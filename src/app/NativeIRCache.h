#pragma once
#include "Portuguese.h"
#include "NativeParameterBinding.h"
#include "../dsp/cab/RecoveredCustomIRPreparation.hpp"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <memory>
#include <vector>

namespace reloaded::app {
inline juce::String nativeIRFileProperty(unsigned id) {
    return juce::String("/parameters/cabParameters:")+(id<3?"left":"right")
        +"Cab"+juce::String(id%3)+"ChosenIRFilePath";
}
struct NativeIRLoadResult {
    dsp::cab::CustomIRPayload payload;
    dsp::cab::CustomIRPreparationInfo preparation;
    juce::String error;
};

#if defined(__APPLE__) && defined(__aarch64__)
inline constexpr auto nativeIRPreparationProfile=dsp::cab::CustomIRPreparationProfile::macArm64;
#else
inline constexpr auto nativeIRPreparationProfile=dsp::cab::CustomIRPreparationProfile::windowsPe;
#endif

// Own WAV decoder around the separately qualified pure preprocessing math.
// Only the first channel and first48000 source frames enter that boundary.
// This function allocates and reads files; it must never run on the audio thread.
inline NativeIRLoadResult loadNativeIR(const juce::String& path) {
    NativeIRLoadResult result;
    const auto fail=[&](const juce::String& message){result.error=message;return result;};
    if(path.isEmpty())return fail(juce::String::fromUTF8 ("Choose a WAV file for the custom IR."));
    if(!juce::File::isAbsolutePath(path))return fail(juce::String::fromUTF8 ("Find the IR file from this preset on your Mac."));
    const juce::File file(path);
    if(!file.hasFileExtension("wav"))return fail(juce::String::fromUTF8 ("The custom IR must be a WAV file."));
    if(!file.existsAsFile())return fail(juce::String::fromUTF8 ("IR file not found: ")+file.getFileName());
    try {
        juce::WavAudioFormat format;
        auto stream=file.createInputStream();
        if(!stream)return fail(juce::String::fromUTF8 ("Could not open the IR file."));
        std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(stream.release(),true));
        if(!reader||reader->numChannels==0||reader->lengthInSamples<2)
            return fail(juce::String::fromUTF8 ("Could not read the WAV samples."));
        const int frames=static_cast<int>(std::min<juce::int64>(48000,reader->lengthInSamples));
        std::vector<float> firstChannel(static_cast<std::size_t>(frames));
        float* destinations[]{firstChannel.data()};
        if(!reader->read(destinations,1,0,frames))return fail(juce::String::fromUTF8 ("Could not read the first IR channel."));
        if(!dsp::cab::prepareCustomImpulse48k(firstChannel.data(),firstChannel.size(),reader->sampleRate,
                                            result.payload.forward,&result.preparation,nativeIRPreparationProfile))
            return fail(juce::String::fromUTF8 ("IR outside the validated range. Use 16 to 192 kHz, at least two samples and finite values up to ±16."));
        result.payload.available=true;
        return result;
    }catch(const std::exception&){return fail(juce::String::fromUTF8 ("Could not prepare the custom IR."));}
}

inline juce::String localizedIRError (const juce::String& error)
{
    if (isPortuguese())
    {
        const std::pair<const char*,const char*> messages[] {
        { "Choose a WAV file for the custom IR.", "Escolha um arquivo WAV para o IR próprio." },
        { "Find the IR file from this preset on your Mac.", "Localize no Mac o arquivo do IR salvo neste preset." },
        { "The custom IR must be a WAV file.", "O IR próprio deve ser um arquivo WAV." },
        { "IR file not found: ", "Arquivo de IR não encontrado: " },
        { "Could not open the IR file.", "Não foi possível abrir o arquivo do IR." },
        { "Could not read the WAV samples.", "Não foi possível ler as amostras do WAV." },
        { "Could not read the first IR channel.", "Falha ao ler o primeiro canal do IR." },
        { "IR outside the validated range. Use 16 to 192 kHz, at least two samples and finite values up to ±16.", "IR fora do domínio validado: 16 a 192 kHz, ao menos duas amostras e valores finitos até ±16." },
        { "Could not prepare the custom IR.", "Não foi possível preparar o IR próprio." },
        };
        for (const auto& [en,pt] : messages)
        {
            const auto prefix = juce::String::fromUTF8 (en);
            if (error == prefix || (prefix.endsWith (": ") && error.startsWith (prefix)))
                return juce::String::fromUTF8 (pt) + error.substring (prefix.length());
        }
    }
    return error;
}

