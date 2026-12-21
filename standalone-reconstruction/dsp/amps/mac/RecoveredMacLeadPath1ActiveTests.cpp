// OWN prepared-body composition against independent authored A64 math leaves.
#include "RecoveredMacLeadPath1Active.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

extern "C" void ownedMacLeadPath1FrontMathReference(const float*,const void* const*)noexcept;
extern "C" void ownedMacLeadPath1BackMathReference(const float*,const void* const*)noexcept;
extern "C" void ownedMacLeadPath1NetworkReference(const float*,float*,const void* const*,float)noexcept;
extern "C" void ownedMacLeadPath1InputFrameReference(const float*,const float*,void*)noexcept;
namespace {
namespace amps=reloaded::dsp::amps;
namespace mac=amps::mac;
using amps::LeadAlternateFrontModelData;using amps::LeadAlternateBackModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "../LeadAlternateBackModelData.inc"
using State=mac::LeadPath1ActiveState;
using Front=mac::LeadPath1FrontControlValues;using Back=mac::LeadPath1BackControlValues;
using Levels=mac::LeadPath1ActiveLevels;using Audio=std::array<float,32>;
using Digest=std::array<unsigned char,32>;using reloaded::dsp::GainState;
struct Models{LeadAlternateFrontModelData front;LeadAlternateBackModelData back;};
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0,snapshots=0,guards=0,comparedBytes=0,poisonEntries=0;
unsigned long long mergeWitnesses=0,gainOrderWitnesses=0,inputOrderWitnesses=0,staleConditionWitnesses=0;
unsigned categoryMask=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
float word(std::uint32_t v){return std::bit_cast<float>(v);}
float sample(unsigned i,unsigned seed){const auto x=1664525u*(i+seed*101u)+1013904223u;return (static_cast<int>((x>>8)&2047u)-1024)*0x1p-13f;}
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0xb7);after.fill(0x69);}
    bool intact()const{for(auto x:before)if(x!=0xb7)return false;for(auto x:after)if(x!=0x69)return false;return true;}
};
struct AudioSpan{
    std::array<float,44> value{};unsigned offset;
    explicit AudioSpan(unsigned alignment):offset(4+alignment%4){value.fill(.375f);}
    float* data(){return value.data()+offset;}
    bool intact()const{for(unsigned i=0;i<44;++i)if((i<offset||i>=offset+32)&&value[i]!=.375f)return false;return true;}
};
State initial(unsigned seed,bool poison=true){
    State s{};
    for(auto* n:{&s.front,&s.back}){
        for(unsigned i=0;i<144;++i){n->recurrent.scale[i]=sample(i,seed);n->recurrent.bias[i]=sample(i+144,seed);
            n->recurrent.targetScale[i]=poison?word(0x7fc11000u+i):sample(i+288,seed);
            n->recurrent.targetBias[i]=poison?word(0xffc11000u+i):sample(i+432,seed);}
        for(unsigned i=0;i<24;++i)n->recurrent.hidden[i]=sample(i+576,seed);
        for(unsigned i=0;i<32;++i)n->features[i]=poison?word(0x7fc21000u+i):sample(i+600,seed);
        for(unsigned i=0;i<64;++i)n->hyperScratch[i]=poison?word(0xffc21000u+i):sample(i+632,seed);
        ++seed;
    }
    for(unsigned i=0;i<64;++i){s.frontScratch[i]=poison?word(0x7fc31000u+i):sample(i,seed);s.backScratch[i]=poison?word(0xffc31000u+i):sample(i+64,seed);}
    s.frontFrame.categories.fill(0xe5e5e5e5u);
    for(auto& f:s.frontFrame.embedding)f=word(0x7fc41000u);
    for(auto& f:s.frontFrame.inputs)f=word(0xffc41000u);
    s.outputGain={.375f,1.125f,96.f};s.polarityGain={1.f,-1.f,64.f};return s;
}
void controls(unsigned id,Front& f,Back& b){
    f={};b={};
    for(unsigned i=0;i<5;++i)f.raw[i]=((id/2+i*3)%10)*.125f-.0625f;
    for(unsigned i=5;i<8;++i)f.raw[i]=((id>>(i-5))&1u)?1.75f:.75f;
    for(unsigned i=0;i<4;++i)b.raw[i]=((id+i*5)%11)*.125f-.125f;
    // Explicit finite prepared scalars, not inferred Source defaults/mappings.
    constexpr float a[]{.0312500037f,.78125006f,1.03124988f,-.43750003f};
    constexpr float c[]{1.33333337f,2.12500024f,-.87500006f,.17782794f};
    f.postGain=a[id%4];b.preGain=c[(id/3)%4];b.postGain=a[(id+1)%4];
}
Levels levels(unsigned id){constexpr float a[]{.17782794f,1.03125012f,-.78125006f,0.f,-0.f,2.12500024f};constexpr float b[]{7.07945776f,.37500003f,1.18750012f,-.62500006f,0.f,-0.f};return {a[id%6],b[(id/2)%6]};}
Audio input(unsigned id){Audio a{};for(unsigned i=0;i<32;++i)a[i]=sample(i+id*32,41)*2.f;
    if(id%11==0)a.fill(0.f);if(id%11==1){a.fill(-0.f);a[id%32]=.375f;}
    if(id%11==2)for(unsigned i=0;i<32;++i)a[i]=word((i+1)|((i&1u)<<31));return a;}
