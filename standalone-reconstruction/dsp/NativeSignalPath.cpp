#include "NativeSignalPath.hpp"
#include "NativeMacFpScope.hpp"
#include "mod/RecoveredModChorusLifecycle.hpp"
#include "mod/RecoveredModInitialSelection.hpp"
#include "eq/RecoveredEqLifecycle.hpp"
#include "eq/mac/RecoveredMacEqFpScope.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp {
namespace {
bool validTremoloClockControls(const NativeSignalParameters& p) noexcept {
#if !defined(__APPLE__) || !defined(__aarch64__)
    if(p.macTremoloMorph)return false;
#endif
    return (!p.macTremoloMorph||p.macTremoloClock)
        &&(!p.macTremoloClock||(p.modulationProfile==NativeModulationProfile::macArm64
        &&std::isfinite(p.modulationSync)&&p.modulationSync>=0.f&&p.modulationSync<=1.f
        &&std::isfinite(p.modulationNote)&&p.modulationNote>=0.f&&p.modulationNote<=13.f));
}
std::array<float,24> ampParameters(const NativeSignalParameters& p) noexcept {
    return {{p.d30.volume,p.d30.bass,p.d30.cut,p.d30.master,p.d30OutputDecibels,
        p.star.gain,p.star.master,p.star.treble,p.star.middle,p.star.bass,p.star.presence,p.star.mode,p.starOutputDecibels,
        p.lead.master,p.lead.presence,p.lead.bright,p.lead.shift,p.lead.gain,p.lead.bass,p.lead.middle,p.lead.treble,p.lead.volume,
        p.leadOutputDecibels,static_cast<float>(p.selectedAmp)}};
}
std::array<float,5> compParameters(const NativeSignalParameters& p) noexcept {
    return {{p.compressor.compression,p.compressor.eq,p.compressor.volume,p.compressor.blend,
        p.pedalsEnabled?p.compressor.bypass:1.f}};
}
std::array<float,5> modParameters(const NativeSignalParameters& p) noexcept {
    return {{p.pedalsEnabled?p.modulation.bypass:1.f,p.modulation.rate,p.modulation.intensity,
        p.modulation.mode,p.modulation.outputDb}};
}
bool finiteAmpParameters(const std::array<float,24>& values,const amps::LeadControls& lead) noexcept {
    for(float v:values)if(!std::isfinite(v))return false;
    return std::isfinite(lead.internalContinuous)&&std::isfinite(lead.internalBoolean);
}
#if defined(__APPLE__) && defined(__aarch64__)
amps::mac::PreparedMacAmpModels completeMacAmpModels() noexcept {
    return {amps::starModelData(),{amps::leadFrontModelData(),amps::leadBackModelData(),
        amps::leadAlternateFrontModelData(),amps::leadAlternateBackModelData()}};
}
bool completeLeadConfiguration(const amps::LeadControls& lead) noexcept {
    // Only the reviewed normal cold configuration is bound. These OWN-only
    // internals are not public24 controls and are never silently discarded.
    return lead.internalContinuous==.25f&&lead.internalBoolean==1.f;
}
#endif
}
#if defined(__APPLE__) && defined(__aarch64__)
NativeSignalPath::CompleteMacAmplifierStorage::CompleteMacAmplifierStorage() noexcept {
    std::memset(&states,0,sizeof states);std::memset(&work,0,sizeof work);std::memset(&cache,0,sizeof cache);
}
bool NativeSignalPath::prepareCompleteMacAmplifiers(const NativeSignalParameters& p) noexcept {
    const auto values=ampParameters(p);
    if(rate!=48000.f||!finiteAmpParameters(values,p.lead)||!completeLeadConfiguration(p.lead))return false;
    const NativeMacFpScope fp;auto& s=*completeMacAmplifiers;
    std::memset(&s.states,0,sizeof s.states);std::memset(&s.cache,0,sizeof s.cache);
    return amps::mac::applyFreshPreparedMacAmpPairLifecycle(values,completeMacAmpModels(),s.states,s.cache,s.work);
}
NativeSignalPath::MacAmplifierStorage::MacAmplifierStorage() noexcept {
    // Explicit OWN initialized storage, including padding; not Source defaults.
    std::memset(&states,0,sizeof(states));std::memset(&work,0,sizeof(work));
    std::memset(&lead,0,sizeof(lead));std::memset(&cache,0,sizeof(cache));
}
bool NativeSignalPath::prepareMacAmplifiers(const NativeSignalParameters& p) noexcept {
    const auto values=ampParameters(p);
    // Lead PE prepare has no rejecting return. Never pass it nonfinite
    // inputs; its model-dependent result is checked by fresh below.
    if(rate!=48000.f||!finiteAmpParameters(values,p.lead))return false;
    const NativeMacFpScope fp;auto& storage=*macAmplifiers;
    std::memset(&storage.states,0,sizeof(storage.states));
    std::memset(&storage.lead,0,sizeof(storage.lead));
    std::memset(&storage.cache,0,sizeof(storage.cache));
    for(auto& slice:storage.lead) {
        slice.leadControls=p.lead;
        amps::prepareLeadMono(48000.f,p.lead,p.leadOutputDecibels,0,slice.lead);
        for(unsigned slot=0;slot<11;++slot) {
            const unsigned id=slot+13;auto& node=slice.otherPublic[slot];
            node.target=node.current=values[id];node.dirty=0;
            node.mode=id==23?1u:(id==15||id==16?2u:0u);
        }
        slice.leadMaster.target=slice.leadMaster.current=p.lead.master;
        slice.leadMaster.steps=96;slice.leadMaster.dirty=0;
    }
    return amps::mac::applyFreshPreparedD30StarAmpPairLifecycle(storage.lead,values,
        amps::starModelData(),storage.states,storage.cache,storage.work);
}
#endif
NativeSignalPath::NativeSignalPath() noexcept {prepare(48000.0f,NativeSignalParameters{});}

