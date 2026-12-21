#include "RecoveredMacLeadPath0Network.hpp"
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

extern "C" void ownedMacLeadPath0NetworkReference(const float*,float*,const void* const*,unsigned) noexcept;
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
using Audio=std::array<float,32>;using Digest=std::array<unsigned char,32>;
static_assert(sizeof(State)==5696&&offsetof(State,recurrent)==4608&&offsetof(State,features)==5312);
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,frontBlocks=0,backBlocks=0,snapshots=0,resets=0,comparedBytes=0,reductionWitnesses=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
float word(std::uint32_t v){return std::bit_cast<float>(v);}
float sample(unsigned i,unsigned seed){const auto x=1664525u*(i+seed*101u)+1013904223u;return (static_cast<int>((x>>8)&4095u)-2048)*0x1p-13f;}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
bool digestEqual(const void* p,std::size_t n,const char* expected){const auto d=digest(p,n);char s[65]{};for(unsigned i=0;i<32;++i)std::snprintf(s+i*2,3,"%02x",d[i]);return std::strcmp(s,expected)==0;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0xb3);after.fill(0x6d);}
    bool intact()const{for(auto v:before)if(v!=0xb3)return false;for(auto v:after)if(v!=0x6d)return false;return true;}
};
struct AudioSpan{
    std::array<float,44> values{};unsigned offset;
    explicit AudioSpan(unsigned alignment):offset(4+alignment%4){values.fill(.3125f);}
    float* data(){return values.data()+offset;}
    bool intact()const{for(unsigned i=0;i<44;++i)if((i<offset||i>=offset+32)&&values[i]!=.3125f)return false;return true;}
};
template<unsigned Layers>State initial(unsigned seed){
    State s{};auto& c=s.condition;
    for(unsigned i=0;i<288;++i){
        c.targetScale[i]=i<Layers*96?sample(i,seed)*2.f:word(0x7fc10000u+seed*1024u+i);
        c.targetOffset[i]=i<Layers*96?sample(i+288,seed):word(0xffc10000u+seed*1024u+i);
        c.currentScale[i]=i<Layers*96?sample(i+576,seed):word(0x7fc20000u+seed*1024u+i);
        c.currentOffset[i]=i<Layers*96?sample(i+864,seed):word(0xffc20000u+seed*1024u+i);
    }
    for(unsigned i=0;i<48;++i)s.recurrent.hidden[i]=i<Layers*16?sample(i,seed+13):word(0x7fc30000u+seed*1024u+i);
    for(unsigned i=0;i<128;++i)s.recurrent.scratch[i]=word(0xffc40000u+seed*1024u+i);
    for(unsigned i=0;i<32;++i)s.features[i]=word(0x7fc50000u+seed*1024u+i);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=word(0xffc50000u+seed*1024u+i);return s;
}
Audio input(unsigned id){Audio a{};for(unsigned i=0;i<32;++i)a[i]=sample(i+id*32,41)*2.f;
    if(id%13==0)a.fill(0.f);if(id%13==1){a.fill(-0.f);a[id%32]=.375f;}
    if(id%13==2)for(unsigned i=0;i<32;++i)a[i]=word((i+1u)|((i&1u)<<31));return a;}
