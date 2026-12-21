#include "NativeIRCache.h"
#include "../dsp/NativeAudioAdapter.hpp"
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace reloaded;
static void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static void writeWav(const juce::File& file,const std::vector<float>& left,float right,double rate){
    require(!file.exists(),"Fixture path already exists");
    std::unique_ptr<juce::OutputStream> stream=file.createOutputStream();
    require(stream!=nullptr,"Cannot create WAV fixture");
    juce::WavAudioFormat wav;
    const auto options=juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer=wav.createWriterFor(stream,options);require(writer!=nullptr,"Cannot write float WAV");
    juce::AudioBuffer<float> samples(2,static_cast<int>(left.size()));
    std::copy(left.begin(),left.end(),samples.getWritePointer(0));
    for(int i=0;i<samples.getNumSamples();++i)samples.setSample(1,i,right);
    require(writer->writeFromAudioSampleBuffer(samples,0,samples.getNumSamples()),"Cannot store WAV samples");
}

#if defined(__APPLE__) && defined(__aarch64__)
static void verifyCabinetImpulseUpdates(dsp::NativeSignalParameters parameters,
                                        const dsp::NativeCustomIR& unloaded,
                                        const dsp::NativeCustomIR& replacement) {
    parameters.ampEnabled=false;
    parameters.pedalsEnabled=false;
    parameters.cabinetEnabled=true;
    parameters.equalizer.bypassed=true;
    parameters.postEffectsEnabled=false;
    parameters.gateEnabled=false;
    parameters.doublerActive=false;
    parameters.transposeSemitones=0;
    parameters.cabinet.mic[0].active=true;
    parameters.cabinet.mic[1].active=false;
    parameters.cabinetRoom={};
    const auto bank=static_cast<unsigned>(parameters.cabinet.cabinet);
    require(bank==0&&parameters.cabinet.mic[0].microphone[bank]==dsp::cab::customMicrophone,
            "Expected the left custom IR in the first cabinet");

    using Response=std::array<std::array<float,1280>,2>;
    const auto requireSameResponse=[](const Response& a,const Response& b,const char* error) {
        for(unsigned channel=0;channel<a.size();++channel)
            for(unsigned i=0;i<a[channel].size();++i)
                if(std::memcmp(&a[channel][i],&b[channel][i],sizeof(float))!=0) {
                    std::cerr<<error<<" at frame "<<i<<", channel "<<channel<<": "
                             <<std::hexfloat<<a[channel][i]<<" vs "<<b[channel][i]<<'\n';
                    throw std::runtime_error(error);
                }
    };
    const auto measure=[](dsp::NativeAudioAdapter& adapter) {
        std::array<float,4096> silence{},left{},right{};
        adapter.processStereo(silence.data(),silence.data(),left.data(),right.data(),silence.size());
        std::array<float,1280> input{};
        input[0]=.1f;
        Response result{};
        adapter.processStereo(input.data(),input.data(),result[0].data(),result[1].data(),input.size());
        require(adapter.supported()&&adapter.nonFiniteSamples()==0,"The native adapter rejected a cabinet update");
        return result;
    };
    const auto hasSignal=[](const Response& response) {
        for(const auto& channel:response)
            for(const float sample:channel)if(sample!=0.f)return true;
        return false;
    };
    auto fresh=std::make_unique<dsp::NativeAudioAdapter>();
    auto replacementParameters=parameters;
    replacementParameters.customImpulses[0]=replacement;
    require(fresh->prepare(48000.f,replacementParameters),"Could not prepare the reference adapter with the replacement WAV");
    auto running=std::make_unique<dsp::NativeAudioAdapter>();
    require(running->prepare(48000.f,parameters),"Could not start the native custom IR route");
    const auto first=measure(*running);
    require(hasSignal(first),"The first prepared WAV produced no cabinet output");
    measure(*fresh);

    parameters.customImpulses[0]=unloaded;
    running->setParameters(parameters);
    require(!hasSignal(measure(*running)),"An unloaded WAV left the old response in the cabinet");
    measure(*fresh);

    parameters.customImpulses[0]=replacement;
    running->setParameters(parameters);
    const auto updated=measure(*running);
    require(hasSignal(updated)&&std::memcmp(&first,&updated,sizeof(updated))!=0,
            "A replacement WAV did not change the response");
    const auto freshResponse=measure(*fresh);
    requireSameResponse(freshResponse,updated,"The replacement WAV has a different response after a warm switch");

    parameters.cabinet.mic[0].microphone[bank]=0;
    running->setParameters(parameters);
    const auto stock=measure(*running);
    require(hasSignal(stock)&&std::memcmp(&stock,&updated,sizeof(stock))!=0,
            "Switching back to a factory microphone retained the custom response");
    measure(*fresh);
    parameters.cabinet.mic[0].microphone[bank]=dsp::cab::customMicrophone;
    running->setParameters(parameters);
    const auto returned=measure(*running);
    requireSameResponse(returned,measure(*fresh),"Returning to the custom microphone did not restore its response");
}
#endif