NativeModulationMeterSnapshot NativeSignalPath::modulationMeterSnapshot() const noexcept {
    NativeModulationMeterSnapshot snapshot{};
    const auto& meterChannel=modulation[0];
    snapshot.currentModel=meterChannel.currentModel;
    snapshot.requestedModel=meterChannel.requestedModel;
    if(controls.modulationProfile!=NativeModulationProfile::macArm64
       ||rate!=48000.f||!modulationValid)return snapshot;
    if(snapshot.requestedModel==1u) {
        snapshot.phase=modulationMac[0].voice.clock.phase;
        snapshot.shape=modulationMac[0].voice.shape;
        snapshot.available=1u;
    } else if(snapshot.requestedModel==0u&&snapshot.currentModel==0u
              &&controls.macTremoloMorph&&std::isfinite(meterChannel.tremolo.voice.output)) {
        snapshot.tremoloLevel=meterChannel.tremolo.voice.output;
        snapshot.available=1u;
    }
    return snapshot;
}

#if defined(__APPLE__) && defined(__aarch64__)
bool NativeSignalPath::updateMacCustomImpulses(const NativeSignalParameters& parameters,bool replaceAll) noexcept {
    for(unsigned slot=0;slot<parameters.customImpulses.size();++slot) {
        const auto& before=controls.customImpulses[slot];
        const auto& next=parameters.customImpulses[slot];
        if((replaceAll||next.revision!=before.revision||next.payload.available!=before.payload.available)
           &&!macStockCabinet->setCustomImpulse(slot,next.payload))
            return false;
    }
    return true;
}
#endif

void NativeSignalPath::prepare(float sampleRate,const NativeSignalParameters& parameters) noexcept {
    rate=std::isfinite(sampleRate)&&sampleRate>0.0f?sampleRate:48000.0f;
    controls=parameters;
    experimentalGainRateValid=parameters.gainProfile!=NativeGainProfile::experimentalMacGraph
        ||(std::isfinite(sampleRate)&&sampleRate==48000.f);
    experimentalGainsValid=parameters.gainProfile==NativeGainProfile::windowsPe;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.gainProfile==NativeGainProfile::experimentalMacGraph)
        experimentalGainsValid=experimentalGainRateValid
            &&experimentalGains.prepare(rate,parameters.inputDecibels,parameters.outputDecibels);
#endif
    experimentalGateRateValid=parameters.gateProfile!=NativeGateProfile::experimentalMacGraph
        ||(std::isfinite(sampleRate)&&sampleRate==48000.f);
    experimentalGatesValid=parameters.gateProfile==NativeGateProfile::windowsPe;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.gateProfile==NativeGateProfile::experimentalMacGraph) {
        const NativeMacFpScope fp;
        experimentalGatesValid=experimentalGateRateValid
            &&experimentalGates.prepare(rate,parameters.gateThresholdNormalized);
    }
#endif
    tunerPublished.fill(false);
    metronomeTransport={};metronomeClock={};
    const bool bpmValid=std::isfinite(parameters.metronomeBpm)&&parameters.metronomeBpm>=40.&&parameters.metronomeBpm<=240.;
    metronome::setMetronomeClockRate(metronomeTransport,48000.);
    metronome::setMetronomeClockBpm(metronomeTransport,bpmValid?parameters.metronomeBpm:120.);
    metronomeClock.playing=parameters.metronomeTransportPlaying;metronomeClock.resync=1;
    metronomeClock.bpm=parameters.metronomeBpm;
    modulationContext={};modulationContext.resync=1;
    modulationContext.playing=parameters.metronomeTransportPlaying;
    modulationContext.bpm=double(float(bpmValid?parameters.metronomeBpm:120.));
    metronomeValid=bpmValid&&metronome::prepareMetronome48k(metronomeState,parameters.metronome);
    auto p=parameters.protein;
    auto d=parameters.drive1981;
    auto comp=parameters.compressor;if(!parameters.pedalsEnabled)comp.bypass=1.f;
    auto modControls=parameters.modulation;if(!parameters.pedalsEnabled)modControls.bypass=1.f;
    const bool validMacModControls=std::isfinite(modControls.rate)&&modControls.rate>=0.f&&modControls.rate<=1.f
        &&std::isfinite(modControls.intensity)&&modControls.intensity>=0.f&&modControls.intensity<=1.f
        &&(modControls.mode==0.f||modControls.mode==1.f||modControls.mode==2.f)
        &&std::isfinite(modControls.outputDb)&&modControls.outputDb>=-24.f&&modControls.outputDb<=24.f
        &&(modControls.bypass==0.f||modControls.bypass==1.f);
    p.bypassed=p.bypassed||!parameters.pedalsEnabled;
    d.bypassed=d.bypassed||!parameters.pedalsEnabled;
    transposeValid=true;transposeProcessingLatched=false;
    modulationValid=validTremoloClockControls(parameters);compressorsValid=true;
    drivesNeuralValid=true;
#if !defined(__APPLE__) || !defined(__aarch64__)
    // Explicit Native ARM64 selection boundary; unsupported Mac profiles never
    // become prepared through the portable PE path.
    if(parameters.drive1981Profile==drives::DriveNeuralProfile::experimentalMacNeural
       ||parameters.proteinProfile==drives::DriveNeuralProfile::experimentalMacNeural)drivesNeuralValid=false;
