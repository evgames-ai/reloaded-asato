#include "RecoveredPreparedMixedAmpStereo.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include <atomic>
#include <chrono>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN mixed stereo tests require Apple ARM64.
#endif
namespace {
using namespace preparedMixedTest;
using States=std::array<mac::PreparedMixedAmpState,2>;
using Audio=std::array<std::array<float,32>,2>;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,pairs=0,references=0,cases=0,rejections=0,lateRight=0;
const char* phase="start";
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool b,const char* m){++checks;if(!b){++failures;if(failures<20)std::fprintf(stderr,"FAIL [%s] %s\n",phase,m);}}
void bytes(const void* a,const void* b,std::size_t n,const char* m){const bool eq=std::memcmp(a,b,n)==0;expect(eq,m);
    if(!eq&&failures<20){auto* x=static_cast<const unsigned char*>(a);auto* y=static_cast<const unsigned char*>(b);
        for(std::size_t i=0;i<n;++i)if(x[i]!=y[i]){std::fprintf(stderr," first differing byte %zu: %02x != %02x\n",i,x[i],y[i]);break;}}}
// Allocate this entire record before counting; Work133,920B is OFF-STACK.
struct PairFixture {
    Guarded<States> state;
    Guarded<mac::PreparedMixedAmpStereoWork> work;
    Guarded<Audio> audio;
    States expected;
    States saved;
    std::array<mac::PreparedMixedAmpWork,2> referenceWork;
    Audio referenceAudio;
    bool intact()const{return state.intact()&&work.intact()&&audio.intact();}
};
void initialize(PairFixture& f,unsigned lm,unsigned lp,unsigned rm,unsigned rp,unsigned seed,bool extraRamps=false){
    auto source=std::make_unique<Fixture>();
    prepare(*source,lm,lp,100+seed*3);std::memcpy(&f.state.value[0],&source->state.value,sizeof(source->state.value));f.audio.value[0]=source->audio.value;
    prepare(*source,rm,rp,105+seed*3);std::memcpy(&f.state.value[1],&source->state.value,sizeof(source->state.value));f.audio.value[1]=source->audio.value;
    for(unsigned ch=0;ch<2;++ch){auto& s=f.state.value[ch];
        require(mac::setPreparedMixedAmpTarget(s,pe::AmpParameterId::cleanVolume,ch?.67f:.31f));
        require(mac::setPreparedMixedAmpTarget(s,pe::AmpParameterId::cleanMaster,ch?.17f:.83f));
        require(mac::setPreparedMixedAmpTarget(s,pe::AmpParameterId::crunchGain,ch?.81f:.27f));
        require(mac::setPreparedMixedAmpTarget(s,pe::AmpParameterId::crunchMaster,ch?.19f:.73f));
        require(mac::setPreparedMixedAmpTarget(s,pe::AmpParameterId::leadMaster,ch?.29f:.53f));
        s.starOwner.publicStar[0].ownerBytes[0]=std::byte((seed+ch*37)&255);
        if(extraRamps)for(unsigned m=0;m<3;++m)s.router.modelFade[m]={.07f*float(1+m+ch),.11f*float(2+m+ch),float(128+32*m)};
    }
    std::memcpy(&f.expected,&f.state.value,sizeof(f.expected));f.referenceAudio=f.audio.value;
}
bool pair(PairFixture& f){countHeap=true;
    const bool ok=mac::processPreparedMixedAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[1].data(),modelData,f.state.value,f.work.value);
    countHeap=false;++pairs;return ok;}
void compare(PairFixture& f,std::uint64_t mode){
    countHeap=true;
    const bool l=mac::processPreparedMixedAmpBlock32(f.referenceAudio[0].data(),modelData,f.expected[0],f.referenceWork[0]);
    const bool r=mac::processPreparedMixedAmpBlock32(f.referenceAudio[1].data(),modelData,f.expected[1],f.referenceWork[1]);
    countHeap=false;references+=2;const bool ok=pair(f);
    expect(l&&r&&ok,"two independently owned mono references and real stereo helper accept");
    if(l&&r&&ok){bytes(&f.state.value,&f.expected,sizeof(f.expected),"all66,704 caller State bytes match two independent monos");
        bytes(&f.audio.value,&f.referenceAudio,sizeof(f.referenceAudio),"all256 L/R audio bytes match without channel cloning or swap");}
    expect(f.intact(),"State/Work/audio redzones intact");expect(fpcr()==mode,"stereo helper/reference preserve caller FPCR");
}
void refresh(PairFixture& f,unsigned serial){std::uint32_t w=0x8161b52du+serial*7919u;
    for(unsigned ch=0;ch<2;++ch)for(unsigned i=0;i<32;++i)f.audio.value[ch][i]=f.referenceAudio[ch][i]=random(w,ch?.17f:.11f);}
