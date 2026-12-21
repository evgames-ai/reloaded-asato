#include <juce_audio_formats/juce_audio_formats.h>
#include "../dsp/amps/RecoveredD30Mono.hpp"
#include "../dsp/amps/RecoveredStar.hpp"
#include "../dsp/drives/RecoveredDrive1981Mono.hpp"
#include "../dsp/drives/RecoveredProteinMono.hpp"
#include "../dsp/compressor/RecoveredCompModel.hpp"
#include "../dsp/timefx/RecoveredEarlyReflections.hpp"
#include "../dsp/timefx/tape/RecoveredTapeModulation.hpp"
#include "NativeParameterBinding.h"
#include "NativeInputRouting.h"
#include "NativeIRCache.h"
#include "../dsp/NativeAudioAdapter.hpp"
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>

// Own offline file adapter. Isolated modes use the file's INNER-core rate.
// Preset mode uses the same recovered resamplers and48k graph as the Mac app;
// complete original-host/preset/runtime equivalence remains unqualified.
namespace {
float number(const std::map<std::string, std::string>& args, const char* key,
             float fallback, float minimum, float maximum) {
    const auto found = args.find(key);
    if (found == args.end()) return fallback;
    char* end = nullptr;
    const float value = std::strtof(found->second.c_str(), &end);
    if (end == found->second.c_str() || *end != '\0' || !std::isfinite(value)
        || value < minimum || value > maximum)
        throw std::runtime_error(std::string("Valor fora do intervalo: ") + key);
    return value;
}

std::string required(const std::map<std::string, std::string>& args, const char* key) {
    const auto found = args.find(key);
    if (found == args.end() || found->second.empty()) throw std::runtime_error(std::string("Falta ") + key);
    return found->second;
}

void help() {
    std::cout << "Render offline dos núcleos recuperados, sem abrir dispositivos.\n"
        "  --input /arquivo.wav --output /novo.wav\n"
        "  --module d30|star|1981|1981-d30|1981-star|compressor-neural|early|tape-wow\n"
        "           protein|protein-d30|protein-star|preset\n"
        "  Prévia do preset: --module preset --preset /arquivo.xml [--tail-ms 3000]\n"
        "  D30: --amp-volume .5 --amp-bass .5 --amp-cut .5 --amp-master .5 --amp-output-db 0\n"
        "  Star: --amp-gain .5 --amp-master .3 --amp-treble .5 --amp-middle .5\n"
        "        --amp-bass .5 --amp-presence .5 --amp-mode 0 --amp-output-db 0\n"
        "  1981: --drive .5 --drive-cut .5 --drive-volume .5\n"
        "  Protein: --protein-gain .5 --protein-tone .5 --protein-volume .5 --protein-midboost 0\n"
        "  Compressor neural: --compression .5\n"
        "  Early reflections: --predelay-ms 0\n"
        "  Tape wow/flutter: --tape-level .5 --tape-shape .5\n"
        "Controles normalizados [0,1]; modo Star 0/1/2. Saída WAV float32 sem normalização.\n"
        "Modos isolados usam a taxa do arquivo diretamente no núcleo interno, sem reamostragem/cab.\n"
        "O modo preset usa a prévia do app, gabinetes e reamostragem real; taxas32 a192kHz.\n"
        "Estágios ativos ainda ausentes são informados no relatório. Não é equivalência do produto inteiro.\n";
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 1 || (argc == 2 && std::string(argv[1]) == "--help")) { help(); return 0; }
        const std::array<std::string, 26> allowed {{"--input", "--output", "--module","--preset","--tail-ms",
            "--amp-volume", "--amp-bass", "--amp-cut", "--amp-master", "--amp-output-db",
            "--drive", "--drive-cut", "--drive-volume", "--compression", "--predelay-ms",
            "--amp-gain", "--amp-treble", "--amp-middle", "--amp-presence", "--amp-mode",
            "--tape-level", "--tape-shape", "--protein-gain", "--protein-tone", "--protein-volume", "--protein-midboost"}};
        std::map<std::string, std::string> args;
        for (int i = 1; i < argc; i += 2) {
            const std::string key = argv[i];
            if (i + 1 == argc || std::find(allowed.begin(), allowed.end(), key) == allowed.end()
                || !args.emplace(key, argv[i + 1]).second)
                throw std::runtime_error("Argumento ausente, desconhecido ou repetido: " + key);
        }
        const auto module = required(args, "--module");
        const bool nativePreset=module=="preset";
        const bool d30 = module == "d30" || module == "1981-d30" || module == "protein-d30";
        const bool star = module == "star" || module == "1981-star" || module == "protein-star";
        const bool amp = d30 || star;
        const bool drive = module == "1981" || module == "1981-d30" || module == "1981-star";
        const bool comp = module == "compressor-neural", early = module == "early";
        const bool tape = module == "tape-wow";
        const bool protein = module == "protein" || module == "protein-d30" || module == "protein-star";
        if (!nativePreset && !amp && !drive && !protein && !comp && !early && !tape) throw std::runtime_error("Módulo desconhecido");
        for (const auto& entry : args) {
            const auto& key = entry.first;
            if ((key.find("--amp-") == 0 && !amp)
                || ((key == "--amp-volume" || key == "--amp-cut") && !d30)
                || ((key == "--amp-gain" || key == "--amp-treble" || key == "--amp-middle"
                     || key == "--amp-presence" || key == "--amp-mode") && !star)
                || (key.find("--drive") == 0 && !drive)
                || (key == "--compression" && !comp) || (key == "--predelay-ms" && !early)
                || (key.find("--tape-") == 0 && !tape) || (key.find("--protein-") == 0 && !protein)
                || ((key=="--preset"||key=="--tail-ms")&&!nativePreset))
                throw std::runtime_error("Controle não pertence ao módulo: " + key);
        }
        const auto inputPath = juce::String::fromUTF8(required(args, "--input").c_str());
        const auto outputPath = juce::String::fromUTF8(required(args, "--output").c_str());
        if (!juce::File::isAbsolutePath(inputPath) || !juce::File::isAbsolutePath(outputPath))
            throw std::runtime_error("Use caminhos absolutos para entrada e saida");
        const juce::File input(inputPath), destination(outputPath);
        if (!input.existsAsFile() || destination.exists()) throw std::runtime_error("Entrada ausente ou saida ja existente");
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(input));
        if (!reader || reader->numChannels < 1 || reader->numChannels > 2
            || !std::isfinite(reader->sampleRate) || reader->sampleRate < 8000 || reader->sampleRate > (nativePreset?192000:96000)
            || reader->lengthInSamples <= 0)
            throw std::runtime_error("Entrada deve ter 1 ou 2 canais, taxa suportada e conter áudio");
        const float rate = static_cast<float>(reader->sampleRate);
        if (protein && rate < 32000.0f)
            throw std::runtime_error("O render de Protein usa taxa interna entre 32 e 96 kHz");
        const int channels = early||nativePreset ? 2 : static_cast<int>(reader->numChannels);
        std::unique_ptr<reloaded::dsp::NativeAudioAdapter> native;
        reloaded::dsp::NativeSignalParameters nativeParameters;
        juce::File presetFile;
        if(nativePreset) {
            const auto path=juce::String::fromUTF8(required(args,"--preset").c_str());
            if(!juce::File::isAbsolutePath(path))throw std::runtime_error("Use caminho absoluto para o preset");
            presetFile=juce::File(path);reloaded::contracts::PresetDocument document;
            const auto result=document.load(presetFile);
            if(result.failed())throw std::runtime_error(result.getErrorMessage().toStdString());
            nativeParameters=reloaded::app::nativeParametersFromPreset(document);
            reloaded::app::NativeIRCache cache;cache.loadSynchronously(document);cache.populate(nativeParameters);
            if(nativeParameters.missingActiveStages&reloaded::app::missingCab)
                throw std::runtime_error(cache.activeError(nativeParameters).toStdString());
            // Existing file-adapter policy: one channel selects logical Mono,
            // two channels select StereoDual. This is not a device-bus rule.
            nativeParameters=reloaded::app::nativeParametersForInputRouting(nativeParameters,reader->numChannels==1);
            native=std::make_unique<reloaded::dsp::NativeAudioAdapter>();
            if(!native->prepare(rate,nativeParameters))throw std::runtime_error("Taxa da prévia deve ser32/44,1/48/88,2/96/176,4/192kHz");
        }
        const auto tailFrames=nativePreset?static_cast<juce::int64>(std::llround(double(rate)*number(args,"--tail-ms",0,0,30000)*.001)):0;
        const auto renderFrames=reader->lengthInSamples+tailFrames;
        const std::array<float, 4> controls {{
            number(args, "--amp-volume", 0.5f, 0, 1),
            number(args, "--amp-cut", 0.5f, 0, 1),
            number(args, "--amp-master", 0.5f, 0, 1),
            number(args, "--amp-bass", 0.5f, 0, 1)}};
        const float outputDb = number(args, "--amp-output-db", 0, -60, 12);
        reloaded::dsp::amps::StarControls starControls;
        starControls.gain = number(args, "--amp-gain", 0.5f, 0, 1);
        starControls.master = number(args, "--amp-master", 0.3f, 0, 1);
        starControls.treble = number(args, "--amp-treble", 0.5f, 0, 1);
        starControls.middle = number(args, "--amp-middle", 0.5f, 0, 1);
        starControls.bass = number(args, "--amp-bass", 0.5f, 0, 1);
        starControls.presence = number(args, "--amp-presence", 0.5f, 0, 1);
        starControls.mode = number(args, "--amp-mode", 0, 0, 2);
        if (starControls.mode != std::floor(starControls.mode)) throw std::runtime_error("Modo Star deve ser 0, 1 ou 2");
        const reloaded::dsp::drives::Drive1981Parameters driveParameters {
            number(args, "--drive", 0.5f, 0, 1), number(args, "--drive-cut", 0.5f, 0, 1),
            number(args, "--drive-volume", 0.5f, 0, 1), false};
        const reloaded::dsp::drives::ProteinParameters proteinParameters {
            number(args, "--protein-gain", 0.5f, 0, 1), number(args, "--protein-tone", 0.5f, 0, 1),
            number(args, "--protein-volume", 0.5f, 0, 1), number(args, "--protein-midboost", 0.0f, 0, 1), false};
        const float compression = number(args, "--compression", 0.5f, 0, 1);
        const float predelay = number(args, "--predelay-ms", 0, 0, 1000);
        const float tapeLevel = number(args, "--tape-level", 0.5f, 0, 1);
        const float tapeShape = number(args, "--tape-shape", 0.5f, 0, 1);
        std::array<reloaded::dsp::amps::D30MonoState, 2> ampStates;
        std::array<reloaded::dsp::amps::StarMonoState, 2> starStates;
        std::array<reloaded::dsp::drives::Drive1981MonoState, 2> driveStates;
        std::array<reloaded::dsp::drives::ProteinMonoState, 2> proteinStates;
        std::array<reloaded::dsp::compressor::CompState, 2> compStates;
        auto earlyState = std::make_unique<reloaded::dsp::timefx::EarlyReflectionsState>();
        // Tape states contain pointers into their own storage. Establish their
        // final addresses before reset/bind and never copy them afterwards.
        std::array<reloaded::dsp::timefx::tape::TapeWowFlutterState, 2> tapeStates;
        for (int channel = 0; channel < channels; ++channel) {
            if (d30) reloaded::dsp::amps::prepareD30Mono(rate, controls, outputDb, ampStates[channel]);
            if (star) reloaded::dsp::amps::prepareStarMono(rate, starControls, outputDb, starStates[channel]);
            if (drive) reloaded::dsp::drives::prepareDrive1981Mono(driveStates[channel], rate, driveParameters);
            if (protein) reloaded::dsp::drives::prepareProteinMono(proteinStates[channel], rate, proteinParameters);
            if (comp) reloaded::dsp::compressor::prepareComp(compression, compStates[channel]);
            if (tape && !reloaded::dsp::timefx::tape::resetRecoveredTapeWowFlutter(
                    tapeStates[channel], rate, tapeLevel, tapeShape))
                throw std::runtime_error("Preparo de wow/flutter recusado");
        }
        if (early && !reloaded::dsp::timefx::resetEarlyReflections(*earlyState, rate, predelay))
            throw std::runtime_error("Preparo de early reflections recusado");
        std::unique_ptr<juce::OutputStream> stream = destination.createOutputStream();
        juce::WavAudioFormat wav;
        const auto options = juce::AudioFormatWriterOptions().withSampleRate(reader->sampleRate)
            .withNumChannels(channels).withBitsPerSample(32)
            .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
        auto writer = wav.createWriterFor(stream, options);
        if (!writer) throw std::runtime_error("Nao foi possivel criar WAV float32");
        constexpr int blockSize = 32;
        juce::AudioBuffer<float> block(2, blockSize);
        float inputPeak = 0, outputPeak = 0;
        for (juce::int64 position = 0; position < renderFrames; position += blockSize) {
            const int count = static_cast<int>(juce::jmin<juce::int64>(blockSize, renderFrames - position));
            block.clear();
            const int readCount=static_cast<int>(juce::jmax<juce::int64>(0,juce::jmin<juce::int64>(count,reader->lengthInSamples-position)));
            if (readCount>0&&!reader->read(&block, 0, readCount, position, true, true)) throw std::runtime_error("Falha ao ler audio");
            if ((early||nativePreset) && reader->numChannels == 1) block.copyFrom(1, 0, block, 0, 0, count);
            for (int channel = 0; channel < channels; ++channel) {
                auto* samples = block.getWritePointer(channel);
                for (int i = 0; i < count; ++i) {
                    if (!std::isfinite(samples[i])) throw std::runtime_error("Entrada contem NaN ou infinito");
                    inputPeak = juce::jmax(inputPeak, std::abs(samples[i]));
                }
                if (drive) reloaded::dsp::drives::processDrive1981MonoBlock32(samples, driveStates[channel]);
                if (protein) reloaded::dsp::drives::processProteinMonoBlock32(samples, proteinStates[channel]);
                if (d30) reloaded::dsp::amps::processD30MonoBlock32(samples, ampStates[channel]);
                if (star) reloaded::dsp::amps::processStarMonoBlock32(samples, starStates[channel]);
                if (comp) reloaded::dsp::compressor::processCompNeuralBlock32(samples, samples, compStates[channel]);
                if (tape) reloaded::dsp::timefx::tape::processTapeWowFlutterBlock32(samples, tapeStates[channel]);
            }
            if (early) reloaded::dsp::timefx::processEarlyReflectionsBlock32(
                block.getWritePointer(0), block.getWritePointer(1), *earlyState);
            if(nativePreset) {
                native->processStereo(block.getReadPointer(0),block.getReadPointer(1),block.getWritePointer(0),block.getWritePointer(1),static_cast<std::size_t>(count));
                if(!native->supported())throw std::runtime_error("Configuração de preset fora da prévia atual (por exemplo IR customizado)");
                if(native->nonFiniteSamples()!=0)throw std::runtime_error("A cadeia gerou valor não finito; render recusado");
            }
            for (int channel = 0; channel < channels; ++channel)
                for (int i = 0; i < count; ++i) {
                    const float value = block.getSample(channel, i);
                    if (!std::isfinite(value)) throw std::runtime_error("Modulo produziu valor nao finito");
                    outputPeak = juce::jmax(outputPeak, std::abs(value));
                }
            if (!writer->writeFromAudioSampleBuffer(block, 0, count)) throw std::runtime_error("Falha ao escrever WAV");
        }
        writer.reset();
        auto* details = new juce::DynamicObject;
        details->setProperty("module", juce::String(module));
        details->setProperty("input", input.getFullPathName());
        details->setProperty("output", destination.getFullPathName());
        details->setProperty("frames", renderFrames);
        details->setProperty("input_frames", reader->lengthInSamples);
        details->setProperty("input_channels", static_cast<int>(reader->numChannels));
        details->setProperty("block_frames", blockSize);
        details->setProperty("tail_frames",tailFrames);
        details->setProperty("channels", channels);
        details->setProperty("sample_rate_inner_core", nativePreset?48000.0:reader->sampleRate);
        details->setProperty("sample_rate_file",reader->sampleRate);
        details->setProperty("input_peak", inputPeak);
        details->setProperty("output_peak", outputPeak);
        details->setProperty("output_format", "WAV IEEE float32, no normalization");
        details->setProperty("original_resampling", nativePreset);
        details->setProperty("cabinet_included", nativePreset&&nativeParameters.cabinetEnabled);
        if(nativePreset) {
            details->setProperty("preset",presetFile.getFullPathName());
            details->setProperty("selected_amp",nativeParameters.selectedAmp);
            const auto ampProfile=nativeParameters.amplifierProfile;
            details->setProperty("amp_kernel_profile",ampProfile==reloaded::dsp::NativeAmpProfile::macArm64?"own-prepared-three-mac-amps":
                ampProfile==reloaded::dsp::NativeAmpProfile::macD30StarLeadPe?"own-prepared-d30mac-starmac-leadpe":"windows-pe");
            details->setProperty("amp_preparation_policy",ampProfile==reloaded::dsp::NativeAmpProfile::macArm64?"own-native-fresh-48k-three-mac-path0":
                ampProfile==reloaded::dsp::NativeAmpProfile::macD30StarLeadPe?"own-native-fresh-48k-leadpe-path0":"legacy-native-prepare");
            details->setProperty("amp_output_mapper_profile","windows-pe-recovered");
            details->setProperty("eq_kernel_profile",nativeParameters.equalizerProfile==reloaded::dsp::NativeEqProfile::macArm64?"prepared-mac-arm64":"windows-pe");
            details->setProperty("mod_preparation_policy",nativeParameters.sourceInitialModulation?"source-cold-model-selection":"legacy-selected-model");
            details->setProperty("resampling_kernel_profile",nativeParameters.resamplingProfile==reloaded::dsp::NativeResamplingProfile::macArm64?"prepared-mac-arm64-source-static":"windows-pe");
            details->setProperty("selected_cabinet",static_cast<int>(nativeParameters.cabinet.cabinet));
            details->setProperty("gate_active",nativeParameters.gateEnabled);
            details->setProperty("transpose_semitones",nativeParameters.transposeSemitones);
            details->setProperty("transpose_declared_latency_48k",static_cast<int>(reloaded::dsp::transpose::transposeDeclaredLatency48k));
            details->setProperty("doubler_requested",nativeParameters.doublerActive);
            details->setProperty("tuner_active",nativeParameters.tuner.enabled!=0.f);
            details->setProperty("tuner_mute_requested",nativeParameters.tuner.mute!=0.f);
            details->setProperty("tuner_reference_hz",nativeParameters.tuner.referenceFrequency);
            const auto tuner=native->tunerSnapshot();
            details->setProperty("tuner_has_published",native->tunerHasPublished());
            details->setProperty("tuner_reading_valid",tuner.valid!=0&&native->tunerHasPublished()&&nativeParameters.tuner.enabled!=0.f);
            details->setProperty("tuner_frequency_hz",tuner.frequency);
            details->setProperty("tuner_note_index",tuner.noteIndex);
            details->setProperty("tuner_cents",tuner.cents);
            details->setProperty("metronome_active",nativeParameters.metronome.active);
            details->setProperty("metronome_transport_playing",nativeParameters.metronomeTransportPlaying);
            details->setProperty("metronome_bpm",nativeParameters.metronomeBpm);
            details->setProperty("metronome_current_step",native->metronomeCurrentStep());
            details->setProperty("compressor_active",nativeParameters.pedalsEnabled&&nativeParameters.compressor.bypass==0.f);
            details->setProperty("modulation_active",nativeParameters.pedalsEnabled&&nativeParameters.modulation.bypass==0.f);
            details->setProperty("room_active",nativeParameters.cabinetRoom[0].active||nativeParameters.cabinetRoom[1].active);
            details->setProperty("post_effects_section_active",nativeParameters.postEffectsEnabled);
            details->setProperty("delay_control_active",nativeParameters.tapeDelay.active);
            details->setProperty("reverb_control_active",nativeParameters.reverb.active);
            details->setProperty("delay_active",nativeParameters.postEffectsEnabled&&nativeParameters.tapeDelay.active);
            details->setProperty("reverb_active",nativeParameters.postEffectsEnabled&&nativeParameters.reverb.active);
            unsigned customCount=0;for(const auto& impulse:nativeParameters.customImpulses)customCount+=impulse.payload.available?1u:0u;
            details->setProperty("custom_impulses_loaded",static_cast<int>(customCount));
            details->setProperty("unavailable_active_stages",reloaded::app::missingNativeStagesText(nativeParameters.missingActiveStages));
            details->setProperty("host_fifo_preload_frames",static_cast<juce::int64>(native->preloadFrames()));
            details->setProperty("routing",nativeParameters.monoInput?"own mono to stereo; no automatic normalization":"own stereo dual; no automatic normalization");
        }
        details->setProperty("complete_preset_chain", false);
        std::cout << juce::JSON::toString(juce::var(details), true) << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