// Message-thread owner with one file/FFT worker. The audio thread sees only
// NativeCustomIR values in the existing three-slot POD mailbox. Old jobs may
// finish after a preset switch; generation checks discard their results.
class NativeIRCache {
public:
    NativeIRCache():state(std::make_shared<State>()),worker(1){}
    ~NativeIRCache(){state.reset();}

    void invalidateFile (const juce::String& property)
    {
        for (unsigned id = 0; id < state->entries.size(); ++id)
        {
            if (nativeIRFileProperty (id) == property)
            {
                state->entries[id].signature.clear();
                return;
            }
        }
    }

    void refreshAsync(const contracts::PresetDocument& document,std::function<void()> changed) {
        for(unsigned id=0;id<6;++id) {
            const auto path=document.getValue(nativeIRFileProperty(id)).toString();
            const auto key=signature(path);auto& entry=state->entries[id];
            if(key==entry.signature)continue;
            const auto generation=begin(entry,key);
            if(path.isEmpty()){entry.loading=false;continue;}
            std::weak_ptr<State> weak=state;
            worker.addJob([weak,path,id,generation,changed]{
                auto loaded=std::make_shared<NativeIRLoadResult>(loadNativeIR(path));
                juce::MessageManager::callAsync([weak,id,generation,loaded,changed]{
                    if(auto current=weak.lock()) {
                        auto& item=current->entries[id];
                        if(item.generation!=generation)return;
                        item.loaded=*loaded;item.value.payload=loaded->payload;item.loading=false;
                        item.value.revision=++current->sequence;
                        if(changed)changed();
                    }
                });
            });
        }
    }
    // Offline caller has no message loop. Same decoder/math, synchronous on
    // the rendering thread before constructing/preparing the audio pipeline.
    void loadSynchronously(const contracts::PresetDocument& document) {
        for(unsigned id=0;id<6;++id) {
            auto& entry=state->entries[id];const auto path=document.getValue(nativeIRFileProperty(id)).toString();
            begin(entry,signature(path));entry.loading=false;
            if(!path.isEmpty()){entry.loaded=loadNativeIR(path);entry.value.payload=entry.loaded.payload;}
        }
    }
    void populate(dsp::NativeSignalParameters& p) const {
        p.missingActiveStages&=~std::uint32_t(missingCab);
        for(unsigned id=0;id<6;++id)p.customImpulses[id]=state->entries[id].value;
        const auto bank=static_cast<unsigned>(p.cabinet.cabinet);
        if(bank>2||!p.cabinetEnabled)return;
        for(unsigned side=0;side<2;++side)
            if(p.cabinet.mic[side].active&&p.cabinet.mic[side].microphone[bank]==dsp::cab::customMicrophone
                &&!p.customImpulses[side*3+bank].payload.available)p.missingActiveStages|=missingCab;
    }
    juce::String activeError(const dsp::NativeSignalParameters& p) const {
        const auto bank=static_cast<unsigned>(p.cabinet.cabinet);juce::StringArray messages;
        if(bank>2||!p.cabinetEnabled)return {};
        for(unsigned side=0;side<2;++side)if(p.cabinet.mic[side].active&&p.cabinet.mic[side].microphone[bank]==10) {
            const auto& entry=state->entries[side*3+bank];
            if(entry.loading)messages.add(uiText ("Preparing custom IR…", "Preparando IR próprio…"));
            else if(!entry.value.payload.available)messages.add(entry.loaded.error.isNotEmpty()?localizedIRError(entry.loaded.error)
                :uiText ("Choose the custom IR WAV from the microphone menu.", "Escolha o WAV do IR próprio no menu do microfone."));
        }
        messages.removeDuplicates(false);return messages.joinIntoString(" ");
    }
private:
    struct Entry {
        juce::String signature;
        dsp::NativeCustomIR value;
        NativeIRLoadResult loaded;
        std::uint64_t generation=0;
        bool loading=false;
    };
    struct State {std::array<Entry,6> entries;std::uint64_t sequence=0;};
    std::shared_ptr<State> state;
    juce::ThreadPool worker;
    std::uint64_t begin(Entry& entry,const juce::String& key) {
        entry.signature=key;entry.value={};entry.loaded={};entry.loading=true;
        entry.value.revision=++state->sequence;return ++entry.generation;
    }
    static juce::String signature(const juce::String& path) {
        if(path.isEmpty()||!juce::File::isAbsolutePath(path))return path;
        const juce::File file(path);
        return path+"\n"+juce::String(file.getSize())+"\n"+juce::String(file.getLastModificationTime().toMilliseconds());
    }
};
} // namespace reloaded::app
