#include "NativeAudioAdapter.hpp"
#include "NativeMacFpScope.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "amps/mac/RecoveredMacResampling.hpp"
#endif
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <new>
#include <memory>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <malloc.h>
#endif

using namespace reloaded::dsp;
namespace {
unsigned checks=0;
bool countMemory=false;
std::size_t allocations=0,deallocations=0;
unsigned finiteRejectionCases=0,twoOutputRejectionCases=0,profilePrepareRecoveryCases=0;
void* allocate(std::size_t n,std::size_t alignment=0) {
    if (countMemory) ++allocations;
    const auto size = n != 0 ? n : 1;
    void* p = nullptr;
    if (alignment != 0) {
#if defined(_WIN32)
        p = _aligned_malloc(size, alignment);
#else
        if (posix_memalign(&p, alignment, size) != 0) p = nullptr;
#endif
    } else {
        p = std::malloc(size);
    }
    if (!p) throw std::bad_alloc();
    return p;
}
void release(void* p) noexcept {
    if (countMemory && p) ++deallocations;
    std::free(p);
}
void releaseAligned(void* p) noexcept {
#if defined(_WIN32)
    if (countMemory && p) ++deallocations;
    _aligned_free(p);
#else
    release(p);
#endif
}
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
// Batch scheduling is independent of the host FIFO. Bound each optional Mac
// kernel call to its reviewed count domain while preserving phase/history.
std::size_t batchResample(const float* input,std::size_t count,float* output,
                          amps::ResamplingState& state,NativeResamplingProfile profile){
    std::size_t written=0;
    for(std::size_t offset=0;offset<count;) {
        const auto n=std::min<std::size_t>(1024,count-offset);
#if defined(__APPLE__) && defined(__aarch64__)
        if(profile==NativeResamplingProfile::macArm64) {
            const NativeMacFpScope fp;
            written+=amps::mac::processMacResampling(input+offset,n,output+written,state);
        } else
#endif
            written+=amps::processAmpResampling(input+offset,n,output+written,state);
        offset+=n;
    }
    return written;
}
void finiteGraphRejectionBoundary(NativeResamplingProfile profile,unsigned rate) {
    constexpr std::size_t warmFrames=4096;
    constexpr std::size_t parts[]{1,2,7,31,32,33,63,127,256};
    NativeSignalParameters good;
    good.resamplingProfile=profile;
    good.ampEnabled=false;good.cabinetEnabled=false;good.pedalsEnabled=false;
    good.gateEnabled=false;good.tuner.enabled=0.f;
    auto rejecting=std::make_unique<NativeAudioAdapter>();
    auto reference=std::make_unique<NativeAudioAdapter>();
    std::array<float,257> actualL{},actualR{},expectedL{},expectedR{};
    std::array<float,2> warmActual{},warmExpected{};
    countMemory=true;
    require(rejecting->prepare(float(rate),good)&&reference->prepare(float(rate),good),
            "Finite-rejection fixture rejected a supported rate/profile");
    bool warmEqual=true;
    for(std::size_t i=0;i<warmFrames;++i) {
        rejecting->processStereoSample(.125f,-.0625f,warmActual[0],warmActual[1]);
        reference->processStereoSample(.125f,-.0625f,warmExpected[0],warmExpected[1]);
        warmEqual=warmEqual&&std::memcmp(warmActual.data(),warmExpected.data(),sizeof(warmActual))==0;
    }
    require(warmEqual&&warmActual[0]!=0.f&&warmActual[1]!=0.f,
            "Finite-rejection fixture did not establish matching nonzero output");
    require(rejecting->supported()&&rejecting->graphRejectedBlocks()==0&&rejecting->nonFiniteSamples()==0,
            "Valid warm stream unexpectedly rejected a block");

    // Predict the NEXT graph boundary from the recovered rate ratio, without
    // inspecting the adapter's private phase, FIFO, or internal block count.
    const std::uint64_t innerAtEvent=std::uint64_t(warmFrames)*48000u/rate;
    const auto nextBlockEnd=(innerAtEvent/32u+1u)*32u;
    const auto failureHostFrame=(nextBlockEnd*rate+47999u)/48000u;
    const auto failureOffset=std::size_t(failureHostFrame-warmFrames-1u);
    const auto priorHostFrames=failureHostFrame-1u;
    const auto priorInnerFrames=priorHostFrames*48000u/rate;
    const auto completePriorInner=priorInnerFrames/32u*32u;
    // There is still OLD queued output before the failed quantum. A valid
    // twin also demonstrates its value is nonzero at this exact host frame.
    require(rejecting->preloadFrames()+completePriorInner*rate/48000u>priorHostFrames,
            "Finite-rejection fixture has no stale FIFO frame to protect");
    const auto generatedAtFailure=failureHostFrame*48000u/rate-priorInnerFrames;
    const bool failsBeforeSecondOutput=generatedAtFailure==2u&&priorInnerFrames%32u==31u;
    if(rate==32000)require(failsBeforeSecondOutput,
            "32k fixture no longer rejects the first of two To48k outputs");
    require(failureOffset+33u<=actualL.size(),"Finite-rejection observation window is too short");
    const auto window=failureOffset+33u;
    actualL.fill(.125f);actualR.fill(-.0625f);expectedL=actualL;expectedR=actualR;
    auto bad=good;bad.ampEnabled=true;bad.selectedAmp=99;
    rejecting->setParameters(bad);
    reference->processStereo(expectedL.data(),expectedR.data(),expectedL.data(),expectedR.data(),window);
    rejecting->processStereo(actualL.data(),actualR.data(),actualL.data(),actualR.data(),window);
    require(std::memcmp(actualL.data(),expectedL.data(),failureOffset*sizeof(float))==0
        &&std::memcmp(actualR.data(),expectedR.data(),failureOffset*sizeof(float))==0,
            "Finite rejection changed host audio before the graph boundary");
    require(expectedL[failureOffset]!=0.f&&expectedR[failureOffset]!=0.f,
            "Valid twin did not witness nonzero queued audio at the rejection frame");
    require(std::all_of(actualL.begin()+failureOffset,actualL.begin()+window,[](float v){return v==0.f;})
        &&std::all_of(actualR.begin()+failureOffset,actualR.begin()+window,[](float v){return v==0.f;}),
            "Rejected graph leaked FIFO audio on its first host frame or later in the same call");
    require(!rejecting->supported()&&rejecting->graphRejectedBlocks()==1&&rejecting->nonFiniteSamples()==0,
            "Finite graph rejection did not latch separately from nonfinite recovery");

    std::array<unsigned char,sizeof(tuner::TunerSnapshot)> frozenTuner{};
    std::memcpy(frozenTuner.data(),&rejecting->tunerSnapshot(),frozenTuner.size());
    const auto frozenPublished=rejecting->tunerHasPublished();
    const auto frozenStep=rejecting->metronomeCurrentStep();
    // These ordinary snapshots would each re-prepare the graph if delivered.
    // Neither an EQ/Mod policy change nor transport activation clears a latch.
    auto changed=good;changed.metronome.active=true;changed.metronomeTransportPlaying=true;
    for(unsigned change=0;change<2;++change) {
        changed.sourceInitialModulation=change==0;
#if defined(__APPLE__) && defined(__aarch64__)
        changed.equalizerProfile=change==0?NativeEqProfile::macArm64:NativeEqProfile::windowsPe;
#endif
        rejecting->setParameters(changed);
        for(std::size_t offset=0,part=0;offset<1024;++part) {
            const auto n=std::min(parts[part%std::size(parts)],1024-offset);
            actualL.fill(.2f);actualR.fill(-.1f);
            rejecting->processStereo(actualL.data(),actualR.data(),actualL.data(),actualR.data(),n);
            require(std::all_of(actualL.begin(),actualL.begin()+n,[](float v){return v==0.f;})
                &&std::all_of(actualR.begin(),actualR.begin()+n,[](float v){return v==0.f;}),
                    "A valid parameter snapshot reactivated a rejected adapter");
            require(!rejecting->supported()&&rejecting->graphRejectedBlocks()==1&&rejecting->nonFiniteSamples()==0,
                    "Latched processing retried the graph or counted a finite rejection as NaN");
            offset+=n;
        }
    }
    require(std::memcmp(frozenTuner.data(),&rejecting->tunerSnapshot(),frozenTuner.size())==0
        &&frozenPublished==rejecting->tunerHasPublished()&&frozenStep==rejecting->metronomeCurrentStep(),
            "Latched processing advanced the graph or applied pending EQ/Mod/transport controls");

    require(rejecting->prepare(float(rate),good),"Explicit prepare rejected a supported rate after graph rejection");
    require(rejecting->graphRejectedBlocks()==0&&rejecting->nonFiniteSamples()==0,
            "Explicit prepare did not reset the separate rejection counter");
    float energy=0.f;
    for(std::size_t offset=0,part=0;offset<warmFrames;++part) {
        const auto n=std::min(parts[part%std::size(parts)],warmFrames-offset);
        actualL.fill(.125f);actualR.fill(-.0625f);
        rejecting->processStereo(actualL.data(),actualR.data(),actualL.data(),actualR.data(),n);
        for(std::size_t i=0;i<n;++i)energy+=std::abs(actualL[i])+std::abs(actualR[i]);
        offset+=n;
    }
    require(rejecting->supported()&&rejecting->graphRejectedBlocks()==0&&rejecting->nonFiniteSamples()==0&&energy>0.f,
            "Explicit prepare did not restore a finite nonzero stream");
#if defined(__APPLE__) && defined(__aarch64__)
    // A resampling-profile change already declares an adapter prepare boundary.
    // It may clear a latch; an ordinary snapshot above may not.
    rejecting->setParameters(bad);
    for(unsigned i=0;i<256&&rejecting->graphRejectedBlocks()==0;++i)
        rejecting->processStereoSample(.125f,-.0625f,warmActual[0],warmActual[1]);
    require(rejecting->graphRejectedBlocks()==1&&!rejecting->supported(),
            "Profile-prepare fixture failed to latch a second rejection");
    auto switched=good;
    switched.resamplingProfile=profile==NativeResamplingProfile::windowsPe
        ?NativeResamplingProfile::macArm64:NativeResamplingProfile::windowsPe;
    rejecting->setParameters(switched);
    require(rejecting->graphRejectedBlocks()==0,"Declared profile prepare did not clear graph rejection");
    energy=0.f;
    for(std::size_t i=0;i<warmFrames;++i) {
        rejecting->processStereoSample(.125f,-.0625f,warmActual[0],warmActual[1]);
        energy+=std::abs(warmActual[0])+std::abs(warmActual[1]);
    }
    require(rejecting->supported()&&rejecting->graphRejectedBlocks()==0&&rejecting->nonFiniteSamples()==0&&energy>0.f,
            "Declared profile prepare did not restore a valid stream");
    ++profilePrepareRecoveryCases;
#endif
    countMemory=false;
    require(allocations==0&&deallocations==0,"Finite-rejection boundary/recovery allocated or reclaimed memory");
    ++finiteRejectionCases;
    if(failsBeforeSecondOutput)++twoOutputRejectionCases;
}
void postEffectsSectionColdSilence() {
    NativeSignalParameters controls;
    controls.ampEnabled=false;controls.cabinetEnabled=false;controls.pedalsEnabled=false;
    controls.gateEnabled=false;controls.tuner.enabled=0.f;controls.equalizer.bypassed=true;
    controls.monoInput=true;controls.tapeDelay.active=false;controls.reverb.active=false;
    controls.postEffectsEnabled=false;
    auto sectionOff=std::make_unique<NativeAudioAdapter>();
    auto sectionOn=std::make_unique<NativeAudioAdapter>();
    auto queuedSectionOff=std::make_unique<NativeAudioAdapter>();
    require(sectionOff->prepare(48000.f,controls),"Disabled FX section prepare failed");
    controls.postEffectsEnabled=true;
    require(sectionOn->prepare(48000.f,controls),"Enabled FX section prepare failed");
    require(queuedSectionOff->prepare(48000.f,controls),"Queued FX section fixture prepare failed");
    controls.postEffectsEnabled=false;queuedSectionOff->setParameters(controls);
    bool offIsExactSilence=true,queuedOffIsExactSilence=true,onHasAutonomousSignal=false,finite=true;
    for(unsigned frame=0;frame<48000;++frame) {
        float offL=0.f,offR=0.f,onL=0.f,onR=0.f,queuedL=0.f,queuedR=0.f;
        sectionOff->processStereoSample(0.f,0.f,offL,offR);
        sectionOn->processStereoSample(0.f,0.f,onL,onR);
        queuedSectionOff->processStereoSample(0.f,0.f,queuedL,queuedR);
        std::uint32_t words[2];std::memcpy(words,&offL,4);std::memcpy(words+1,&offR,4);
        offIsExactSilence=offIsExactSilence&&words[0]==0&&words[1]==0;
        std::memcpy(words,&queuedL,4);std::memcpy(words+1,&queuedR,4);
        queuedOffIsExactSilence=queuedOffIsExactSilence&&words[0]==0&&words[1]==0;
        onHasAutonomousSignal=onHasAutonomousSignal||onL!=0.f||onR!=0.f;
        finite=finite&&std::isfinite(onL)&&std::isfinite(onR);
    }
    require(offIsExactSilence,"Disabled post-FX section leaked an autonomous wet signal");
    require(queuedOffIsExactSilence,"Group-only snapshot was not applied before the first DSP block");
    require(onHasAutonomousSignal&&finite,"FX section control no longer distinguishes the two cold states");
    require(sectionOff->supported()&&sectionOn->supported()&&queuedSectionOff->supported()
        &&sectionOff->nonFiniteSamples()==0&&sectionOn->nonFiniteSamples()==0
        &&queuedSectionOff->nonFiniteSamples()==0,"FX section regression rejected a valid stream");
}
#if defined(__APPLE__) && defined(__aarch64__)
std::uint64_t fpcr(){std::uint64_t mode;asm volatile("mrs %0, fpcr":"=r"(mode));return mode;}
void fpcr(std::uint64_t mode){asm volatile("msr fpcr, %0"::"r"(mode):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
#endif
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{releaseAligned(p);}void operator delete[](void* p,std::align_val_t)noexcept{releaseAligned(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{releaseAligned(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{releaseAligned(p);}

int main(int argc,char** argv){try {
    postEffectsSectionColdSilence();
    constexpr std::size_t frames=16387;
    constexpr unsigned rates[]{32000,44100,48000,88200,96000,176400,192000};
    constexpr NativeResamplingProfile profiles[]{NativeResamplingProfile::windowsPe,
#if defined(__APPLE__) && defined(__aarch64__)
        NativeResamplingProfile::macArm64,
#endif
    };
    require(NativeSignalParameters{}.resamplingProfile==NativeResamplingProfile::windowsPe,"Legacy resampling default changed");
    std::vector<float> left(frames),right(frames);
    for(std::size_t i=0;i<frames;++i) {
        left[i]=.01f*std::sin(float(i)*.019f);
        right[i]=.02f*std::cos(float(i)*.029f);
    }
    // Batch reference is independent of host FIFO scheduling: resample the
    // complete input, process complete32 blocks, resample the complete result,
    // prepend the recovered FIFO silence, then retain exactly the host length.
    for(const auto profile:profiles)for(const auto rate:rates) {
        NativeSignalParameters p;p.ampEnabled=false;p.cabinetEnabled=false;
        p.resamplingProfile=profile;
        p.monoInput=rate==44100||rate==96000;p.doublerActive=p.monoInput;
        p.inputDecibels=-1.7f;p.outputDecibels=2.3f;
        auto direct=std::make_unique<NativeSignalPath>();direct->prepare(48000.f,p);
        amps::ResamplingState to[2],from[2];
        for(unsigned c=0;c<2;++c) {
            require(amps::prepareAmpResampling(rate,amps::ResamplingDirection::toInternal48k,to[c]),"To48k preparation rejected native rate");
            require(amps::prepareAmpResampling(rate,amps::ResamplingDirection::fromInternal48k,from[c]),"From48k preparation rejected native rate");
        }
        const auto innerCount=amps::ampResamplingOutputCount(frames,to[0]);
        const auto completeInner=innerCount&~std::size_t(31);
        std::vector<float> innerL(innerCount),innerR(innerCount);
        require(batchResample(left.data(),frames,innerL.data(),to[0],profile)==innerCount,"Batch To48k count changed");
        batchResample(right.data(),frames,innerR.data(),to[1],profile);
        for(std::size_t i=0;i<completeInner;i+=32)
            require(direct->processStereoBlock32(innerL.data()+i,innerR.data()+i),"Batch graph rejected48k");
        const auto hostCount=amps::ampResamplingOutputCount(completeInner,from[0]);
        std::vector<float> filteredL(hostCount),filteredR(hostCount),expectedL(frames),expectedR(frames);
        batchResample(innerL.data(),completeInner,filteredL.data(),from[0],profile);
        batchResample(innerR.data(),completeInner,filteredR.data(),from[1],profile);
        const auto preload=std::max<std::size_t>(32,static_cast<std::size_t>(std::ceil(double(rate)*32./48000.)));
        const auto copied=std::min(hostCount,frames-preload);
        std::copy_n(filteredL.data(),copied,expectedL.data()+preload);
        std::copy_n(filteredR.data(),copied,expectedR.data()+preload);

        auto adapter=std::make_unique<NativeAudioAdapter>();
        std::vector<float> actualL(frames),actualR(frames);
        countMemory=true;
        const bool prepared=adapter->prepare(float(rate),p);
        require(prepared&&adapter->preloadFrames()==preload,"Host rate/preload mismatch");
        constexpr std::size_t parts[]{1,2,7,31,32,33,63,127,256,511};
        for(std::size_t offset=0,part=0;offset<frames;++part) {
            const auto n=std::min(parts[part%std::size(parts)],frames-offset);
            adapter->processStereo(left.data()+offset,right.data()+offset,actualL.data()+offset,actualR.data()+offset,n);
            offset+=n;
        }
        countMemory=false;
        require(allocations==0&&deallocations==0,"Host prepare/process allocated after construction");
        require(adapter->supported()&&adapter->nonFiniteSamples()==0,"Host stream failed or generated non-finite output");
        require(std::memcmp(actualL.data(),expectedL.data(),frames*4)==0,"Left host FIFO/resampler differs from independent batch reference");
        require(std::memcmp(actualR.data(),expectedR.data(),frames*4)==0,"Right host FIFO/resampler differs from independent batch reference");
        // Partition/in-place comparisons require the same INITIAL DSP state.
        // Source Doubler prepare preserves PRNG/history, so reusing a streamed
        // object is intentionally not equivalent to a fresh object. Its reset
        // semantics have a separate original-byte oracle. Still count reused
        // prepare here to ensure it performs no allocation or reclamation.
        auto inPlaceAdapter=std::make_unique<NativeAudioAdapter>();
        actualL=left;actualR=right;countMemory=true;adapter->prepare(float(rate),p);
        inPlaceAdapter->prepare(float(rate),p);
        inPlaceAdapter->processStereo(actualL.data(),actualR.data(),actualL.data(),actualR.data(),frames);
        countMemory=false;
        require(allocations==0&&deallocations==0,"Host reset/in-place process allocated after construction");
        require(std::memcmp(actualL.data(),expectedL.data(),frames*4)==0,"In-place left changed with host partition");
        require(std::memcmp(actualR.data(),expectedR.data(),frames*4)==0,"In-place right changed with host partition");

        // Muted analysis uses only To48k + tuner32. Compare its published POD
        // with a separate batch path at every supported device rate.
        auto analysis=std::make_unique<NativeAudioAdapter>();
        auto analysisReference=std::make_unique<NativeSignalPath>();
        p.tuner.referenceFrequency=432.1f;p.metronome.active=true;p.metronomeTransportPlaying=true;
        analysisReference->prepare(48000.f,p);
        for(unsigned c=0;c<2;++c)amps::prepareAmpResampling(rate,amps::ResamplingDirection::toInternal48k,to[c]);
        batchResample(left.data(),frames,innerL.data(),to[0],profile);
        batchResample(right.data(),frames,innerR.data(),to[1],profile);
        for(std::size_t i=0;i<completeInner;i+=32)analysisReference->analyseStereoBlock32(innerL.data()+i,innerR.data()+i);
        countMemory=true;
        require(analysis->prepare(float(rate),p,true),"Analysis adapter rejected a recovered rate");
        for(std::size_t offset=0,part=0;offset<frames;++part) {
            const auto n=std::min(parts[part%std::size(parts)],frames-offset);
            analysis->processStereo(left.data()+offset,right.data()+offset,actualL.data()+offset,actualR.data()+offset,n);offset+=n;
        }
        countMemory=false;
        require(allocations==0&&deallocations==0,"Muted analysis allocated after construction");
        require(std::all_of(actualL.begin(),actualL.end(),[](float v){return v==0.f;})
            &&std::all_of(actualR.begin(),actualR.end(),[](float v){return v==0.f;}),"Analysis-only processing leaked output");
        require(std::memcmp(&analysis->tunerSnapshot(),&analysisReference->tunerSnapshot(),sizeof(tuner::TunerSnapshot))==0,
            "Muted host tuner snapshot differed from independent batch analysis");
        require(analysis->metronomeCurrentStep()==-1,"Muted analysis advanced the metronome display");
    }
    for(const auto profile:profiles)for(const auto rate:rates)finiteGraphRejectionBoundary(profile,rate);
    // UI snapshots may repeat while native control ramps are still moving.
    // Reapplying the same snapshot must match one parameter event, including
    // custom IR payload revisions and the complete time-effect controllers.
    auto once=std::make_unique<NativeSignalPath>(),repeated=std::make_unique<NativeSignalPath>();
    NativeSignalParameters active;
    active.compressor={.65f,.4f,.55f,.7f,0.f};active.protein.bypassed=false;active.drive1981.bypassed=false;
    active.cabinet.mic[0].microphone[1]=10;active.customImpulses[1].payload.available=true;
    active.cabinet.cabinet=cab::Cabinet::star;
    active.customImpulses[1].revision=1;active.customImpulses[1].payload.forward[0]=.8f;
    active.customImpulses[1].payload.forward[25]=.1f;
    active.cabinetRoom[0]={true,-9.f};active.tapeDelay.active=true;active.tapeDelay.syncMode=0;
    active.tapeDelay.timeMilliseconds=32.f;active.reverb.active=true;
    active.transposeSemitones=-5;
    active.monoInput=true;active.doublerActive=true;
    active.metronome.active=true;active.metronomeTransportPlaying=true;active.metronomeBpm=178.03;
    active.tuner.referenceFrequency=438.2f;
    active.modulation={.35f,.6f,1.f,0.f,0.f};
    countMemory=true;
    once->prepare(48000.f,active);repeated->prepare(48000.f,active);
    active.star.master=.8f;active.compressor.volume=.7f;
    active.transposeSemitones=7;
    active.doubler.spreadMilliseconds=13.7f;
    active.modulation.rate=.62f;active.modulation.mode=2.f;
    active.reverb.mode=1;active.reverb.decaySeconds=13.7f;active.reverb.mix=.21f;
    active.reverb.predelayMilliseconds=17.f;
    active.metronomeBpm=137.01;active.metronome.timeSignature=13;active.metronome.noteLength=2;
    once->setParameters(active);repeated->setParameters(active);
    for(unsigned b=0;b<1024;++b) {
        std::array<float,32> l{},r{};
        if(b<128)for(unsigned i=0;i<32;++i){l[i]=std::sin(float(b*32+i)*.031f)*.01f;r[i]=l[i]*.37f;}
        auto rl=l,rr=r;repeated->setParameters(active);
        require(once->processStereoBlock32(l.data(),r.data())&&repeated->processStereoBlock32(rl.data(),rr.data()),"Repeated snapshot graph rejected valid parameters");
        require(std::memcmp(l.data(),rl.data(),sizeof(l))==0&&std::memcmp(r.data(),rr.data(),sizeof(r))==0,
                "Repeated UI snapshots restarted DSP automation or IR loading");
    }
    countMemory=false;
    require(allocations==0&&deallocations==0,"Active full-chain controls/process allocated after construction");
    // Keep the metronome out of all instrument effects. Its independent
    // recovered core must add to the completed Reverb result before unity
    // OutputGain, using the standalone's explicit sample-count transport.
    auto withClick=std::make_unique<NativeSignalPath>(),instrumentOnly=std::make_unique<NativeSignalPath>();
    NativeSignalParameters mixed;mixed.tapeDelay.active=true;mixed.reverb.active=true;
    mixed.metronome.active=true;mixed.metronomeTransportPlaying=true;mixed.metronomeBpm=139.125;
    mixed.metronome.soundSet=3;mixed.metronome.noteLength=2;
    mixed.metronome.steps={{2,0,3,1,0,0,0,0,0,0,0,0,0}};
    withClick->prepare(48000.f,mixed);auto noClick=mixed;noClick.metronome.active=false;noClick.metronomeTransportPlaying=false;
    instrumentOnly->prepare(48000.f,noClick);
    metronome::MetronomeState click;metronome::prepareMetronome48k(click,mixed.metronome);
    metronome::MetronomeClockState transport;metronome::setMetronomeClockRate(transport,48000.);
    metronome::setMetronomeClockBpm(transport,mixed.metronomeBpm);
    metronome::MetronomeSourceClock clock;clock.playing=1;clock.resync=1;clock.bpm=mixed.metronomeBpm;
    countMemory=true;
    for(unsigned b=0;b<1024;++b) {
        std::array<float,32> l{},r{};
        for(unsigned i=0;i<32;++i){l[i]=.01f*std::sin(float(b*32+i)*.047f);r[i]=l[i]*.3f;}
        auto expectedL=l,expectedR=r;
        require(instrumentOnly->processStereoBlock32(expectedL.data(),expectedR.data())&&withClick->processStereoBlock32(l.data(),r.data()),
            "Metronome composition rejected a valid instrument graph");
        clock.quarterTicks=metronome::metronomeClockTicks(transport);
        require(metronome::processMetronomeBlock32(expectedL.data(),expectedR.data(),click,clock),"Independent metronome core rejected its source clock");
        clock.resync=0;metronome::advanceMetronomeClockFrames(transport,32);
        require(std::memcmp(l.data(),expectedL.data(),sizeof(l))==0&&std::memcmp(r.data(),expectedR.data(),sizeof(r))==0,
            "Native metronome was filtered by instrument effects or used a different clock");
    }
    countMemory=false;
    require(allocations==0&&deallocations==0,"Metronome composition allocated after construction");
    // One explicit global standalone BPM drives APP delay sync. Panel Tap
    // and Free retain their independent fields, regardless of that BPM.
    for(unsigned sync=0;sync<3;++sync) {
        auto slow=std::make_unique<NativeSignalPath>(),fast=std::make_unique<NativeSignalPath>();
        NativeSignalParameters tempo;tempo.ampEnabled=false;tempo.cabinetEnabled=false;tempo.pedalsEnabled=false;
        tempo.gateEnabled=false;tempo.tuner.enabled=0.f;tempo.tapeDelay.active=true;tempo.tapeDelay.mix=1.f;
        tempo.tapeDelay.feedback=0.f;tempo.tapeDelay.syncMode=sync;tempo.tapeDelay.tempo=120.f;
        tempo.tapeDelay.timeMilliseconds=100.f;tempo.metronomeBpm=40.;slow->prepare(48000.f,tempo);
        tempo.metronomeBpm=240.;fast->prepare(48000.f,tempo);bool difference=false;
        countMemory=true;
        for(unsigned b=0;b<2048;++b) {
            std::array<float,32> l{},r{};if(b==0)l[0]=r[0]=.2f;
            auto fl=l,fr=r;
            require(slow->processStereoBlock32(l.data(),r.data())&&fast->processStereoBlock32(fl.data(),fr.data()),"Delay transport composition rejected valid BPM");
            difference=difference||std::memcmp(l.data(),fl.data(),sizeof(l))!=0||std::memcmp(r.data(),fr.data(),sizeof(r))!=0;
        }
        countMemory=false;
        require(difference==(sync==1),"Global BPM did not exclusively control the APP delay mode");
        require(allocations==0&&deallocations==0,"Delay transport controls allocated after construction");
    }
    auto recovering=std::make_unique<NativeAudioAdapter>();
    NativeSignalParameters recoveryParameters;recoveryParameters.monoInput=true;recoveryParameters.doublerActive=true;
    std::array<float,32> recoveryL{},recoveryR{},recoveredL{},recoveredR{};
    countMemory=true;recovering->prepare(48000.f,recoveryParameters);
    recoveryL.fill(std::numeric_limits<float>::quiet_NaN());recoveryR=recoveryL;
    recovering->processStereo(recoveryL.data(),recoveryR.data(),recoveredL.data(),recoveredR.data(),32);
    std::uint64_t settledCount=0;float recoveredEnergy=0.f;
    for(unsigned b=0;b<384;++b) {
        for(unsigned i=0;i<32;++i){recoveryL[i]=.02f*std::sin(float(b*32+i)*.031f);recoveryR[i]=recoveryL[i];}
        recovering->processStereo(recoveryL.data(),recoveryR.data(),recoveredL.data(),recoveredR.data(),32);
        for(unsigned i=0;i<32;++i)require(std::isfinite(recoveredL[i])&&std::isfinite(recoveredR[i]),"Invalid DSP state escaped native output boundary");
        if(b==255)settledCount=recovering->nonFiniteSamples();
        if(b>255)for(float value:recoveredL)recoveredEnergy+=std::abs(value);
    }
    countMemory=false;
    require(settledCount>0&&recovering->nonFiniteSamples()==settledCount&&recoveredEnergy>0.f,
            "Nonfinite DSP output did not recover to a finite audible stream");
    require(allocations==0&&deallocations==0,"Nonfinite recovery allocated or reclaimed memory");
    auto invalid=std::make_unique<NativeAudioAdapter>();NativeSignalParameters p;
    require(!invalid->prepare(22050.f,p)&&!invalid->supported(),"Unknown rate silently used a different native resampler");
    float l=1.f,r=1.f;invalid->processStereoSample(.1f,.2f,l,r);
    require(l==0.f&&r==0.f,"Unsupported rate leaked audio");
    p.resamplingProfile=static_cast<NativeResamplingProfile>(255);
    require(!invalid->prepare(48000.f,p)&&!invalid->supported(),"Unknown arithmetic profile silently selected a backend");
#if defined(__APPLE__) && defined(__aarch64__)
    {
        RestoreFp restore;
        auto scoped=std::make_unique<NativeAudioAdapter>();NativeSignalParameters settings;
        settings.ampEnabled=false;settings.cabinetEnabled=false;settings.pedalsEnabled=false;
        settings.resamplingProfile=NativeResamplingProfile::macArm64;
        for(const std::uint64_t callerMode:{0ull,0x1000000ull}) {
            fpcr(callerMode);countMemory=true;
            require(scoped->prepare(44100.f,settings)&&fpcr()==callerMode,"Mac Farrow prepare leaked FPCR");
            for(unsigned i=0;i<4096;++i) {
                float a,b;scoped->processStereoSample(.01f,-.005f,a,b);
                require(fpcr()==callerMode&&std::isfinite(a)&&std::isfinite(b),"Mac Farrow adapter changed caller mode or produced nonfinite output");
            }
            auto legacy=settings;legacy.resamplingProfile=NativeResamplingProfile::windowsPe;
            scoped->setParameters(legacy);scoped->setParameters(settings);
            require(scoped->supported()&&fpcr()==callerMode,"Explicit adapter profile switch failed");
            countMemory=false;
        }
        require(allocations==0&&deallocations==0,"Mac Farrow prepare/process/profile change allocated memory");
    }
#endif
    const std::string report="{\"passed\":true,\"checks\":"+std::to_string(checks)+",\"host_rates\":7,\"frames_per_rate\":"+std::to_string(frames)
             +",\"resampling_profiles\":"+std::to_string(std::size(profiles))
             +",\"bit_differences\":0,\"new_calls_after_constructor\":"+std::to_string(allocations)
             +",\"delete_calls_after_constructor\":"+std::to_string(deallocations)
             +",\"repeated_snapshot_blocks\":1024"
             +",\"muted_tuner_rates\":7,\"muted_tuner_bit_differences\":0"
             +",\"metronome_post_effect_addition_blocks\":1024"
             +",\"delay_transport_modes_checked\":3"
             +",\"nonfinite_recovery_checked\":true"
             +",\"finite_graph_rejection_cases\":"+std::to_string(finiteRejectionCases)
             +",\"first_of_two_to48k_rejection_cases\":"+std::to_string(twoOutputRejectionCases)
             +",\"profile_prepare_rejection_recovery_cases\":"+std::to_string(profilePrepareRecoveryCases)
             +",\"scope\":\"Own host composition; PE original-kernel regression and Mac source-static/owned-A64 profile; full original host unexecuted; direct library malloc not intercepted\"}\n";
    if(argc>1){std::ofstream output(argv[1]);output<<report;if(!output)throw std::runtime_error("Cannot save host test report");}
    std::cout<<report;
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
