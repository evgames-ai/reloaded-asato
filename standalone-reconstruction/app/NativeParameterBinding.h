#pragma once
#include "../contracts/RecoveredState.h"
#include "PresetSelection.h"
#include "NativeMacDriveComposition.h"
#include "NativeMacTransposeComposition.h"
#include "../dsp/NativeSignalPath.hpp"
#include "../dsp/RecoveredParameterTarget.hpp"
#include "../dsp/amps/RecoveredParameterMapping.hpp"
#include "../dsp/mod/RecoveredModMapping.hpp"
#include <cmath>

namespace reloaded::app {
enum MissingNativeStage : std::uint32_t {
    missingGate=1u,missingTranspose=2u,missingCompressor=4u,missingMod=8u,
    missingCab=16u,missingEq=32u,missingDelay=64u,missingReverb=128u,missingDoubler=256u,missingRoom=512u,
    missingMetronome=1024u
};

// Message-thread only: resolve ValueTree paths, validate against public model
// ranges, and map normalized controls BEFORE publishing a POD audio snapshot.
inline dsp::NativeSignalParameters nativeParametersFromPreset(const contracts::PresetDocument& document) {
    const auto number=[&](const juce::String& path,float fallback,float low,float high) {
        const auto value=document.getValue(path);
        const double scalar=value.isVoid()?fallback:static_cast<double>(value);
        return std::isfinite(scalar)?juce::jlimit(low,high,static_cast<float>(scalar)):fallback;
    };
    const auto flag=[&](const juce::String& path,bool fallback) {
        return presetBoolean (document, path, fallback);
    };
    const auto normalized=[&](const juce::String& path,float fallback=.5f) {return number(path,fallback,0.0f,1.0f);};
    const auto nativeNumber=[&](const juce::String& path,float fallback,float low,float high,float interval) {
#if defined(__APPLE__) && defined(__aarch64__)
        return dsp::nativeMacParameterTarget(number(path,fallback,low,high),low,high,interval);
#else
        return dsp::nativeParameterTarget(number(path,fallback,low,high),low,high,interval);
#endif
    };
    // Module descriptors quantize the DSP target separately from the saved
    // model. Continuous amp controls use .001; their outputs use the distinct
    // normalized-to-dB mapper below, which already includes the .1 dB step.
    const auto ampControl=[&](const juce::String& path) {return nativeNumber(path,.5f,0.f,1.f,.001f);};
    const auto ampLevel=[&](const juce::String& path) {
        return dsp::amps::ampOutputDecibelsFromNormalized(normalized(path));
    };
    dsp::NativeSignalParameters p;
#if defined(__APPLE__) && defined(__aarch64__)
    p.amplifierProfile=dsp::NativeAmpProfile::macArm64;
    p.equalizerProfile=dsp::NativeEqProfile::macArm64;
    p.resamplingProfile=dsp::NativeResamplingProfile::macArm64;
    // Partial Tape: checked primitives, supplied NN/conditioning, mono gains,
    // saturation outer arithmetic,wow/flutter and nine stereo gains. OWN
    // tables/producers/loader/startup/prepare/controls/cold keep their policy.
    p.tapeProcessingProfile=dsp::timefx::tape::TapeProcessingProfile::experimentalMacPrimitives;
    // Partial Reverb: supplied Biquad/Stereo processing only; remaining
    // networks/Early/oscillators/feedback/producers/cold keep OWN legacy policy.
    p.reverbProcessingProfile=dsp::timefx::late::ReverbProcessingProfile::experimentalMacPrimitives;
    p.gainProfile=dsp::NativeGainProfile::experimentalMacGraph;
    p.gateProfile=dsp::NativeGateProfile::experimentalMacGraph;
    // Partial candidate: Mac neural leaves and four Biquad recurrences.
    // Coefficients/gains/tone/automation/preparation remain PE/OWN.
    p.compressorProfile=dsp::compressor::CompNeuralProfile::experimentalMacNeural;
    // Explicit app-only ARM64 neural composition. Model/provider/OWN legacy
    // seeds have stable identity across snapshots/TUs; outer wrappers stay PE/OWN.
    p.drive1981Profile=dsp::drives::DriveNeuralProfile::experimentalMacNeural;
    p.proteinProfile=dsp::drives::DriveNeuralProfile::experimentalMacNeural;
    p.drive1981NeuralBindings=mac_drives::drive1981Bindings();
    p.proteinNeuralBindings=mac_drives::proteinBindings();
    // Mac processing +24 local-init filter words; fresh/reset/ratio/outer PE/OWN.
    p.transposeProfile=dsp::transpose::TransposeProcessingProfile::experimentalMacKernel;
    p.transposeCosineProviders=mac_transpose::cosineProviders();
    // Investigative model projection is separate from physical CAB numerics.
    p.cabinetProfile=dsp::NativeCabinetProfile::experimentalMacStockModel;
    p.sourceInitialModulation=true;
    p.modulationProfile=dsp::NativeModulationProfile::macArm64;
    p.macTremoloClock=true;
    p.macTremoloMorph=true;
#endif
    p.inputDecibels=number("/parameters:inputGain",0,-24,24);
    p.outputDecibels=number("/parameters:outputGain",0,-24,24);
    p.pedalsEnabled=isSectionActive(document,ProductSection::pedals);
    p.ampEnabled=isSectionActive(document,ProductSection::amplifier);
    p.tuner={flag("/parameters/tunerParameters:tunerActive",true)?1.f:0.f,
        flag("/parameters/tunerParameters:tunerMuteActive",false)?1.f:0.f,
        number("/parameters/tunerParameters:tunerReferenceFrequency",440.f,420.f,460.f)};
    const juce::String metro="/parameters/metronomeParameters:metronome";
    p.metronome.volumeDecibels=number(metro+"Volume",0.f,-12.f,12.f);
    p.metronome.pan=number(metro+"Pan",0.f,-50.f,50.f)/50.f;
    p.metronome.timeSignature=static_cast<unsigned>(std::lround(number(metro+"TimeSignature",2.f,0.f,20.f)));
    p.metronome.noteLength=static_cast<unsigned>(std::lround(number(metro+"NoteLength",0.f,0.f,3.f)));
    p.metronome.soundSet=static_cast<unsigned>(std::lround(number(metro+"SoundSet",0.f,0.f,5.f)));
    p.metronome.active=flag(metro+"PlayActive",false);
    p.metronomeTransportPlaying=p.metronome.active;
    for(unsigned i=0;i<13;++i)p.metronome.steps[i]=static_cast<std::uint8_t>(std::lround(number(
        metro+"Step"+juce::String(i+1)+"State",i==0?2.f:0.f,0.f,3.f)));
    const auto bpm=document.getValue("/parameters:tapTempoBpm");
    const double bpmValue=bpm.isVoid()?120.:static_cast<double>(bpm);
    p.metronomeBpm=std::isfinite(bpmValue)?juce::jlimit(40.,240.,bpmValue):120.;
    p.selectedAmp=static_cast<std::int32_t>(std::lround(number("selectedAmp",1,0,2)));
    const juce::String clean="/parameters/ampParameters/cleanAmp:cleanAmp";
    p.d30.volume=ampControl(clean+"Volume");p.d30.bass=ampControl(clean+"Bass");
    p.d30.cut=ampControl(clean+"Cut");p.d30.master=ampControl(clean+"Master");
    p.d30OutputDecibels=ampLevel(clean+"Output");
    const juce::String crunch="/parameters/ampParameters/crunchAmp:crunchAmp";
    p.star.gain=ampControl(crunch+"Gain");p.star.bass=ampControl(crunch+"Bass");
    p.star.middle=ampControl(crunch+"Mid");p.star.treble=ampControl(crunch+"Treble");
    p.star.presence=ampControl(crunch+"Presence");p.star.master=ampControl(crunch+"Master");
    p.star.mode=static_cast<float>(std::lround(number(crunch+"Mode",0,0,2)));
    p.starOutputDecibels=ampLevel(crunch+"Output");
    const juce::String lead="/parameters/ampParameters/leadAmp:leadAmp";
    p.lead.gain=ampControl(lead+"Gain");p.lead.bass=ampControl(lead+"Bass");
    p.lead.middle=ampControl(lead+"Mid");p.lead.treble=ampControl(lead+"Treble");
    p.lead.master=ampControl(lead+"Master");p.lead.presence=ampControl(lead+"Presence");
    p.lead.bright=flag(lead+"Bright",true)?1.0f:0.0f;p.lead.shift=flag(lead+"Shift",false)?1.0f:0.0f;
    p.leadOutputDecibels=ampLevel(lead+"Output");
    // Both Mac drives and Compressor match the archived public audio at
    // thousandth-step DSP targets. Presets retain their serialized values.
    const auto steppedPedalControl=[&](const juce::String& path,float fallback=.5f) {
#if defined(__APPLE__) && defined(__aarch64__)
        return nativeNumber(path,fallback,0.f,1.f,.001f);
#else
        return normalized(path,fallback);
#endif
    };
    const juce::String protein="/parameters/pedalParameters/drive1:drive1";
    p.protein={steppedPedalControl(protein+"Gain"),steppedPedalControl(protein+"Tone"),
               steppedPedalControl(protein+"Volume"),steppedPedalControl(protein+"MidBoost",0.f),
               !flag(protein+"Active",false)};
    const juce::String drive="/parameters/pedalParameters/drive2:drive2";
    p.drive1981={steppedPedalControl(drive+"Gain"),steppedPedalControl(drive+"Cut"),steppedPedalControl(drive+"Volume"),
                 !flag(drive+"Active",false)};
    p.gateEnabled=flag("/parameters:gateActive",true);
    p.gateThresholdNormalized=(number("/parameters:gateThreshold",-80,-96,0)+96.f)/96.f;
    p.transposeSemitones=static_cast<int>(std::lround(number("/parameters:transpose",0,-12,12)));
    p.doublerActive=flag("/parameters:doublerActive",false);
    p.doubler.spreadMilliseconds=number("/parameters:doublerSpread",6,3,20);
    const juce::String comp="/parameters/pedalParameters/compressor:compressor";
    p.compressor={steppedPedalControl(comp+"Compression"),steppedPedalControl(comp+"EQ"),
                  steppedPedalControl(comp+"Volume"),steppedPedalControl(comp+"Mix"),
                  flag(comp+"Active",false)?0.f:1.f};
    const juce::String modulation="/parameters/pedalParameters/mod:mod";
    p.modulation.rate=dsp::mod::modSpeedPropertyToNativeRate(number(modulation+"Speed",3.92f,.69f,7.19f));
    p.modulation.intensity=nativeNumber(modulation+"Intensity",.5f,0.f,1.f,.01f);
    p.modulation.mode=static_cast<float>(std::lround(number(modulation+"Mode",0,0,2)));
    p.modulation.bypass=flag(modulation+"Active",false)?0.f:1.f;
    p.cabinetEnabled=isSectionActive(document,ProductSection::cabinet);
    p.cabinet.cabinet=static_cast<dsp::cab::Cabinet>(effectiveCabinetIndex(document));
    for (unsigned side=0;side<2;++side) {
        const juce::String prefix=side==0?"/parameters/cabParameters:left":"/parameters/cabParameters:right";
        auto& mic=p.cabinet.mic[side];
        for (unsigned bank=0;bank<3;++bank) {
            mic.microphone[bank]=static_cast<unsigned>(std::lround(number(prefix+"Cab"+juce::String(bank)+"MicType",side==0?0.f:8.f,0,10)));
        }
        mic.position=normalized(prefix+"CabPosition");mic.distance=normalized(prefix+"CabDistance",0);
        mic.levelDecibels=number(prefix+"CabMicLevel",0,-40,6);
        mic.pan=number(prefix+"CabPan",0,-50,50)/50.0f;
        mic.active=flag(prefix+"CabActive",true);mic.inverted=flag(prefix+"CabPhase",false);
        mic.stereo=flag(prefix+"CabStereo",false);
        p.cabinetRoom[side].active=flag(prefix+"RoomActive",false);
        auto roomLevel=number(prefix+"RoomMicLevel",-6,-40,6);
#if defined(__APPLE__) && defined(__aarch64__)
        // Apply the Room Send 0.1 dB step in decibels. The archived 0 dB
        // sends use exact unity, and the factory -9.03078 dB uses -9 dB.
        roomLevel=std::round(roomLevel*10.f)/10.f;
#endif
        p.cabinetRoom[side].levelDecibels=roomLevel;
    }
    const auto selectedCab=static_cast<unsigned>(p.cabinet.cabinet);
    for(const auto& mic:p.cabinet.mic)
        if(p.cabinetEnabled&&mic.active&&mic.microphone[selectedCab]==10)p.missingActiveStages|=missingCab;
    p.equalizer.bypassed=!isSectionActive(document,ProductSection::equalizer);
    p.equalizer.selected=p.selectedAmp;
    for(unsigned bank=0;bank<3;++bank) {
        const juce::String name=bank==0?"cleanEQ":bank==1?"crunchEQ":"leadEQ";
        const juce::String prefix="/parameters/eqParameters/"+name+":"+name;
        auto& eq=p.equalizer.banks[bank];
        eq.bypassed=!flag(prefix+"Active",true);
        for(unsigned band=0;band<9;++band)eq.bandDecibels[band]=nativeNumber(prefix+"Band"+juce::String(band+1),0,-12,12,.01f);
        eq.highpass=nativeNumber(prefix+"Hpf",20,20,500,.1f);eq.lowpass=nativeNumber(prefix+"Lpf",20000,1000,20000,.1f);
    }
    p.postEffectsEnabled=isSectionActive(document,ProductSection::postEffects);
    const juce::String delay="/parameters/fxParameters/delay:delay";
    p.tapeDelay.active=flag(delay+"Active",false);
    p.tapeDelay.mix=nativeNumber(delay+"Mix",.5f,0.f,1.f,.01f);p.tapeDelay.feedback=nativeNumber(delay+"Feedback",.5f,0.f,1.f,.01f);
    p.tapeDelay.treble=nativeNumber(delay+"Treble",.5f,0.f,1.f,.01f);p.tapeDelay.bass=nativeNumber(delay+"Bass",.5f,0.f,1.f,.01f);
#if defined(__APPLE__) && defined(__aarch64__)
    p.tapeDelay.width=nativeNumber(delay+"Width",1.f,0.f,1.f,.01f);
#else
    p.tapeDelay.width=normalized(delay+"Width",1);
#endif
    p.tapeDelay.timeMilliseconds=nativeNumber(delay+"Time",500,16,2500,.1f);
    p.tapeDelay.mode=static_cast<unsigned>(std::lround(number(delay+"ModeSelector",0,0,3)));
    p.tapeDelay.syncMode=static_cast<unsigned>(std::lround(number(delay+"SyncMode",1,0,2)));
    p.tapeDelay.syncNote=static_cast<unsigned>(std::lround(number(delay+"SyncNote",13,0,20)));
    p.tapeDelay.tempo=nativeNumber(delay+"Tempo",120,40,240,.1f);
    p.tapeDelay.tapeDrive=nativeNumber(delay+"TapeDrive",0,0,1,.01f);p.tapeDelay.tapeModulation=nativeNumber(delay+"TapeMod",.5f,0.f,1.f,.01f);
    const juce::String reverb="/parameters/fxParameters/reverb:reverb";
    p.reverb.active=flag(reverb+"Active",false);
    p.reverb.mode=static_cast<unsigned>(std::lround(number(reverb+"Mode",0,0,1)));
    p.reverb.mix=normalized(reverb+"Mix");
    p.reverb.decaySeconds=number(reverb+"Decay",2.5f,1,60);
    p.reverb.lowCutHz=number(reverb+"LowCut",20,20,500);
    p.reverb.highCutHz=number(reverb+"HighCut",5000,800,5000);
    p.reverb.predelayMilliseconds=number(reverb+"PreDelay",50,1,200);
#if defined(__APPLE__) && defined(__aarch64__)
    // PRIVATE V9 opt-in: partial post arithmetic, not complete Mac Doubler.
    p.doubler.profile=dsp::doubler::DoublerArithmeticProfile::experimentalMacPost;
#endif
    return p;
}

inline juce::String missingNativeStagesText(std::uint32_t bits, bool portuguese = true) {
    juce::StringArray names;
    for (const auto& entry:std::initializer_list<std::pair<std::uint32_t,const char*>>{
        {missingGate,"gate"},{missingTranspose,"transpose"},{missingCompressor,"compressor"},
        {missingMod,"mod"},{missingCab,portuguese?"IR próprio indisponível":"custom IR unavailable"},{missingEq,"EQ"},{missingDelay,"delay"},
        {missingReverb,"reverb"},{missingDoubler,"doubler"},{missingRoom,portuguese?"ambiência do gabinete":"cabinet Room"},
        {missingMetronome,portuguese?"metrônomo":"metronome"}})
        if (bits&entry.first) names.add(juce::String::fromUTF8(entry.second));
    return names.joinIntoString(", ");
}
}