void runCase(unsigned lm,unsigned lp,unsigned rm,unsigned rp,unsigned serial,unsigned blocks,bool extra,std::uint64_t mode){
    auto f=std::make_unique<PairFixture>();initialize(*f,lm,lp,rm,rp,serial,extra);++cases;
    expect(!same(f->state.value[0],f->state.value[1])&&!same(f->audio.value[0],f->audio.value[1]),"case has distinct channel controls/history/audio");
    expect(f->state.value[0].router.alignment[0].writeIndex!=f->state.value[1].router.alignment[0].writeIndex
        &&f->state.value[0].lead.alignment.writeIndex!=f->state.value[1].lead.alignment.writeIndex,"left/right outer and Lead internal cursors are deliberately distinct");
    for(unsigned block=0;block<blocks;++block){refresh(*f,serial*31+block);compare(*f,mode);}
}
void realCases(std::uint64_t mode){unsigned serial=0;
    for(unsigned lm=0;lm<3;++lm)for(unsigned rm=0;rm<3;++rm)
        for(unsigned lp=0;lp<2;++lp)for(unsigned rp=0;rp<2;++rp)
            runCase(lm,lp,rm,rp,serial++,6,false,mode); //36 cross products
    for(unsigned model=0;model<3;++model)for(unsigned path=0;path<2;++path)
        runCase(model,path,model,path,serial++,12,true,mode); //6 equal pairs, distinct histories/ramps
}
void lateRightRejects(std::uint64_t mode){
    for(unsigned kind=0;kind<3;++kind){auto f=std::make_unique<PairFixture>();initialize(*f,0,1,2,0,100+kind);
        // All objects/live spans remain valid. These are defensive negatives,
        // outside a valid prepared/finite-input domain, not new Source behavior.
        if(kind==0)f->state.value[1].starOwner.mono[0].mode=7;
        if(kind==1)f->state.value[1].router.pending=2;
        if(kind==2)f->audio.value[1][7]=std::numeric_limits<float>::quiet_NaN();
        std::memcpy(&f->expected,&f->state.value,sizeof(f->expected));f->referenceAudio=f->audio.value;
        countHeap=true;const bool leftAccepted=mac::processPreparedMixedAmpBlock32(f->referenceAudio[0].data(),modelData,f->expected[0],f->referenceWork[0]);countHeap=false;++references;
        std::memcpy(&f->saved,&f->state.value,sizeof(f->saved));const auto input=f->audio.value;
        expect(leftAccepted,"independent real left is admissible before right guard rejection");
        expect(!pair(*f),"right rejection propagates after accepted left candidate");++rejections;++lateRight;
        expect(same(f->state.value,f->saved)&&same(f->audio.value,input),"late right failure preserves every byte of both caller States and audio spans");
        bytes(&f->work.value.candidate[0],&f->expected[0],sizeof(f->expected[0]),"left candidate really advanced to independent successful mono result");
        expect(f->work.value.candidate[0].router.alignment[0].writeIndex==((f->state.value[0].router.alignment[0].writeIndex+32)&127)
            &&f->work.value.candidate[0].otherPublic[0].dirty==0,"left ring/control tick occurred, not preflight early exit");
        expect(same(f->work.value.candidate[1],f->state.value[1]),"rejected mono right itself did not commit its candidate");
        expect(f->intact()&&fpcr()==mode,"late rejection canaries/FPCR");
    }
}
void spanGuards(std::uint64_t mode){auto f=std::make_unique<PairFixture>();initialize(*f,1,0,2,1,200);
    std::memcpy(&f->saved,&f->state.value,sizeof(f->saved));const auto audio=f->audio.value;
    auto savedWork=std::make_unique<mac::PreparedMixedAmpStereoWork>();
    auto reject=[&](float* l,float* r,const StarModelData& model=modelData){std::memcpy(savedWork.get(),&f->work.value,sizeof(*savedWork));
        countHeap=true;const bool ok=mac::processPreparedMixedAmpStereoBlock32(l,r,model,f->state.value,f->work.value);countHeap=false;++pairs;++rejections;
        expect(!ok,"invalid/overlapping raw span rejects before any write");
        expect(same(f->state.value,f->saved)&&same(f->audio.value,audio)
            &&same(f->work.value,*savedWork)&&f->intact(),"preflight rejection changes no caller or Work byte");};
    auto* l=f->audio.value[0].data();auto* r=f->audio.value[1].data();
    reject(nullptr,r);reject(l,nullptr);reject(l,l);
    std::array<float,64> overlapping{};for(unsigned i=0;i<64;++i)overlapping[i]=float(i)*.01f;const auto overlapBefore=overlapping;
    reject(overlapping.data(),overlapping.data()+16);expect(same(overlapping,overlapBefore),"two valid overlapping32-float subspans remain untouched");
    alignas(float)std::array<unsigned char,132> misaligned{};const auto before=misaligned;
    reject(reinterpret_cast<float*>(misaligned.data()+1),r);expect(same(misaligned,before),"misaligned negative raw pointer is not dereferenced");
    reject(l,reinterpret_cast<float*>(UINTPTR_MAX-63u));
    reject(f->state.value[0].starNeural.condition.currentScale.data(),r);
    reject(l,f->work.value.audio[1].data());
    reject(f->work.value.candidate[0].clean.neural.condition.currentScale.data(),r);
    auto mutableModel=std::make_unique<StarModelData>(modelData);auto savedModel=std::make_unique<StarModelData>(*mutableModel);
    reject(mutableModel->network.input.data(),r,*mutableModel);
    expect(same(*mutableModel,*savedModel),"valid OWN mutable-model array alias rejects without const-casting static data");
    // State pair is the real, live candidate member; no forged typed references.
    std::memcpy(&f->work.value.candidate,&f->state.value,sizeof(f->state.value));
    std::memcpy(savedWork.get(),&f->work.value,sizeof(*savedWork));
    countHeap=true;const bool alias=mac::processPreparedMixedAmpStereoBlock32(l,r,modelData,f->work.value.candidate,f->work.value);countHeap=false;++pairs;++rejections;
    expect(!alias&&same(f->work.value,*savedWork)&&same(f->audio.value,audio),"live State-pair/Work containment alias rejects before copying");
    expect(fpcr()==mode,"span guards preserve FPCR");
}
void diagnostics(std::uint64_t mode,double& maxUs){auto f=std::make_unique<PairFixture>();initialize(*f,1,0,2,1,300);
    for(unsigned i=0;i<8;++i){const auto t=std::chrono::steady_clock::now();const bool ok=pair(*f);const auto end=std::chrono::steady_clock::now();
        expect(ok&&fpcr()==mode&&f->intact(),"bounded diagnostic pair accepts");const double us=std::chrono::duration<double,std::micro>(end-t).count();if(us>maxUs)maxUs=us;}}
