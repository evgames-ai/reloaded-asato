#include "NativeSignalPath.hpp"
#include "eq/mac/RecoveredMacEqFpScope.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

using namespace reloaded::dsp;
namespace reloaded::dsp {
struct NativeMacEqIntegrationTestAccess {
    static eq::mac::StereoEqSourceState& mac(NativeSignalPath& p){return p.macEqualizer;}
    static const eq::StereoEqState& pe(const NativeSignalPath& p){return p.equalizer;}
};
}
namespace {
bool tracking=false;
std::size_t allocations=0,deallocations=0;
unsigned checks=0;
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void require(bool v,const char* reason){++checks;if(!v)throw std::runtime_error(reason);}
void* allocate(std::size_t bytes,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,bytes?bytes:1))p=nullptr;}
    else p=std::malloc(bytes?bytes:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p) noexcept {if(tracking&&p)++deallocations;std::free(p);}
NativeSignalParameters parameters(){
    NativeSignalParameters p;p.equalizerProfile=NativeEqProfile::macArm64;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.pedalsEnabled=false;
    p.equalizer.selected=2;p.equalizer.banks[0].bandDecibels[1]=-4.f;
    p.equalizer.banks[1].bandDecibels[3]=8.f;p.equalizer.banks[2].bandDecibels[5]=6.f;
    p.equalizer.banks[2].highpass=96.2f;p.equalizer.banks[2].lowpass=17000.f;
    p.metronome.active=false;p.metronomeTransportPlaying=false;
    return p;
}
bool finite(const std::array<float,32>& a){return std::all_of(a.begin(),a.end(),[](float v){return std::isfinite(v);});}
}
void* operator new(std::size_t n){return allocate(n);}void* operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p) noexcept {release(p);}void operator delete[](void* p) noexcept {release(p);}
void operator delete(void* p,std::size_t) noexcept {release(p);}void operator delete[](void* p,std::size_t) noexcept {release(p);}
void* operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void* operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t) noexcept {release(p);}void operator delete[](void* p,std::align_val_t) noexcept {release(p);}
void operator delete(void* p,std::size_t,std::align_val_t) noexcept {release(p);}void operator delete[](void* p,std::size_t,std::align_val_t) noexcept {release(p);}

int main(){try {
    RestoreFp restore;
    require(NativeSignalParameters{}.equalizerProfile==NativeEqProfile::windowsPe,"Legacy fixture profile changed");
    for(const std::uint64_t callerMode:{0ull,0x1000000ull}) {
        fpcr(callerMode);
        {const eq::mac::EqFpScope scope;require(fpcr()==(callerMode|0x1000000ull),"Mac EQ scope did not enable source FZ");}
        require(fpcr()==callerMode,"Mac EQ scope leaked FPCR");
        auto path=std::make_unique<NativeSignalPath>();auto p=parameters();
        const auto legacyBefore=NativeMacEqIntegrationTestAccess::pe(*path);
        auto& state=NativeMacEqIntegrationTestAccess::mac(*path);
        require(state.audio.combo.banks[0].dynamic.bands[0].currentGain==0.f,"Dormant Mac EQ was prematurely prepared");
        path->prepare(48000.f,p);require(fpcr()==callerMode,"Mac EQ prepare leaked FPCR");
        require(std::memcmp(&legacyBefore,&NativeMacEqIntegrationTestAccess::pe(*path),sizeof(legacyBefore))==0,"Mac EQ prepare mutated legacy owner");
        require(state.audio.combo.current==0&&state.audio.combo.requested==2&&state.audio.combo.transitioning==1,"Cold source EQ selection was snapped early");
        const auto duplicate=state;path->setParameters(p);
        require(std::memcmp(&duplicate,&state,sizeof(state))==0,"Duplicate UI snapshot restarted Mac EQ state");
        require(fpcr()==callerMode,"Mac EQ setter leaked FPCR");
        bool energy=false;
        tracking=true;
        for(unsigned b=0;b<2048;++b) {
            if(b&&b%257==0)p.equalizer.selected=(p.equalizer.selected+1)%3;
            if(b%113==0)p.equalizer.bypassed=!p.equalizer.bypassed;
            path->setParameters(p);require(fpcr()==callerMode,"Realtime setter leaked FPCR");
            std::array<float,32> l,r;
            for(unsigned i=0;i<32;++i){const auto n=float(b*32+i);l[i]=.01f*std::sin(n*.031f);r[i]=-.5f*l[i];}
            require(path->processStereoBlock32(l.data(),r.data()),"Mac EQ profile rejected valid graph block");
            require(fpcr()==callerMode&&finite(l)&&finite(r),"Mac EQ graph changed FPCR or produced nonfinite output");
            energy=energy||std::any_of(l.begin(),l.end(),[](float v){return v!=0.f;});
        }
        path->prepare(48000.f,p);
        tracking=false;
        require(energy&&allocations==0&&deallocations==0,"Mac EQ graph must process and allocate zero");
        // Distinguish a warm source prepare from our explicit invalid-state
        // reconstruction. A recovered per-band frequency is retained by warm
        // prepare; a fresh source owner starts at the constructor's65Hz.
        state.audio.combo.banks[0].dynamic.bands[0].frequency=777.f;
        state.audio.combo.banks[0].dryAlignment.index=17;state.audio.combo.banks[0].dryAlignment.delay=5;
        path->prepare(48000.f,p);
        require(state.audio.combo.banks[0].dynamic.bands[0].frequency==777.f
            &&state.audio.combo.banks[0].dryAlignment.index==17&&state.audio.combo.banks[0].dryAlignment.delay==5,"Warm graph prepare reconstructed the Mac EQ owner");
        state.audio.combo.banks[0].dynamic.cascade.channels[0][0].z1=std::numeric_limits<float>::quiet_NaN();
        tracking=true;path->recoverFromNonFinite();tracking=false;
        require(fpcr()==callerMode&&state.audio.combo.banks[0].dynamic.bands[0].frequency==65.f
            &&state.audio.combo.banks[0].dryAlignment.index==0&&state.audio.combo.banks[0].dryAlignment.delay==0
            &&state.audio.combo.banks[0].dynamic.cascade.channels[0][0].z1==0.f,"Recovery did not reconstruct poisoned Mac EQ storage");
        require(allocations==0&&deallocations==0,"Mac EQ recovery allocated memory");
        p.equalizerProfile=NativeEqProfile::windowsPe;path->setParameters(p);
        require(path->parameters().equalizerProfile==NativeEqProfile::windowsPe&&fpcr()==callerMode,"Explicit profile switch failed");
        p.equalizerProfile=NativeEqProfile::macArm64;path->setParameters(p);
        require(path->parameters().equalizerProfile==NativeEqProfile::macArm64&&fpcr()==callerMode,"Returning to Mac profile failed");
    }
    std::printf("{\"passed\":true,\"checks\":%u,\"rt_blocks\":4096,\"new_calls\":%zu,\"delete_calls\":%zu,\"fpcr_modes\":[0,16777216],\"scope\":\"own graph integration; original full-chain fidelity excluded\"}\n",checks,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}}
