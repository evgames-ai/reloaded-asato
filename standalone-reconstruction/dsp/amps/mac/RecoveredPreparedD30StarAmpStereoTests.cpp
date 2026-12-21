#include "PreparedD30StarAmpTestSupport.hpp"
#include "RecoveredMacD30Model.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared D30/Star stereo qualification requires Apple ARM64.
#endif
namespace {
using namespace preparedD30StarTest;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,stereoEntries=0,monoReferences=0,comparisonPairs=0,rejections=0;
unsigned long long rightFailures=0,leftStops=0,masterPairs=0;
const char* phase="startup";
struct Observe {Observe(){countHeap=true;}~Observe(){countHeap=false;}};
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<20)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
template<class T>auto digest(const T& object){std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> d{};CC_SHA256(&object,sizeof(object),d.data());return d;}
bool process(Data& f){Observe observe;++stereoEntries;return mac::processPreparedD30StarAmpStereoBlock32(f.audio.value[0].data(),f.audio.value[1].data(),modelData,f.state.value,f.work.value);}
void event(Data& f,unsigned channel,unsigned id,float value){
    bool a,b;{Observe observe;a=mac::setPreparedD30StarAmpTarget(f.state.value[channel],static_cast<pe::AmpParameterId>(id),value);
        b=mac::setPreparedD30StarAmpTarget(f.expected[channel],static_cast<pe::AmpParameterId>(id),value);}
    expect(a&&b,"real channel event accepted by its independent mono owner");
}
void compare(Data& f,std::uint64_t mode){
    std::memcpy(&f.referenceAudio,&f.audio.value,sizeof(f.referenceAudio));bool left,right=false;
    {Observe observe;++monoReferences;left=mac::processPreparedD30StarAmpBlock32(f.referenceAudio[0].data(),modelData,f.expected[0],f.referenceWork[0]);
        if(left){++monoReferences;right=mac::processPreparedD30StarAmpBlock32(f.referenceAudio[1].data(),modelData,f.expected[1],f.referenceWork[1]);}}
    const bool ok=process(f);expect(left&&right&&ok,"both admitted independent monos and stereo transaction accept");
    if(left&&right&&ok){++comparisonPairs;expect(same(f.state.value,f.expected),"all67424 State pair bytes match two independent real monos");expect(same(f.audio.value,f.referenceAudio),"all64 audio words match exactly");}
    expect(f.intact()&&fpcr()==mode,"pair/redzones and inherited FPCR preserved");
}
void corpus(std::uint64_t mode){
    for(unsigned l=0;l<3;++l)for(unsigned r=0;r<3;++r)for(unsigned lp=0;lp<2;++lp)for(unsigned rp=0;rp<2;++rp){
        auto f=std::make_unique<Data>();prepare(*f,l,r,lp,rp,100+l*16+r*4+lp*2+rp);
        for(unsigned tick=0;tick<12;++tick){
            if(tick==2){event(*f,0,0,.81f);event(*f,1,0,.26f);event(*f,0,5,.74f);event(*f,1,14,.29f);}
            if(tick==4){event(*f,0,4,-6);event(*f,1,12,-4);event(*f,0,22,-3);}
            if(tick==6){event(*f,0,23,float((l+1)%3));event(*f,1,23,float((r+2)%3));}
            refresh(*f,1000+l*100+r*40+tick);compare(*f,mode);
        }
    }
}
void masters(std::uint64_t mode){
    auto f=std::make_unique<Data>();prepare(*f,0,1,1,0,200);
    for(unsigned ch=0;ch<2;++ch){event(*f,ch,3,ch?.76f:.91f);event(*f,ch,6,ch?.87f:.66f);event(*f,ch,13,ch?.72f:.83f);}
    for(unsigned tick=1;tick<=257;++tick){refresh(*f,2000+tick);compare(*f,mode);++masterPairs;
        for(unsigned ch=0;ch<2;++ch){const auto& s=f->state.value[ch];
            if(tick<=256)expect(s.d30Owner.publicD30[3].remaining==256-tick,"each D30 consumes exactly one publicMaster tick per stereo quantum");
            if(tick<=96)expect(s.starOwner.mono[1].remaining==96-tick&&s.leadMaster.remaining==96-tick,"each channel Star/Lead consumes one independent96 tick");
            if(tick==257)expect(!s.d30Owner.publicD30[3].dirty&&s.d30Owner.nativeCurrent[2]==(ch?.76f:.91f),"both D30 exact endpoints delivered after256 additions");
        }
    }
}
void rightRejections(std::uint64_t mode){
    for(unsigned which=0;which<3;++which){auto f=std::make_unique<Data>();prepare(*f,2,which==2?1:0,1,0,300+which);
        event(*f,0,0,.81f);snapshot(*f);f->expected=f->state.value;f->referenceAudio=f->audio.value;
        bool l;{Observe observe;++monoReferences;l=mac::processPreparedD30StarAmpBlock32(f->referenceAudio[0].data(),modelData,f->expected[0],f->referenceWork[0]);}
        expect(l,"left real Lead accepts independently before right rejection");
        if(which==0)f->audio.value[1][17]=std::numeric_limits<float>::quiet_NaN();
        else if(which==1)f->state.value[1].d30Owner.publicD30[3].steps=255;
        else f->state.value[1].starOwner.mono[1].steps=95;
        snapshot(*f);expect(!process(*f)&&same(f->state.value,f->saved)&&same(f->audio.value,f->savedAudio),"right rejection rolls back both caller States and both audio channels");++rejections;++rightFailures;
        expect(same(f->work.value.candidate[0],f->expected[0])&&same(f->work.value.audio[0],f->referenceAudio[0])
            &&!same(f->work.value.candidate[0],f->state.value[0]),"left candidate really completed exactly one independent mono before right failed");
        expect(f->intact()&&fpcr()==mode,"right failure preserves redzones/FPCR");
    }
}
void leftStop(std::uint64_t mode){
    auto f=std::make_unique<Data>();prepare(*f,0,1,0,1,310);
    std::memset(&f->work.value.mono[1],0xa5,sizeof(MonoWork));const auto oldRightWork=f->work.value.mono[1];
    f->audio.value[0][3]=std::numeric_limits<float>::quiet_NaN();snapshot(*f);
    expect(!process(*f)&&same(f->state.value,f->saved)&&same(f->audio.value,f->savedAudio),"left rejection preserves entire caller pair/audio");++rejections;++leftStops;
    expect(same(f->work.value.mono[1],oldRightWork)&&same(f->work.value.candidate[1],f->state.value[1]),"left false prevents any right mono call");
    expect(f->intact()&&fpcr()==mode,"left stop redzones/FPCR");
}
void aliases(std::uint64_t mode){
    auto f=std::make_unique<Data>();prepare(*f,0,1,0,1,400);snapshot(*f);bool accepted;
    for(unsigned kind=0;kind<3;++kind){
        float* l=kind==1?f->state.value[0].router.alignment[0].samples.data():f->audio.value[0].data();
        float* r=kind==0?l:(kind==2?f->work.value.audio[1].data():f->audio.value[1].data());
        {Observe observe;++stereoEntries;accepted=mac::processPreparedD30StarAmpStereoBlock32(l,r,modelData,f->state.value,f->work.value);}
        expect(!accepted&&same(f->state.value,f->saved)&&same(f->audio.value,f->savedAudio),"same audio/State audio/Work audio overlaps reject before stores");++rejections;
    }
    {
        Guarded<std::array<float,64>> large;const auto old=large.value;
        {Observe observe;++stereoEntries;accepted=mac::processPreparedD30StarAmpStereoBlock32(large.value.data(),large.value.data()+16,modelData,f->state.value,f->work.value);}
        expect(!accepted&&same(large.value,old)&&large.intact(),"two legitimate32 spans overlapping within64-float array reject");++rejections;
    }
    {
        std::memcpy(&f->work.value.candidate,&f->state.value,sizeof(States));auto old=std::make_unique<StereoWork>();std::memcpy(old.get(),&f->work.value,sizeof(StereoWork));
        {Observe observe;++stereoEntries;accepted=mac::processPreparedD30StarAmpStereoBlock32(f->audio.value[0].data(),f->audio.value[1].data(),modelData,f->work.value.candidate,f->work.value);}
        expect(!accepted&&same(*old,f->work.value)&&same(f->audio.value,f->savedAudio),"live pair inside StereoWork rejects before stores");++rejections;
    }
    {
        auto model=std::make_unique<pe::StarModelData>(modelData);const auto old=digest(*model);
        {Observe observe;++stereoEntries;accepted=mac::processPreparedD30StarAmpStereoBlock32(model->hyperBias.data(),f->audio.value[1].data(),*model,f->state.value,f->work.value);}
        expect(!accepted&&digest(*model)==old&&same(f->state.value,f->saved),"live mutable model audio subobject overlap rejected without model writes");++rejections;
    }
    expect(f->intact()&&fpcr()==mode,"alias guards preserve redzones and FPCR");
}
} // namespace
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;const auto d30=digest(mac::macD30ModelData()),star=digest(modelData),lf=digest(pe::leadFrontModelData()),lb=digest(pe::leadBackModelData());
    const auto af=digest(pe::leadAlternateFrontModelData()),ab=digest(pe::leadAlternateBackModelData());
    for(std::uint64_t mode:{0ull,0x1000000ull}){fpcr(mode);phase="3x3models/2x2paths";corpus(mode);phase="six independent Masters";masters(mode);
        phase="right failure";rightRejections(mode);phase="left stop";leftStop(mode);phase="legitimate overlaps";aliases(mode);}
    phase="final";expect(d30==digest(mac::macD30ModelData())&&star==digest(modelData)&&lf==digest(pe::leadFrontModelData())&&lb==digest(pe::leadBackModelData())
        &&af==digest(pe::leadAlternateFrontModelData())&&ab==digest(pe::leadAlternateBackModelData()),"all six model SHA256 values preserved");
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during observed wrapper/mono/event calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"stereo_entries\":%llu,\"mono_reference_entries\":%llu,\"comparison_pairs\":%llu,\"rejection_entries\":%llu,\"right_rejection_cases\":%llu,\"left_stop_cases\":%llu,\"master_comparison_pairs\":%llu,\"new\":%llu,\"delete\":%llu,\"state_pair_bytes\":%zu,\"Stereo_Work_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"qualification\":\"OWN_L_then_R_prepared_D30Star_pair_transaction_not_Source_stereo_or_Native\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,stereoEntries,monoReferences,comparisonPairs,rejections,rightFailures,leftStops,masterPairs,news.load(),deletes.load(),sizeof(States),sizeof(StereoWork));
    return failures?1:0;
}
