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
void* allocate(std::size_t size){if(track)++allocations;if(void* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
}
void* operator new(std::size_t n){return allocate(n);}void* operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}

using namespace reloaded::dsp;
using namespace reloaded::dsp::eq;
namespace mac=reloaded::dsp::eq::mac;
int main(){
    unsigned checks=0,failed=0;auto check=[&](bool v){++checks;if(!v)++failed;};
    const auto originalMode=[](){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}();
    for(std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x1000000)}) {
        asm volatile("msr fpcr, %0"::"r"(mode):"memory");
        mac::StereoEqSourceState s;StereoEqParameters p;
        check(s.stageBypass[0][9]==0&&s.stageBypass[0][10]==0&&s.audio.combo.banks[0].dynamic.bands[0].currentGain==0.f);
        check(s.audio.combo.fade[0].current==0.f&&s.audio.bypass.wet.current==0.f);
        mac::prepareStereoEq48k(p,s);
        check(s.stageBypass[0][9]==1&&s.stageBypass[0][10]==1);
        const auto& hp=s.audio.combo.banks[0].dynamic.cascade.channels[0][9];
        check(hp.wet.current==1.f&&hp.wet.target==0.f&&hp.wet.remainingSamples==480.f);
        std::array<float,32> l{},r{};
        for(unsigned block=0;block<16;++block)mac::processStereoEqBlock32(l.data(),r.data(),s);
        check(s.audio.combo.banks[0].dynamic.cascade.channels[0][9].wet.remainingSamples==0.f);
        check(s.audio.combo.banks[1].dynamic.cascade.channels[0][9].wet.remainingSamples==480.f);
        std::array<unsigned char,sizeof(s)> before;std::memcpy(before.data(),&s,sizeof(s));
        for(unsigned i=0;i<20;++i)mac::setStereoEqParameters(p,s);
        check(std::memcmp(before.data(),&s,sizeof(s))==0);
        auto& custom=s.audio.combo.banks[1].dynamic.bands[2];custom.frequency=456.25f;custom.q=.333f;custom.linearGain=.5f;custom.type=RecoveredFilterType::highpassFirst;
        for(unsigned i=0;i<3;++i){s.audio.combo.banks[i].dryAlignment.index=17+i;s.audio.combo.banks[i].dryAlignment.delay=3+i;s.audio.combo.alignment[i].index=41+i;s.audio.combo.alignment[i].delay=9+i;}
        s.audio.dryAlignment.index=97;s.audio.dryAlignment.delay=13;s.audio.combo.requested=2;s.audio.combo.transitioning=1;p.selected=2;
        mac::prepareStereoEq48k(p,s);
        check(custom.type==RecoveredFilterType::highpassFirst&&custom.currentFrequency==456.25f&&custom.currentQ==.333f&&custom.currentGain==.5f&&custom.linearGain==1.f);
        check(s.audio.combo.current==2&&s.audio.combo.requested==2);
        check(s.audio.combo.banks[1].dryAlignment.index==18&&s.audio.combo.banks[1].dryAlignment.delay==4&&s.audio.combo.alignment[2].index==43&&s.audio.dryAlignment.index==97&&s.audio.dryAlignment.delay==13);
        custom.currentFrequency=321.5f;s.audio.combo.banks[1].dynamic.cascade.coefficients[2].b0=.123f;
        s.audio.combo.current=0;s.audio.combo.requested=2;s.audio.combo.transitioning=1;
        mac::resetStereoEqSource(s);
        check(custom.currentFrequency==321.5f&&s.audio.combo.banks[1].dynamic.cascade.coefficients[2].b0==.123f);
        check(s.audio.combo.current==0&&s.audio.combo.requested==2&&s.audio.combo.transitioning==1&&s.audio.dryAlignment.index==97);
        mac::StereoEqSourceState fresh;check(fresh.audio.combo.banks[1].dynamic.bands[2].currentGain==0.f&&fresh.stageBypass[0][9]==0);
        allocations=0;track=true;
        for(unsigned i=0;i<128;++i){mac::prepareStereoEq48k(p,s);mac::setStereoEqParameters(p,s);l.fill(.01f);r.fill(-.02f);mac::processStereoEqBlock32(l.data(),r.data(),s);mac::resetStereoEqSource(s);}
        track=false;check(allocations==0);
        bool finite=true;for(float x:l)finite&=std::isfinite(x);for(float x:r)finite&=std::isfinite(x);check(finite);
        std::uint64_t after;asm volatile("mrs %0, fpcr":"=r"(after));check(after==mode);
    }
    asm volatile("msr fpcr, %0"::"r"(originalMode):"memory");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failed\":%u,\"cpp_new_calls_in_scope\":%u,\"kind\":\"own-lifecycle-properties-static-wrapper-no-whole-original-claim\"}\n",failed?"false":"true",checks,failed,unsigned(allocations));return failed?1:0;
}