template<unsigned Layers>void actual(const float* in,float* out,const amps::NetworkWeights& m,State& s){
    if constexpr(Layers==2)mac::processLeadPath0FrontNetworkBlock32(in,out,m,s.condition,s.recurrent);
    else mac::processLeadPath0BackNetworkBlock32(in,out,m,s.condition,s.recurrent);
}
template<unsigned Layers>void reference(const float* in,float* out,const amps::NetworkWeights& m,State& s){
    auto& c=s.condition;
    const void* p[]{m.input.data(),m.recurrentFirst.data(),m.inputUpper.data(),m.recurrentUpper.data(),m.output.data(),m.biases.data(),&m.outputBias,
        c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data(),s.recurrent.hidden.data(),s.recurrent.scratch.data()};
    ownedMacLeadPath0NetworkReference(in,out,p,Layers);
}
template<unsigned Layers>bool preserved(const State& before,const State& after){
    const auto* a=reinterpret_cast<const unsigned char*>(&before);const auto* b=reinterpret_cast<const unsigned char*>(&after);
    for(unsigned i=0;i<sizeof(State);++i){const bool writes=(i>=2304&&i<2304+Layers*384)||(i>=3456&&i<3456+Layers*384)||(i>=4608&&i<4608+Layers*64)||(i>=4800&&i<5312);
        if(!writes&&a[i]!=b[i])return false;
    }return true;
}
template<unsigned Layers>bool finiteActive(const State& s){
    for(unsigned i=0;i<Layers*96;++i)if(!std::isfinite(s.condition.currentScale[i])||!std::isfinite(s.condition.currentOffset[i]))return false;
    for(unsigned i=0;i<Layers*16;++i)if(!std::isfinite(s.recurrent.hidden[i]))return false;
    for(float x:s.recurrent.scratch)if(!std::isfinite(x))return false;return true;
}
template<unsigned Layers>void compare(const Audio& in,const amps::NetworkWeights& model,Guarded<State>& a,Guarded<State>& r,bool alias,unsigned offset,std::uint64_t mode){
    const auto before=a.value;AudioSpan source(offset),dest(offset+1);std::memcpy(source.data(),in.data(),128);const auto unused=dest.values;
    auto* out=alias?source.data():dest.data();Audio expected{};reference<Layers>(in.data(),expected.data(),model,r.value);
    actual<Layers>(source.data(),out,model,a.value);
    expect(same(a.value,r.value)&&std::memcmp(out,expected.data(),128)==0,"whole5696B state+128B audio exact independent gate-major OWN reference");
    expect(preserved<Layers>(before,a.value),"all targets/features/hyperScratch and unused current/hidden tails preserved byte-exactly");
    expect(a.intact()&&r.intact()&&source.intact()&&dest.intact(),"kernel state/audio canaries intact");
    expect(alias?same(dest.values,unused):std::memcmp(source.data(),in.data(),128)==0,"unused output or disjoint input preserved");
    expect(finiteActive<Layers>(a.value),"all written active state/scratch finite");for(unsigned i=0;i<32;++i)expect(std::isfinite(out[i]),"admitted output finite");
    expect(fpcr()==mode,"caller FPCR inherited/preserved");
    // A sequential fused dot is an intentionally wrong output tree, not a fit.
    float wrong=model.outputBias;for(unsigned i=0;i<16;++i)wrong=std::fma(a.value.recurrent.hidden[(Layers-1)*16+i],model.output[i],wrong);
    reductionWitnesses+=std::bit_cast<std::uint32_t>(wrong)!=std::bit_cast<std::uint32_t>(out[31]);
    if constexpr(Layers==2)++frontBlocks;else ++backBlocks;comparedBytes+=sizeof(State)+128;
}
template<unsigned Layers,class Model>void conditionSnapshot(const Model& model,unsigned id,Guarded<State>& a,Guarded<State>& r){
    std::array<float,Layers==2?21:4> raw{};
    if constexpr(Layers==2){for(unsigned i=0;i<5;++i)raw[i]=float((id+i*3)%9)*.125f-.0625f;const auto row=id%8;for(unsigned i=0;i<16;++i)raw[5+i]=model.embeddings[row*16+i];}
    else for(unsigned i=0;i<4;++i)raw[i]=sample(i,id)*4.f;
    if constexpr(Layers==2)expect(mac::updateLeadPath0FrontCondition(raw,model,a.value),"front explicit conditioner snapshot");
    else expect(mac::updateLeadPath0BackCondition(raw,model,a.value),"back explicit conditioner snapshot");
    const void* p[]{model.hyperWeights.data(),model.hyperBias.data(),r.value.hyperScratch.data(),r.value.features.data(),model.scaleMatrix.data(),model.offsetMatrix.data(),model.scaleBias.data(),model.offsetBias.data(),r.value.condition.targetScale.data(),r.value.condition.targetOffset.data()};
    ownedMacLeadPath0ConditionerReference(raw.data(),p,Layers==2?21:4,Layers);
    expect(same(a.value,r.value),"complete state after explicit OWN conditioner snapshot");++snapshots;comparedBytes+=sizeof(State);
}
template<unsigned Layers,class Model>void numericReset(const Model& model,Guarded<State>& a,Guarded<State>& r){
    if constexpr(Layers==2)mac::resetLeadPath0FrontProjection(model,a.value.condition);else mac::resetLeadPath0BackProjection(model,a.value.condition);
    auto& c=r.value.condition;const void* p[]{model.scaleMatrix.data(),model.offsetMatrix.data(),model.scaleBias.data(),model.offsetBias.data(),c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data()};
    ownedMacLeadPath0ProjectionResetReference(p,Layers);
    expect(same(a.value,r.value),"full state after explicit OWN numeric reset,not whole Source warm prepare");++resets;comparedBytes+=sizeof(State);
}
template<unsigned Layers,class Model>void corpus(const Model& model,bool alias,std::uint64_t mode){
    for(unsigned id=0;id<64;++id){Guarded<State>a,r;a.value=r.value=initial<Layers>(id);const auto in=input(id);compare<Layers>(in,model.network,a,r,alias,id%4,mode);}
    Guarded<State>a,r;a.value=r.value=initial<Layers>(71);
    for(unsigned block=0;block<32;++block){if(block%4==1)conditionSnapshot<Layers>(model,block/4,a,r);if(block==16)numericReset<Layers>(model,a,r);
        const auto in=input(block+17);compare<Layers>(in,model.network,a,r,alias,block%4,mode);}
}
void identity(){
    const auto& f=frontData;const auto& n=f.network;
    const void* fp[]{n.input.data(),n.output.data(),n.recurrentFirst.data(),n.inputUpper.data(),n.recurrentUpper.data(),n.biases.data(),&n.outputBias,f.scaleBias.data(),f.offsetBias.data(),f.scaleMatrix.data(),f.offsetMatrix.data(),f.hyperWeights.data(),f.hyperBias.data(),f.embeddings.data()};
    const auto& b=backData;const auto& k=b.network;
    const void* bp[]{k.input.data(),k.output.data(),k.recurrentFirst.data(),k.biases.data(),&k.outputBias,b.scaleBias.data(),b.offsetBias.data(),b.scaleMatrix.data(),b.offsetMatrix.data(),b.hyperWeights.data(),b.hyperBias.data()};
    for(unsigned i=0;i<14;++i)expect(digestEqual(fp[i],frontModelPins[i].words*4,frontModelPins[i].sha),"front14 active fields exact retained Source static pins");
    for(unsigned i=0;i<11;++i)expect(digestEqual(bp[i],backModelPins[i].words*4,backModelPins[i].sha),"back11 active fields exact retained Source static pins");
}
template<unsigned Layers,class Model>void synthetic(Model& m,unsigned seed){
    auto& n=m.network;for(unsigned i=0;i<48;++i)n.input[i]=sample(i,seed)*2.f;for(unsigned i=0;i<768;++i)n.recurrentFirst[i]=sample(i+48,seed);
    for(unsigned i=0;i<(Layers-1)*768;++i){n.inputUpper[i]=sample(i+816,seed);n.recurrentUpper[i]=sample(i+1584,seed);}
    for(unsigned i=0;i<16;++i)n.output[i]=sample(i+2352,seed)*2.f;for(unsigned i=0;i<Layers*96;++i)n.biases[i]=sample(i+2368,seed);n.outputBias=.0312500037f;
    for(unsigned i=0;i<m.hyperWeights.size();++i)m.hyperWeights[i]=sample(i,seed+1);for(unsigned i=0;i<96;++i)m.hyperBias[i]=sample(i,seed+2);
    for(unsigned i=0;i<m.scaleMatrix.size();++i){m.scaleMatrix[i]=sample(i,seed+3);m.offsetMatrix[i]=sample(i,seed+4);}
    for(unsigned i=0;i<m.scaleBias.size();++i){m.scaleBias[i]=sample(i,seed+5);m.offsetBias[i]=sample(i,seed+6);}
}
template<unsigned Layers,class Model>void poisonUnused(Model& m){
    for(unsigned i=(Layers-1)*768;i<1536;++i){m.network.inputUpper[i]=word(0x7fc10000u+i);m.network.recurrentUpper[i]=word(0xffc10000u+i);}
    for(unsigned i=Layers*96;i<288;++i)m.network.biases[i]=word(0x7fc20000u+i);
    for(auto& x:m.initialHidden)x=word(0xffc30001);if constexpr(Layers==1)for(auto& x:m.embeddings)x=word(0x7fc30002);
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
    (*models)[1].value.front={};(*models)[1].value.back={};(*models)[1].value.front.network.outputBias=.125f;(*models)[1].value.back.network.outputBias=-.25f;
    synthetic<2>((*models)[2].value.front,71);synthetic<1>((*models)[2].value.back,79);
    for(auto& m:*models){poisonUnused<2>(m.value.front);poisonUnused<1>(m.value.back);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observeHeap=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);for(const auto& m:*models)for(bool alias:{false,true}){corpus<2>(m.value.front,alias,mode);corpus<1>(m.value.back,alias,mode);}}
    observeHeap=false;
    expect(frontBlocks==1152&&backBlocks==1152&&snapshots==192&&resets==24,"complete fixed core/continuity corpus exercised");
    expect(reductionWitnesses>0,"sequential fused-dot output differs from Source pairwise tree");expect(news==0&&deletes==0,"zero observed C++ new/delete in core streams");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"entire models immutable including inactive NaN payloads");
    std::printf("checks=%llu failures=%llu front_blocks=%llu back_blocks=%llu audio_frames=%llu conditioner_snapshots=%llu numeric_resets=%llu compared_bytes=%llu output_tree_witnesses=%llu new=%llu delete=%llu Source_calls=0\n",checks,failures,frontBlocks,backBlocks,(frontBlocks+backBlocks)*32,snapshots,resets,comparedBytes,reductionWitnesses,news.load(),deletes.load());return failures?1:0;
}