#endif
    for (unsigned channel=0;channel<2;++channel) {
        modulationLevelValues[channel]=1.f;
        modulationTremoloClocks[channel]={};
        modulationTremoloMorphs[channel]={};
        inputGain[channel].prepare(rate,parameters.inputDecibels,0.0f);
        outputGain[channel].prepare(rate,parameters.outputDecibels,0.0f);
        tuner::prepareTuner(rate,parameters.tuner,tuners[channel]);
        if(parameters.gateProfile==NativeGateProfile::windowsPe)
            gate::resetInputGate(inputGate[channel],rate,parameters.gateThresholdNormalized);
        if(parameters.transposeProfile==transpose::TransposeProcessingProfile::windowsPe) {
            // Preserve the original PE prepare/control behavior, with no Mac context.
            transposeProcessing[channel]={};
            transposeValid=transpose::prepareTranspose48k((*pitch)[channel],parameters.transposeSemitones)&&transposeValid;
        } else if(parameters.transposeProfile==transpose::TransposeProcessingProfile::experimentalMacKernel&&sampleRate!=48000.f) {
            transposeProcessing[channel]={};transposeProcessing[channel].profile=parameters.transposeProfile;
            transposeValid=false; // actual requested rate, no sanitized Mac epoch
        } else {
            transposeValid=transpose::prepareTranspose48k((*pitch)[channel],parameters.transposeSemitones,
                parameters.transposeProfile,parameters.transposeCosineProviders[channel],transposeProcessing[channel])&&transposeValid;
        }
        // Reject invalid requested Mac rate even when Native's legacy PE
        // preparation substitutes48k for a nonfinite/nonpositive host rate.
        const float compRate=parameters.compressorProfile==compressor::CompNeuralProfile::experimentalMacNeural
            ?sampleRate:rate;
        compressorsValid=compressor::prepareCompMono(compRate,comp,compressors[channel],
            parameters.compressorProfile,compressorBackends[channel])&&compressorsValid;
        if(parameters.modulationProfile==NativeModulationProfile::macArm64&&!validMacModControls) {
            modulationValid=false;
        } else if(parameters.sourceInitialModulation) {
            modulationValid=rate==48000.f
                &&(parameters.modulationProfile==NativeModulationProfile::macArm64
                    ?mod::prepareModMonoSourceInitialMac48k(modControls,modulation[channel],modulationClocks[channel])
                    :mod::prepareModMonoSourceInitial48k(modControls,modulation[channel],modulationClocks[channel]))
                &&modulationValid;
        } else {
            if(parameters.modulationProfile==NativeModulationProfile::macArm64)
                modulationValid=mod::prepareModMonoMac(rate,modControls,modulation[channel])&&modulationValid;
            else mod::prepareModMono(rate,modControls,modulation[channel]);
            mod::prepareModChorusSourceSelected(rate,modControls.rate,modControls.intensity,
                modControls.outputDb,modControls.mode>=1.5f?1u:0u,
                modulation[channel].chorus,modulationClocks[channel]);
        }
        if(parameters.modulationProfile==NativeModulationProfile::macArm64&&validMacModControls)
            modulationValid=mod::mac::prepareMacModChorusSourceSelected(rate,modControls.rate,
                modControls.intensity,modControls.outputDb,modControls.mode>=1.5f?1u:0u,
                modulationMac[channel])&&modulationValid;
        if(parameters.macTremoloClock&&modulationValid){
            modulationValid=mod::mac::prepareMacModTremoloClock48k(modulation[channel].tremolo,
                modulationTremoloClocks[channel])&&modulationValid;
            if(parameters.macTremoloMorph&&modulationValid){
#if defined(__APPLE__) && defined(__aarch64__)
                modulationValid=mod::mac::prepareMacModTremoloMorph48k(modulation[channel].tremolo,
                    modulationTremoloMorphs[channel])&&modulationValid;
#else
                modulationValid=false;
#endif
            }
            mod::setModMonoParameter(mod::ModMonoParameter::sync,parameters.modulationSync,modulation[channel]);
            mod::setModMonoParameter(mod::ModMonoParameter::note,parameters.modulationNote,modulation[channel]);
        }
        if(parameters.amplifierProfile==NativeAmpProfile::windowsPe)
            amps::prepareAutomatedAmpCombo(rate,parameters.d30,parameters.star,parameters.lead,
                {parameters.d30OutputDecibels,parameters.starOutputDecibels,parameters.leadOutputDecibels},
                static_cast<unsigned>(parameters.selectedAmp),0,amplifiers[channel]);
        const float driveRate=parameters.drive1981Profile==drives::DriveNeuralProfile::experimentalMacNeural?sampleRate:rate;
        drivesNeuralValid=drives::prepareDrive1981Mono(drive1981[channel],driveRate,d,
            parameters.drive1981Profile,parameters.drive1981NeuralBindings[channel],drive1981Backends[channel])&&drivesNeuralValid;
        // Retain portable dormant-rate policy only for PE. Mac requires the
        // caller's actual rate48k, never a sanitized/floored substitute.
        const float proteinRate=parameters.proteinProfile==drives::DriveNeuralProfile::experimentalMacNeural?sampleRate:std::max(rate,32000.0f);
        drivesNeuralValid=drives::prepareProteinMono(protein[channel],proteinRate,p,
            parameters.proteinProfile,parameters.proteinNeuralBindings[channel],proteinBackends[channel])&&drivesNeuralValid;
    }
    amplifiersValid=parameters.amplifierProfile==NativeAmpProfile::windowsPe;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.amplifierProfile==NativeAmpProfile::macD30StarLeadPe)
        amplifiersValid=prepareMacAmplifiers(parameters);
    else if(parameters.amplifierProfile==NativeAmpProfile::macArm64)
        amplifiersValid=prepareCompleteMacAmplifiers(parameters);
#endif
    cabinetValid=false;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStock
       ||parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStockModel) {
        const NativeMacFpScope fp;
        // Commit this independent model epoch only after physical acceptance.
        auto nextProjection=macCabModelProjection;
        cab::StockCabParameters physical=parameters.cabinet;
        const bool mapped=parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStock
            ||nextProjection.project(parameters.cabinet,physical);
        cabinetValid=mapped&&updateMacCustomImpulses(parameters,true)
            &&(parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStockModel
            ?macStockCabinet->prepareCommonLevels(rate,physical,parameters.cabinetRoom)
            :macStockCabinet->preparePhysical(rate,physical,parameters.cabinetRoom));
        if(cabinetValid)macCabModelProjection=nextProjection;
    } else
