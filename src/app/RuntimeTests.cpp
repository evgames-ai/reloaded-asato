#include "Runtime.h"
#include "InputRouting.h"
#include "NativeParameterBinding.h"
#include "SessionState.h"
#include <iostream>
#include <stdexcept>
#include <limits>
#include <cstring>
#include <thread>
#include <chrono>

using namespace reloaded::app;
namespace dsp = reloaded::dsp;
namespace contracts = reloaded::contracts;

int main (int argc, char** argv)
{
    int checks = 0;
    auto require = [&] (bool condition, const char* description)
    {
        ++checks;
        if (! condition) throw std::runtime_error (description);
    };

    try
    {
        std::cerr << "Checking session serialization." << std::endl;
        const auto treeBytes=[](const juce::ValueTree& tree){juce::MemoryOutputStream bytes;tree.writeToStream(bytes);return bytes.getMemoryBlock();};
        juce::ValueTree session("reloadedStandaloneSession"),sessionBindings("midiBindings"),unknown("futureSetting");
        session.setProperty("version",1,nullptr);
        session.setProperty("audioDeviceXml","<DEVICESETUP device='preserved'/>",nullptr);
        session.setProperty("customSetting","retained",nullptr);
        session.appendChild(unknown,nullptr);
        session.appendChild(sessionBindings.createCopy(),nullptr);
        const char payload[]{'p','r','e','s','e','t','\0',static_cast<char>(255)};
        const juce::MemoryBlock presetBytes(payload,sizeof(payload));
        auto savedSession=updatedSession(session,presetBytes,sessionBindings,nullptr);
        require(supportedSession(savedSession),"Native session version changed");
        require(savedSession.getProperty("audioDeviceXml")==session.getProperty("audioDeviceXml"),"Inspection save discarded audio devices");
        require(savedSession.getProperty("customSetting")=="retained"&&savedSession.getChildWithName("futureSetting").isValid(),"Session save discarded unknown fields");
        juce::MemoryBlock sessionDecoded;
        require(sessionDecoded.fromBase64Encoding(savedSession.getProperty("presetData").toString())&&sessionDecoded==presetBytes,"Session preset bytes changed encoding");
        savedSession=updatedSession(savedSession,presetBytes,sessionBindings,nullptr);
        require(savedSession.getNumChildren()==2&&session.getProperty("presetData").isVoid(),"Session save duplicated MIDI bindings or mutated its source");
        session.setProperty("version",2,nullptr);
        require(!updatedSession(session,presetBytes,sessionBindings,nullptr).isValid(),"Session save accepted an unknown version");

        // Version1 is emitted as an integer and becomes a string through XML.
        // Preserve complete decimal spellings of one without accepting a
        // fractional value, a numeric prefix, or the low32 bits of an int64.
        const std::vector<juce::var> acceptedVersions {
            1, juce::int64(1), 1.0, "1", "1.0", "1.000", "01", "+1", " +001.000 "
        };
        const std::vector<juce::var> rejectedVersions {
            1.9, "1future", "1.9", "1.0future",
            "1.0000000000000000000000000000000000001",
            juce::int64(0x100000001LL), "4294967297", "18446744073709551617",
            0, 2, -1, 0.999999, "", "1.", "1e0", "true", true, false, juce::var{},
            std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::quiet_NaN()
        };
        juce::ValueTree midiVersionFixture("midiState");
        midiVersionFixture.setProperty("version",1,nullptr);
        midiVersionFixture.setProperty("retained","opaque",nullptr);
        const auto envelopeSession=updatedSession({},presetBytes,sessionBindings,nullptr,midiVersionFixture);
        for(const auto& version:acceptedVersions) {
            auto candidate=savedSession.createCopy();candidate.setProperty("version",version,nullptr);
            const auto before=candidate.createCopy();
            require(supportedSession(candidate),"Exact version1 representation was rejected");
            require(supportedSession(juce::ValueTree::fromXml(*candidate.createXml())),"XML version1 representation was rejected");
            require(updatedSession(candidate,presetBytes,sessionBindings,nullptr).isValid()
                &&candidate.isEquivalentTo(before),"Valid version save mutated its source");
            auto envelope=envelopeSession.createCopy();
            envelope.getChildWithName("midiState").setProperty("storageVersion",version,nullptr);
            require(midiStateFromSession(envelope).isEquivalentTo(midiVersionFixture),"Exact MIDI storage version1 rejected");
        }
        for(const auto& version:rejectedVersions) {
            auto candidate=savedSession.createCopy();candidate.setProperty("version",version,nullptr);
            const auto beforeBytes=treeBytes(candidate);
            require(!supportedSession(candidate),"Fractional/malformed session version was truncated to1");
            require(!updatedSession(candidate,presetBytes,sessionBindings,nullptr).isValid()
                &&treeBytes(candidate)==beforeBytes,"Rejected version changed its session tree");
            auto envelope=envelopeSession.createCopy();
            envelope.getChildWithName("midiState").setProperty("storageVersion",version,nullptr);
            const auto opaqueEnvelope=envelope.getChildWithName("midiState").createCopy();
            require(treeBytes(midiStateFromSession(envelope))==treeBytes(opaqueEnvelope),"Unsupported MIDI envelope version was decoded");
            const auto resaved=updatedSession(savedSession,presetBytes,sessionBindings,nullptr,midiStateFromSession(envelope));
            require(treeBytes(resaved.getChildWithName("midiState"))==treeBytes(opaqueEnvelope),"Unsupported MIDI envelope changed while saving");
        }

        // Real I/O contract: arbitrary callback lengths, independent stereo,
        // immediate test-target changes, and silence without opt-in.
        std::cerr << "Checking the native audio callback." << std::endl;
        // Keep graph-sized fixtures within the default Windows executable stack budget.
        const auto engineStorage = std::make_unique<KernelAudio>();
        auto& engine = *engineStorage;
        std::array<float, 1024> left {}, right {}, outL {}, outR {};
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            left[i] = static_cast<float> (static_cast<int> (i % 53) - 26) / 32.0f;
            right[i] = static_cast<float> (static_cast<int> (i % 23) - 11) / 16.0f;
        }
        const float* inputs[] { left.data(), right.data() };
        float* outputs[] { outL.data(), outR.data() };
        for (int length : { 1, 17, 31, 32, 33, 64, 127, 128, 511 })
        {
            outL.fill (7.0f); outR.fill (7.0f);
            engine.enabled.store (false);
            engine.render (inputs, 2, outputs, 2, length);
            require (std::all_of (outL.begin(), outL.begin() + length, [] (float v) { return v == 0.0f; }), "Muted left leaked input");
            auto peak=[](const auto& samples,int count){float value=0.f;for(int i=0;i<count;++i)value=juce::jmax(value,std::abs(samples[std::size_t(i)]));return value;};
            require(engine.inputPeakLeft.load()==peak(left,length)&&engine.inputPeakRight.load()==peak(right,length),"Stereo input meters lost channel independence");
            require(engine.outputPeakLeft.load()==0.f&&engine.outputPeakRight.load()==0.f,"Stereo meters reported output while muted");
            require (std::all_of (outR.begin(), outR.begin() + length, [] (float v) { return v == 0.0f; }), "Muted right leaked input");
            require (outL[static_cast<std::size_t> (length)] == 7.0f, "Audio callback overwrote buffer boundary");
            engine.enabled.store (true);
            engine.gain.store (0.5f);
            engine.render (inputs, 2, outputs, 2, length);
            for (int i = 0; i < length; ++i)
            {
                require (outL[static_cast<std::size_t> (i)] == left[static_cast<std::size_t> (i)] * 0.5f, "Stereo left target or segmentation mismatch");
                require (outR[static_cast<std::size_t> (i)] == right[static_cast<std::size_t> (i)] * 0.5f, "Stereo right target or segmentation mismatch");
            }
        }

        engine.gain.store (0.25f);
        engine.render (inputs, 2, outputs, 2, 17);
        require (outL[0] == left[0] * 0.25f, "New test target did not apply at callback boundary");
        const auto originalLeft = left;
        float* inPlaceOutputs[] { left.data(), outR.data() };
        engine.render (inputs, 1, inPlaceOutputs, 2, 65);
        for (int i = 0; i < 65; ++i)
        {
            require (left[static_cast<std::size_t> (i)] == originalLeft[static_cast<std::size_t> (i)] * 0.25f, "In-place mono output mismatch");
            require (outR[static_cast<std::size_t> (i)] == left[static_cast<std::size_t> (i)], "Mono-to-stereo applied gain twice");
        }
        engine.render (nullptr, 0, outputs, 2, 33);
        require (std::all_of (outL.begin(), outL.begin() + 33, [] (float v) { return v == 0.0f; }), "No-input callback produced signal");
        engine.enabled.store (false);
        engine.render (inputs, 2, outputs, 2, 64);
        require (engine.outputPeak.load() == 0.0f, "Disabling test left output signal");
        require (engine.callbackCount.load() == 22, "Callback accounting mismatch");

        engine.enabled.store (true);
        engine.gain.store (std::numeric_limits<float>::quiet_NaN());
        engine.render (inputs, 2, outputs, 2, 33);
        require (std::all_of (outL.begin(), outL.begin() + 33, [] (float v) { return v == 0.0f; }), "Non-finite target escaped host boundary");
        engine.gain.store (0.5f);
        const auto savedLeft = left[0];
        left[0] = std::numeric_limits<float>::infinity();
        engine.render (inputs, 2, outputs, 2, 1);
        require (outL[0] == 0.0f && std::isfinite (outR[0]), "Non-finite input escaped host boundary");
        left[0] = savedLeft;
        engine.render (nullptr, 2, outputs, 2, 1);
        require (outL[0] == 0.0f && outR[0] == 0.0f, "Missing input array was not silent");

        // A real tuner reading must reach the UI mailbox while all physical
        // outputs remain zero, including when the preset enables a metronome.
        auto mutedTuner=std::make_unique<KernelAudio>();
        dsp::NativeSignalParameters tuning;tuning.tuner={1.f,1.f,440.f};
        tuning.metronome.active=true;tuning.metronomeTransportPlaying=true;
        mutedTuner->controls.publish(tuning);
        mutedTuner->render(nullptr,0,outputs,2,32);
        dsp::tuner::TunerSnapshot initialReading;
        require(mutedTuner->tunerReadings.consume(initialReading)&&!initialReading.valid,
            "Host UI exposed the source constructor's C/440 snapshot before any publication");
        constexpr unsigned tuningFrames=32768;
        for(unsigned offset=0;offset<tuningFrames;offset+=512) {
            for(unsigned i=0;i<512;++i){left[i]=.2f*std::sin(float(offset+i)*float(6.283185307179586*440./48000.));right[i]=0.f;}
            mutedTuner->render(inputs,2,outputs,2,512);
            require(std::all_of(outL.begin(),outL.begin()+512,[](float v){return v==0.f;})
                &&std::all_of(outR.begin(),outR.begin()+512,[](float v){return v==0.f;}),"Muted tuner leaked sound");
        }
        dsp::tuner::TunerSnapshot tuningReading;
        require(mutedTuner->tunerReadings.consume(tuningReading)&&tuningReading.valid&&tuningReading.noteIndex==9
            &&std::abs(tuningReading.frequency-440.f)<1.f,"Muted input did not publish the expected A4 reading");
        require(mutedTuner->metronomeStep.load()==-1,"Muted host advanced metronome transport");

        unsigned modulationMeterLifecycleChecks=0;
       #if defined(__APPLE__) && defined(__aarch64__)
        {
            // Device-free production callback: phase/shape originate in the
            // real OWN C path, while synthetic zero input remains silent.
            auto meterRuntime=std::make_unique<KernelAudio>();
            dsp::NativeSignalParameters meterControls;
            meterControls.ampEnabled=false;meterControls.cabinetEnabled=false;
            meterControls.postEffectsEnabled=false;meterControls.gateEnabled=false;
            meterControls.modulationProfile=dsp::NativeModulationProfile::macArm64;
            meterControls.modulation={.5f,.5f,2.f,0.f,0.f};
            meterControls.macTremoloClock=true;
            meterRuntime->controls.publish(meterControls);
            meterRuntime->mode.store(KernelAudio::Mode::nativePath);
            meterRuntime->enabled.store(true);
            std::array<float,64> meterInL{},meterInR{},meterOutL{},meterOutR{};
            const float* meterInputs[]{meterInL.data(),meterInR.data()};
            float* meterOutputs[]{meterOutL.data(),meterOutR.data()};
            auto renderMeter=[&]{meterRuntime->render(meterInputs,2,meterOutputs,2,64);};
            auto meterCheck=[&](bool ok,const char* text){++modulationMeterLifecycleChecks;require(ok,text);};
            renderMeter();
            NativeModulationMeterFrame firstMeter;
            meterCheck(meterRuntime->modulationReadings.consume(firstMeter)
                &&meterRuntime->modulationMeterFrameCurrent(firstMeter)
                &&firstMeter.snapshot.available==1u&&firstMeter.snapshot.requestedModel==1u,
                "OWN C callback did not publish a live coherent meter frame");
            meterCheck(std::all_of(meterOutL.begin(),meterOutL.end(),[](float v){return v==0.f;})
                &&std::all_of(meterOutR.begin(),meterOutR.end(),[](float v){return v==0.f;}),
                "Synthetic silence changed while publishing the C meter");
            renderMeter();
            NativeModulationMeterFrame nextMeter;
            meterCheck(meterRuntime->modulationReadings.consume(nextMeter)
                &&meterRuntime->modulationMeterFrameCurrent(nextMeter)
                &&nextMeter.snapshot.phase!=firstMeter.snapshot.phase,
                "C meter did not carry the progressed DSP phase");
            float liveMeter=0.f;
            meterCheck(dsp::mod::mac::sampleMacModChorusMeter(nextMeter.snapshot.phase,nextMeter.snapshot.shape,liveMeter)
                &&std::isfinite(liveMeter),"C phase/shape frame could not be read on the message side");
            meterRuntime->audioDeviceStopped();
            meterCheck(!meterRuntime->modulationMeterRunning.load()
                &&!meterRuntime->modulationMeterFrameCurrent(nextMeter),"Stopped device retained a live C frame");
            meterRuntime->audioDeviceAboutToStart(nullptr);
            meterInL.fill(0.25f);
            meterInR.fill(0.25f);
            renderMeter();
            meterCheck(!meterRuntime->enabled.load()
                &&std::all_of(meterOutL.begin(),meterOutL.end(),[](float value){return value==0.f;})
                &&std::all_of(meterOutR.begin(),meterOutR.end(),[](float value){return value==0.f;}),
                "Replacement device emitted audio before listening was explicitly enabled");
            meterInL.fill(0.f);
            meterInR.fill(0.f);
            meterRuntime->enabled.store(true);
            renderMeter();
            NativeModulationMeterFrame restartedMeter;
            meterCheck(meterRuntime->modulationReadings.consume(restartedMeter)
                &&meterRuntime->modulationMeterFrameCurrent(restartedMeter)
                &&restartedMeter.generation!=nextMeter.generation,"Restart reused the previous meter generation");
            meterRuntime->reset();
            meterCheck(!meterRuntime->modulationMeterFrameCurrent(restartedMeter),"Reset retained the previous C frame");
            renderMeter();
            NativeModulationMeterFrame beforeMute;
            meterCheck(meterRuntime->modulationReadings.consume(beforeMute)
                &&meterRuntime->modulationMeterFrameCurrent(beforeMute),"Reset did not allow a fresh C publication");
            meterRuntime->enabled.store(false);
            renderMeter();
            NativeModulationMeterFrame mutedMeter;
            meterCheck(!meterRuntime->modulationMeterFrameCurrent(beforeMute)
                &&meterRuntime->modulationReadings.consume(mutedMeter)&&mutedMeter.snapshot.available==0u,
                "Muted native callback retained a C reading");
            meterRuntime->enabled.store(true);
            meterRuntime->mode.store(KernelAudio::Mode::gainTest);
            renderMeter();
            NativeModulationMeterFrame gainMeter;
            meterCheck(meterRuntime->modulationReadings.consume(gainMeter)&&gainMeter.snapshot.available==0u
                &&!meterRuntime->modulationMeterRunning.load(),"Gain-only mode published native C telemetry");

            meterControls.modulation.mode=0.f;
            meterControls.modulation.intensity=0.f;
            meterControls.modulation.bypass=0.f;
            meterControls.macTremoloMorph=true;
            meterRuntime->controls.publish(meterControls);
            meterRuntime->mode.store(KernelAudio::Mode::nativePath);
            meterRuntime->reset();
            float lowest=1.f,highest=0.f;
            for(unsigned block=0;block<64;++block) {
                renderMeter();
                NativeModulationMeterFrame tremolo;
                meterCheck(meterRuntime->modulationReadings.consume(tremolo)
                    &&meterRuntime->modulationMeterFrameCurrent(tremolo)
                    &&tremolo.snapshot.currentModel==0u&&tremolo.snapshot.requestedModel==0u
                    &&tremolo.snapshot.available==1u&&std::isfinite(tremolo.snapshot.tremoloLevel),
                    "Tremolo callback did not publish a live voice with zero intensity");
                lowest=std::min(lowest,tremolo.snapshot.tremoloLevel);
                highest=std::max(highest,tremolo.snapshot.tremoloLevel);
            }
            meterCheck(highest>lowest,"Tremolo meter stopped moving at zero intensity");
            meterCheck(std::all_of(meterOutL.begin(),meterOutL.end(),[](float v){return v==0.f;})
                &&std::all_of(meterOutR.begin(),meterOutR.end(),[](float v){return v==0.f;}),
                "Synthetic silence changed while publishing the Tremolo meter");
        }
       #endif

        // UI activity must come from an accepted native stream. Invalidate
        // the last real beat immediately at lifecycle boundaries, without a
        // dummy render or a second producer on the tuner mailbox.
        auto metroRuntime=std::make_unique<KernelAudio>();
        dsp::NativeSignalParameters metroControls;
        metroControls.ampEnabled=false;metroControls.cabinetEnabled=false;
        metroControls.pedalsEnabled=false;metroControls.gateEnabled=false;
        metroControls.tuner.enabled=0.f;
        metroControls.metronome.active=true;metroControls.metronomeTransportPlaying=true;
        metroControls.metronomeBpm=240.;
        metroRuntime->controls.publish(metroControls);
        metroRuntime->mode.store(KernelAudio::Mode::nativePath);
        metroRuntime->routing.store(KernelAudio::Routing::stereoDual);
        metroRuntime->enabled.store(true);metroRuntime->gain.store(1.f);
        std::array<float,64> metroInputL{},metroInputR{},metroOutputL{},metroOutputR{};
        const float* metroInputs[]{metroInputL.data(),metroInputR.data()};
        float* metroOutputs[]{metroOutputL.data(),metroOutputR.data()};
        auto renderPublishedBeat=[&]
        {
            // More than one quarter at240BPM: prove progress beyond the
            // source's initial tick0, using only normal public render calls.
            for(unsigned block=0;block<256;++block)
                metroRuntime->render(metroInputs,2,metroOutputs,2,64);
            require(metroRuntime->nativePathSupported.load()
                &&metroRuntime->metronomeStep.load()>0&&metroRuntime->metronomeStep.load()<4,
                "Accepted native metronome did not publish a progressed beat");
        };
        unsigned metronomeLifecycleInvalidations=0;
        require(metroRuntime->metronomeStep.load()==-1,"Native metronome exposed a beat before its first callback");
        renderPublishedBeat();
        const auto callbacksBeforeStop=metroRuntime->callbackCount.load();
        const auto samplesBeforeStop=metroRuntime->sampleCount.load();
        metroRuntime->audioDeviceStopped();
        require(metroRuntime->metronomeStep.load()==-1
            &&metroRuntime->callbackCount.load()==callbacksBeforeStop&&metroRuntime->sampleCount.load()==samplesBeforeStop,
                "Device stop left a beat highlighted until another callback");
        ++metronomeLifecycleInvalidations;
        metroRuntime->audioDeviceAboutToStart(nullptr);
        require(metroRuntime->metronomeStep.load()==-1&&!metroRuntime->enabled.load(),
                "Device restart started the metronome before listening was explicitly enabled");
        metroRuntime->enabled.store(true);
        renderPublishedBeat();
        metroRuntime->reset();
        require(metroRuntime->metronomeStep.load()==-1,"Runtime reset retained the previously published beat");
        ++metronomeLifecycleInvalidations;
        renderPublishedBeat();
        metroRuntime->audioDeviceAboutToStart(nullptr);
        require(metroRuntime->metronomeStep.load()==-1,"Device reprepare retained a real beat before its next callback");
        ++metronomeLifecycleInvalidations;
        renderPublishedBeat();

        // RAW control boundary, not a UI-generated amp99 (the normal preset
        // binding clamps that enum). This naturally makes the real graph
        // return false at the next32-frame quantum and latches its adapter.
        auto rejectedMetro=metroControls;rejectedMetro.ampEnabled=true;rejectedMetro.selectedAmp=99;
        metroRuntime->controls.publish(rejectedMetro);
        metroRuntime->render(metroInputs,2,metroOutputs,2,64);
        require(!metroRuntime->nativePathSupported.load()&&metroRuntime->metronomeStep.load()==-1,
                "Rejected native graph kept publishing its last valid metronome beat");
        require(std::all_of(metroOutputL.begin()+31,metroOutputL.end(),[](float v){return v==0.f;})
            &&std::all_of(metroOutputR.begin()+31,metroOutputR.end(),[](float v){return v==0.f;}),
                "Rejected native graph leaked audio from its first failed host frame");
        auto validMetro=metroControls;validMetro.sourceInitialModulation=true;
        metroRuntime->controls.publish(validMetro);
        for(unsigned block=0;block<4;++block)
        {
            metroRuntime->render(metroInputs,2,metroOutputs,2,64);
            require(!metroRuntime->nativePathSupported.load()&&metroRuntime->metronomeStep.load()==-1
                &&std::all_of(metroOutputL.begin(),metroOutputL.end(),[](float v){return v==0.f;})
                &&std::all_of(metroOutputR.begin(),metroOutputR.end(),[](float v){return v==0.f;}),
                    "An ordinary valid snapshot reactivated a latched graph or its metronome indicator");
        }
        metroRuntime->audioDeviceAboutToStart(nullptr);
        require(metroRuntime->metronomeStep.load()==-1,"Explicit latch recovery published a beat before processing");
        renderPublishedBeat();

        // Whole latest snapshots survive a stopped device and repeated UI
        // edits; obsolete intermediate values never fill a stale FIFO.
        std::cerr << "Checking native snapshots and routing." << std::endl;
        NativeControlMailbox mailbox;
        dsp::NativeSignalParameters published, consumed;
        for (int i=0;i<7;++i)
        {
            published.inputDecibels=static_cast<float>(i);
            published.outputDecibels=-static_cast<float>(i);
            published.postEffectsEnabled=(i&1)!=0;
            require(mailbox.publish(published),"Control mailbox lost capacity");
        }
        require(mailbox.consume(consumed),"Control mailbox lost latest snapshot");
        require(consumed.inputDecibels==6&&consumed.outputDecibels==-6&&!consumed.postEffectsEnabled,"Control snapshot was torn or stale");
        require(!mailbox.consume(consumed),"Control mailbox repeated consumed snapshot");
        for (int i=0;i<1000;++i)
        {
            published.selectedAmp=i%3;
            published.amplifierProfile=static_cast<dsp::NativeAmpProfile>(i%3);
            published.postEffectsEnabled=(i&1)!=0;
            require(mailbox.publish(published)&&mailbox.consume(consumed)
                    &&consumed.selectedAmp==i%3
                    &&consumed.amplifierProfile==static_cast<dsp::NativeAmpProfile>(i%3)
                    &&consumed.postEffectsEnabled==((i&1)!=0),"Control mailbox wrap changed amp profile or payload");
        }
        NativeControlMailbox concurrent;
        std::atomic<bool> producerDone{false};
        constexpr int messages=100000;
        std::thread producer([&]{
            dsp::NativeSignalParameters p;
            for(int i=1;i<=messages;++i){p.inputDecibels=float(i);p.outputDecibels=-float(i);p.selectedAmp=i%3;
                p.amplifierProfile=static_cast<dsp::NativeAmpProfile>(i%3);p.postEffectsEnabled=(i&1)!=0;concurrent.publish(p);}
            producerDone.store(true,std::memory_order_release);
        });
        int latest=0;bool whole=true;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(latest<messages&&std::chrono::steady_clock::now()<deadline){
            if(concurrent.consume(consumed)){
                const int value=static_cast<int>(consumed.inputDecibels);
                whole=whole&&value>=latest&&consumed.outputDecibels==-consumed.inputDecibels&&consumed.selectedAmp==value%3
                    &&consumed.amplifierProfile==static_cast<dsp::NativeAmpProfile>(value%3)
                    &&consumed.postEffectsEnabled==((value&1)!=0);
                latest=value;
            }else if(!producerDone.load(std::memory_order_acquire))std::this_thread::yield();
        }
        producer.join();
        require(whole&&latest==messages,"Concurrent control snapshots were torn, reordered or lost the final state");

        // Independent batch To48k -> graph32 -> From48k reference. The host
        // stream must preserve it across arbitrary callbacks and32FIFO preload.
        constexpr std::size_t nativeFrames=8192;
        std::array<float,nativeFrames> nativeLeft{},nativeRight{},renderedLeft{},renderedRight{},expectedLeft{},expectedRight{};
        for (std::size_t i=0;i<nativeFrames;++i)
        {
            nativeLeft[i]=.025f*std::sin(static_cast<float>(i)*.031f);
            nativeRight[i]=.017f*std::cos(static_cast<float>(i)*.047f);
        }
        dsp::NativeSignalParameters nativeControls;
        nativeControls.selectedAmp=1;
        nativeControls.transposeSemitones=-5;
        nativeControls.protein={.6f,.4f,.7f,.3f,false};
        nativeControls.compressor={.65f,.4f,.5f,.7f,0.f};
        nativeControls.modulation={.52f,.4f,1.f,0.f,0.f};
        nativeControls.drive1981={.5f,.6f,.8f,false};
        nativeControls.tapeDelay.active=true;nativeControls.tapeDelay.syncMode=0;
        nativeControls.tapeDelay.timeMilliseconds=32.f;nativeControls.tapeDelay.mix=.3f;
        nativeControls.reverb.active=true;nativeControls.reverb.mode=1;
        nativeControls.reverb.predelayMilliseconds=1.f;nativeControls.reverb.mix=.3f;
        nativeControls.cabinetRoom[0]={true,-9.f};
        // The host's StereoDual input mode forces both cabinet microphones
        // to preserve their stereo input, even when the published preset
        // snapshot contains stale false flags and the Doubler is off.
        auto stereoExpectedControls=nativeControls;
        stereoExpectedControls.monoInput=false;
        stereoExpectedControls.cabinet.mic[0].stereo=true;
        stereoExpectedControls.cabinet.mic[1].stereo=true;
        const auto referenceStorage = std::make_unique<dsp::NativeSignalPath>();
        auto& reference = *referenceStorage;
        reference.prepare(48000.0f,stereoExpectedControls);
        std::array<float,nativeFrames> internalLeft{},internalRight{};
        dsp::amps::ResamplingState toLeft,toRight,fromLeft,fromRight;
        dsp::amps::prepareAmpResampling(48000,dsp::amps::ResamplingDirection::toInternal48k,toLeft);
        dsp::amps::prepareAmpResampling(48000,dsp::amps::ResamplingDirection::toInternal48k,toRight);
        dsp::amps::prepareAmpResampling(48000,dsp::amps::ResamplingDirection::fromInternal48k,fromLeft);
        dsp::amps::prepareAmpResampling(48000,dsp::amps::ResamplingDirection::fromInternal48k,fromRight);
        require(dsp::amps::processAmpResampling(nativeLeft.data(),nativeFrames,internalLeft.data(),toLeft)==nativeFrames,"Unexpected To48k count");
        dsp::amps::processAmpResampling(nativeRight.data(),nativeFrames,internalRight.data(),toRight);
        for (std::size_t offset=0;offset<nativeFrames;offset+=32)
        {
            std::array<float,32> l{},r{},hostL{},hostR{};
            std::copy_n(internalLeft.data()+offset,32,l.data());
            std::copy_n(internalRight.data()+offset,32,r.data());
            require(reference.processStereoBlock32(l.data(),r.data()),"Direct native path rejected valid configuration");
            dsp::amps::processAmpResampling(l.data(),32,hostL.data(),fromLeft);
            dsp::amps::processAmpResampling(r.data(),32,hostR.data(),fromRight);
            if (offset+32<nativeFrames)
            {
                std::copy(hostL.begin(),hostL.end(),expectedLeft.begin()+static_cast<std::ptrdiff_t>(offset+32));
                std::copy(hostR.begin(),hostR.end(),expectedRight.begin()+static_cast<std::ptrdiff_t>(offset+32));
            }
        }
        const auto nativeEngineStorage = std::make_unique<KernelAudio>();
        auto& nativeEngine = *nativeEngineStorage;
        require(nativeEngine.controls.publish(nativeControls),"Initial native snapshot rejected");
        nativeEngine.mode.store(KernelAudio::Mode::nativePath);
        nativeEngine.routing.store(KernelAudio::Routing::stereoDual);
        nativeEngine.gain.store(1.0f);
        nativeEngine.enabled.store(true);
        const std::array<std::size_t,7> partitions{{1,7,19,32,63,127,257}};
        for (std::size_t offset=0,part=0;offset<nativeFrames;++part)
        {
            const auto count=std::min(partitions[part%partitions.size()],nativeFrames-offset);
            const float* in[]{nativeLeft.data()+offset,nativeRight.data()+offset};
            float* out[]{renderedLeft.data()+offset,renderedRight.data()+offset};
            nativeEngine.audioDeviceIOCallbackWithContext(in,2,out,2,static_cast<int>(count),{});
            offset+=count;
        }
        require(std::memcmp(renderedLeft.data(),expectedLeft.data(),sizeof(renderedLeft))==0,"Native left changed with callback partition");
        require(std::memcmp(renderedRight.data(),expectedRight.data(),sizeof(renderedRight))==0,"Native right changed with callback partition");
        require(nativeEngine.sampleCount.load()==nativeFrames&&nativeEngine.nativePathSupported.load(),"Native callback accounting/capability mismatch");
        require(nativeEngine.nonFiniteOutputSamples.load()==0,"Finite native test generated non-finite output");
        nativeEngine.enabled.store(false);
        nativeEngine.audioDeviceIOCallbackWithContext(inputs,2,outputs,2,64,{});
        require(std::all_of(outL.begin(),outL.begin()+64,[](float x){return x==0.0f;}),"Native mute leaked queued output");
        nativeEngine.enabled.store(true);
        nativeEngine.audioDeviceIOCallbackWithContext(inputs,2,outputs,2,32,{});
        require(std::all_of(outL.begin(),outL.begin()+32,[](float x){return x==0.0f;}),"Re-enabled native stream leaked stale buffer");

        {
            dsp::NativeSignalParameters dryMonitor;
            dryMonitor.gateEnabled = false;
            dryMonitor.pedalsEnabled = false;
            dryMonitor.ampEnabled = false;
            dryMonitor.cabinetEnabled = false;
            dryMonitor.equalizer.bypassed = true;
            dryMonitor.postEffectsEnabled = false;
            dryMonitor.outputDecibels = 8.0f;

            constexpr std::size_t frames = 4096, warmup = 640;
            std::array<float,frames> signalLeft{}, signalRight{}, rawLeft{}, rawRight{};
            std::array<float,frames> monitorLeft{}, monitorRight{}, monoOutput{}, sparseOutput{};
            signalLeft.fill (.125f);
            signalRight.fill (-.0625f);
            std::fill_n (signalRight.begin() + warmup, 64, -.8f);
            const float* monitorInputs[]{signalLeft.data(), signalRight.data()};
            auto makeMonitor = [&] {
                auto engine = std::make_unique<KernelAudio>();
                engine->controls.publish (dryMonitor);
                engine->routing.store (KernelAudio::Routing::stereoDual);
                engine->mode.store (KernelAudio::Mode::nativePath);
                engine->gain.store (1.0f);
                engine->enabled.store (true);
                engine->audioDeviceAboutToStart (nullptr);
                return engine;
            };
            float* rawOutputs[]{rawLeft.data(), rawRight.data()};
            auto raw = makeMonitor();
            raw->render (monitorInputs, 2, rawOutputs, 2, static_cast<int> (frames));

            auto stereo = makeMonitor();
            for (std::size_t offset = 0; offset < frames;)
            {
                const auto count = std::min<std::size_t> (127, frames - offset);
                const float* in[]{signalLeft.data() + offset, signalRight.data() + offset};
                float* out[]{monitorLeft.data() + offset, monitorRight.data() + offset};
                stereo->audioDeviceIOCallbackWithContext (in, 2, out, 2, static_cast<int> (count), {});
                offset += count;
            }
            require (raw->nativePathSupported.load() && stereo->nativePathSupported.load(), "Peak test did not reach the native path");
            require (raw->outputPeakRight.load() > 1.0f && raw->outputPeakLeft.load() < 1.0f, "Peak fixture needs a right-only overload");
            bool bounded = true, stereoBalancePreserved = true;
            for (std::size_t i = 0; i < frames; ++i)
            {
                bounded = bounded && std::abs (monitorLeft[i]) <= 1.0f && std::abs (monitorRight[i]) <= 1.0f;
                stereoBalancePreserved = stereoBalancePreserved
                    && std::abs (double (monitorLeft[i]) * rawRight[i] - double (monitorRight[i]) * rawLeft[i]) < 1.0e-7;
            }
            require (bounded && stereoBalancePreserved, "Monitoring exceeded full scale or changed stereo balance");
            const auto firstOverload = std::find_if (rawRight.begin(), rawRight.end(),
                                                     [] (float sample) { return std::abs (sample) > 1.0f; });
            require (firstOverload != rawRight.end(), "Missing raw overload in monitor fixture");
            const auto firstFrame = static_cast<std::size_t> (firstOverload - rawRight.begin());
            require (monitorRight[firstFrame] == std::copysign (1.0f, *firstOverload)
                     && std::abs (monitorLeft[firstFrame]) > 0.0f
                     && std::abs (monitorLeft[firstFrame]) < std::abs (rawLeft[firstFrame]),
                     "Monitoring muted the first peak instead of scaling the audible pair");
            constexpr std::size_t compareBytes = warmup * sizeof (float);
            constexpr std::size_t recoveryStart = frames - warmup;
            require (std::memcmp (monitorLeft.data(), rawLeft.data(), compareBytes) == 0
                     && std::memcmp (monitorRight.data(), rawRight.data(), compareBytes) == 0
                     && std::memcmp (monitorLeft.data() + recoveryStart, rawLeft.data() + recoveryStart, compareBytes) == 0
                     && std::memcmp (monitorRight.data() + recoveryStart, rawRight.data() + recoveryStart, compareBytes) == 0,
                     "Monitoring changed samples before the overload or after recovery");

            auto mono = makeMonitor();
            auto sparse = makeMonitor();
            float* monoOutputs[]{monoOutput.data()};
            float* sparseOutputs[]{sparseOutput.data(), nullptr};
            mono->audioDeviceIOCallbackWithContext (monitorInputs, 2, monoOutputs, 1, static_cast<int> (frames), {});
            sparse->audioDeviceIOCallbackWithContext (monitorInputs, 2, sparseOutputs, 2, static_cast<int> (frames), {});
            require (std::memcmp (monoOutput.data(), rawLeft.data(), sizeof (rawLeft)) == 0
                     && std::memcmp (sparseOutput.data(), rawLeft.data(), sizeof (rawLeft)) == 0,
                     "A disconnected right output reduced the audible left channel");
            require (mono->outputPeakRight.load() == 0.0f && sparse->outputPeakRight.load() == 0.0f
                     && mono->outputPeak.load() == raw->outputPeakLeft.load()
                     && sparse->outputPeak.load() == raw->outputPeakLeft.load(),
                     "Monitor meters included a disconnected output");
        }

        // The mono-to-stereo graph additionally has Doubler and its parallel
        // stereo dry branch. Check host routing against that graph explicitly;
        // it need not equal the distinct stereo-dual graph.
        nativeControls.monoInput=true;nativeControls.doublerActive=true;
        auto monoExpectedControls=nativeControls;
        monoExpectedControls.cabinet.mic[0].stereo=true;
        monoExpectedControls.cabinet.mic[1].stereo=true;
        const auto monoReferenceStorage = std::make_unique<dsp::NativeAudioAdapter>();
        auto& monoReference = *monoReferenceStorage;
        require(monoReference.prepare(48000.f,monoExpectedControls),"Mono reference rate rejected");
        monoReference.processStereo(nativeLeft.data(),nativeLeft.data(),expectedLeft.data(),expectedRight.data(),nativeFrames);
        const auto monoEngineStorage = std::make_unique<KernelAudio>();
        auto& monoEngine = *monoEngineStorage;
        monoEngine.controls.publish(nativeControls);
        monoEngine.mode.store(KernelAudio::Mode::nativePath);monoEngine.routing.store(KernelAudio::Routing::monoLeft);
        monoEngine.gain.store(1.f);monoEngine.enabled.store(true);
        const float* monoSource[]{nativeLeft.data(),nativeRight.data()};
        float* monoResult[]{renderedLeft.data(),renderedRight.data()};
        monoEngine.render(monoSource,2,monoResult,2,static_cast<int>(nativeFrames));
        require(std::memcmp(renderedLeft.data(),expectedLeft.data(),sizeof(renderedLeft))==0
                &&std::memcmp(renderedRight.data(),expectedRight.data(),sizeof(renderedRight))==0,"Mono host routing differs from native mono-to-stereo graph");

        // Preset outputs use the original native-target remap and0.1dB snap.
        // The separate UI float remapper can show a tiny nonzero midpoint.
        contracts::ParameterCatalog catalog;
        require(catalog.load(juce::File(RELOADED_TEST_MODEL_DIR)).wasOk(),"Native binding catalog unavailable");
        contracts::PresetDocument preset;
        require(preset.createDefaults(catalog).wasOk(),"Native binding defaults failed");
        contracts::PresetDocument routingPreset;
        require(routingPreset.createDefaults(catalog).wasOk(),"Input routing preset fixture failed");
        const auto routedAudioStorage = std::make_unique<KernelAudio>();
        auto& routedAudio = *routedAudioStorage;
        require(setInputRouting(routingPreset,routedAudio,KernelAudio::Routing::stereoDual).wasOk()
            &&routingPreset.getValue("selectedMode").toString().getIntValue()==1,"Routing selector did not update document Stereo");
        const auto stereoState=routingPreset.toBytes();
        require(setInputRouting(routingPreset,routedAudio,KernelAudio::Routing::monoRight).wasOk()
            &&routingPreset.getValue("selectedMode").toString().getIntValue()==0,"Routing selector did not update document Mono");
        require(routingPreset.loadData(stereoState.getData(),stereoState.getSize()).wasOk(),"Routing session restore fixture");
        applyDocumentInputRouting(routingPreset,routedAudio);
        require(routedAudio.routing.load()==KernelAudio::Routing::stereoDual&&!routedAudio.enabled.load(),"Session restored wrong routing or enabled audio");
        const auto routingFactory=juce::File(RELOADED_TEST_PRESET_DIR).getChildFile("Default.xml");
        for(const auto selected:{KernelAudio::Routing::monoRight,KernelAudio::Routing::stereoSummed,KernelAudio::Routing::stereoDual})
        {
            require(setInputRouting(routingPreset,routedAudio,selected).wasOk(),"Select physical input before preset change");
            require(routingPreset.load(routingFactory).wasOk()&&routingPreset.getValue("selectedMode").isVoid(),"Factory routing fixture must omit session field");
            const auto uneditedRouting=routingPreset.toBytes();
            require(applyDocumentInputRouting(routingPreset,routedAudio).wasOk()&&routedAudio.routing.load()==selected,
                "Factory preset changed physical input routing");
            require(routingPreset.getValue("selectedMode").isVoid()&&routingPreset.toBytes()==uneditedRouting,
                "Factory routing restore inserted a session-only field");
        }
        for(int route=0;route<4;++route)
        {
            const auto rawFactory=routingPreset.toBytes();
            const auto routedSession=updatedSession(savedSession,rawFactory,sessionBindings,nullptr,{},route);
            const auto restoredSession=juce::ValueTree::fromXml(*routedSession.createXml());
            routedAudio.routing.store(static_cast<KernelAudio::Routing>(inputRoutingFromSession(restoredSession,-1)));
            juce::MemoryBlock restoredPreset;
            require(restoredPreset.fromBase64Encoding(restoredSession.getProperty("presetData").toString())&&restoredPreset==rawFactory,
                "Session routing persistence rewrote preset bytes");
            require(applyDocumentInputRouting(routingPreset,routedAudio).wasOk()&&static_cast<int>(routedAudio.routing.load())==route,
                "Session routing did not survive factory preset omission");
            require(routedSession.getProperty("customSetting")=="retained"&&savedSession.getProperty("inputRouting").isVoid(),
                "Native routing persistence discarded unknown data or mutated source session");
        }
        for(const auto invalid:{juce::var(),juce::var(-1),juce::var(4),juce::var("invalid")})
        {
            auto invalidRoute=savedSession.createCopy();invalidRoute.setProperty("inputRouting",invalid,nullptr);
            require(inputRoutingFromSession(invalidRoute,3)==3,"Invalid saved routing did not preserve fallback");
        }
        const auto sessionFixtures=juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("reloaded-session-test-"+juce::Uuid().toString());
        require(sessionFixtures.createDirectory().wasOk(),"Session migration fixtures");
        const auto oldSession=sessionFixtures.getChildFile("legacy.xml"),newSession=nativeSessionFile(sessionFixtures.getChildFile("UserLibrary"));
        require(savedSession.createXml()->writeTo(oldSession),"Legacy session fixture");
        require(migrateLegacySession(oldSession,newSession).wasOk()&&oldSession.existsAsFile()
            &&oldSession.loadFileAsString()==newSession.loadFileAsString(),"Session migration changed source or content");
        const auto migratedBytes=newSession.loadFileAsString();
        require(oldSession.replaceWithText("<invalid/>")&&migrateLegacySession(oldSession,newSession).wasOk()
            &&newSession.loadFileAsString()==migratedBytes,"Migration overwrote an existing user session");
        const auto invalidDestination = sessionFixtures.getChildFile ("invalid-destination.xml");
        const auto readFailure = migrateLegacySession (oldSession, invalidDestination);
        require (readFailure.getErrorMessage() == legacySessionReadError
                 && isLegacySessionMigrationError (readFailure.getErrorMessage())
                 && ! invalidDestination.exists() && oldSession.loadFileAsString() == "<invalid/>",
                 "Invalid legacy session was not preserved or was not reported as a read error");
        const auto blockedParent = sessionFixtures.getChildFile ("not-a-directory");
        require (blockedParent.replaceWithText ("Keep this file"), "Blocked migration destination fixture");
        const auto blockedDestination = blockedParent.getChildFile ("session.xml");
        const auto copyFailure = migrateLegacySession (newSession, blockedDestination);
        require (copyFailure.getErrorMessage() == legacySessionCopyError
                 && isLegacySessionMigrationError (copyFailure.getErrorMessage())
                 && ! blockedDestination.exists() && blockedParent.loadFileAsString() == "Keep this file"
                 && newSession.loadFileAsString() == migratedBytes,
                 "Blocked legacy migration changed a file or returned the wrong error");
        unsigned versionFixtureIndex=0;
        for(const auto& version:acceptedVersions){
            auto candidate=savedSession.createCopy();candidate.setProperty("version",version,nullptr);
            const auto legacy=sessionFixtures.getChildFile("valid-version-"+juce::String(versionFixtureIndex)+".xml");
            const auto destination=sessionFixtures.getChildFile("valid-copy-"+juce::String(versionFixtureIndex++)+".xml");
            require(candidate.createXml()->writeTo(legacy),"Valid version migration fixture");
            const auto retained=legacy.loadFileAsString();
            require(migrateLegacySession(legacy,destination).wasOk()
                &&legacy.loadFileAsString()==retained&&destination.loadFileAsString()==retained,
                "Exact version1 migration changed file bytes");
        }
        for(const auto& version:juce::StringArray{"1.9","1future","1.0000000000000000000000000000000000001","4294967297","18446744073709551617"}){
            auto candidate=savedSession.createCopy();candidate.setProperty("version",version,nullptr);
            const auto legacy=sessionFixtures.getChildFile("invalid-version-"+juce::String(versionFixtureIndex)+".xml");
            const auto destination=sessionFixtures.getChildFile("invalid-copy-"+juce::String(versionFixtureIndex++)+".xml");
            require(candidate.createXml()->writeTo(legacy),"Unsupported version migration fixture");
            const auto retained=legacy.loadFileAsString();
            require(migrateLegacySession(legacy,destination).failed()&&!destination.exists()
                &&legacy.loadFileAsString()==retained,"Unsupported version migration changed a file");
        }
        struct RoutingCase {bool mono,doubler,stereo;};
        constexpr std::array<RoutingCase,4> routingTruthTable{{
            {true,false,false},{true,true,true},{false,false,true},{false,true,true}}};
        juce::Array<juce::var> inputRoutingCases;
        for(const auto& scenario:routingTruthTable)for(unsigned stale=0;stale<4;++stale)
        {
            require(routingPreset.setValue("/parameters:doublerActive",scenario.doubler).wasOk(),"Cannot set routing fixture Doubler");
            require(routingPreset.setValue("/parameters/cabParameters:leftCabStereo",(stale&1u)!=0).wasOk(),"Cannot set stale left stereo flag");
            require(routingPreset.setValue("/parameters/cabParameters:rightCabStereo",(stale&2u)!=0).wasOk(),"Cannot set stale right stereo flag");
            const auto presetBytes=routingPreset.toBytes();
            auto raw=nativeParametersFromPreset(routingPreset);
            require(raw.cabinet.mic[0].stereo==((stale&1u)!=0)&&raw.cabinet.mic[1].stereo==((stale&2u)!=0),
                "Raw preset binding unexpectedly derives input-routing controls");
            raw.monoInput=!scenario.mono;
            raw.outputDecibels=-7.5f;raw.cabinet.mic[0].pan=.25f;raw.cabinet.mic[1].pan=-.5f;
            raw.customImpulses[0].revision=0x123456789abcdef0ull;
            std::array<std::uint8_t,sizeof(dsp::NativeSignalParameters)> before;
            std::memcpy(before.data(),&raw,before.size());
            const auto derived=nativeParametersForInputRouting(raw,scenario.mono);
            require(derived.monoInput==scenario.mono&&derived.cabinet.mic[0].stereo==scenario.stereo
                &&derived.cabinet.mic[1].stereo==scenario.stereo,"Derived input/CabStereo truth table mismatch");
            require(derived.doublerActive==scenario.doubler&&derived.outputDecibels==-7.5f
                &&derived.cabinet.mic[0].pan==.25f&&derived.cabinet.mic[1].pan==-.5f
                &&derived.customImpulses[0].revision==0x123456789abcdef0ull,"Routing helper changed unrelated snapshot controls");
            require(std::memcmp(before.data(),&raw,before.size())==0,"Routing helper mutated the published source snapshot");
            require(routingPreset.toBytes()==presetBytes,"Input routing derivation changed lossless preset bytes");
            auto* detail=new juce::DynamicObject();detail->setProperty("mono_route",scenario.mono);detail->setProperty("doubler_active",scenario.doubler);
            detail->setProperty("stale_flags",int(stale));detail->setProperty("cabinet_stereo",scenario.stereo);inputRoutingCases.add(juce::var(detail));
        }
        // The public section control has an audio effect even when both
        // individual effects are off. Preserve all three saved controls.
        contracts::PresetDocument fxSectionFixture;
        require(fxSectionFixture.createDefaults(catalog).wasOk(),"Cannot create FX section fixture");
        for(unsigned section=0;section<2;++section)for(unsigned effects=0;effects<4;++effects) {
            require(fxSectionFixture.setValue("/parameters/fxParameters:sectionActive",section!=0).wasOk(),"Cannot set FX section control");
            require(fxSectionFixture.setValue("/parameters/fxParameters/delay:delayActive",(effects&1u)!=0).wasOk(),"Cannot set independent delay control");
            require(fxSectionFixture.setValue("/parameters/fxParameters/reverb:reverbActive",(effects&2u)!=0).wasOk(),"Cannot set independent reverb control");
            const auto bytes=fxSectionFixture.toBytes();
            const auto fx=nativeParametersFromPreset(fxSectionFixture);
            require(fx.postEffectsEnabled==(section!=0),"FX section control was lost from the audio snapshot");
            require(fx.tapeDelay.active==((effects&1u)!=0)&&fx.reverb.active==((effects&2u)!=0),"FX section overwrote individual saved controls");
            require(fxSectionFixture.toBytes()==bytes,"FX binding changed the lossless preset");
        }
        require(preset.setValue("selectedAmp",0).wasOk(),"Cannot set bound amp selection");
        require(preset.setValue("/parameters:transpose",-7).wasOk(),"Cannot set bound transpose control");
        require(preset.setValue("/parameters/ampParameters/cleanAmp:cleanAmpVolume",.75).wasOk(),"Cannot set bound D30 control");
        require(preset.setValue("/parameters/ampParameters/cleanAmp:cleanAmpOutput",.5).wasOk(),"Cannot set bound amp output");
        require(preset.setValue("/parameters/pedalParameters/drive1:drive1Active",true).wasOk(),"Cannot set bound pedal enable");
        require(preset.setValue("/parameters/eqParameters/cleanEQ:cleanEQBand4",7.5).wasOk(),"Cannot set bound EQ band");
        require(preset.setValue("/parameters/fxParameters/delay:delayActive",true).wasOk(),"Cannot set bound delay active");
        require(preset.setValue("/parameters/fxParameters/delay:delayTime",333.0).wasOk(),"Cannot set bound delay time");
        require(preset.setValue("/parameters/fxParameters/reverb:reverbActive",true).wasOk(),"Cannot set bound reverb active");
        require(preset.setValue("/parameters/fxParameters/reverb:reverbMode",1).wasOk(),"Cannot set bound reverb mode");
        require(preset.setValue("/parameters/fxParameters/reverb:reverbDecay",12.5).wasOk(),"Cannot set bound reverb decay");
        require(preset.setValue("/parameters/cabParameters:leftRoomActive",true).wasOk(),"Cannot set bound Room active");
        require(preset.setValue("/parameters/pedalParameters/compressor:compressorActive",true).wasOk(),"Cannot set bound compressor active");
        require(preset.setValue("/parameters/pedalParameters/mod:modActive",true).wasOk(),"Cannot set bound modulation active");
        require(preset.setValue("/parameters/pedalParameters/mod:modSpeed",3.92).wasOk(),"Cannot set bound modulation speed");
        const auto bound=nativeParametersFromPreset(preset);
        require(bound.selectedAmp==0&&bound.d30.volume==0x1.800002p-1f&&!bound.protein.bypassed,"Preset paths did not reach descriptor-snapped native controls");
        require(bound.transposeSemitones==-7&&(bound.missingActiveStages&missingTranspose)==0,"Transpose did not reach the recovered mono path");
        require(bound.d30OutputDecibels==0.f,"Amp output did not reach the snapped native target");
        require(bound.cabinetEnabled&&(bound.missingActiveStages&missingCab)==0
                &&bound.gateEnabled&&bound.gateThresholdNormalized==1.f/6.f
                &&(bound.missingActiveStages&missingGate)==0,"Cabinet/Gate binding or capability reporting failed");
#if defined(__APPLE__) && defined(__aarch64__)
        const float expectedEqBand=0x1.dffffep+2f; // FMADD1950*.01f-12, one ULP below7.5.
        require(bound.amplifierProfile==dsp::NativeAmpProfile::macArm64,"ARM64 application did not select qualified OWN three-Mac-amp profile");
        require(bound.equalizerProfile==dsp::NativeEqProfile::macArm64,"ARM64 application did not select the qualified Mac EQ");
        require(bound.sourceInitialModulation,"ARM64 application did not select the source cold Mod model order");
        require(bound.modulationProfile==dsp::NativeModulationProfile::macArm64,
            "ARM64 application did not select prepared Mac Chorus/Vibrato arithmetic");
        require(bound.macTremoloClock,"ARM64 application did not select the primary Tremolo transport clock");
        require(bound.resamplingProfile==dsp::NativeResamplingProfile::macArm64,"ARM64 application did not select the Mac Farrow profile");
#else
        const float expectedEqBand=7.5f;
        require(bound.amplifierProfile==dsp::NativeAmpProfile::windowsPe,"Non-ARM64 application changed its amp profile");
#endif
        require(bound.equalizer.selected==0&&bound.equalizer.banks[0].bandDecibels[3]==expectedEqBand
                &&(bound.missingActiveStages&missingEq)==0,"EQ controls did not bind to recovered stereo module");
        require(bound.tapeDelay.active&&bound.tapeDelay.timeMilliseconds==333.f
                &&(bound.missingActiveStages&missingDelay)==0,"Tape controls did not bind to recovered delay");
        require(bound.reverb.active&&bound.reverb.mode==1&&bound.reverb.decaySeconds==12.5f
                &&bound.reverb.lowCutHz==20.f&&bound.reverb.highCutHz==5000.f
                &&bound.reverb.predelayMilliseconds==50.f&&(bound.missingActiveStages&missingReverb)==0,
                "Reverb controls or public defaults did not bind to the recovered controller");
        require(bound.cabinetRoom[0].active&&(bound.missingActiveStages&missingRoom)==0,
                "Room control did not bind to the cabinet ambience");
        require(bound.compressor.bypass==0.f&&(bound.missingActiveStages&missingCompressor)==0,"Compressor did not bind to complete recovered mono path");
        require(bound.modulation.bypass==0.f&&bound.modulation.rate==dsp::mod::modSpeedPropertyToNativeRate(3.92f)
                &&(bound.missingActiveStages&missingMod)==0,"Physical Mod speed did not use the recovered mapping");
        contracts::PresetDocument fractional;
        require(fractional.createDefaults(catalog).wasOk(),"Cannot create descriptor target fixture");
        const std::array<std::pair<const char*,double>,9> fractionalControls{{
            {"/parameters/ampParameters/crunchAmp:crunchAmpGain",.150298},
            {"/parameters/ampParameters/crunchAmp:crunchAmpPresence",.802736},
            {"/parameters/eqParameters/leadEQ:leadEQHpf",96.1639},
            {"/parameters/pedalParameters/mod:modIntensity",.611526},
            {"/parameters/fxParameters/delay:delayMix",.268219},
            {"/parameters/fxParameters/delay:delayFeedback",.243769},
            {"/parameters/fxParameters/delay:delayTapeDrive",.119416},
            {"/parameters/fxParameters/delay:delayTapeMod",.465775},
            {"/parameters/fxParameters/delay:delayWidth",.168766}}};
        for(const auto& item:fractionalControls)require(fractional.setValue(item.first,item.second).wasOk(),"Cannot set fractional target fixture");
        const auto fractionalBytes=fractional.toBytes();
        const auto targets=nativeParametersFromPreset(fractional);
        auto word=[](float x){std::uint32_t v;std::memcpy(&v,&x,4);return v;};
        // Exact target words from the recovered descriptors and original
        // snap/clamp arithmetic; the preset keeps its unsnapped model values.
        require(word(targets.star.gain)==0x3e19999au&&word(targets.star.presence)==0x3f4d9169u,"Amp descriptor targets differ");
        require(word(targets.equalizer.banks[2].highpass)==0x42c06667u,"EQ cutoff did not use minimum-anchored float snap");
#if defined(__APPLE__) && defined(__aarch64__)
        require(word(targets.equalizer.banks[2].bandDecibels[0])==0xb4900000u,"Mac default EQ zero lost the source FMADD residual");
#endif
        require(word(targets.modulation.intensity)==0x3f1c28f6u,"Mod intensity descriptor target differs");
        require(word(targets.tapeDelay.mix)==0x3e8a3d70u&&word(targets.tapeDelay.feedback)==0x3e75c28fu,"Delay mix/feedback descriptor targets differ");
        require(word(targets.tapeDelay.tapeDrive)==0x3df5c28fu&&word(targets.tapeDelay.tapeModulation)==0x3ef0a3d7u,"Tape drive/mod descriptor targets differ");
#if defined(__APPLE__) && defined(__aarch64__)
        require(word(targets.tapeDelay.width)==0x3e2e147bu,"Mac Echo Width did not project to the measured .17 step");
#else
        require(targets.tapeDelay.width==static_cast<float>(.168766),"PE continuous Echo Width was quantized");
#endif
        require(fractional.toBytes()==fractionalBytes,"Descriptor target derivation rewrote preset bytes");
        require(preset.setValue("selectedCab",2).wasOk()&&preset.setValue("ampCabLinkedState",false).wasOk(),"Cannot configure linked cabinet test");
        const auto linkedBytes=preset.toBytes();
        require(nativeParametersFromPreset(preset).cabinet.cabinet==dsp::cab::Cabinet::d30,
                "Linked cabinet ignored selectedAmp and used the stored unlinked choice");
        require(preset.toBytes()==linkedBytes&&preset.getValue("selectedCab").toString().getIntValue()==2,
                "Deriving linked cabinet rewrote lossless preset data");
        require(preset.setValue("ampCabLinkedState",true).wasOk(),"Cannot unlink cabinet test");
        require(nativeParametersFromPreset(preset).cabinet.cabinet==dsp::cab::Cabinet::vishnu,
                "Unlinking failed to restore stored independent cabinet selection");

        // Check fresh preparation and real callback transitions across the factory corpus.
        std::cerr << "Checking factory presets and monitored changes." << std::endl;
        auto factoryEngine=std::make_unique<dsp::NativeAudioAdapter>();
        std::array<std::unique_ptr<KernelAudio>,2> transitionEngines{{
            std::make_unique<KernelAudio>(),std::make_unique<KernelAudio>()}};
        transitionEngines[0]->routing.store(KernelAudio::Routing::monoLeft);
        transitionEngines[1]->routing.store(KernelAudio::Routing::stereoDual);
        for(const auto& runtime:transitionEngines) {
            runtime->enabled.store(true);
            runtime->mode.store(KernelAudio::Mode::nativePath);
            runtime->gain.store(1.f);
        }
        const auto factoryRoot=juce::File(RELOADED_TEST_PRESET_DIR);
        {
            contracts::PresetDocument factoryDefault;
            require(factoryDefault.load(factoryRoot.getChildFile("Default.xml")).wasOk(),
                    "Default preset unavailable for muted startup regression");
            const auto settings=nativeParametersFromPreset(factoryDefault);
            auto direct=std::make_unique<KernelAudio>();
            auto muted=std::make_unique<KernelAudio>();
            direct->enabled.store(true);
            for(auto* runtime : {direct.get(),muted.get()}) {
                runtime->mode.store(KernelAudio::Mode::nativePath);
                runtime->gain.store(1.f);
                runtime->controls.publish(settings);
                runtime->audioDeviceAboutToStart(nullptr);
            }
            constexpr int frames=32;
            std::array<float,frames> input{},directLeft{},directRight{},mutedLeft{},mutedRight{};
            const float* inputs[]{input.data()};
            float* directOutputs[]{directLeft.data(),directRight.data()};
            float* mutedOutputs[]{mutedLeft.data(),mutedRight.data()};
            input.fill(.25f);
            muted->render(inputs,1,mutedOutputs,2,frames);
            require(muted->inputPeak.load()==.25f&&muted->outputPeak.load()==0.f,
                    "Muted startup emitted the test input");
            muted->enabled.store(true);
            for(unsigned block=0;block<128;++block) {
                for(unsigned i=0;i<input.size();++i)
                    input[i]=.05f*std::sin(float(block*input.size()+i)*.028797932f);
                direct->render(inputs,1,directOutputs,2,frames);
                muted->render(inputs,1,mutedOutputs,2,frames);
                require(std::memcmp(directLeft.data(),mutedLeft.data(),sizeof(directLeft))==0
                        &&std::memcmp(directRight.data(),mutedRight.data(),sizeof(directRight))==0,
                        "The muted tuner changed the first native preview of Default");
            }
        }
        auto factoryFiles=factoryRoot.findChildFiles(juce::File::findFiles,true,"*.xml");factoryFiles.sort();
        unsigned factoryCount=0,factoryWithMissingStages=0,factorySnapshotTransitions=0;
        unsigned factoryRoomPresets=0,roomLiveUpdates=0;
        std::array<unsigned,3> factoryAmpCounts{},factoryActiveAmpCounts{};
        float factoryPeak=0.f,transitionPeak=0.f;
        for(const auto& file:factoryFiles) {
            contracts::PresetDocument factory;require(factory.load(file).wasOk(),"Factory preset failed to load for native integration");
            const auto unedited=factory.toBytes();
            require(applyDocumentInputRouting(factory,routedAudio).wasOk()&&factory.toBytes()==unedited,
                "Restoring input routing rewrote a factory preset");
            const auto snapshot=nativeParametersFromPreset(factory);
            const auto settings=nativeParametersForInputRouting(snapshot,(factoryCount%2)==0);
            const bool roomActive=settings.cabinetEnabled
                &&(settings.cabinetRoom[0].active||settings.cabinetRoom[1].active);
#if defined(__APPLE__) && defined(__aarch64__)
            require(roomActive==(file==factoryRoot.getChildFile("Neural DSP/Another Brick In The Whole - Intro.xml")),
                    "Factory Room fixture changed");
            if(roomActive)
                require(settings.cabinetRoom[0].active&&!settings.cabinetRoom[1].active
                        &&settings.cabinetRoom[0].levelDecibels==-9.f,
                        "The Room preset must deliver its stepped left send");
            require(settings.amplifierProfile==dsp::NativeAmpProfile::macArm64
                &&settings.equalizerProfile==dsp::NativeEqProfile::macArm64
                &&settings.resamplingProfile==dsp::NativeResamplingProfile::macArm64
                &&settings.sourceInitialModulation
                &&settings.modulationProfile==dsp::NativeModulationProfile::macArm64,
                    "Factory preset did not use the combined application Mac profiles");
#endif
            require(settings.selectedAmp>=0&&settings.selectedAmp<3,"Factory selected amp is outside the native contract");
            ++factoryAmpCounts[static_cast<unsigned>(settings.selectedAmp)];
            if(settings.ampEnabled)++factoryActiveAmpCounts[static_cast<unsigned>(settings.selectedAmp)];
            factoryWithMissingStages+=settings.missingActiveStages?1u:0u;
            require(factoryEngine->prepare(48000.f,settings),"Factory preset preparation failed");
            std::array<float,32> inL{},inR{},outL{},outR{};
            const float* factoryInputs[]{inL.data(),inR.data()};
            float* factoryOutputs[]{outL.data(),outR.data()};
            std::array<float,2> presetRoutePeaks{};
            for(const auto& runtime:transitionEngines) {
                runtime->controls.publish(snapshot);
                if(factoryCount!=0) {
                    runtime->requestRecoveryForPresetLoad();
                    ++factorySnapshotTransitions;
                }
            }
            for(unsigned b=0;b<256;++b) {
                for(unsigned i=0;i<32;++i){
                    const auto n=float(b*32+i);inL[i]=.01f*std::sin(n*.028797932f);
                    inR[i]=.009f*std::sin(n*.043196898f);
                }
                factoryEngine->processStereo(inL.data(),inR.data(),outL.data(),outR.data(),32);
                const bool freshAccepted=factoryEngine->supported()
                    &&factoryEngine->nonFiniteSamples()==0&&factoryEngine->graphRejectedBlocks()==0;
                if(!freshAccepted)std::cerr<<"Factory prepare context: "<<file.getFullPathName()<<" block="<<b<<std::endl;
                require(freshAccepted,"Fresh factory render did not meet its processing contract");
                for(unsigned i=0;i<32;++i)factoryPeak=std::max({factoryPeak,std::abs(outL[i]),std::abs(outR[i])});
                for(unsigned route=0;route<transitionEngines.size();++route){
                    auto& runtime=*transitionEngines[route];
                    runtime.audioDeviceIOCallbackWithContext(factoryInputs,2,factoryOutputs,2,static_cast<int>(inL.size()),{});
                    const bool accepted=runtime.nativePathSupported.load()
                        &&runtime.nonFiniteOutputSamples.load()==0;
                    if(!accepted)std::cerr<<"Factory callback context: "<<file.getFullPathName()<<" route="<<route<<" block="<<b<<std::endl;
                    require(accepted,"Fixed-route factory callback did not meet its processing contract");
                    presetRoutePeaks[route]=std::max(presetRoutePeaks[route],runtime.outputPeak.load());
                }
            }
            for(const auto peak:presetRoutePeaks)
                transitionPeak=std::max(transitionPeak,peak);
            if(roomActive) {
                ++factoryRoomPresets;
                require(presetRoutePeaks[0]>0.f&&presetRoutePeaks[1]>0.f,
                        "The factory Room preset produced no audio on a fixed route");
#if defined(__APPLE__) && defined(__aarch64__)
                auto off=snapshot, quieter=snapshot, both=snapshot;
                off.cabinetRoom[0].active=false;
                quieter.cabinetRoom[0].levelDecibels=-12.f;
                both.cabinetRoom[1].active=true;
                both.cabinet.cabinet=dsp::cab::Cabinet::d30;
                const std::array<const dsp::NativeSignalParameters*,4> edits{&off,&quieter,&both,&snapshot};
                for(const auto* change:edits) {
                    for(const auto& runtime:transitionEngines) {
                        require(runtime->controls.publish(*change),"Live Cabinet/Room snapshot was rejected");
                        float peak=0.f;
                        for(unsigned block=0;block<176;++block) {
                            runtime->audioDeviceIOCallbackWithContext(factoryInputs,2,factoryOutputs,2,static_cast<int>(inL.size()),{});
                            require(runtime->nativePathSupported.load()&&runtime->nonFiniteOutputSamples.load()==0,
                                    "Live Cabinet/Room edit rejected the audio callback");
                            peak=std::max(peak,runtime->outputPeak.load());
                        }
                        require(peak>0.f,"Live Cabinet/Room edit produced only silence");
                        require(peak<=1.f,"Live Cabinet/Room edit exceeded device full scale");
                        ++roomLiveUpdates;
                    }
                }
#endif
            }
            require(factory.toBytes()==unedited,"Factory processing or snapshot derivation rewrote preset bytes");
            ++factoryCount;
        }
        require(factoryCount==219,"Factory integration coverage changed from the supplied219 presets");
        require(factorySnapshotTransitions==436,"Fixed-route factory snapshots did not cover all218 transitions in both routes");
#if defined(__APPLE__) && defined(__aarch64__)
        require(factoryRoomPresets==1&&roomLiveUpdates==8,
                "Factory Room and its live edits must run on both fixed routes");
#endif
        require(std::all_of(factoryActiveAmpCounts.begin(),factoryActiveAmpCounts.end(),[](unsigned n){return n>0;}),
            "Factory corpus did not reach all three active amps");
        require(factoryPeak>0.f&&transitionPeak>0.f,"Factory streams returned only silence");
        require(transitionPeak<=1.f,"Factory preset changes exceeded device full scale");

        // MIDI capture does not require audio hardware and retains channel/data.
        std::cerr << "Checking MIDI intake and session restore." << std::endl;
        MidiCapture midi;
        for (int channel = 1; channel <= 16; ++channel)
            midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::controllerEvent (channel, 74, channel * 7));
        auto received = midi.drain();
        require (received.size() == 16, "MIDI channel events lost");
        for (std::size_t i = 0; i < received.size(); ++i)
            require (received[i].channel == static_cast<int> (i) + 1 && received[i].data1 == 74
                         && received[i].data2 == static_cast<int> (i + 1) * 7, "MIDI channel/data changed");
        midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::noteOn (3, 60, static_cast<juce::uint8> (100)));
        midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::noteOff (3, 60));
        midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::programChange (6, 42));
        received = midi.drain();
        require (received.size() == 3 && received[0].kind == MidiEvent::Kind::noteOn
                     && received[1].kind == MidiEvent::Kind::noteOff && received[2].kind == MidiEvent::Kind::program
                     && received[2].data1 == 42, "MIDI note/program classification mismatch");
        midi.handleIncomingMidiMessage(nullptr,juce::MidiMessage::noteOn(16,61,static_cast<juce::uint8>(0)));
        midi.handleIncomingMidiMessage(nullptr,juce::MidiMessage::programChange(16,127));
        received=midi.drain();
        require(received.size()==2&&received[0].byteCount==3&&received[0].bytes[0]==0x9f
            &&received[0].bytes[1]==61&&received[0].bytes[2]==0,
            "MIDI capture lost raw NoteOn-zero status needed by the original routing rules");
        require(received[1].byteCount==2&&received[1].bytes[0]==0xcf&&received[1].bytes[1]==127,
            "MIDI capture changed two-byte program status or its original numbering");
        for (int i = 0; i < 300; ++i)
            midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::controllerEvent (1, i % 128, i % 128));
        received = midi.drain();
        require (received.size() == 256 && midi.dropped.load() == 44, "MIDI queue bound accounting mismatch");
        midi.handleIncomingMidiMessage (nullptr, juce::MidiMessage::controllerEvent (16, 99, 64));
        received = midi.drain();
        require (received.size() == 1 && received[0].channel == 16 && received[0].data1 == 99, "MIDI queue did not recover after overflow");

        std::vector<MidiBinding> bindings { { "/parameters:inputGain", 16, 74 }, { "selectedAmp", 1, 9 } };
        auto bindingTree = bindingsToTree (bindings);
        auto decoded = bindingsFromTree (juce::ValueTree::fromXml (*bindingTree.createXml()));
        require (decoded.size() == 2 && decoded[0].target == bindings[0].target
                     && decoded[0].channel == 16 && decoded[1].controller == 9, "MIDI bindings not retained through session XML");
        juce::ValueTree invalid ("ccAbsolute");
        invalid.setProperty ("target", "/parameters:outputGain", nullptr);
        invalid.setProperty ("channel", 0, nullptr);
        invalid.setProperty ("controller", 128, nullptr);
        bindingTree.appendChild (invalid, nullptr);
        require (bindingsFromTree (bindingTree).size() == 2, "Invalid MIDI bindings accepted");

        auto* object = new juce::DynamicObject();
        object->setProperty ("passed", true);
        object->setProperty ("checks", checks);
        object->setProperty ("modulation_meter_offline_lifecycle_checks", static_cast<int>(modulationMeterLifecycleChecks));
        object->setProperty ("scope", "Native audio adapter and MIDI/session behavior with generated audio and MIDI input");
        object->setProperty ("audio_lengths", "1,17,31,32,33,64,127,128,511");
        object->setProperty ("audio_max_error", 0.0);
        object->setProperty ("native_stream_frames", static_cast<juce::int64>(nativeFrames));
        object->setProperty ("native_stream_latency_frames", 32);
        object->setProperty ("native_stream_bit_differences", 0);
        object->setProperty ("derived_input_routing_cases", inputRoutingCases);
        object->setProperty ("descriptor_targets_preserve_preset_bytes", true);
        object->setProperty ("stereo_dual_stock_cab_stale_false_bit_differences", 0);
        object->setProperty ("mono_doubler_stock_cab_stale_false_bit_differences", 0);
        object->setProperty ("muted_tuner_a4_hz", tuningReading.frequency);
        object->setProperty ("muted_tuner_output_peak", mutedTuner->outputPeak.load());
        object->setProperty ("metronome_step_lifecycle_invalidations", static_cast<int>(metronomeLifecycleInvalidations));
        object->setProperty ("raw_rejection_metronome_publication_checked", true);
        object->setProperty ("factory_presets_processed", static_cast<int>(factoryCount));
        object->setProperty ("factory_presets_supported", static_cast<int>(factoryCount));
        object->setProperty ("factory_room_presets_supported", static_cast<int>(factoryRoomPresets));
        object->setProperty ("factory_room_presets_rejected", 0);
        object->setProperty ("factory_frames_per_preset", 8192);
        object->setProperty ("factory_presets_with_missing_stages", static_cast<int>(factoryWithMissingStages));
        object->setProperty ("factory_output_peak", factoryPeak);
        object->setProperty ("factory_fixed_route_snapshot_transitions", static_cast<int>(factorySnapshotTransitions));
        object->setProperty ("factory_fixed_route_streams", 2);
        object->setProperty ("factory_fixed_route_initial_prepares", 2);
        object->setProperty ("factory_fixed_route_frames_per_preset", 8192);
        object->setProperty ("factory_fixed_route_output_peak", transitionPeak);
        object->setProperty ("device_monitor_peak_guard_passed", true);
        object->setProperty ("factory_fixed_route_room_live_updates", static_cast<int>(roomLiveUpdates));
        object->setProperty ("factory_fixed_route_room_refusals", 0);
        object->setProperty ("factory_fixed_route_explicit_load_recoveries", 0);
        object->setProperty ("factory_graph_rejections", 0);
        object->setProperty ("factory_nonfinite_samples", 0);
        object->setProperty ("factory_preset_bytes_preserved", true);
        juce::Array<juce::var> ampCounts,activeAmpCounts;
        for(unsigned i=0;i<3;++i){ampCounts.add(static_cast<int>(factoryAmpCounts[i]));activeAmpCounts.add(static_cast<int>(factoryActiveAmpCounts[i]));}
        object->setProperty ("factory_selected_amp_counts", ampCounts);
        object->setProperty ("factory_active_amp_counts", activeAmpCounts);
#if defined(__APPLE__) && defined(__aarch64__)
        object->setProperty ("preset_amp_profile", "macArm64");
#else
        object->setProperty ("preset_amp_profile", "windowsPe");
#endif
        object->setProperty ("reference_equivalence", "unverified");
        const auto json = juce::JSON::toString (juce::var (object), true);
        if (argc > 1)
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
            file.getParentDirectory().createDirectory();
            if (! file.replaceWithText (json)) throw std::runtime_error ("Cannot write runtime test report");
        }
        std::cout << json << std::endl;
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Runtime adapter test failed: " << error.what() << std::endl;
        return 1;
    }
}
