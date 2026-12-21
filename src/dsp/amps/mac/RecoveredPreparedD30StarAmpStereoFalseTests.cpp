#include "PreparedD30StarAmpTestSupport.hpp"
#include "RecoveredMacStarActive.hpp"
#include <atomic>
#include <memory>
#include <new>

namespace {
using namespace preparedD30StarTest;
std::atomic<bool> countHeap{false};std::atomic<unsigned> news{0},deletes{0};
unsigned d30Calls=0,starCalls=0,checks=0,failures=0,rightFalseCases=0,leftStopCases=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL OWN stereo finite-false: %s\n",message);}}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
}
// Test-only link replacements; both real Active objects are excluded. These
// preserve finite audio and all arguments, and only reject the selected body.
// Not linked to production or the normal numerical tests.
namespace reloaded::dsp::amps::mac {
bool processD30ActiveBlock32(const float*,float*,const D30NativeControls&,D30ActiveLevels,
    const D30ModelData&,D30State&,GainState&,GainState&) noexcept {++d30Calls;return false;}
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,
    const StarModelData&,StarCoreState&,GainState&,GainState&) noexcept {++starCalls;return false;}
}
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){const auto saved=fpcr();
    for(std::uint64_t mode:{0ull,0x1000000ull}){fpcr(mode);
        for(unsigned right=0;right<2;++right){auto f=std::make_unique<Data>();prepare(*f,2,right,1,0,500+right);
            require(mac::setPreparedD30StarAmpTarget(f->state.value[0],pe::AmpParameterId::cleanVolume,.81f));
            require(mac::setPreparedD30StarAmpTarget(f->state.value[1],pe::AmpParameterId::cleanVolume,.27f));
            require(mac::setPreparedD30StarAmpTarget(f->state.value[1],pe::AmpParameterId::crunchGain,.74f));
            std::memcpy(&f->expected,&f->state.value,sizeof(States));f->referenceAudio=f->audio.value;
            countHeap=true;const bool left=mac::processPreparedD30StarAmpBlock32(f->referenceAudio[0].data(),modelData,f->expected[0],f->referenceWork[0]);countHeap=false;
            expect(left,"real left LeadPE accepts independently");snapshot(*f);const auto oldD30=d30Calls,oldStar=starCalls;
            countHeap=true;const bool ok=mac::processPreparedD30StarAmpStereoBlock32(f->audio.value[0].data(),f->audio.value[1].data(),modelData,f->state.value,f->work.value);countHeap=false;
            expect(!ok&&d30Calls==oldD30+unsigned(right==0)&&starCalls==oldStar+unsigned(right==1),"selected right D30/Star finite-false propagates through mono and stereo");++rightFalseCases;
            expect(same(f->state.value,f->saved)&&same(f->audio.value,f->savedAudio),"all67424 caller State and256audio bytes roll back");
            expect(same(f->work.value.candidate[0],f->expected[0])&&same(f->work.value.audio[0],f->referenceAudio[0])
                &&!same(f->work.value.candidate[0],f->state.value[0]),"left candidate really completed one exact real mono before right false");
            float mapped;require(mac::starGainTargetFromPhysical(.74f,mapped));
            expect(f->work.value.mono[1].staged.d30Owner.nativeCurrent[0]==.27f
                &&f->work.value.mono[1].staged.starOwner.nativeCurrent[0]==mapped,"right candidate both downstreams delivered new values before selected finite false");
            bool finite=true;for(const auto& channel:f->work.value.audio)for(float x:channel)finite&=std::isfinite(x);
            for(float x:f->work.value.mono[1].audio)finite&=std::isfinite(x);
            expect(finite,"all scratch audio remains finite; audio scan alone cannot reject");
            expect(f->intact()&&fpcr()==mode,"finite-right-false canaries and inherited FPCR");
        }
        for(unsigned left=0;left<2;++left){auto f=std::make_unique<Data>();prepare(*f,left,1-left,0,1,510+left);snapshot(*f);
            std::memset(&f->work.value.mono[1],0xa5,sizeof(MonoWork));const auto oldRight=f->work.value.mono[1];const auto oldD30=d30Calls,oldStar=starCalls;
            countHeap=true;const bool ok=mac::processPreparedD30StarAmpStereoBlock32(f->audio.value[0].data(),f->audio.value[1].data(),modelData,f->state.value,f->work.value);countHeap=false;
            expect(!ok&&d30Calls==oldD30+unsigned(left==0)&&starCalls==oldStar+unsigned(left==1),"left finite-false stops before opposite right stand-in");++leftStopCases;
            expect(same(f->state.value,f->saved)&&same(f->audio.value,f->savedAudio)&&same(f->work.value.mono[1],oldRight),"left false preserves caller pair/audio and never enters right mono Work");
            expect(f->intact()&&fpcr()==mode,"left finite-false redzones and FPCR");
        }
    }
    fpcr(saved);expect(news==0&&deletes==0,"zero ordinary C++ new/delete during observed processing");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"d30_stand_in_calls\":%u,\"star_stand_in_calls\":%u,\"right_finite_false_cases\":%u,\"left_finite_false_stop_cases\":%u,\"new\":%u,\"delete\":%u,\"state_pair_bytes\":%zu,\"Stereo_Work_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"scope\":\"OWN_separate_link_stereo_finite_false_glue_only\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,d30Calls,starCalls,rightFalseCases,leftStopCases,news.load(),deletes.load(),sizeof(States),sizeof(StereoWork));
    return failures?1:0;
}
