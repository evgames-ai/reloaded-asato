#include "PreparedMacAmpStereoTestSupport.hpp"
#include <atomic>
#include <cstdio>
#include <memory>
#include <new>

namespace {
using namespace ownedMacAmpStereoTest;
const reloaded::dsp::GainState* blocked=nullptr;unsigned calls[3]{};
std::atomic<bool> observe{false};std::atomic<unsigned> news{0},deletes{0};
unsigned checks=0,failures=0,rightFalse=0,leftStops=0;
void expect(bool b,const char* why){++checks;if(!b){++failures;std::fprintf(stderr,"FAIL stereo boundary %s\n",why);}}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
reloaded::dsp::GainState& gain(State& s,unsigned amp){return amp==0?s.d30Owner.outputGain:amp==1?s.starOwner.outputGain:s.lead.owner.externalOutputGain;}
}
// Separate OWN link-boundary executable: only the three real body objects are
// excluded. Stand-ins keep every float finite and return false at one exact
// selected body address. No hook/substitution enters production/numeric tests.
namespace reloaded::dsp::amps::mac {
bool processD30ActiveBlock32(const float*,float*,const D30NativeControls&,D30ActiveLevels,const D30ModelData&,D30State&,GainState& g,GainState&) noexcept {++calls[0];return &g!=blocked;}
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,const StarModelData&,StarCoreState&,GainState& g,GainState&) noexcept {++calls[1];return &g!=blocked;}
bool processPreparedLeadMixerBlock32(const float*,float*,LeadPreparedOwnerModels,LeadPreparedMixerState& s,LeadPreparedMixerWork&) noexcept {++calls[2];return &s.owner.externalOutputGain!=blocked;}
}
void* operator new(std::size_t n){if(observe)++news;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}void operator delete(void*p)noexcept{if(p&&observe)++deletes;std::free(p);}
void operator delete[](void*p)noexcept{::operator delete(p);}void operator delete(void*p,std::size_t)noexcept{::operator delete(p);}void operator delete[](void*p,std::size_t)noexcept{::operator delete(p);}
int main(){const auto saved=fpcr();auto m=std::make_unique<Models>();auto f=std::make_unique<Fixture>();*m={q::starData::modelData,{q::t::data0::frontData,q::t::data0::backData,q::t::data1::frontData,q::t::data1::backData}};
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);
        for(unsigned l=0;l<3;++l)for(unsigned r=0;r<3;++r)for(bool leftBad:{false,true}){
            prepare(*f,*m,l,r,1,0,127);fillAudio(*f,9);f->saved=f->state.value;const auto input=f->audio.value;
            q::require(mac::setPreparedMacAmpTarget(f->state.value[0],q::pe::AmpParameterId::cleanVolume,.81f));
            q::require(mac::setPreparedMacAmpTarget(f->state.value[1],q::pe::AmpParameterId::leadPresence,.7f));
            f->saved=f->state.value;f->expected=f->state.value;
            blocked=&gain(f->work.value.mono[leftBad?0:1].staged,leftBad?l:r);
            if(!leftBad){observe=true;const bool ok=mac::processPreparedMacAmpBlock32(f->referenceAudio[0].data(),m->view(),f->expected[0],f->referenceWork[0]);observe=false;
                q::require(ok);}
            std::memset(&f->work.value.mono[1],0xa5,sizeof(Work));const auto right=digest(f->work.value.mono[1]);
            const std::array<unsigned,3> old{calls[0],calls[1],calls[2]};
            observe=true;const bool ok=mac::processPreparedMacAmpStereoBlock32(f->audio.value[0].data(),f->audio.value[1].data(),m->view(),f->state.value,f->work.value);observe=false;
            expect(!ok&&same(f->saved,f->state.value)&&same(input,f->audio.value),"selected finite-false rolls back BOTH State/audio");
            bool count=true;for(unsigned a=0;a<3;++a)count&=calls[a]-old[a]==unsigned(l==a)+(leftBad?0u:unsigned(r==a));
            expect(count,"only expected L then optional R body called once each");
            if(leftBad){expect(digest(f->work.value.mono[1])==right,"left false never enters right MonoWork");++leftStops;}
            else {expect(same(f->work.value.candidate[0],f->expected[0])&&same(f->work.value.audio[0],f->referenceAudio[0])
                    &&!same(f->work.value.candidate[0],f->saved[0]),"left candidate completed exact independent mono before R finite-false");
                expect(f->work.value.mono[1].staged.lead.owner.controls.external[1].current==.7f,"right public/downstream actually ran before selected body refused");++rightFalse;}
            bool finite=true;for(const auto& a:f->work.value.audio)for(float x:a)finite&=std::isfinite(x);
            expect(finite,"all scratch audio stays finite;scan alone cannot propagate refusal");
            expect(f->intact()&&fpcr()==mode,"redzones and FPCR");
        }
    }fpcr(saved);expect(news==0&&deletes==0,"zero observed C++ new/delete in boundary mono/stereo calls");
    std::printf("checks=%u failures=%u right_finite_false=%u left_stop=%u d30_calls=%u star_calls=%u lead_calls=%u State_pair_bytes=%zu StereoWork_bytes=%zu new=%u delete=%u Source_calls=0\n",checks,failures,rightFalse,leftStops,calls[0],calls[1],calls[2],sizeof(States),sizeof(StereoWork),news.load(),deletes.load());return failures?1:0;
}