#endif
    if(parameters.cabinetProfile==NativeCabinetProfile::windowsPe) {
    cabinetValid=cab::prepareCustomCab48k(*cabinet,{parameters.cabinet,parameters.cabinetRoom});
    for(unsigned id=0;id<parameters.customImpulses.size();++id)
        if(parameters.customImpulses[id].payload.available)
            cabinetValid=cab::setCustomCabImpulse(*cabinet,id,parameters.customImpulses[id].payload.forward)&&cabinetValid;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.equalizerProfile==NativeEqProfile::macArm64) {
        const eq::mac::EqFpScope fp;
        eq::mac::prepareStereoEq48k(parameters.equalizer,macEqualizer);
    } else
#endif
    {
        eq::prepareStereoEq48k(parameters.equalizer,equalizer);
        for(unsigned bank=0;bank<3;++bank)
            eq::prepareEqBankSourceSelected48k(parameters.equalizer.banks[bank],equalizer.combo.banks[bank]);
    }
    doublerValid=doublerProcessor->prepare(48000.f,parameters.doubler);
    doubler::prepareDoublerGraphMute(doublerMute,!parameters.doublerActive);
    doubler::prepareDoublerGraphMute(doublerDryMute,parameters.doublerActive);
    for(auto& g:doublerDryGain)g.prepare(48000.f,1.430511474609375e-6f,0.f);
    delayValid=tapeDelay->prepare(parameters.tapeProcessingProfile==timefx::tape::TapeProcessingProfile::windowsPe
            ?48000.f:sampleRate,parameters.tapeDelay,parameters.tapeProcessingProfile)
        &&tapeDelay->setHostTempo(static_cast<float>(parameters.metronomeBpm));
    reverbValid=reverb->prepare(parameters.reverbProcessingProfile==timefx::late::ReverbProcessingProfile::windowsPe
            ?48000.f:sampleRate,parameters.reverb,parameters.reverbProcessingProfile);
}

void NativeSignalPath::setParameters(const NativeSignalParameters& parameters) noexcept {
    bool sameTranspose=parameters.transposeProfile==controls.transposeProfile;
    if(parameters.transposeProfile==transpose::TransposeProcessingProfile::experimentalMacKernel)
        for(unsigned ch=0;ch<2;++ch)sameTranspose=transpose::sameTransposeCosineProvider(
            parameters.transposeCosineProviders[ch],controls.transposeCosineProviders[ch])&&sameTranspose;
    const bool macTranspose=controls.transposeProfile==transpose::TransposeProcessingProfile::experimentalMacKernel;
    if(transposeProcessingLatched||!sameTranspose||(macTranspose&&(!transposeValid
       ||!transpose::transposeProcessingSupported(transposeProcessing[0])
       ||!transpose::transposeProcessingSupported(transposeProcessing[1])))) {
        invalidateTransposeProcessingEpoch();return;
    }
    // Only the new Tape processing/profile epoch is latched here, never a
    // generic !delayValid. Declared Native/Adapter prepare remains recovery.
    if(!tapeDelay->acceptProcessingProfile(parameters.tapeProcessingProfile)){delayValid=false;return;}
    // Rejected Reverb processing/profile epochs also precede automatic prepare.
    if(!reverb->acceptProcessingProfile(parameters.reverbProcessingProfile)){reverbValid=false;return;}
    // The Transpose latch guard precedes other profiles' automatic prepare.
    // Matching PE controls retain their original setter/recovery policy.
    bool sameDrives=parameters.drive1981Profile==controls.drive1981Profile&&parameters.proteinProfile==controls.proteinProfile;
    for(unsigned ch=0;ch<2;++ch){
        if(parameters.drive1981Profile==drives::DriveNeuralProfile::experimentalMacNeural)
            sameDrives=drives::sameDriveNeuralBindings(parameters.drive1981NeuralBindings[ch],controls.drive1981NeuralBindings[ch])&&sameDrives;
        if(parameters.proteinProfile==drives::DriveNeuralProfile::experimentalMacNeural)
            sameDrives=drives::sameDriveNeuralBindings(parameters.proteinNeuralBindings[ch],controls.proteinNeuralBindings[ch])&&sameDrives;
    }
    if(!drivesNeuralValid||!sameDrives
       ||!drives::driveNeuralSupported(drive1981Backends[0])||!drives::driveNeuralSupported(drive1981Backends[1])
       ||!drives::driveNeuralSupported(proteinBackends[0])||!drives::driveNeuralSupported(proteinBackends[1])){
        drivesNeuralValid=false;return;
    }
    // Compressor profile changes and rejection recovery require explicit
    // prepare. Neither a later snapshot nor another profile's auto-prepare
    // branch may silently recover/switch this experimental backend.
    if(!compressorsValid||parameters.compressorProfile!=controls.compressorProfile
       ||!compressor::compNeuralBackendSupported(compressorBackends[0])
       ||!compressor::compNeuralBackendSupported(compressorBackends[1])) {
        compressorsValid=false;return;
    }
    if(parameters.cabinetProfile!=controls.cabinetProfile
       ||parameters.gateProfile!=controls.gateProfile
       ||parameters.gainProfile!=controls.gainProfile
       ||parameters.equalizerProfile!=controls.equalizerProfile
       ||parameters.sourceInitialModulation!=controls.sourceInitialModulation
       ||parameters.modulationProfile!=controls.modulationProfile
       ||parameters.macTremoloClock!=controls.macTremoloClock
       ||parameters.macTremoloMorph!=controls.macTremoloMorph
       ||parameters.amplifierProfile!=controls.amplifierProfile
       ||parameters.doubler.profile!=controls.doubler.profile) {
        prepare(rate,parameters);return;
    }
    const auto before=ampParameters(controls),after=ampParameters(parameters);
    const auto beforeComp=compParameters(controls),afterComp=compParameters(parameters);
    const auto beforeMod=modParameters(controls),afterMod=modParameters(parameters);
    const bool syncChanged=controls.modulationSync!=parameters.modulationSync;
    const bool noteChanged=controls.modulationNote!=parameters.modulationNote;
    const bool validClock=validTremoloClockControls(parameters);
    if(!validClock)modulationValid=false;
    const bool transposeChanged=controls.transposeSemitones!=parameters.transposeSemitones;
    if(transposeChanged)transposeValid=true;
    bool nextCabinetValid=false;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStock
       ||parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStockModel) {
        const NativeMacFpScope fp;
        // Commit this independent model epoch only after physical acceptance.
        auto nextProjection=macCabModelProjection;
        cab::StockCabParameters physical=parameters.cabinet;
        const bool mapped=parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStock
            ||nextProjection.project(parameters.cabinet,physical);
        nextCabinetValid=mapped&&updateMacCustomImpulses(parameters,!cabinetValid)
            &&(parameters.cabinetProfile==NativeCabinetProfile::experimentalMacStockModel
            ?macStockCabinet->setCommonLevelParameters(physical,parameters.cabinetRoom)
            :macStockCabinet->setPhysicalParameters(physical,parameters.cabinetRoom));
        if(nextCabinetValid)macCabModelProjection=nextProjection;
    } else
