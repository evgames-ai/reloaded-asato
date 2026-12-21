#include "PreparedMacAmpOwnedReference.hpp"
#include <atomic>
#include <cstdio>
#include <memory>
#include <new>

namespace {
namespace q=ownedMacAmpTest;namespace mac=q::mac;using q::State;using q::Work;using q::Models;using q::Audio;
const reloaded::dsp::GainState* rejectDestination=nullptr;bool armed=false;
unsigned faultMode=0,calls[3]{},schedulerRejects=0,checks=0,failures=0;
std::atomic<bool> observe{false};std::atomic<unsigned> news{0},deletes{0};
void expect(bool b,const char* why){++checks;if(!b){++failures;std::fprintf(stderr,"FAIL OWN boundary: %s\n",why);}}
template<class T>bool same(const T&a,const T&b){return std::memcmp(&a,&b,sizeof a)==0;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
bool fault(reloaded::dsp::GainState& gain){if(faultMode==0)return false;if(faultMode==1)gain.current=INFINITY;else armed=true;return true;}
template<class T>struct Guarded {std::array<unsigned char,64>b{};T value{};std::array<unsigned char,64>a{};
    Guarded(){b.fill(0x37);a.fill(0x91);}bool intact()const{for(auto v:b)if(v!=0x37)return false;for(auto v:a)if(v!=0x91)return false;return true;}};
}
// Test-only rename/include keeps REAL scheduler implementation for every
// ordinary call. Only the post-body designated tail call can return false
// unchanged/finite. No fault API, macro or replacement enters production.
#define setMacGainLinearTarget ownedBoundaryBaseLinearTarget
#include "RecoveredMacGainControls.cpp"
#undef setMacGainLinearTarget
namespace reloaded::dsp::amps::mac {
GainControlUpdate setMacGainLinearTarget(GainState& g,const GainTiming& t,float v) noexcept {
    if(armed&&&g==rejectDestination){++schedulerRejects;return GainControlUpdate::rejected;}
    return ownedBoundaryBaseLinearTarget(g,t,v);
}
// Real three bodies are excluded from this separate executable. All modes
// leave audio finite: false, true+gain corruption, true+arm finite tailfalse.
bool processD30ActiveBlock32(const float*,float*,const D30NativeControls&,D30ActiveLevels,const D30ModelData&,D30State&,GainState& gain,GainState&) noexcept {++calls[0];return fault(gain);}
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,const StarModelData&,StarCoreState&,GainState& gain,GainState&) noexcept {++calls[1];return fault(gain);}
bool processPreparedLeadMixerBlock32(const float*,float*,LeadPreparedOwnerModels,LeadPreparedMixerState& s,LeadPreparedMixerWork&) noexcept {++calls[2];return fault(s.owner.externalOutputGain);}
}
void* operator new(std::size_t n){if(observe)++news;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete(void*p)noexcept{if(p&&observe)++deletes;std::free(p);}
void operator delete[](void*p)noexcept{::operator delete(p);}void operator delete(void*p,std::size_t)noexcept{::operator delete(p);}void operator delete[](void*p,std::size_t)noexcept{::operator delete(p);}
int main(){const auto saved=fpcr();auto m=std::make_unique<Models>();*m={q::starData::modelData,{q::t::data0::frontData,q::t::data0::backData,q::t::data1::frontData,q::t::data1::backData}};
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);
        for(unsigned selected=0;selected<3;++selected)for(faultMode=0;faultMode<3;++faultMode){
            Guarded<State>s;Guarded<Work>w;Guarded<Audio>a;armed=false;rejectDestination=nullptr;
            auto v=q::values(selected,1);q::require(mac::applyFreshPreparedMacAmpLifecycle(v,m->view(),s.value,w.value));
            q::require(mac::applyWarmPreparedMacAmpLifecycle(m->view(),s.value,w.value));
            q::require(mac::setPreparedMacAmpTarget(s.value,q::pe::AmpParameterId::cleanVolume,.81f));
            q::require(mac::setPreparedMacAmpTarget(s.value,q::pe::AmpParameterId::crunchGain,.74f));
            q::require(mac::setPreparedMacAmpTarget(s.value,q::pe::AmpParameterId::leadPresence,.7f));
            if(faultMode==2){const auto incoming=(selected+1)%3;s.value.router.requestedModel=incoming;s.value.router.pending=0;
                s.value.router.modelFade[selected]={0,0,0};rejectDestination=&w.value.staged.router.modelFade[incoming];}
            a.value=q::t::input(9);const auto before=s.value;const auto input=a.value;const auto c0=calls[0],c1=calls[1],c2=calls[2],oldRejects=schedulerRejects;
            observe=true;const bool ok=mac::processPreparedMacAmpBlock32(a.value.data(),m->view(),s.value,w.value);observe=false;
            expect(!ok,"finite false,typed gain corruption or unchanged finite tailfalse rejects whole transaction");
            expect(calls[0]==c0+(selected==0)&&calls[1]==c1+(selected==1)&&calls[2]==c2+(selected==2),"exactly one selected body entered once");
            expect(schedulerRejects==oldRejects+unsigned(faultMode==2),"only designated post-body tail call rejected");
            expect(same(before,s.value)&&same(input,a.value),"all State/audio bytes roll back");
            expect(w.value.staged.d30Owner.nativeCurrent[0]==.81f&&w.value.staged.lead.owner.front0.raw[0]>=0.f
                &&w.value.staged.lead.owner.controls.external[1].current==.7f,"Work proves whole public and all downstream phases completed before boundary fault");
            bool finite=true;for(float x:w.value.audio)finite&=std::isfinite(x);expect(finite,"scratch audio stays finite;outputscan cannot substitute for checkedbool");
            expect(s.intact()&&w.intact()&&a.intact()&&fpcr()==mode,"boundary canaries and FPCR");
        }
    }fpcr(saved);expect(news==0&&deletes==0,"zero observed C++ new/delete during boundary calls");
    std::printf("checks=%u failures=%u d30_calls=%u star_calls=%u lead_calls=%u finite_body_false=6 gain_corruption=6 finite_tail_false=%u new=%u delete=%u Source_calls=0\n",checks,failures,calls[0],calls[1],calls[2],schedulerRejects,news.load(),deletes.load());return failures?1:0;
}