void gainEvent(State& a,State& b,unsigned block,unsigned variant){
    if(block%5)return;constexpr float remaining[]{0.f,1.f,16.f,31.f,32.f,33.f,64.f,96.f,256.f};
    a.outputGain.target=(block&1u)?-.87500006f:1.18750012f;a.outputGain.remainingSamples=remaining[(block/5+variant)%9];
    a.polarityGain.target=(block&2u)?-1.f:1.f;a.polarityGain.remainingSamples=remaining[(block/5+variant+4)%9];
    b.outputGain=a.outputGain;b.polarityGain=a.polarityGain;
}
float multiply(float a,float b){float r;asm volatile("fmul %s0,%s1,%s2":"=w"(r):"w"(a),"w"(b));return r;}
void scale(Audio& a,float k){for(auto& v:a)v=multiply(v,k);}
template<class Model>void referenceCondition(const float* in,const Model& m,amps::LeadAlternateState& s,bool back){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),s.recurrent.targetScale.data(),s.recurrent.targetBias.data()};
    if(back)ownedMacLeadPath1BackMathReference(in,p);else ownedMacLeadPath1FrontMathReference(in,p);
}
void referenceNetwork(Audio& audio,const reloaded::dsp::drives::RecurrentWeights& w,reloaded::dsp::drives::RecurrentState& s,mac::LeadPath1NetworkScratch& scratch){
    const void* p[]{w.input.data(),w.recurrentFirst.data(),w.inputHigher.data(),w.recurrentHigher.data(),w.output.data(),w.biases.data(),&w.outputBias,s.targetScale.data(),s.targetBias.data(),s.scale.data(),s.bias.data(),s.hidden.data(),scratch.data()};
    ownedMacLeadPath1NetworkReference(audio.data(),audio.data(),p,word(0x3a83126f));
}
void referenceGain(Audio& a,GainState& g){std::array<float,3> n{g.current,g.target,g.remainingSamples};ownedMacMonoGain::process(a.data(),n.data());g={n[0],n[1],n[2]};}
enum class Alternative{correct,merge,inputAfterFront,reverseGains,staleConditions};
void reference(const Audio& in,Audio& out,const Front& f,const Back& b,Levels l,const Models& model,State& s,Alternative alt=Alternative::correct){
    out=in;if(alt!=Alternative::inputAfterFront)scale(out,l.inputLinear);
    ownedMacLeadPath1InputFrameReference(f.raw.data(),model.front.embeddings.data(),&s.frontFrame);
    if(alt!=Alternative::staleConditions)referenceCondition(s.frontFrame.inputs.data(),model.front,s.front,false);
    referenceNetwork(out,model.front.network,s.front.recurrent,s.frontScratch);
    if(alt==Alternative::inputAfterFront)scale(out,l.inputLinear);
    if(alt==Alternative::merge)scale(out,multiply(f.postGain,b.preGain));else{scale(out,f.postGain);scale(out,b.preGain);}
    if(alt!=Alternative::staleConditions)referenceCondition(b.raw.data(),model.back,s.back,true);
    referenceNetwork(out,model.back.network,s.back.recurrent,s.backScratch);
    if(alt==Alternative::merge)scale(out,multiply(b.postGain,l.outputLinear));else{scale(out,b.postGain);scale(out,l.outputLinear);}
    if(alt==Alternative::reverseGains){referenceGain(out,s.polarityGain);referenceGain(out,s.outputGain);}else{referenceGain(out,s.outputGain);referenceGain(out,s.polarityGain);}
}
void prepass(const Front& f,const Back& b,const Models& m,State& a,State& r){
    expect(mac::assembleLeadPath1FrontInputs(f,m.front,a.frontFrame),"explicit OWN preceding frame");
    expect(mac::updateLeadPath1FrontCondition(a.frontFrame.inputs,m.front,a.front),"explicit OWN preceding front update");
    expect(mac::updateLeadPath1BackCondition(b.raw,m.back,a.back),"explicit OWN preceding back update");
    ownedMacLeadPath1InputFrameReference(f.raw.data(),m.front.embeddings.data(),&r.frontFrame);
    referenceCondition(r.frontFrame.inputs.data(),m.front,r.front,false);referenceCondition(b.raw.data(),m.back,r.back,true);
    expect(same(a,r),"preceding OWN conditioner snapshot all6264B vs independent A64");++snapshots;comparedBytes+=sizeof(State);
}
bool finiteState(const State& s){
    const auto stage=[](const amps::LeadAlternateState& n){
        for(const auto* a:{&n.recurrent.targetScale,&n.recurrent.targetBias,&n.recurrent.scale,&n.recurrent.bias})for(float f:*a)if(!std::isfinite(f))return false;
        for(float f:n.recurrent.hidden)if(!std::isfinite(f))return false;for(float f:n.features)if(!std::isfinite(f))return false;for(float f:n.hyperScratch)if(!std::isfinite(f))return false;return true;};
    if(!stage(s.front)||!stage(s.back))return false;for(float f:s.frontScratch)if(!std::isfinite(f))return false;for(float f:s.backScratch)if(!std::isfinite(f))return false;
    for(float f:s.frontFrame.inputs)if(!std::isfinite(f))return false;return true;
}
void streams(const Models& model,unsigned variant,bool alias,std::uint64_t mode){
    Guarded<State>a,r;a.value=r.value=initial(13+variant);
    for(unsigned block=0;block<32;++block){
        Front f;Back b;controls(block+variant*11,f,b);const auto f0=f;const auto b0=b;const auto l=levels(block+variant*7);
        gainEvent(a.value,r.value,block,variant);if(block%4==1)prepass(f,b,model,a.value,r.value);
        if(block==0){expect(!finiteState(a.value),"first Active receives old NaN targets/features/scratches/frame without preceding cleanup");++poisonEntries;}
        const auto in=input(block+variant*11);AudioSpan source(block%4),dest((block+1)%4);std::memcpy(source.data(),in.data(),128);const auto destBefore=dest.value;
        auto* out=alias?source.data():dest.data();Audio expected{};reference(in,expected,f,b,l,model,r.value);
        expect(mac::processLeadPath1ActiveBlock32(source.data(),out,f,b,l,model.front,model.back,a.value),"prepared path1 call accepted");
        expect(same(a.value,r.value)&&std::memcmp(out,expected.data(),128)==0,"whole6264B state and128B audio exact OWN independent reference");
        const auto& c=a.value.frontFrame.categories;
        if(c[0]<2u&&c[1]<2u&&c[2]<2u)categoryMask|=1u<<(c[0]+2u*(c[1]+2u*c[2]));
        comparedBytes+=sizeof(State)+128;++blocks;
        expect(a.intact()&&r.intact()&&source.intact()&&dest.intact(),"all body/audio canaries intact");
        expect(same(f,f0)&&same(b,b0),"raw controls and all3 compensation scalars preserved");
        expect(alias?same(dest.value,destBefore):std::memcmp(source.data(),in.data(),128)==0,"unused output or disjoint input preserved");
        expect(finiteState(a.value),"admitted full written neural/frame/scratch state finite");for(unsigned i=0;i<32;++i)expect(std::isfinite(out[i]),"admitted output finite");expect(fpcr()==mode,"caller FPCR preserved");
    }
}
void witnesses(const Models& model,std::uint64_t mode){
    for(unsigned id=0;id<6;++id){
        Front f;Back b;controls(3+id,f,b);Levels l{1.03125012f,.78125006f};const auto in=input(7+id);
        const auto before=initial(61+id,false);auto actual=before;Audio out{};
        expect(mac::processLeadPath1ActiveBlock32(in.data(),out.data(),f,b,l,model.front,model.back,actual),"witness prepared call accepted");
        auto correct=before;Audio expected{};reference(in,expected,f,b,l,model,correct);
        expect(same(actual,correct)&&same(out,expected),"witness full state/audio exact OWN");comparedBytes+=sizeof(State)+128;++blocks;
        for(auto alt:{Alternative::merge,Alternative::inputAfterFront,Alternative::reverseGains,Alternative::staleConditions}){
            auto wrong=before;Audio wrongAudio{};reference(in,wrongAudio,f,b,l,model,wrong,alt);
            const bool different=std::memcmp(wrongAudio.data(),out.data(),128)!=0;
            if(alt==Alternative::merge)mergeWitnesses+=different;if(alt==Alternative::inputAfterFront)inputOrderWitnesses+=different;
            if(alt==Alternative::reverseGains)gainOrderWitnesses+=different;if(alt==Alternative::staleConditions)staleConditionWitnesses+=different;
            expect(finiteState(wrong),"alternative witness arithmetic remains finite");
        }
        expect(fpcr()==mode,"witness FPCR preserved");
    }
}
void guardsFor(const Models& model,std::uint64_t mode){
    Guarded<State>s;Guarded<Audio>in,out;Front f;Back b;controls(1,f,b);auto l=levels(1);in.value=input(17);
    const auto base=initial(91);s.value=base;
    const auto reject=[&](const float* ip,float* op,const Models& m){
        const auto before=s.value;const auto outBefore=out.value;const auto inBefore=in.value;
        expect(!mac::processLeadPath1ActiveBlock32(ip,op,f,b,l,m.front,m.back,s.value),"invalid prepared input rejected");
        expect(same(s.value,before)&&same(out.value,outBefore)&&same(in.value,inBefore),"guard preserves full state and both audio spans");
        expect(s.intact()&&in.intact()&&out.intact(),"guard canaries");expect(fpcr()==mode,"guard FPCR preserved");++guards;
    };
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY}){
        for(auto& v:in.value){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(auto* raw:{&f.raw})for(auto& v:*raw){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(auto& v:b.raw){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(float* v:{&l.inputLinear,&f.postGain,&b.preGain,&b.postGain,&l.outputLinear,&s.value.outputGain.current,&s.value.outputGain.target,&s.value.outputGain.remainingSamples,&s.value.polarityGain.current,&s.value.polarityGain.target,&s.value.polarityGain.remainingSamples}){
            const float old=*v;*v=bad;reject(in.value.data(),out.value.data(),model);*v=old;
        }
    }
    for(float bad:{2.f,3.5f,std::numeric_limits<float>::max()})for(unsigned slot=5;slot<8;++slot){const float old=f.raw[slot];f.raw[slot]=bad;reject(in.value.data(),out.value.data(),model);f.raw[slot]=old;}
    reject(nullptr,out.value.data(),model);reject(in.value.data(),nullptr,model);
    reject(reinterpret_cast<const float*>(UINTPTR_MAX-3u),out.value.data(),model);reject(in.value.data(),reinterpret_cast<float*>(UINTPTR_MAX-3u),model);
    reject(reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(in.value.data())+1),out.value.data(),model);
    reject(in.value.data(),reinterpret_cast<float*>(reinterpret_cast<unsigned char*>(out.value.data())+1),model);
    reject(in.value.data(),in.value.data()+1,model);reject(in.value.data()+1,in.value.data(),model);
    reject(s.value.front.hyperScratch.data(),out.value.data(),model);reject(in.value.data(),s.value.front.hyperScratch.data(),model);
    reject(model.front.hyperWeights.data(),out.value.data(),model);reject(in.value.data(),const_cast<float*>(model.front.hyperWeights.data()),model);
    reject(model.back.hyperWeights.data(),out.value.data(),model);reject(in.value.data(),const_cast<float*>(model.back.hyperWeights.data()),model);
    // Model copy outside the measured body; only selected embedding is read.
    auto m=model;f.raw[5]=f.raw[6]=f.raw[7]=0.f;
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY})for(unsigned i=0;i<16;++i){const float old=m.front.embeddings[i];m.front.embeddings[i]=bad;reject(in.value.data(),out.value.data(),m);m.front.embeddings[i]=old;}
}
template<class Model>void synthetic(Model& m,unsigned seed){
    auto& n=m.network;for(unsigned i=0;i<24;++i)n.input[i]=sample(i,seed);for(unsigned i=0;i<192;++i)n.recurrentFirst[i]=sample(i+24,seed);
    for(unsigned i=0;i<384;++i){n.inputHigher[i]=sample(i+216,seed);n.recurrentHigher[i]=sample(i+600,seed);}
    for(unsigned i=0;i<8;++i)n.output[i]=sample(i+984,seed);for(unsigned i=0;i<144;++i)n.biases[i]=sample(i+992,seed);n.outputBias=.03125f;
    for(unsigned i=0;i<m.hyperWeights.size();++i)m.hyperWeights[i]=sample(i,seed+1);for(unsigned i=0;i<96;++i)m.hyperBias[i]=sample(i,seed+2);
    for(unsigned i=0;i<4608;++i){m.scaleMatrix[i]=sample(i,seed+3);m.offsetMatrix[i]=sample(i,seed+4);}
    for(unsigned i=0;i<144;++i){m.scaleBias[i]=sample(i,seed+5);m.offsetBias[i]=sample(i,seed+6);}
}
}
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<std::array<Guarded<Models>,3>>();for(auto& m:*models){m.value.front=frontData;m.value.back=backData;}
    // Degenerate active fields, still finite; output biases retain a signal.
    auto& zero=(*models)[1].value;zero.front={};zero.back={};zero.front.network.outputBias=.3125f;zero.back.network.outputBias=-.21875f;
    synthetic((*models)[2].value.front,71);synthetic((*models)[2].value.back,79);
    for(auto& m:*models){for(auto& f:m.value.front.initialHidden)f=word(0x7fc45678);for(auto& f:m.value.back.initialHidden)f=word(0xffc45678);for(auto& f:m.value.back.embeddings)f=word(0x7fc56789);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observeHeap=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(mode);for(auto& m:*models)for(unsigned v=0;v<2;++v)for(bool alias:{false,true})streams(m.value,v,alias,mode);
        witnesses((*models)[0].value,mode);guardsFor((*models)[0].value,mode);
    }
    observeHeap=false;
    expect(blocks==780&&snapshots==192&&poisonEntries==24,"entire fixed active-body corpus completed");
    expect(categoryMask==255u,"all8 category rows exercised through complete prepared body");
    expect(mergeWitnesses&&gainOrderWitnesses&&inputOrderWitnesses&&staleConditionWitnesses,"each wrong wiring has raw-audio witnesses");
    expect(news==0&&deletes==0,"zero observed C++ new/delete in numeric body/corpus");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"full models immutable, including inactive NaN payloads");
    std::printf("checks=%llu failures=%llu active_blocks=%llu stage_frames=%llu preceding_snapshots=%llu rejected=%llu compared_bytes=%llu poison_entries=%llu category_mask=%u merge_witnesses=%llu gain_order_witnesses=%llu input_order_witnesses=%llu stale_condition_witnesses=%llu new=%llu delete=%llu Source_calls=0\n",checks,failures,blocks,blocks*64,snapshots,guards,comparedBytes,poisonEntries,categoryMask,mergeWitnesses,gainOrderWitnesses,inputOrderWitnesses,staleConditionWitnesses,news.load(),deletes.load());return failures?1:0;
}