#endif
    if(parameters.cabinetProfile==NativeCabinetProfile::windowsPe) {
    nextCabinetValid=cab::setCustomCabParameters(*cabinet,{parameters.cabinet,parameters.cabinetRoom});
    // Apply payload changes before copying the latest snapshot. Unavailable
    // responses clear a previously loaded IR to the source's zeroed buffer.
    for(unsigned id=0;id<parameters.customImpulses.size();++id) {
        const auto& old=controls.customImpulses[id];const auto& next=parameters.customImpulses[id];
        if(old.revision!=next.revision||old.payload.available!=next.payload.available) {
            const std::array<float,cab::impulseLength> empty{};
            nextCabinetValid=cab::setCustomCabImpulse(*cabinet,id,next.payload.available?next.payload.forward:empty)&&nextCabinetValid;
        }
        if(next.payload.available)for(float v:next.payload.forward)nextCabinetValid=std::isfinite(v)&&nextCabinetValid;
    }
    }
    if(!controls.metronomeTransportPlaying&&parameters.metronomeTransportPlaying) {
        metronomeTransport={};metronome::setMetronomeClockRate(metronomeTransport,48000.);
        metronomeClock.resync=1;
        modulationContext.resync=1;modulationContext.seconds=0.;
    }
    metronomeValid=std::isfinite(parameters.metronomeBpm)&&parameters.metronomeBpm>=40.&&parameters.metronomeBpm<=240.
        &&metronome::setMetronomeControls(metronomeState,parameters.metronome);
    if(metronomeValid)metronome::setMetronomeClockBpm(metronomeTransport,parameters.metronomeBpm);
    metronomeClock.playing=parameters.metronomeTransportPlaying;metronomeClock.bpm=parameters.metronomeBpm;
    modulationContext.playing=parameters.metronomeTransportPlaying;
    modulationContext.bpm=double(float(parameters.metronomeBpm));
    modulationContext.quarterTicks=metronome::metronomeClockTicks(metronomeTransport);
    controls=parameters;
    experimentalGainsValid=parameters.gainProfile==NativeGainProfile::windowsPe;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.gainProfile==NativeGainProfile::experimentalMacGraph)
        experimentalGainsValid=experimentalGainRateValid
            &&experimentalGains.snapshot(parameters.inputDecibels,parameters.outputDecibels);
#endif
    experimentalGatesValid=parameters.gateProfile==NativeGateProfile::windowsPe;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.gateProfile==NativeGateProfile::experimentalMacGraph) {
        const NativeMacFpScope fp;
        experimentalGatesValid=experimentalGateRateValid
            &&experimentalGates.snapshot(parameters.gateThresholdNormalized);
    }
#endif
    auto p=parameters.protein;
    auto d=parameters.drive1981;
    p.bypassed=p.bypassed||!parameters.pedalsEnabled;
    d.bypassed=d.bypassed||!parameters.pedalsEnabled;
    for (unsigned channel=0;channel<2;++channel) {
        inputGain[channel].setDecibels(parameters.inputDecibels);
        outputGain[channel].setDecibels(parameters.outputDecibels);
        tuner::setTunerControls(parameters.tuner,tuners[channel]);
        if(parameters.gateProfile==NativeGateProfile::windowsPe)
            gate::setInputGateThresholdNormalized(inputGate[channel],parameters.gateThresholdNormalized);
        if(transposeChanged) {
            const bool accepted=parameters.transposeProfile==transpose::TransposeProcessingProfile::windowsPe
                ?transpose::setTransposeSemitones((*pitch)[channel],parameters.transposeSemitones)
                :transpose::setTransposeSemitones((*pitch)[channel],parameters.transposeSemitones,transposeProcessing[channel]);
            transposeValid=accepted&&transposeValid;
            if(!accepted&&parameters.transposeProfile!=transpose::TransposeProcessingProfile::windowsPe)transposeProcessingLatched=true;
        }
        for(unsigned id=0;id<afterComp.size();++id)if(beforeComp[id]!=afterComp[id])
            compressorsValid=compressor::setCompMonoParameter(static_cast<compressor::CompMonoParameter>(id),
                afterComp[id],compressors[channel],compressorBackends[channel])&&compressorsValid;
        constexpr mod::ModMonoParameter modIds[]{mod::ModMonoParameter::bypass,mod::ModMonoParameter::rate,
            mod::ModMonoParameter::intensity,mod::ModMonoParameter::mode,mod::ModMonoParameter::outputDb};
        for(unsigned id=0;id<afterMod.size();++id)if(beforeMod[id]!=afterMod[id])
            mod::setModMonoParameter(modIds[id],afterMod[id],modulation[channel]);
        if(parameters.macTremoloClock&&validClock){
            if(syncChanged)mod::setModMonoParameter(mod::ModMonoParameter::sync,parameters.modulationSync,modulation[channel]);
            if(noteChanged)mod::setModMonoParameter(mod::ModMonoParameter::note,parameters.modulationNote,modulation[channel]);
        }
        if(parameters.amplifierProfile==NativeAmpProfile::windowsPe) {
            auto& amp=amplifiers[channel];
            // A UI snapshot is not24 new parameter events. Deliver only changed
            // controls so repeated snapshots cannot restart a Master ramp.
            for(unsigned id=0;id<after.size();++id)if(before[id]!=after[id])
                amps::setAutomatedAmpParameter(static_cast<amps::AmpParameterId>(id),after[id],amp);
        }
        drivesNeuralValid=drives::setDrive1981Parameters(drive1981[channel],d,drive1981Backends[channel])&&drivesNeuralValid;
        drivesNeuralValid=drives::setProteinParameters(protein[channel],p,proteinBackends[channel])&&drivesNeuralValid;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.amplifierProfile==NativeAmpProfile::macD30StarLeadPe) {
        const NativeMacFpScope fp;auto& storage=*macAmplifiers;
        // A rejected snapshot latches this amp epoch invalid until prepare.
        // Pair/cache rollback does not imply rollback of the surrounding graph.
        amplifiersValid=amplifiersValid&&finiteAmpParameters(after,parameters.lead)
            &&amps::mac::setPreparedD30StarAmpPairSnapshot(after,amps::starModelData(),
                storage.states,storage.cache,storage.work);
    } else if(parameters.amplifierProfile==NativeAmpProfile::macArm64) {
        const NativeMacFpScope fp;auto& s=*completeMacAmplifiers;
        amplifiersValid=amplifiersValid&&finiteAmpParameters(after,parameters.lead)&&completeLeadConfiguration(parameters.lead)
            &&amps::mac::setPreparedMacAmpPairSnapshot(after,completeMacAmpModels(),s.states,s.cache,s.work);
    }
