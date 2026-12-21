// Written-only OWN app-composition tests. No commercial PCM or cold oracle.
#include "NativeParameterBinding.h"
#include "MacDriveAppIdentity.h"
#include "../dsp/NativeAudioAdapter.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
namespace app=reloaded::app;
namespace dsp=reloaded::dsp;
namespace d=dsp::drives;
using Profile=d::DriveNeuralProfile;
unsigned checks=0,rejectedPrepares=0,peComparedFrames=0;
void check(bool ok,const char* message) {++checks;if(!ok)throw std::runtime_error(message);}
std::uint32_t word(float x) {std::uint32_t u;std::memcpy(&u,&x,sizeof u);return u;}
std::uint64_t fpcr() {std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x) {asm volatile("msr fpcr, %0\nisb"::"r"(x):"memory");}
struct FpScope {
    std::uint64_t saved=fpcr();
    explicit FpScope(std::uint64_t requested) {fpcr(requested);}
    ~FpScope() {fpcr(saved);}
};
template<std::size_t N>void zero(const std::array<float,N>& a) {
    for(float x:a)check(word(x)==0u,"seed field is not literal +0");
}
void commonSeedZeros(const d::RecurrentState& s) {
    zero(s.targetScale);zero(s.targetBias);zero(s.scale);zero(s.bias);
}
template<class B>void bindingIdentity(const B& a,const B& b) {
    check(a.model==b.model,"model identity differs between TUs/snapshots");
    check(a.activation.evaluate==b.activation.evaluate,"provider identity differs between TUs/snapshots");
    check(a.activation.context==b.activation.context,"provider context differs between TUs/snapshots");
    check(a.initialSeed==b.initialSeed,"seed identity differs between TUs/snapshots");
}
void seedAndIdentity() {
    const auto a=app::mac_drives::drive1981Bindings();
    const auto p=app::mac_drives::proteinBindings();
    const auto fromA=app::drive_identity_test::identityFromA();
    const auto fromB=app::drive_identity_test::identityFromB();
    // Include the retained OWN/legacy words, rather than derive a seed with any
    // PE prepare/conditioner. Both current/target pairs remain zero separately.
#include "../dsp/drives/Drive1981InitialState.inc"
    static_assert(sizeof initialHiddenWords==24*sizeof(std::uint32_t),"legacy hidden extent");
    for(unsigned c=0;c<2;++c) {
        bindingIdentity(a[c],fromA.drive[c]);bindingIdentity(a[c],fromB.drive[c]);
        bindingIdentity(p[c],fromA.protein[c]);bindingIdentity(p[c],fromB.protein[c]);
        check(a[c].model==&d::recoveredDrive1981Weights(),"app selected a different 1981 model");
        check(p[c].model==&d::recoveredProteinWeights(),"app selected a different Protein model");
        check(a[c].activation.evaluate==app::mac_drives::hostTanhf
              &&p[c].activation.evaluate==app::mac_drives::hostTanhf,"host provider not explicit");
        check(a[c].activation.context==nullptr&&p[c].activation.context==nullptr,"unexpected provider context");
        check(a[c].initialSeed==&app::mac_drives::drive1981LegacySeeds()[c]
              &&p[c].initialSeed==&app::mac_drives::proteinLegacySeeds()[c],"wrong seed channel");
        commonSeedZeros(*a[c].initialSeed);commonSeedZeros(*p[c].initialSeed);
        for(unsigned i=0;i<24;++i)check(word(a[c].initialSeed->hidden[i])==initialHiddenWords[i],"1981 legacy hidden word changed");
        zero(p[c].initialSeed->hidden);
    }
    check(a[0].initialSeed!=a[1].initialSeed&&p[0].initialSeed!=p[1].initialSeed,"channel seed objects alias");
    check(a[0].initialSeed!=p[0].initialSeed&&a[1].initialSeed!=p[1].initialSeed,"drive seed packs alias");
}
void appBinderSelection() {
    const dsp::NativeSignalParameters raw{};
    check(raw.drive1981Profile==Profile::windowsPe&&raw.proteinProfile==Profile::windowsPe,"generic backend no longer defaults PE");
    for(unsigned c=0;c<2;++c) {
        check(!raw.drive1981NeuralBindings[c].model&&!raw.drive1981NeuralBindings[c].activation.evaluate
              &&!raw.drive1981NeuralBindings[c].initialSeed,"generic 1981 auto-selected dependencies");
        check(!raw.proteinNeuralBindings[c].model&&!raw.proteinNeuralBindings[c].activation.evaluate
              &&!raw.proteinNeuralBindings[c].initialSeed,"generic Protein auto-selected dependencies");
    }
    // An empty OWN catalogue exercises existing binder fallback values. No
    // file import, official preset, app launch or unrelated full graph prepare.
    reloaded::contracts::ParameterCatalog catalogue;
    reloaded::contracts::PresetDocument document;
    check(document.createDefaults(catalogue).wasOk(),"OWN default model could not be constructed");
    const auto first=app::nativeParametersFromPreset(document);
    const auto second=app::nativeParametersFromPreset(document);
    check(first.drive1981Profile==Profile::experimentalMacNeural
          &&first.proteinProfile==Profile::experimentalMacNeural,"ARM64 app did not select both Mac profiles");
    check(second.drive1981Profile==first.drive1981Profile&&second.proteinProfile==first.proteinProfile,"snapshot profile changed");
    const auto a=app::mac_drives::drive1981Bindings();const auto p=app::mac_drives::proteinBindings();
    for(unsigned c=0;c<2;++c) {
        bindingIdentity(first.drive1981NeuralBindings[c],a[c]);bindingIdentity(second.drive1981NeuralBindings[c],a[c]);
        bindingIdentity(first.proteinNeuralBindings[c],p[c]);bindingIdentity(second.proteinNeuralBindings[c],p[c]);
    }
}
dsp::NativeSignalParameters portable() {
    dsp::NativeSignalParameters p;
    p.gateEnabled=false;p.ampEnabled=false;p.cabinetEnabled=false;p.postEffectsEnabled=false;
    p.tuner.enabled=0.f;
    return p;
}
dsp::NativeSignalParameters boundMac() {
    auto p=portable();
    p.drive1981Profile=p.proteinProfile=Profile::experimentalMacNeural;
    p.drive1981NeuralBindings=app::mac_drives::drive1981Bindings();
    p.proteinNeuralBindings=app::mac_drives::proteinBindings();
    return p;
}
void prepareBoundary() {
    const auto good=boundMac();
    auto path=std::make_unique<dsp::NativeSignalPath>();
    path->prepare(48000.f,portable());check(path->drivesProfileSupported(),"raw PE prepare rejected by getter");
    path->prepare(48000.f,good);check(path->drivesProfileSupported(),"valid explicit Mac prepare rejected by getter");
    auto adapter=std::make_unique<dsp::NativeAudioAdapter>();
    // One missing dependency in either channel of either family must be visible
    // already at prepare, even when all audio branches are dormant/analysis-only.
    for(unsigned family=0;family<2;++family)for(unsigned channel=0;channel<2;++channel)
    for(unsigned missing=0;missing<3;++missing)for(bool analysis:std::array<bool,2>{{false,true}}) {
        auto bad=good;
        if(family==0) {
            auto& b=bad.drive1981NeuralBindings[channel];
            if(missing==0)b.model=nullptr;
            if(missing==1)b.activation.evaluate=nullptr;
            if(missing==2)b.initialSeed=nullptr;
        } else {
            auto& b=bad.proteinNeuralBindings[channel];
            if(missing==0)b.model=nullptr;
            if(missing==1)b.activation.evaluate=nullptr;
            if(missing==2)b.initialSeed=nullptr;
        }
        path->prepare(48000.f,bad);
        check(!path->drivesProfileSupported(),"getter missed a rejected drive prepare");
        check(!adapter->prepare(48000.f,bad,analysis),"adapter accepted missing drive binding during prepare");
        ++rejectedPrepares;
        check(!adapter->supported(),"invalid adapter appears supported before first block");
        check(adapter->graphRejectedBlocks()==0,"rejection required an audio block");
        adapter->setParameters(good);
        check(!adapter->supported(),"snapshot silently recovered failed prepare");
        float left=17.f,right=19.f;adapter->processStereoSample(.125f,-.25f,left,right);
        check(word(left)==0&&word(right)==0,"invalid prepare leaked audio");
        check(adapter->graphRejectedBlocks()==0,"invalid prepare consumed a graph block");
        check(adapter->prepare(48000.f,good,analysis)&&adapter->supported(),"explicit valid reprepare did not recover");
    }
    // Invalid enum values are not coerced to PE by the adapter's new gate.
    for(unsigned family=0;family<2;++family) {
        auto bad=good;
        if(family==0)bad.drive1981Profile=static_cast<Profile>(255);
        else bad.proteinProfile=static_cast<Profile>(255);
        check(!adapter->prepare(48000.f,bad)&&!adapter->supported(),"unknown drive profile accepted");
        check(adapter->graphRejectedBlocks()==0,"unknown profile discovered only by render");
        ++rejectedPrepares;
    }
}
bool forbiddenProvider(void* context,float,float&) noexcept {
    ++*static_cast<unsigned*>(context);return false;
}
void peAdapterPreserved() {
    const auto raw=portable();
    auto adapter=std::make_unique<dsp::NativeAudioAdapter>();
    for(float rate:std::array<float,7>{{32000.f,44100.f,48000.f,88200.f,96000.f,176400.f,192000.f}})
        check(adapter->prepare(rate,raw)&&adapter->supported(),"PE adapter default prepare changed");
    auto withUnused=raw;unsigned providerCalls=0;
    // Valid pointers but failing callback: selecting PE must ignore these
    // optional dependencies completely, both during prepare and active audio.
    withUnused.drive1981NeuralBindings=app::mac_drives::drive1981Bindings();
    withUnused.proteinNeuralBindings=app::mac_drives::proteinBindings();
    for(unsigned c=0;c<2;++c) {
        withUnused.drive1981NeuralBindings[c].activation={forbiddenProvider,&providerCalls};
        withUnused.proteinNeuralBindings[c].activation={forbiddenProvider,&providerCalls};
    }
    auto baseline=std::make_unique<dsp::NativeAudioAdapter>();
    auto plain=raw;
    for(unsigned phase=0;phase<4;++phase) {
        plain.drive1981.bypassed=withUnused.drive1981.bypassed=(phase==0);
        plain.protein.bypassed=withUnused.protein.bypassed=(phase==0);
        plain.drive1981.drive=withUnused.drive1981.drive=.25f+float(phase)*.125f;
        plain.protein.gain=withUnused.protein.gain=.75f-float(phase)*.125f;
        if(phase==0) {
            check(baseline->prepare(48000.f,plain)&&adapter->prepare(48000.f,withUnused),"PE ignored bindings rejected prepare");
        } else {baseline->setParameters(plain);adapter->setParameters(withUnused);}
        for(unsigned i=0;i<512;++i) {
            const float l=float(int(i%31)-15)*0x1p-8f,r=float(int(i%23)-11)*0x1p-8f;
            float al,ar,bl,br;baseline->processStereoSample(l,r,al,ar);adapter->processStereoSample(l,r,bl,br);
            check(std::isfinite(al)&&std::isfinite(ar)&&std::isfinite(bl)&&std::isfinite(br),"PE regression nonfinite");
            check(word(al)==word(bl)&&word(ar)==word(br),"unused app bindings changed PE audio");
            ++peComparedFrames;
        }
        check(baseline->supported()&&adapter->supported(),"PE graph rejected after snapshot");
        check(baseline->graphRejectedBlocks()==0&&adapter->graphRejectedBlocks()==0,"PE graph rejection changed");
    }
    check(providerCalls==0,"PE invoked app Mac provider");
}
} // namespace
int main() {
    const auto original=fpcr();
    try {
        for(auto mode:std::array<std::uint64_t,2>{{0,std::uint64_t{1}<<24}}) {
            FpScope fp(mode);
            seedAndIdentity();appBinderSelection();prepareBoundary();peAdapterPreserved();
            seedAndIdentity(); // static caller seeds remain readonly after every prepare/audio path
            check(fpcr()==mode,"composed code did not preserve FPCR");
        }
        check(fpcr()==original,"test harness did not restore original FPCR");
        std::printf("{\"checks\":%u,\"fp_domains\":2,\"translation_units\":3,\"rejected_prepares\":%u,\"pe_compared_frames\":%u,\"passed\":true}\n",
                    checks,rejectedPrepares,peComparedFrames);
        return 0;
    } catch(const std::exception& e) {
        fpcr(original);std::fprintf(stderr,"check %u: %s\n",checks,e.what());return 1;
    }
}
