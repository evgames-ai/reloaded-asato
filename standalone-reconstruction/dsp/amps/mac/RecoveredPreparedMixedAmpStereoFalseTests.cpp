#include "RecoveredPreparedMixedAmpStereo.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include <atomic>
#include <memory>
#include <new>

namespace {
std::atomic<bool> countHeap{false};std::atomic<unsigned> news{0},deletes{0};
unsigned calls=0,checks=0,failures=0;
void expect(bool b,const char* m){++checks;if(!b){++failures;std::fprintf(stderr,"FAIL finite stereo false: %s\n",m);}}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
}
// Test-only separate-link stand-in. Positive numerical tests link REAL Active.
// Do not link this source into production or the positive test executable.
namespace reloaded::dsp::amps::mac {
bool processStarActiveBlock32(const float*,float*,const StarNativeControls&,float,
    const StarModelData&,StarCoreState&,GainState&,GainState&) noexcept {++calls;return false;}
}
namespace {
using namespace preparedMixedTest;
using States=std::array<mac::PreparedMixedAmpState,2>;
using Audio=std::array<std::array<float,32>,2>;
struct Data {
    Guarded<States> state;
    Guarded<mac::PreparedMixedAmpStereoWork> work;
    Guarded<Audio> audio;
    mac::PreparedMixedAmpState expectedLeft;
    States saved;
    mac::PreparedMixedAmpWork referenceWork;
    std::array<float,32> expectedLeftAudio;
};
}
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){const auto saved=fpcr();
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);
        for(unsigned left:{0u,2u}){auto f=std::make_unique<Data>();auto source=std::make_unique<Fixture>();
            prepare(*source,left,1,410+left);std::memcpy(&f->state.value[0],&source->state.value,sizeof(source->state.value));f->audio.value[0]=source->audio.value;
            prepare(*source,1,0,430+left);std::memcpy(&f->state.value[1],&source->state.value,sizeof(source->state.value));f->audio.value[1]=source->audio.value;
            require(mac::setPreparedMixedAmpTarget(f->state.value[0],pe::AmpParameterId::cleanVolume,.83f));
            std::memcpy(&f->expectedLeft,&f->state.value[0],sizeof(f->expectedLeft));f->expectedLeftAudio=f->audio.value[0];
            countHeap=true;const bool l=mac::processPreparedMixedAmpBlock32(f->expectedLeftAudio.data(),modelData,f->expectedLeft,f->referenceWork);countHeap=false;
            expect(l,"real left Clean/Lead mono accepts independently");
            std::memcpy(&f->saved,&f->state.value,sizeof(f->saved));const auto audio=f->audio.value;const auto before=calls;
            countHeap=true;const bool ok=mac::processPreparedMixedAmpStereoBlock32(f->audio.value[0].data(),f->audio.value[1].data(),modelData,f->state.value,f->work.value);countHeap=false;
            expect(!ok&&calls==before+1,"finite false on selected RIGHT Star propagates through both wrappers");
            expect(same(f->state.value,f->saved)&&same(f->audio.value,audio),"every caller66,704State+256audio byte remains unchanged");
            expect(same(f->work.value.candidate[0],f->expectedLeft)&&same(f->work.value.audio[0],f->expectedLeftAudio),"left candidate progressed exactly to real independent success before right failure");
            expect(!same(f->work.value.candidate[0],f->state.value[0])&&f->work.value.candidate[0].otherPublic[0].dirty==0,"left actually ticked control/ring/neural state");
            bool finite=true;for(const auto& channel:f->work.value.audio)for(float v:channel)finite&=std::isfinite(v);
            for(float v:f->work.value.mono[1].audio)finite&=std::isfinite(v);
            expect(finite,"all scratch output remains finite; a nonfinite scan alone cannot reject this case");
            expect(f->state.intact()&&f->work.intact()&&f->audio.intact()&&fpcr()==mode,"heap-allocated Work redzones/FPCR intact");
        }
    }
    fpcr(saved);expect(news==0&&deletes==0,"zero counted new/delete");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"right_finite_false_calls\":%u,\"new\":%u,\"delete\":%u,\"fpcr_modes\":[0,16777216],\"Stereo_Work_bytes\":%zu,\"scope\":\"OWN_separate_link_right_false_glue_only\",\"new_original_calls\":0}\n",failures?"false":"true",checks,failures,calls,news.load(),deletes.load(),sizeof(mac::PreparedMixedAmpStereoWork));
    return failures?1:0;
}