#endif
    cabinetValid=nextCabinetValid;
#if defined(__APPLE__) && defined(__aarch64__)
    if(parameters.equalizerProfile==NativeEqProfile::macArm64) {
        const eq::mac::EqFpScope fp;
        eq::mac::setStereoEqParameters(parameters.equalizer,macEqualizer);
    } else
#endif
        eq::setStereoEqParameters(parameters.equalizer,equalizer);
    doublerValid=doublerProcessor->setSettings(parameters.doubler);
    doubler::setDoublerGraphMuted(doublerMute,!parameters.doublerActive);
    doubler::setDoublerGraphMuted(doublerDryMute,parameters.doublerActive);
    delayValid=tapeDelay->setSettings(parameters.tapeDelay)
        &&tapeDelay->setHostTempo(static_cast<float>(parameters.metronomeBpm));
    reverbValid=reverb->setSettings(parameters.reverb);
}

void NativeSignalPath::recoverFromNonFinite() noexcept {
    if(tapeDelay->processingRequiresExplicitPrepare()){delayValid=false;return;}
    if(reverb->processingRequiresExplicitPrepare()){reverbValid=false;return;}
    if(transposeProcessingLatched||(controls.transposeProfile==transpose::TransposeProcessingProfile::experimentalMacKernel
       &&(!transposeValid||!transpose::transposeProcessingSupported(transposeProcessing[0])
          ||!transpose::transposeProcessingSupported(transposeProcessing[1])))) {
        // Generic NaN recovery must not turn a rejected partial Mac epoch into
        // a new implicit prepare. Caller must invoke prepare explicitly.
        invalidateTransposeProcessingEpoch();return;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(controls.equalizerProfile==NativeEqProfile::macArm64)
        eq::mac::constructStereoEqCold(macEqualizer);
    if(controls.gateProfile==NativeGateProfile::experimentalMacGraph)
        experimentalGates=experimental::MacGraphGates{};
#endif
    const bool fresh=doublerProcessor->reinitializeForSettings(controls.doubler);
    // Source Tape reset/prepare intentionally preserve nonlinear histories.
    // Invalid-state recovery needs fresh ownership before re-preparing them.
    const bool freshTape=tapeDelay->reinitializeForSettings(controls.tapeDelay);
    prepare(rate,controls);doublerValid=fresh&&doublerValid;delayValid=freshTape&&delayValid;
}

void NativeSignalPath::invalidateTransposeProcessingEpoch() noexcept {
    transposeValid=false;transposeProcessingLatched=true;
    for(auto& c:transposeProcessing)transpose::invalidateTransposeProcessing(c);
}
bool NativeSignalPath::processTranspose(unsigned channel,float* audio) noexcept {
    if(controls.transposeProfile==transpose::TransposeProcessingProfile::windowsPe) {
        transpose::processTransposeBlock32(audio,(*pitch)[channel]);return true;
    }
    if(controls.transposeProfile!=transpose::TransposeProcessingProfile::experimentalMacKernel) {
        invalidateTransposeProcessingEpoch();return false;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    const NativeMacFpScope fp;
#endif
    if(!transpose::processTransposeBlock32(audio,(*pitch)[channel],transposeProcessing[channel])) {
        invalidateTransposeProcessingEpoch();return false;
    }
    return true;
}

bool NativeSignalPath::processGate(unsigned channel,float* audio,const float* detector) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    if(controls.gateProfile==NativeGateProfile::experimentalMacGraph) {
        const NativeMacFpScope fp;
        experimentalGatesValid=experimentalGates.process(channel,audio,detector,controls.gateEnabled);
        return experimentalGatesValid;
    }
#endif
    if(controls.gateProfile!=NativeGateProfile::windowsPe)return false;
    if(controls.gateEnabled)gate::processInputGateBlock32(audio,detector,inputGate[channel]);
    return true;
}

void NativeSignalPath::prepareTunerAnalysis(const tuner::TunerControls& parameters) noexcept {
    tunerPublished.fill(false);
    for(auto& state : tuners)
        tuner::prepareTuner(48000.f,parameters,state);
}

void NativeSignalPath::setTunerAnalysisControls(const tuner::TunerControls& parameters) noexcept {
    for(auto& state : tuners)
        tuner::setTunerControls(parameters,state);
}

void NativeSignalPath::analyseStereoBlock32(const float* left,const float* right,bool monoInput) noexcept {
    const float* channels[]{left,right};
    for(unsigned channel=0;channel<(monoInput?1u:2u);++channel) {
        std::array<float,32> scratch;std::copy_n(channels[channel],32,scratch.data());
        processTuner(channel,scratch.data());
    }
}

void NativeSignalPath::processTuner(unsigned channel,float* samples) noexcept {
    const auto before=tuners[channel].publicationCounter;
    tuner::processTunerBlock32(samples,tuners[channel]);
    if(tuners[channel].publicationCounter<before)tunerPublished[channel]=true;
}

bool NativeSignalPath::processStereoBlock32(float* left,float* right) noexcept {
    // This producer belongs to the Mac standalone. Explicit host snapshots
    // use the overload below; original host timestamp production is separate.
    const auto context=modulationContext;
    return processStereoBlock32(left,right,context);
}

bool NativeSignalPath::processStereoBlock32(float* left,float* right,const mod::ModSourceClock& source) noexcept {
    const auto context=source;
    // Never present an unsupported active amp/rate as a supported signal path.
    const bool supportedAmp=!controls.ampEnabled||(amplifiersValid
        &&controls.selectedAmp>=0&&controls.selectedAmp<=2);
    const bool supportedRate=rate==48000.0f; // Real global graph wrapper uses48k; adapter resampler follows separately.
#if defined(__APPLE__) && defined(__aarch64__)
    const bool supportedEq=true;
#else
    const bool supportedEq=controls.equalizerProfile!=NativeEqProfile::macArm64;
#endif
    const bool supportedCab=!controls.cabinetEnabled||cabinetValid;
    const bool supportedTape=tapeProcessingProfileSupported();
    if(!supportedTape)delayValid=false;
    const bool supportedReverb=reverbProcessingProfileSupported();
    if(!supportedReverb)reverbValid=false;
    const bool supportedDoublerProfile=controls.doubler.profile==doubler::DoublerArithmeticProfile::windowsPe
#if defined(__APPLE__) && defined(__aarch64__)
        ||controls.doubler.profile==doubler::DoublerArithmeticProfile::experimentalMacPost
#endif
        ;
    const bool supportedMod=controls.modulationProfile==NativeModulationProfile::windowsPe
        ||controls.modulationProfile==NativeModulationProfile::macArm64;
    const bool supportedComp=compressorsValid
        &&compressor::compNeuralBackendSupported(compressorBackends[0])
        &&compressor::compNeuralBackendSupported(compressorBackends[1]);
    if(!supportedComp)compressorsValid=false;
    const bool supportedTranspose=transposeValid&&!transposeProcessingLatched
        &&(controls.transposeProfile==transpose::TransposeProcessingProfile::windowsPe
           ||(controls.transposeProfile==transpose::TransposeProcessingProfile::experimentalMacKernel
              &&transpose::transposeProcessingSupported(transposeProcessing[0])
              &&transpose::transposeProcessingSupported(transposeProcessing[1])));
    if(!supportedTranspose&&controls.transposeProfile!=transpose::TransposeProcessingProfile::windowsPe)
        invalidateTransposeProcessingEpoch();
    const bool supportedDrives=drivesNeuralValid
        &&drives::driveNeuralSupported(drive1981Backends[0])&&drives::driveNeuralSupported(drive1981Backends[1])
        &&drives::driveNeuralSupported(proteinBackends[0])&&drives::driveNeuralSupported(proteinBackends[1]);
    if(!supportedDrives)drivesNeuralValid=false;
    if (!experimentalGatesValid||!experimentalGainsValid||!supportedAmp||!supportedRate||!supportedEq||!supportedCab||!supportedComp||!supportedDrives||!supportedMod||!modulationValid||!delayValid||!reverbValid||!supportedTranspose||!metronomeValid||(controls.monoInput&&(!doublerValid||!supportedDoublerProfile))
        ||!std::isfinite(context.bpm)||!std::isfinite(context.seconds)) {
        std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);return false;
    }
    float* channels[]{left,right};
    std::array<float,32> doublerSidechain;
    const unsigned monoChannels=controls.monoInput?1u:2u;
#if defined(__APPLE__) && defined(__aarch64__)
    const bool macGraphGains=controls.gainProfile==NativeGainProfile::experimentalMacGraph;
    if(macGraphGains) {
        // Both channel pre-gain branches finish before a shared stereo owner
        // advances once. Mono keeps the original single-channel input route.
        for(unsigned channel=0;channel<monoChannels;++channel) {
            auto* samples=channels[channel];
            std::array<float,32> detector;std::copy_n(samples,32,detector.data());
            processTuner(channel,samples);
            if(!processGate(channel,samples,detector.data())) {
                std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
            }
            if(channel==0)std::copy_n(samples,32,doublerSidechain.data());
            if(!processTranspose(channel,samples)) {
                std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
            }
        }
        const bool accepted=controls.monoInput?experimentalGains.input.mono(left)
                                             :experimentalGains.input.stereo(left,right);
        if(!accepted){experimentalGainsValid=false;return false;}
    }
#else
    constexpr bool macGraphGains=false;
#endif
    for (unsigned channel=0;channel<monoChannels;++channel) {
        auto* samples=channels[channel];
        if(!macGraphGains) {
        std::array<float,32> detector;std::copy_n(samples,32,detector.data());
        // The source graph feeds raw input to the detector; tuner mute sits
        // on the audio branch before Gate/Transpose/InputGain. Effect tails
        // therefore continue after muting the tuner input.
        processTuner(channel,samples);
        if(!processGate(channel,samples,detector.data())) {
                std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
            }
        if(channel==0)std::copy_n(samples,32,doublerSidechain.data());
        if(!processTranspose(channel,samples)) {
            std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
        }
        inputGain[channel].processBlock32(samples);
        }
        if(!compressor::processCompMonoBlock32(samples,compressors[channel],compressorBackends[channel])) {
            compressorsValid=false;
            std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
        }
        if(!drives::processProteinMonoBlock32(samples,protein[channel],proteinBackends[channel])
           ||!drives::processDrive1981MonoBlock32(samples,drive1981[channel],drive1981Backends[channel])){
            drivesNeuralValid=false;std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
        }
        if(controls.modulationProfile==NativeModulationProfile::macArm64) {
            // Normal Mac float dispatch sets FZ and restores its caller.
            // Preserve the leaf API environment contract outside this graph.
            const NativeMacFpScope fp;
            const bool accepted=controls.macTremoloMorph
                ?mod::processModMonoMacClockedBlock32(samples,modulation[channel],modulationMac[channel],&context,
                    modulationLevelValues[channel],modulationTremoloClocks[channel],modulationTremoloMorphs[channel])
                :controls.macTremoloClock
                ?mod::processModMonoMacClockedBlock32(samples,modulation[channel],modulationMac[channel],&context,
                    modulationLevelValues[channel],modulationTremoloClocks[channel])
                :mod::processModMonoMacClockedBlock32(samples,modulation[channel],modulationMac[channel],&context,
                    modulationLevelValues[channel]);
            if(!accepted) {
                modulationValid=false;
                std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
            }
        } else mod::processModMonoClockedBlock32(samples,modulation[channel],modulationClocks[channel],&context);
        if (controls.ampEnabled&&controls.amplifierProfile==NativeAmpProfile::windowsPe) {
            amps::processAutomatedAmpComboBlock32(samples,amplifiers[channel]);
        }
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(controls.ampEnabled&&controls.amplifierProfile==NativeAmpProfile::macD30StarLeadPe) {
        const NativeMacFpScope fp;auto& storage=*macAmplifiers;
        const bool accepted=controls.monoInput
            ?amps::mac::processPreparedD30StarAmpBlock32(left,amps::starModelData(),storage.states[0],storage.work.mono[0])
            :amps::mac::processPreparedD30StarAmpStereoBlock32(left,right,amps::starModelData(),storage.states,storage.work);
        if(!accepted) {
            amplifiersValid=false;std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
        }
    } else if(controls.ampEnabled&&controls.amplifierProfile==NativeAmpProfile::macArm64) {
        const NativeMacFpScope fp;auto& s=*completeMacAmplifiers;
        const bool accepted=controls.monoInput
            ?amps::mac::processPreparedMacAmpBlock32(left,completeMacAmpModels(),s.states[0],s.work.mono[0])
            :amps::mac::processPreparedMacAmpStereoBlock32(left,right,completeMacAmpModels(),s.states,s.work);
        if(!accepted){amplifiersValid=false;std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;}
    }
#endif
    if(controls.monoInput)std::copy_n(left,32,right);
    if(controls.cabinetEnabled) {
#if defined(__APPLE__) && defined(__aarch64__)
        if(controls.cabinetProfile==NativeCabinetProfile::experimentalMacStock
           ||controls.cabinetProfile==NativeCabinetProfile::experimentalMacStockModel) {
            const NativeMacFpScope fp;
            if(!macStockCabinet->processStereoBlock32(left,right)) {
                cabinetValid=false;std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
            }
        } else
#endif
        {cab::processCustomCabBlock32(left,right,*cabinet);}
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(controls.equalizerProfile==NativeEqProfile::macArm64) {
        const eq::mac::EqFpScope fp;
        eq::mac::processStereoEqBlock32(left,right,macEqualizer);
    } else
#endif
        eq::processStereoEqBlock32(left,right,equalizer);
    // Only the source mono-to-stereo and summed-stereo graphs have Doubler.
    // Its second input is Gate audio before Transpose/InputGain; the separate
    // dry branch retains both cabinet/EQ channels and the WORKBENCH gain.
    if(controls.monoInput) {
        std::array<float,32> wetLeft;std::copy_n(left,32,wetLeft.data());
        auto wetRight=doublerSidechain;
        if(controls.doubler.profile==doubler::DoublerArithmeticProfile::experimentalMacPost) {
#if defined(__APPLE__) && defined(__aarch64__)
            const NativeMacFpScope fp;
            doubler::processDoublerGraphMutedBlock32(wetLeft.data(),wetRight.data(),*doublerProcessor,doublerMute);
#else
            doublerValid=false;std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);return false;
#endif
        } else {
        doubler::processDoublerGraphMutedBlock32(wetLeft.data(),wetRight.data(),*doublerProcessor,doublerMute);
        }
        doubler::DoublerGraphMuteScratch scratch;
        if(doubler::beginDoublerGraphMuteBlock32(left,right,doublerDryMute,scratch)) {
#if defined(__APPLE__) && defined(__aarch64__)
            if(macGraphGains) {
                if(!experimentalGains.dry.stereo(left,right)){experimentalGainsValid=false;return false;}
            } else
#endif
            {doublerDryGain[0].processBlock32(left);doublerDryGain[1].processBlock32(right);}
        }
        doubler::finishDoublerGraphMuteBlock32(left,right,doublerDryMute,scratch);
        for(unsigned i=0;i<32;++i){left[i]=left[i]+wetLeft[i];right[i]=right[i]+wetRight[i];}
    }
    // The section switch is independent of the individual effect bypasses.
    // In particular, an inactive Tape still has autonomous wet state when
    // its section runs. Do not collapse this switch into the two controls.
    if(controls.postEffectsEnabled) {
        if(!tapeDelay->processBlock32Checked(left,right)){delayValid=false;return false;}
        if(!reverb->processBlock32Checked(left,right)){reverbValid=false;return false;}
    }
    metronomeClock.quarterTicks=metronome::metronomeClockTicks(metronomeTransport);
    metronomeValid=metronome::processMetronomeBlock32(left,right,metronomeState,metronomeClock);
    metronomeClock.resync=0;
    if(metronomeClock.playing)metronome::advanceMetronomeClockFrames(metronomeTransport,32);
    // Publish the next frame only after every channel/node consumed this one.
    modulationContext.resync=0;
    modulationContext.seconds+=32.*(1./48000.);
    modulationContext.quarterTicks=metronome::metronomeClockTicks(metronomeTransport);
#if defined(__APPLE__) && defined(__aarch64__)
    if(macGraphGains) {
        if(!experimentalGains.output.stereo(left,right)){experimentalGainsValid=false;return false;}
    } else
#endif
    for (unsigned channel=0;channel<2;++channel) {
        outputGain[channel].processBlock32(channels[channel]);
    }
    return true;
}
}
