// Own static-wrapper contracts; original numeric snapshots are tested separately.
#include "RecoveredMacStereoEq.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {
std::atomic<bool> track{false};std::atomic<unsigned> allocations{0};
void* allocate(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
}
void* operator new(std::size_t n){return allocate(n);}void* operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
using namespace reloaded::dsp;
using namespace reloaded::dsp::eq;
namespace mac=reloaded::dsp::eq::mac;
namespace {
struct FpScope {std::uint64_t mode,status;explicit FpScope(std::uint64_t bits){asm volatile("mrs %0, fpcr":"=r"(mode));asm volatile("mrs %0, fpsr":"=r"(status));asm volatile("msr fpcr, %0"::"r"(bits):"memory");}~FpScope(){asm volatile("msr fpcr, %0"::"r"(mode):"memory");asm volatile("msr fpsr, %0"::"r"(status):"memory");}};
template<class T>auto bytes(const T& value){std::array<unsigned char,sizeof(T)> out;std::memcpy(out.data(),&value,sizeof(value));return out;}
void input(std::array<float,32>& l,std::array<float,32>& r,unsigned block){for(unsigned i=0;i<32;++i){const auto f=block*32+i;l[i]=float(int(f%11)-5)*.0078125f+.00390625f;r[i]=float(int(f%7)-3)*.01171875f+.001953125f;}}
bool zeros(const StereoRing128& ring){for(const auto& channel:ring.history)for(float x:channel)if(x!=0.f)return false;return true;}
}
int main(){
    unsigned checks=0,failed=0;auto check=[&](bool ok,const char* name){++checks;if(!ok){++failed;std::fprintf(stderr,"FAIL %s\n",name);}};
    for(std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x1000000)}){FpScope fp(mode);mac::StereoEqSourceState state;StereoEqParameters p;p.banks[1].bandDecibels[4]=6.f;p.banks[2].bandDecibels[4]=-6.f;mac::prepareStereoEq48k(p,state);
        std::array<float,32> l{},r{};unsigned block=0;auto render=[&](unsigned n){for(unsigned i=0;i<n;++i){input(l,r,block++);mac::processStereoEqBlock32(l.data(),r.data(),state);}};
        render(1600);check(state.audio.combo.current==0&&state.audio.combo.fade[0].current==1.f,"initial bank active");
        p.selected=2;mac::setStereoEqParameters(p,state);check(state.audio.combo.current==0&&state.audio.combo.requested==2&&state.audio.combo.transitioning==1,"selection starts from existing active bank");
        auto before=bytes(state);for(unsigned i=0;i<25;++i)mac::setStereoEqParameters(p,state);check(before==bytes(state),"duplicate selection snapshot preserves pending transition");
        const auto inactive=bytes(state.audio.combo.banks[1].dynamic);const auto oldIndex=state.audio.combo.alignment[1].index;render(201);
        check(state.audio.combo.current==2&&state.audio.combo.requested==2&&state.audio.combo.transitioning==0,"selection finishes");
        check(state.audio.combo.fade[0].current==0.f&&state.audio.combo.fade[1].current==0.f&&state.audio.combo.fade[2].current==1.f,"selector endpoint gains");
        check(inactive==bytes(state.audio.combo.banks[1].dynamic),"inactive bank DSP does not advance");check(state.audio.combo.alignment[1].index==((oldIndex+201*32)&127u),"all selector alignment rings advance");
        p.bypassed=true;mac::setStereoEqParameters(p,state);before=bytes(state);for(unsigned i=0;i<25;++i)mac::setStereoEqParameters(p,state);check(before==bytes(state),"duplicate outer bypass snapshot preserves pending transition");render(201);
        check(state.audio.bypass.current==1&&state.audio.bypass.requested==1&&state.audio.bypass.transitioning==0,"outer bypass completes");
        input(l,r,block++);const auto dryL=l,dryR=r;mac::processStereoEqBlock32(l.data(),r.data(),state);check(bytes(l)==bytes(dryL)&&bytes(r)==bytes(dryR),"outer fully dry is exact stereo input at delay0");
        p.bypassed=false;mac::setStereoEqParameters(p,state);render(201);check(state.audio.bypass.current==0&&state.audio.bypass.requested==0&&state.audio.bypass.wet.current==1.f&&state.audio.bypass.dry.current==0.f,"outer return completes");
        p.banks[2].bypassed=true;mac::setStereoEqParameters(p,state);render(201);check(state.audio.combo.banks[2].bypass.current==1&&state.audio.combo.banks[2].bypass.transitioning==0,"selected bank bypass completes");
        input(l,r,block++);const auto bankDryL=l,bankDryR=r;mac::processStereoEqBlock32(l.data(),r.data(),state);check(bytes(l)==bytes(bankDryL)&&bytes(r)==bytes(bankDryR),"fully dry selected bank is exact stereo input");
        auto& custom=state.audio.combo.banks[1].dynamic.bands[2];custom.frequency=432.125f;custom.q=.333f;custom.linearGain=.25f;custom.type=static_cast<RecoveredFilterType>(3);custom.changedFlags=0x5a010101u;
        state.stageBypass[1][9]=0;state.audio.combo.banks[1].dryAlignment.index=17;state.audio.combo.banks[1].dryAlignment.delay=9;state.audio.combo.alignment[1].index=37;state.audio.combo.alignment[1].delay=3;state.audio.dryAlignment.index=63;state.audio.dryAlignment.delay=7;
        mac::prepareStereoEq48k(p,state);check(custom.currentFrequency==432.125f&&custom.currentQ==.333f&&custom.currentGain==.25f&&custom.type==static_cast<RecoveredFilterType>(3),"warm preparation uses existing band targets and type");
        check(custom.linearGain==1.f&&custom.changedFlags==0x5a000000u,"public controls delivered after force design; high flags preserved");
        check(state.stageBypass[1][9]==1&&state.audio.combo.banks[1].dynamic.cascade.channels[0][9].wet.current==1.f&&state.audio.combo.banks[1].dynamic.cascade.channels[0][9].wet.target==0.f,"prepare uses stored stage flag before forced cutoff delivery");
        check(state.audio.combo.banks[1].dryAlignment.index==17&&state.audio.combo.banks[1].dryAlignment.delay==9&&state.audio.combo.alignment[1].index==37&&state.audio.combo.alignment[1].delay==3&&state.audio.dryAlignment.index==63&&state.audio.dryAlignment.delay==7,"warm preparation preserves ring indices and delays");
        custom.currentFrequency=321.5f;state.audio.combo.banks[1].dynamic.cascade.coefficients[2].b0=.123f;state.audio.combo.current=0;state.audio.combo.requested=2;state.audio.combo.transitioning=1;mac::resetStereoEqSource(state);
        check(custom.currentFrequency==321.5f&&state.audio.combo.banks[1].dynamic.cascade.coefficients[2].b0==.123f,"reset preserves band current values and coefficients");
        check(state.audio.combo.current==0&&state.audio.combo.requested==2&&state.audio.combo.transitioning==1,"reset preserves pending selection");
        check(state.audio.combo.banks[1].dryAlignment.index==17&&state.audio.combo.banks[1].dryAlignment.delay==9&&state.audio.dryAlignment.index==63,"reset preserves ring indices and delays");
        check(zeros(state.audio.dryAlignment)&&zeros(state.audio.combo.alignment[1])&&zeros(state.audio.combo.banks[1].dryAlignment),"reset clears alignment history");
        state=mac::StereoEqSourceState{};check(state.audio.combo.current==0&&state.audio.combo.requested==0&&state.audio.combo.transitioning==0&&state.audio.dryAlignment.index==0&&state.audio.dryAlignment.delay==0,"explicit reconstruction restores cold selection and rings");
        check(state.stageBypass[1][9]==0&&state.audio.combo.banks[1].dynamic.bands[2].currentGain==0.f&&state.audio.combo.fade[0].current==0.f&&state.audio.bypass.wet.current==0.f,"explicit reconstruction restores cold model, stages and fades");
        allocations=0;track=true;for(unsigned i=0;i<128;++i){mac::prepareStereoEq48k(p,state);mac::setStereoEqParameters(p,state);render(1);mac::resetStereoEqSource(state);}track=false;check(allocations==0,"scoped C++ new count0");
        bool finite=true;for(float x:l)finite&=std::isfinite(x);for(float x:r)finite&=std::isfinite(x);check(finite,"finite audio");std::uint64_t actualMode;asm volatile("mrs %0, fpcr":"=r"(actualMode));check(actualMode==mode,"production leaves preserve caller FPCR");
    }
    std::printf("{\"passed\":%s,\"checks\":%u,\"failed\":%u,\"cpp_new_calls_in_scope\":%u,\"kind\":\"own-MacEqSource-composition-contract-not-original-whole-wrapper\"}\n",failed?"false":"true",checks,failed,unsigned(allocations));return failed?1:0;
}