int main(int argc,char** argv){try{
    require(argc==3,"Expected resource directory and evidence directory");
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root(juce::String::fromUTF8(argv[1]));
    const auto parent=juce::File(juce::String::fromUTF8(argv[2]));
    require(parent.createDirectory().wasOk(),"Cannot create evidence directory");
    // Each run keeps its own generated inputs and never removes older evidence.
    const auto directory=parent.getNonexistentChildFile("run",{},false);
    require(directory.createDirectory().wasOk(),"Cannot create unique fixture directory");
    std::vector<float> first(48017);
    for(unsigned i=0;i<first.size();++i)first[i]=std::sin(float(i)*.071f)*std::exp(-float(i)*.001f)*.3f;
    const auto file=directory.getChildFile("first-channel-44100.wav");writeWav(file,first,99.f,44100);
    const auto loaded=app::loadNativeIR(file.getFullPathName());
    require(loaded.payload.available&&loaded.error.isEmpty(),"Valid IR was rejected");
    require(loaded.preparation.usedInputFrames==48000&&loaded.preparation.fileSampleRate==44100,
            "IR decoder changed first48000-frame/file-rate contract");
    std::array<float,1024> expected;
    require(dsp::cab::prepareCustomImpulse48k(first.data(),48000,44100,expected,nullptr,
                                            app::nativeIRPreparationProfile),"Pure preparation failed");
    require(std::memcmp(expected.data(),loaded.payload.forward.data(),sizeof(expected))==0,
            "WAV adapter changed first-channel samples or used second channel");
    const auto shortFile=directory.getChildFile("short-48000.wav");
    const std::vector<float> shortInput{.8f,.1f,-.05f,.02f,.001f,0.f,0.f,0.f};
    writeWav(shortFile,shortInput,-99.f,48000);
    const auto shortLoaded=app::loadNativeIR(shortFile.getFullPathName());
    require(shortLoaded.payload.available,"Short valid WAV was rejected");
    auto poisoned=shortInput;poisoned[2]=std::numeric_limits<float>::quiet_NaN();
    const auto poisonFile=directory.getChildFile("nonfinite.wav");writeWav(poisonFile,poisoned,0.f,48000);
    require(!app::loadNativeIR(poisonFile.getFullPathName()).payload.available,"Nonfinite IR accepted");
    require(!app::loadNativeIR("C:\\old-windows-path\\cab.wav").payload.available,"Relative Windows path was reinterpreted as Mac path");
    require(!app::loadNativeIR(directory.getChildFile("missing.wav").getFullPathName()).payload.available,"Missing IR accepted");
    const auto wrongType=directory.getChildFile("not-wav.aiff");
    require(!app::loadNativeIR(wrongType.getFullPathName()).payload.available,"Unsupported extension accepted");

    contracts::ParameterCatalog catalog;contracts::PresetDocument preset;
    require(catalog.load(root.getChildFile("models")).wasOk()
            &&preset.createDefaults(catalog).wasOk(),"Cannot construct IR preset");
    require(preset.setValue("selectedCab",0).wasOk()&&preset.setValue("ampCabLinkedState",true).wasOk()
            &&preset.setValue("/parameters/cabParameters:leftCab0MicType",10).wasOk(),"Cannot select independent CustomIR cabinet");
    const auto property=app::nativeIRFileProperty(0);
    require(preset.setValue(property,file.getFullPathName()).wasOk(),"Cannot set IR filename");
    app::NativeIRCache sync;sync.loadSynchronously(preset);
    auto p=app::nativeParametersFromPreset(preset);sync.populate(p);
    require(p.customImpulses[0].payload.available&&(p.missingActiveStages&app::missingCab)==0,
            "Prepared custom response was still reported unavailable");
    require(std::memcmp(p.customImpulses[0].payload.forward.data(),expected.data(),sizeof(expected))==0,
            "Synchronous cache changed prepared IR");
#if defined(__APPLE__) && defined(__aarch64__)
    const auto initialCustomParameters=p;
#endif

    app::NativeIRCache async;int notifications=0;bool onMessageThread=true;
    const auto completed=[&]{++notifications;onMessageThread=juce::MessageManager::getInstance()->isThisTheMessageThread()&&onMessageThread;};
    async.refreshAsync(preset,completed);
    preset.setValue(property,juce::String());async.refreshAsync(preset,completed);
    preset.setValue(property,shortFile.getFullPathName());async.refreshAsync(preset,completed);
    const auto deadline=juce::Time::getMillisecondCounterHiRes()+10000.;
    while(notifications==0&&juce::Time::getMillisecondCounterHiRes()<deadline)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    require(notifications==1&&onMessageThread,"IR completion lost/stale or called outside message thread");
    p=app::nativeParametersFromPreset(preset);async.populate(p);
    require(p.customImpulses[0].payload.available&&std::memcmp(p.customImpulses[0].payload.forward.data(),
            shortLoaded.payload.forward.data(),sizeof(expected))==0,"Old preset job replaced newest IR");
#if defined(__APPLE__) && defined(__aarch64__)
    const auto replacement=p.customImpulses[0];
#endif
    const auto previousRevision=p.customImpulses[0].revision;
    preset.setValue(property,juce::String());async.refreshAsync(preset,completed);
    p=app::nativeParametersFromPreset(preset);async.populate(p);
    require(!p.customImpulses[0].payload.available&&p.customImpulses[0].revision>previousRevision
            &&(p.missingActiveStages&app::missingCab)!=0,"Clearing a filename retained the old response");
#if defined(__APPLE__) && defined(__aarch64__)
    verifyCabinetImpulseUpdates(initialCustomParameters,p.customImpulses[0],replacement);
#endif
    const auto waitForReload = [&] (int count)
    {
        const auto limit = juce::Time::getMillisecondCounterHiRes() + 10000.0;
        while (notifications < count && juce::Time::getMillisecondCounterHiRes() < limit)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        require (notifications == count && onMessageThread, "Custom IR reselection did not complete once on the message thread");
    };

    const auto samePath = directory.getChildFile ("same-path.wav");
    require (shortFile.copyFileTo (samePath) && preset.setValue (property, samePath.getFullPathName()).wasOk(),
             "Could not select the initial WAV at the reused path");
    async.refreshAsync (preset, completed);
    waitForReload (2);
    async.populate (p);
    const auto cached = p.customImpulses[0];
    require (cached.payload.available, "The initial WAV was not prepared");

    const auto replacementFile = directory.getChildFile ("same-size-replacement.wav");
    auto newInput = shortInput;
    newInput[0] = 0.25f;
    newInput[3] = -0.125f;
    writeWav (replacementFile, newInput, -99.0f, 48000.0);
    juce::MemoryBlock replacementBytes;
    const auto previousSize = samePath.getSize();
    const auto modificationTime = samePath.getLastModificationTime();
    require (replacementFile.loadFileAsData (replacementBytes)
             && samePath.replaceWithData (replacementBytes.getData(), replacementBytes.getSize())
             && samePath.setLastModificationTime (modificationTime)
             && samePath.getSize() == previousSize
             && samePath.getLastModificationTime() == modificationTime,
             "The replacement fixture changed the path signature");

    async.refreshAsync (preset, completed);
    async.populate (p);
    require (p.customImpulses[0].revision == cached.revision, "The unchanged signature did not retain the cached WAV");

    async.invalidateFile (property);
    async.refreshAsync (preset, completed);
    waitForReload (3);
    async.populate (p);
    const auto expectedReload = app::loadNativeIR (replacementFile.getFullPathName());
    const auto& reloaded = p.customImpulses[0];
    require (expectedReload.payload.available && reloaded.payload.available && reloaded.revision > cached.revision
             && std::memcmp (reloaded.payload.forward.data(), cached.payload.forward.data(), sizeof (expected)) != 0
             && std::memcmp (reloaded.payload.forward.data(), expectedReload.payload.forward.data(), sizeof (expected)) == 0,
             "Explicit reselection did not use the replacement WAV bytes");

    int afterDestruction=0;
    {app::NativeIRCache closing;preset.setValue(property,file.getFullPathName());closing.refreshAsync(preset,[&]{++afterDestruction;});}
    juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    require(afterDestruction==0,"Destroyed IR cache delivered a callback");
    auto* report=new juce::DynamicObject();report->setProperty("passed",true);
    report->setProperty("input_frames_used",48000);report->setProperty("decoded_first_channel_bit_differences",0);
    report->setProperty("async_stale_jobs_discarded",true);report->setProperty("audio_devices_opened",false);
    report->setProperty ("reselected_same_signature_reloaded", true);
#if defined(__APPLE__) && defined(__aarch64__)
    report->setProperty("warm_cabinet_ir_updates",true);
#endif
    report->setProperty("evidence_directory",directory.getFullPathName());
    require(parent.getChildFile("ir-cache-tests.json").replaceWithText(juce::JSON::toString(juce::var(report),true)),"Cannot write IR report");
    std::cout<<"Native IR file adapter/cache passed; no audio device opened.\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
