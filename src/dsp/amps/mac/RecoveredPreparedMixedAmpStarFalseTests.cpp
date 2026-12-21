#include "PreparedMixedAmpTestSupport.hpp"
#include <atomic>
#include <limits>
#include <new>

namespace {
std::atomic<bool> countHeap{false};std::atomic<unsigned> news{0},deletes{0};
unsigned ownFaultMode=0,standInCalls=0,checks=0,failures=0;
void expect(bool b,const char* m){++checks;if(!b){++failures;std::fprintf(stderr,"FAIL OWN fault glue: %s\n",m);}}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
}
// Test-only link replacement: NEVER linked into production/normal tests. A
// finite false cannot be mistaken for a successful pass-through. Modes1/2 are
// OWN boundary corruption negatives, outside the admitted finite-arithmetic
// source domain, solely to exercise typed post-body GainState checks.
namespace reloaded::dsp::amps::mac {
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,
    const StarModelData&,StarCoreState&,GainState& outputGain,GainState& polarityGain) noexcept {
    ++standInCalls;
    if(ownFaultMode==0)return false;
    if(ownFaultMode==1)outputGain.current=std::numeric_limits<float>::infinity();
    else polarityGain.remainingSamples=std::numeric_limits<float>::infinity();
    return true;
}
}
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){using namespace preparedMixedTest;const auto saved=fpcr();
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);
        for(ownFaultMode=0;ownFaultMode<3;++ownFaultMode){Fixture f;prepare(f,1,0,700+ownFaultMode);
            expect(mac::setPreparedMixedAmpTarget(f.state.value,pe::AmpParameterId::cleanVolume,.81f),"earlier PE event accepted");
            const auto before=f.state.value;const auto audio=f.audio.value;const auto callsBefore=standInCalls;
            countHeap=true;const bool ok=mac::processPreparedMixedAmpBlock32(f.audio.value.data(),modelData,f.state.value,f.work.value);countHeap=false;
            expect(!ok,"Star false/typed postgain failure propagates despite finite branch audio");
            expect(standInCalls==callsBefore+1,"selected Star callback invoked once");
            expect(same(f.state.value,before)&&same(f.audio.value,audio)&&f.intact(),"complete caller State/audio rollback with canaries");
            expect(f.work.value.staged.otherPublic[0].dirty==0&&f.work.value.staged.cleanControls.volume==.81f,"earlier PE delivery occurred in Work before later rejection");
            bool finiteAudio=true;for(float v:f.work.value.audio)finiteAudio&=std::isfinite(v);
            expect(finiteAudio,"post-router audio remains finite: output scan alone cannot pass this test");
            expect(fpcr()==mode,"fault bridge preserves FPCR");
        }
    }
    fpcr(saved);expect(news==0&&deletes==0,"zero counted new/delete");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"stand_in_calls\":%u,\"finite_false_calls\":2,\"own_corruption_negatives\":4,\"new\":%u,\"delete\":%u,\"fpcr_modes\":[0,16777216],\"scope\":\"OWN_separate_link_glue_only\",\"original_calls\":0}\n",failures?"false":"true",checks,failures,standInCalls,news.load(),deletes.load());
    return failures?1:0;
}