std::array<std::uint64_t,6> modelHashes(){return {{hash(&modelData,sizeof(modelData)),hash(&pe::d30ModelData(),sizeof(pe::D30ModelData)),
    hash(&pe::leadFrontModelData(),sizeof(pe::LeadFrontModelData)),hash(&pe::leadBackModelData(),sizeof(pe::LeadBackModelData)),
    hash(&pe::leadAlternateFrontModelData(),sizeof(pe::LeadAlternateFrontModelData)),hash(&pe::leadAlternateBackModelData(),sizeof(pe::LeadAlternateBackModelData))}};}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t a){if(countHeap.load(std::memory_order_relaxed))++news;void* p=nullptr;if(posix_memalign(&p,static_cast<std::size_t>(a),n?n:1)!=0)throw std::bad_alloc();return p;}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;const auto modelsBefore=modelHashes();double maxUs=0;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);expect(fpcr()==mode,"test installs FPCR0/FZ1");
        phase="36cross+6equal";realCases(mode);phase="late right";lateRightRejects(mode);phase="span guards";spanGuards(mode);phase="diagnostic";diagnostics(mode,maxUs);}
    expect(news==0&&deletes==0,"zero counted new/delete for stereo/mono/reference entries");expect(modelHashes()==modelsBefore,"all399128 shared model bytes immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"pair_entries\":%llu,\"independent_mono_references\":%llu,\"positive_cases\":%llu,\"cross_product_cases_each_FPmode\":36,\"equal_cases_each_FPmode\":6,\"rejections\":%llu,\"late_right_rejections\":%llu,\"new\":%llu,\"delete\":%llu,\"State_pair_bytes\":%zu,\"Stereo_Work_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"diagnostic_max_pair_us\":%.3f,\"is_WCET\":false,\"new_original_calls\":0,\"scope\":\"OWN_prepared_amp_pair_only\"}\n",
        failures?"false":"true",checks,failures,pairs,references,cases,rejections,lateRight,news.load(),deletes.load(),sizeof(States),sizeof(mac::PreparedMixedAmpStereoWork),maxUs);
    return failures?1:0;
}
