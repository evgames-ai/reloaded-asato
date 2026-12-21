#include "RecoveredMacLeadPath0Conditioner.hpp"
#include "RecoveredMacLeadPath0ProjectionReset.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

extern "C" void ownedMacLeadPath0ConditionerReference(const float*,const void* const*,unsigned,unsigned) noexcept;
extern "C" void ownedMacLeadPath0ProjectionResetReference(const void* const*,unsigned) noexcept;
namespace {
namespace amps=reloaded::dsp::amps;namespace mac=amps::mac;
using amps::LeadFrontModelData;using amps::LeadBackModelData;using State=amps::LeadNeuralState;
#include "../LeadFrontModelData.inc"
#include "../LeadBackModelData.inc"
struct ModelPin{const char* field;unsigned words;const char* sha;};
#include "MacLeadPath0ModelPins.inc"
struct Models{LeadFrontModelData front;LeadBackModelData back;};
using Digest=std::array<unsigned char,32>;
static_assert(sizeof(State)==5696&&offsetof(State,features)==5312&&offsetof(State,hyperScratch)==5440);
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,frontCases=0,backCases=0,rejected=0,comparedBytes=0,nonfusedWords=0,resetStates=0,nonzeroTargets=0,uniqueResetInputs=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
bool digestEqual(const void* p,std::size_t n,const char* expected){const auto d=digest(p,n);char s[65]{};for(unsigned i=0;i<32;++i)std::snprintf(s+i*2,3,"%02x",d[i]);return std::strcmp(s,expected)==0;}
float word(std::uint32_t v){return std::bit_cast<float>(v);}
float sample(unsigned i,unsigned seed){const auto x=1664525u*(i+seed*101u)+1013904223u;return (static_cast<int>((x>>8)&4095u)-2048)*0x1p-13f;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x73);after.fill(0xc9);}
    bool intact()const{for(auto v:before)if(v!=0x73)return false;for(auto v:after)if(v!=0xc9)return false;return true;}
};
State initial(unsigned seed){
    State s{};auto& c=s.condition;
    for(unsigned i=0;i<288;++i){c.targetScale[i]=word(0x7fc10000u+i);c.targetOffset[i]=word(0xffc10000u+i);
        c.currentScale[i]=word(0x7fc20000u+i);c.currentOffset[i]=word(0xffc20000u+i);}
    for(unsigned i=0;i<48;++i)s.recurrent.hidden[i]=word(0x7fc30000u+i);
    for(unsigned i=0;i<128;++i)s.recurrent.scratch[i]=word(0xffc30000u+i);
    for(unsigned i=0;i<32;++i)s.features[i]=sample(i,seed);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=sample(i+32,seed);return s;
}
template<unsigned N>std::array<float,N> raw(unsigned id){
    std::array<float,N> a{};
    for(unsigned i=0;i<N;++i){
        if(id==0)a[i]=0.f;else if(id==1)a[i]=-0.f;
        else if(id==2)a[i]=word((i+1u)|((i&1u)<<31));
        else if(id<3+N)a[i]=i==id-3?1.f:0.f;
        else a[i]=sample(i,id)*8.f;
    }return a;
}
template<class Model>void reference(const float* in,unsigned inputs,unsigned layers,const Model& m,State& s){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),s.condition.targetScale.data(),s.condition.targetOffset.data()};
    ownedMacLeadPath0ConditionerReference(in,p,inputs,layers);
}
bool preserved(const State& a,const State& b,unsigned targets){
    const auto* x=reinterpret_cast<const unsigned char*>(&a);const auto* y=reinterpret_cast<const unsigned char*>(&b);
    for(unsigned i=0;i<sizeof(State);++i){
        const bool writes=i<targets*4||(i>=1152&&i<1152+targets*4)||i>=5312;
        if(!writes&&x[i]!=y[i])return false;
    }return true;
}
bool finiteWritten(const State& s,unsigned targets){
    for(unsigned i=0;i<targets;++i)if(!std::isfinite(s.condition.targetScale[i])||!std::isfinite(s.condition.targetOffset[i]))return false;
    for(float x:s.features)if(!std::isfinite(x))return false;for(float x:s.hyperScratch)if(!std::isfinite(x))return false;return true;
}
float nonfused(float a,float b,float c){float product,result;asm volatile("fmul %s0,%s2,%s3\nfadd %s1,%s0,%s4":"=&w"(product),"=&w"(result):"w"(a),"w"(b),"w"(c));return result;}
template<unsigned Layers,class Model>void witnessProjection(const Model& m,const State& s){
    for(unsigned layer=0;layer<Layers;++layer)for(unsigned o=0;o<96;++o){
        float wrong=m.scaleBias[layer*96+o];
        for(unsigned f=0;f<32;++f)wrong=nonfused(s.features[f],m.scaleMatrix[layer*3072+f*96+o],wrong);
        nonfusedWords+=std::bit_cast<std::uint32_t>(wrong)!=std::bit_cast<std::uint32_t>(s.condition.targetScale[layer*96+o]);
    }
}
template<unsigned N,unsigned Layers,class Model>void compare(const std::array<float,N>& in,const Model& model,Guarded<State>& a,Guarded<State>& b,std::uint64_t mode){
    const auto before=a.value;const auto inputBefore=in;
    reference(in.data(),N,Layers,model,b.value);
    bool ok;if constexpr(N==21)ok=mac::updateLeadPath0FrontCondition(in,model,a.value);else ok=mac::updateLeadPath0BackCondition(in,model,a.value);
    expect(ok,"finite prepared raw accepted");expect(same(a.value,b.value),"whole5696B state exact independently ordered OWN A64");
    expect(preserved(before,a.value,Layers*96),"all currents/hidden/neural scratch/target tails preserved including NaN payloads");
    expect(same(in,inputBefore),"all raw inputs preserved");expect(a.intact()&&b.intact(),"state canaries intact");
    expect(finiteWritten(a.value,Layers*96),"all written active fields finite");expect(fpcr()==mode,"FPCR inherited/preserved");
    witnessProjection<Layers>(model,a.value);if constexpr(N==21)++frontCases;else ++backCases;comparedBytes+=sizeof(State);
}
template<unsigned N,unsigned Layers,class Model>void corpus(const Model& model,std::uint64_t mode){
    for(unsigned id=0;id<128;++id){Guarded<State>a,b;a.value=b.value=initial(id);const auto in=raw<N>(id);compare<N,Layers>(in,model,a,b,mode);}
    Guarded<State>a,b;a.value=b.value=initial(113);
    for(unsigned id=0;id<32;++id){const auto in=raw<N>(31+id*3);compare<N,Layers>(in,model,a,b,mode);}
}
template<unsigned N,class Model>void guards(const Model& model,std::uint64_t mode){
    constexpr std::uint32_t bad[]{0x7fc12345u,0xffc12345u,0x7f800000u,0xff800000u};
    for(unsigned i=0;i<N;++i)for(auto value:bad){Guarded<State>a;a.value=initial(i);const auto before=a.value;auto in=raw<N>(31);in[i]=word(value);const auto old=in;
        bool ok;if constexpr(N==21)ok=mac::updateLeadPath0FrontCondition(in,model,a.value);else ok=mac::updateLeadPath0BackCondition(in,model,a.value);
        expect(!ok&&same(a.value,before),"each nonfinite raw slot rejected before any state write");expect(same(in,old)&&a.intact(),"rejected input/canaries unchanged");expect(fpcr()==mode,"guard FPCR preserved");++rejected;
    }
}
template<unsigned Layers,class Model>void resets(const Model& model,std::uint64_t mode){
    std::array<Digest,32> seen{};
    for(unsigned id=0;id<32;++id){
        Guarded<State>a,b;a.value=initial(id);
        const auto tag=id*1024u;
        for(unsigned i=0;i<288;++i){a.value.condition.targetScale[i]=word(0x7fc10000u+tag+i);a.value.condition.targetOffset[i]=word(0xffc10000u+tag+i);
            a.value.condition.currentScale[i]=word(0x7fc20000u+tag+i);a.value.condition.currentOffset[i]=word(0xffc20000u+tag+i);}
        for(unsigned i=0;i<48;++i)a.value.recurrent.hidden[i]=word(0x7fc30000u+tag+i);
        for(unsigned i=0;i<128;++i)a.value.recurrent.scratch[i]=word(0xffc30000u+tag+i);
        for(unsigned i=0;i<32;++i)a.value.features[i]=word(0x7fc60000u+tag+i);
        for(unsigned i=0;i<64;++i)a.value.hyperScratch[i]=word(0xffc60000u+tag+i);
        b.value=a.value;const auto before=a.value;
        const auto inputDigest=digest(&before,sizeof before);bool unique=true;
        for(unsigned j=0;j<id;++j)if(inputDigest==seen[j])unique=false;
        seen[id]=inputDigest;expect(unique,"32 distinct old-state payloads per model/FPCR/stage reset group");uniqueResetInputs+=unique;
        auto& c=b.value.condition;
        const void* p[]{model.scaleMatrix.data(),model.offsetMatrix.data(),model.scaleBias.data(),model.offsetBias.data(),c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data()};
        ownedMacLeadPath0ProjectionResetReference(p,Layers);
        if constexpr(Layers==2)mac::resetLeadPath0FrontProjection(model,a.value.condition);else mac::resetLeadPath0BackProjection(model,a.value.condition);
        expect(same(a.value,b.value),"reset complete5696B matches independent target-major scalar OWN reference");
        bool zero=true,finite=true,untouched=true;
        for(unsigned i=0;i<Layers*96;++i){zero=zero&&std::bit_cast<std::uint32_t>(a.value.condition.currentScale[i])==0&&std::bit_cast<std::uint32_t>(a.value.condition.currentOffset[i])==0;
            finite=finite&&std::isfinite(a.value.condition.targetScale[i])&&std::isfinite(a.value.condition.targetOffset[i]);
            nonzeroTargets+=std::bit_cast<std::uint32_t>(a.value.condition.targetScale[i])!=0;
        }
        const auto* x=reinterpret_cast<const unsigned char*>(&before);const auto* y=reinterpret_cast<const unsigned char*>(&a.value);
        for(unsigned i=0;i<sizeof(State);++i){const bool writes=i<Layers*384||(i>=1152&&i<1152+Layers*384)||(i>=2304&&i<2304+Layers*384)||(i>=3456&&i<3456+Layers*384);if(!writes&&x[i]!=y[i])untouched=false;}
        expect(zero,"reset current prefixes exact positive-zero bits");expect(finite,"reset active targets finite");
        expect(untouched,"reset preserves target/current tails,hidden,scratches,features including inactive NaNs");
        expect(a.intact()&&b.intact(),"reset state canaries intact");expect(fpcr()==mode,"reset FPCR inherited/preserved");
        ++resetStates;comparedBytes+=sizeof(State);
    }
}
void identity(){
    const auto& f=frontData;const auto& a=f.network;
    const void* fp[]{a.input.data(),a.output.data(),a.recurrentFirst.data(),a.inputUpper.data(),a.recurrentUpper.data(),a.biases.data(),&a.outputBias,f.scaleBias.data(),f.offsetBias.data(),f.scaleMatrix.data(),f.offsetMatrix.data(),f.hyperWeights.data(),f.hyperBias.data(),f.embeddings.data()};
    const auto& b=backData;const auto& n=b.network;
    const void* bp[]{n.input.data(),n.output.data(),n.recurrentFirst.data(),n.biases.data(),&n.outputBias,b.scaleBias.data(),b.offsetBias.data(),b.scaleMatrix.data(),b.offsetMatrix.data(),b.hyperWeights.data(),b.hyperBias.data()};
    for(unsigned i=0;i<14;++i)expect(digestEqual(fp[i],frontModelPins[i].words*4,frontModelPins[i].sha),"14 selected front fields exact Source static pins");
    for(unsigned i=0;i<11;++i)expect(digestEqual(bp[i],backModelPins[i].words*4,backModelPins[i].sha),"11 selected back fields exact Source static pins");
}
template<class Model>void poisonUnused(Model& m){
    auto& n=m.network;for(auto* a:{&n.input})for(auto& v:*a)v=word(0x7fc55111);
    for(auto& v:n.recurrentFirst)v=word(0xffc55112);for(auto& v:n.inputUpper)v=word(0x7fc55113);for(auto& v:n.recurrentUpper)v=word(0xffc55114);
    for(auto& v:n.output)v=word(0x7fc55115);for(auto& v:n.biases)v=word(0xffc55116);n.outputBias=word(0x7fc55117);
    for(auto& v:m.initialHidden)v=word(0xffc55118);for(auto& v:m.embeddings)v=word(0x7fc55119);
}
template<class Model>void synthetic(Model& m,unsigned seed){
    for(unsigned i=0;i<m.hyperWeights.size();++i)m.hyperWeights[i]=sample(i,seed);for(unsigned i=0;i<96;++i)m.hyperBias[i]=sample(i,seed+1);
    for(unsigned i=0;i<m.scaleMatrix.size();++i){m.scaleMatrix[i]=sample(i,seed+2);m.offsetMatrix[i]=sample(i,seed+3);}
    for(unsigned i=0;i<m.scaleBias.size();++i){m.scaleBias[i]=sample(i,seed+4);m.offsetBias[i]=sample(i,seed+5);}
}
}
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;identity();auto models=std::make_unique<std::array<Guarded<Models>,3>>();for(auto& m:*models){m.value.front=frontData;m.value.back=backData;}
    auto& z=(*models)[1].value;z.front={};z.back={};z.front.scaleBias.fill(.125f);z.back.offsetBias.fill(-.25f);
    synthetic((*models)[2].value.front,71);synthetic((*models)[2].value.back,79);
    for(auto& m:*models){poisonUnused(m.value.front);poisonUnused(m.value.back);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observeHeap=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);for(const auto& m:*models){corpus<21,2>(m.value.front,mode);corpus<4,1>(m.value.back,mode);resets<2>(m.value.front,mode);resets<1>(m.value.back,mode);}guards<21>((*models)[0].value.front,mode);guards<4>((*models)[0].value.back,mode);}
    observeHeap=false;
    expect(frontCases==960&&backCases==960&&rejected==200&&resetStates==384&&uniqueResetInputs==384,"complete fixed conditioner/reset corpus exercised");expect(nonfusedWords>0,"fused projection differs from separate multiply-add in the exercised corpus");expect(nonzeroTargets>0,"neutral prepared targets are not identical to zero currents");expect(news==0&&deletes==0,"zero observed C++ new/delete");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"entire models immutable including unused NaN payloads");
    std::printf("checks=%llu failures=%llu front_states=%llu back_states=%llu reset_states=%llu reset_unique_inputs_in_groups=%llu rejected=%llu compared_bytes=%llu nonfused_witness_words=%llu nonzero_target_witnesses=%llu new=%llu delete=%llu Source_calls=0\n",checks,failures,frontCases,backCases,resetStates,uniqueResetInputs,rejected,comparedBytes,nonfusedWords,nonzeroTargets,news.load(),deletes.load());return failures?1:0;
}
