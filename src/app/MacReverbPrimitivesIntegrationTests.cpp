#include "MacReverbTestSupport.hpp"
#include "amps/mac/MacMonoGainOwnedA64.hpp"
#include <algorithm>

namespace {
using namespace reverb_test;
void metadataAndOwnerEpoch(){
    check(d::NativeSignalParameters{}.reverbProcessingProfile==Profile::windowsPe,"default Native Reverb profile");
    l::ReverbProcessingContext context;
    check(l::reverbProcessingSupported(context),"default PE metadata");
    check(l::prepareReverbProcessing(Profile::windowsPe,44100.f,context),"PE metadata acquired a rate restriction");
    check(!l::prepareReverbProcessing(Profile::experimentalMacPrimitives,44100.f,context)&&context.requiresPrepare,"Mac invalid rate accepted");
    check(!l::prepareReverbProcessing(static_cast<Profile>(240),48000.f,context)&&context.requiresPrepare,"unknown profile fallback");
    {FpScope unsupported(std::uint64_t{1}<<22);check(!l::prepareReverbProcessing(Profile::experimentalMacPrimitives,48000.f,context),"unsupported inherited FP accepted");}
    prepare(context);check(!l::requestReverbProcessingProfile(Profile::windowsPe,context)&&context.requiresPrepare,"snapshot profile switch accepted");
    check(!l::requestReverbProcessingProfile(Profile::experimentalMacPrimitives,context),"snapshot restored rejected epoch");
    auto owner=std::make_unique<l::RecoveredReverb>();
    const auto before=image(owner->state());
    check(!owner->prepare(44100.f,settings(),Profile::experimentalMacPrimitives),"owner invalid Mac rate");
    check(owner->processingRequiresExplicitPrepare()&&image(owner->state())==before,"invalid-rate prepare changed numerical state");
    check(owner->prepare(48000.f,settings(),Profile::experimentalMacPrimitives),"explicit owner Mac prepare");
    auto& state=Access::frame(*owner);auto& field=at<t::TapeStereoBand>(state,0x228).filters[1].coefficients[2];const float saved=field;field=value(0x7fc04444);
    auto a=audio();check(!call([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"right Tone leaf refusal swallowed");
    check(owner->processingRequiresExplicitPrepare(),"owner leaf failure not latched");
    field=saved;const auto repaired=image(owner->state());const auto stopped=image(a);
    check(!owner->setSettings(settings())&&!owner->resetForSettings(settings()),"setter/reset cleared rejected owner epoch");owner->reset();
    check(!call([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"repaired field cleared owner epoch");
    check(image(owner->state())==repaired&&image(a)==stopped,"rejected owner advanced after repair");canaries(a);
    check(owner->prepare(48000.f,settings(),Profile::experimentalMacPrimitives),"owner explicit prepare did not recover");a=audio();
    check(call([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"recovered owner rejected");
}
void sameNormalized(const l::RecoveredReverb& a,const l::RecoveredReverb& b,l::ReverbObject& scratch){
    // Canonicalize only the existing OWN embedded-ring bindings, at the same
    // scratch address. No foreign pointer or native layout is interpreted.
    scratch=a.state();l::bindReverbProcessingStorage(*reinterpret_cast<l::ReverbProcessingState*>(scratch.bytes.data()+0x1c0));const auto first=scratch.bytes;
    scratch=b.state();l::bindReverbProcessingStorage(*reinterpret_cast<l::ReverbProcessingState*>(scratch.bytes.data()+0x1c0));
    check(first==scratch.bytes,"PE owner numerical/control state changed");
}
void legacyPEAndMacSmoke(){
    auto owner=std::make_unique<l::RecoveredReverb>();auto reference=std::make_unique<l::RecoveredReverb>();auto scratch=std::make_unique<l::ReverbObject>();
    for(unsigned mode:{0u,1u}){
        auto s=settings(mode);check(owner->prepare(48000.f,s)&&reference->prepare(48000.f,s),"PE legacy prepare");
        for(unsigned block=0;block<12;++block){
            if(block==4){s.mix=.25f;s.active=false;check(owner->setSettings(s)&&reference->setSettings(s),"PE settings");}
            auto a=audio(block);auto expected=a;
            call([&]{(void)l::advanceRecoveredReverbControls(Access::object(*reference));l::processRecoveredReverbBlock32(expected.left.data(),expected.right.data(),Access::frame(*reference));return true;});
            check(call([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"PE checked processing rejected");
            check(image(a.left)==image(expected.left)&&image(a.right)==image(expected.right),"PE differs from unchanged three-argument/control composition");sameNormalized(*owner,*reference,*scratch);canaries(a);
        }
        check(owner->processingProfile()==Profile::windowsPe&&!owner->processingRequiresExplicitPrepare(),"legacy owner selected Mac");
        check(owner->prepare(48000.f,settings(mode),Profile::experimentalMacPrimitives),"Mac owner prepare");
        for(unsigned block=0;block<8;++block){auto a=audio(block);check(call([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"real-leaf Mac prepared smoke");for(unsigned i=0;i<32;++i)check(std::isfinite(a.left[i])&&std::isfinite(a.right[i]),"Mac smoke nonfinite");canaries(a);}
    }
}
void plateDecayAtFactoryPreset() {
    auto owner=std::make_unique<l::RecoveredReverb>();
    auto controls=settings(0);
    controls.decaySeconds=1.12551f;
    check(owner->prepare(48000.f,controls,Profile::experimentalMacPrimitives),"Mac Plate decay prepare");
    const auto& plate=at<l::LateNetworkAState>(Access::frame(*owner),0xad0);
    check(word(plate.feedback)==0x3dc7ae15u,"Mac Plate factory decay lost the measured feedback value");
}
void plateModeSwitchRetainsPreparedFilters(bool interruptFade){
    auto owner=std::make_unique<l::RecoveredReverb>();
    auto controls=settings(0);
    check(owner->prepare(48000.f,controls,Profile::experimentalMacPrimitives),"Mac Plate prepare");
    auto& frame=Access::frame(*owner);
    auto& plate=at<l::LateNetworkAState>(frame,0xad0);
    auto* selection=frame.bytes.data()+0x450;
    const auto& currentMode=at<std::int32_t>(selection,0x611fc);
    const auto& desiredMode=at<std::int32_t>(selection,0x611f8);
    unsigned block=0;
    auto process=[&]{
        auto samples=audio(block++);
        check(call([&]{return owner->processBlock32Checked(samples.left.data(),samples.right.data());}),
              "Mac Plate/Hall process failed");
        canaries(samples);
    };

    for(unsigned step=0;step<512;++step)process();
    const auto initialFilters=plate.filters;
    check(currentMode==0&&std::any_of(plate.filters.begin(),plate.filters.end(),[](const auto& filter){
        return filter.history[0]!=0.f||filter.history[1]!=0.f;
    }),"Mac Plate warmup did not exercise the feedback filters");
    const auto checkPreparedFilters=[&]{
        for(unsigned index=0;index<plate.filters.size();++index){
            const auto& current=plate.filters[index];
            const auto& initial=initialFilters[index];
            check(image(current.coefficients)==image(initial.coefficients),
                  "Mac Plate mode switch replaced the prepared filter coefficients");
            check(current.sampleRate==initial.sampleRate&&current.frequency==initial.frequency
                  &&current.q==initial.q&&current.gain==initial.gain&&current.type==initial.type
                  &&current.scale==initial.scale,"Mac Plate mode switch changed the filter parameters");
        }
    };

    controls.mode=1;
    check(owner->setSettings(controls),"request Mac Hall");
    process();
    if(interruptFade){
        check(currentMode==0&&desiredMode==1,"Plate fade was not pending before the reverse request");
        controls.mode=0;
        check(owner->setSettings(controls),"reverse pending Mac Hall request");
        process();
        check(desiredMode==0,"Mac Plate reverse request was not applied");
    }else{
        for(unsigned step=0;step<512&&currentMode!=1;++step)process();
        check(currentMode==1,"Mac Plate did not switch to Hall");
    }
    checkPreparedFilters();
    for(const auto& filter:plate.filters)
        check(filter.history==std::array<float,4>{},"Mac Plate retained history while inactive");
    for(const auto& ring:plate.rings)
        check(ring.writeIndex==0&&std::all_of(ring.samples,ring.samples+ring.size,[](float value){return value==0.f;}),
              "Mac Plate retained ring samples while inactive");

    if(!interruptFade){
        for(unsigned step=0;step<16;++step)process();
        controls.mode=0;
        check(owner->setSettings(controls),"return to Mac Plate");
    }
    for(unsigned step=0;step<512&&currentMode!=0;++step)process();
    check(currentMode==0,"Mac Hall did not return to Plate");
    for(unsigned step=0;step<512;++step)process();
    checkPreparedFilters();
    check(std::any_of(plate.filters.begin(),plate.filters.end(),[](const auto& filter){
        return filter.history[0]!=0.f||filter.history[1]!=0.f;
    }),"Mac Plate's feedback filters did not resume after the mode switch");
}
void actualOriginalDryGraph(){
    auto owner=std::make_unique<l::RecoveredReverb>();check(owner->prepare(48000.f,settings(),Profile::experimentalMacPrimitives),"real graph owner prepare");auto& state=Access::frame(*owner);
    auto ff=filters(state);for(auto& f:ff){*f.coefficients={{1.f,0.f,0.f,0.f,0.f}};f.history->fill(0.f);*f.scale=1.f;}
    auto gg=gains(state);for(auto& g:gg){*g.current=*g.target=0.f;*g.remaining=0.f;}
    for(unsigned id:{0u,3u,4u})*gg[id].current=*gg[id].target=1.f;
    *gg[5].current=.625f;*gg[5].target=value(0x3f2001e8u);*gg[5].remaining=960.f;
    auto* q=state.bytes.data()+0x450;at<std::int32_t>(q,0x611fc)=at<std::int32_t>(q,0x611f8)=2;at<std::uint8_t>(q,0x61200)=0;
    at<std::uint32_t>(state,0x92448)=0;at<std::uint32_t>(state,0x9244c)=125;
    auto a=audio();a.left.fill(1.f);a.right.fill(2.f);auto expected=a;auto legacy=a;
    d::GainState lstate{*gg[5].current,*gg[5].target,*gg[5].remaining},rstate=lstate,old=lstate;
    ownedMacMonoGain::process(expected.left.data(),&lstate.current);ownedMacMonoGain::process(expected.right.data(),&rstate.current);
    Block values;d::renderGainBlock32(values.data(),old);for(unsigned i=0;i<32;++i){legacy.left[i]=values[i];legacy.right[i]=2.f*values[i];}
    check(image(expected.left)!=image(legacy.left),"analytic real graph fixture lost PE discriminator");
    l::ReverbProcessingContext context;prepare(context);
    check(call([&]{return l::processRecoveredReverbBlock32(a.left.data(),a.right.data(),state,context);}),"real graph dispatcher rejected supplied OWN skip fixture");
    check(image(a.left)==image(expected.left)&&image(a.right)==image(expected.right),"real production leaf original-dry graph differs from OWN A64");
    check(word(*gg[5].current)==word(lstate.current)&&word(*gg[5].remaining)==word(lstate.remainingSamples)&&word(*gg[5].target)==0x3f2001e8u,"real graph common state publication");canaries(a);
}
void nativeAndAdapterEpoch(){
    auto p=parameters();auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000.f,p);auto a=audio();
    check(path->reverbProcessingProfileSupported()&&call([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"Native initial Mac Reverb");
    auto& owner=Native::owner(*path);auto& field=at<t::TapeStereoBand>(Access::frame(owner),0x40).filters[0].coefficients[2];const float saved=field;field=value(0x7fc05555);
    check(!call([&]{return path->processStereoBlock32(a.left.data(),a.right.data());})&&path->reverbRequiresExplicitPrepare(),"Native swallowed Reverb false");
    field=saved;const auto repaired=image(owner.state());path->setParameters(p);path->recoverFromNonFinite();
    check(path->reverbRequiresExplicitPrepare()&&image(owner.state())==repaired,"Native snapshot/NaN recovery healed Reverb");
    path->prepare(48000.f,p);check(!path->reverbRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"Native explicit prepare did not recover");
    auto changed=p;changed.reverbProcessingProfile=Profile::windowsPe;const auto ready=image(owner.state());path->setParameters(changed);path->setParameters(p);
    check(path->reverbRequiresExplicitPrepare()&&image(owner.state())==ready,"profile swap silently prepared Reverb");
    for(bool tapeFailure:{false,true}){
        auto adapter=std::make_unique<d::NativeAudioAdapter>();auto params=parameters();
        if(tapeFailure){params.reverbProcessingProfile=Profile::windowsPe;params.tapeProcessingProfile=t::TapeProcessingProfile::experimentalMacPrimitives;}
        check(adapter->prepare(48000.f,params),"Adapter prepared capability");Native::quantum(*adapter);check(!Native::rejected(*adapter),"Adapter initial quantum");auto& native=Native::path(*adapter);
        float* poison=nullptr;
        if(tapeFailure)poison=&t::MacTapeIntegrationTestAccess::delay(Native::tape(native)).inputFilters.bands[1].filter.coefficients[2];
        else poison=&at<t::TapeStereoBand>(Access::frame(Native::owner(native)),0x228).filters[1].coefficients[2];
        const float old=*poison;*poison=value(0x7fc06666);
        const auto from0=image(Native::from(*adapter,0)),from1=image(Native::from(*adapter,1));const auto queue=image(Native::queue(*adapter));const auto queued=Native::queued(*adapter),read=Native::read(*adapter),write=Native::write(*adapter);
        call([&]{Native::quantum(*adapter);return true;});
        check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1,"Adapter lost checked rejection");
        check(image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&image(Native::queue(*adapter))==queue&&Native::queued(*adapter)==queued&&Native::read(*adapter)==read&&Native::write(*adapter)==write,"rejected quantum advanced From48k/FIFO");
        *poison=old;const auto reverbBefore=image(Native::owner(native).state());
        const auto tapeBefore=image(Native::tape(native).state());
        auto ordinary=params;ordinary.inputDecibels=1.f;adapter->setParameters(ordinary);
        check(Native::pending(*adapter)&&Native::rejected(*adapter),"ordinary snapshot healed rejected epoch");
        check((tapeFailure?native.tapeRequiresExplicitPrepare():native.reverbRequiresExplicitPrepare())&&image(Native::owner(native).state())==reverbBefore&&image(Native::tape(native).state())==tapeBefore,"ordinary snapshot changed rejected state");
        float ol=1.f,orr=1.f;adapter->processStereoSample(0.f,0.f,ol,orr);
        check(ol==0.f&&orr==0.f&&Native::queued(*adapter)==queued&&Native::pending(*adapter),"rejected Adapter consumed FIFO or pending snapshot");
        check(image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&image(Native::queue(*adapter))==queue,"ordinary rejected snapshot advanced From48k/FIFO");
        // V26 already declares an Adapter resampling-policy change as a
        // prepare boundary. Preserve that host policy for Tape and Reverb.
        auto next=params;next.resamplingProfile=d::NativeResamplingProfile::macArm64;adapter->setParameters(next);
        check(adapter->supported()&&!Native::rejected(*adapter)&&!Native::pending(*adapter)&&!native.tapeRequiresExplicitPrepare()&&!native.reverbRequiresExplicitPrepare(),"declared resampling prepare did not recover");
        check(native.parameters().resamplingProfile==d::NativeResamplingProfile::macArm64,"declared resampling prepare did not commit policy");
        Native::quantum(*adapter);check(!Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==0,"declared resampling prepare rejected next quantum");
        check(adapter->prepare(48000.f,next),"Adapter explicit prepare recovery");Native::quantum(*adapter);check(!Native::rejected(*adapter),"Adapter explicit prepare left rejection");
    }
}
}
int main(){
    try{
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){
            reverb_test::FpScope scope(mode);
            metadataAndOwnerEpoch();
            legacyPEAndMacSmoke();
            plateDecayAtFactoryPreset();
            plateModeSwitchRetainsPreparedFilters(false);
            plateModeSwitchRetainsPreparedFilters(true);
            actualOriginalDryGraph();
            nativeAndAdapterEpoch();
        }
        std::printf("%u real-leaf Reverb profile/PE/graph/lifecycle checks; strict OWN A64 dry witness; no Original/PCM\n",
                    reverb_test::checks);
        return 0;
    }catch(const std::exception& e){
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
