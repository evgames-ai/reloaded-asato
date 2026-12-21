// OWN path0 callbacks and full prepared-body composition versus independent
// authored A64 math. No Source execution, commercial ABI or hardware access.
#include "RecoveredMacLeadPath0Active.hpp"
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

extern "C" float ownedMacLeadPath0ControlCurveReference(float,const float*) noexcept;
extern "C" void ownedMacLeadPath0InputFrameReference(const float*,const float*,void*) noexcept;
extern "C" void ownedMacLeadPath0ConditionerReference(const float*,const void* const*,unsigned,unsigned) noexcept;
extern "C" void ownedMacLeadPath0NetworkReference(const float*,float*,const void* const*,unsigned) noexcept;
namespace {
namespace amps=reloaded::dsp::amps;namespace mac=amps::mac;
using amps::LeadFrontModelData;using amps::LeadBackModelData;
#include "../LeadFrontModelData.inc"
#include "../LeadBackModelData.inc"
#include "MacLeadPath0ControlSourceWords.inc"
using State=mac::LeadPath0ActiveState;using Frame=mac::LeadPath0FrontInputFrame;
using Front=mac::LeadPath0FrontControlValues;using Back=mac::LeadPath0BackControlValues;
using Levels=mac::LeadPath0ActiveLevels;using Audio=std::array<float,32>;
using Digest=std::array<unsigned char,32>;using reloaded::dsp::GainState;
struct Models{LeadFrontModelData front;LeadBackModelData back;};
std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0,snapshots=0,bodyGuards=0,comparedBytes=0,poisonEntries=0;
unsigned long long deliveries=0,frames=0,controlGuards=0,callbackBlocks=0;
unsigned long long mergeWitnesses=0,gainOrderWitnesses=0,inputOrderWitnesses=0,staleWitnesses=0,swapWitnesses=0;
unsigned categoryMask=0,frameCategoryMask=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
float word(std::uint32_t v){return std::bit_cast<float>(v);}
float sample(unsigned i,unsigned seed){const auto x=1664525u*(i+seed*101u)+1013904223u;return (static_cast<int>((x>>8)&2047u)-1024)*0x1p-13f;}
template<class T>T patterned(){T v;std::memset(&v,0xa5,sizeof v);return v;}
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
std::array<float,22> points(const std::array<std::uint32_t,22>& words){
    std::array<float,22> p{};for(unsigned i=0;i<22;++i)p[i]=word(words[i]);return p;
}
const auto frontPoints=points(frontSlot0Words),back1Points=points(backSlot1Words),back2Points=points(backSlot2Words);
void referenceFront(unsigned slot,float current,Front& value){
    value.raw[slot]=current;
    if(slot==0)value.postGain=ownedMacLeadPath0ControlCurveReference(current,frontPoints.data());
}
void referenceBack(unsigned slot,float current,Back& value){
    value.raw[slot]=current;
    if(slot==1)value.postGain=ownedMacLeadPath0ControlCurveReference(current,back1Points.data());
    if(slot==2)value.preGain=ownedMacLeadPath0ControlCurveReference(current,back2Points.data());
}
void directControls(){
    std::array<float,120> currents{};unsigned count=0;
    for(float v:{-std::numeric_limits<float>::max(),-4.f,-1.f,-.1f,-0.f,0.f,word(1),word(0x80000001),word(0x007fffff),word(0x00800000),1.5f,4.f,std::numeric_limits<float>::max()})currents[count++]=v;
    for(unsigned p=0;p<11;++p){const float x=frontPoints[p*2];currents[count++]=std::nextafterf(x,-INFINITY);currents[count++]=x;currents[count++]=std::nextafterf(x,INFINITY);}
    for(unsigned p=0;p<64;++p)currents[count++]=(static_cast<int>(p*37u%257u)-64)*0x1p-7f;
    expect(count==110,"all finite callback boundary/current cases generated");
    for(unsigned i=0;i<count;++i){
        for(unsigned slot=0;slot<8;++slot){Guarded<Front>a,r;a.value=r.value=patterned<Front>();referenceFront(slot,currents[i],r.value);
            expect(mac::deliverLeadPath0FrontCurrent(slot,currents[i],a.value)&&same(a.value,r.value),"front callback all36B exact OWN A64/system math");
            expect(a.intact()&&r.intact(),"front callback canaries");++deliveries;comparedBytes+=sizeof(Front);}
        for(unsigned slot=0;slot<4;++slot){Guarded<Back>a,r;a.value=r.value=patterned<Back>();referenceBack(slot,currents[i],r.value);
            expect(mac::deliverLeadPath0BackCurrent(slot,currents[i],a.value)&&same(a.value,r.value),"back callback all24B exact OWN A64/system math");
            expect(a.intact()&&r.intact(),"back callback canaries");++deliveries;comparedBytes+=sizeof(Back);}
    }
}
void inputFrames(const LeadFrontModelData& synthetic){
    const std::array<float,12> categories{-std::numeric_limits<float>::max(),-4.f,-1.f,-0.f,word(0x80000001),0.f,word(1),.499f,.501f,std::nextafterf(1.f,0.f),1.f,std::nextafterf(2.f,0.f)};
    for(unsigned model=0;model<2;++model)for(float a:categories)for(float b:categories)for(float c:categories){
        Front f{};f.raw={-.125f,-0.f,word(1),1.125f,.7654321f,a,b,c};f.postGain=word(0x7fc12345);const auto before=f;
        Guarded<Frame>x,r;x.value=r.value=patterned<Frame>();const auto& m=model?synthetic:frontData;
        ownedMacLeadPath0InputFrameReference(f.raw.data(),m.embeddings.data(),&r.value);
        expect(mac::assembleLeadPath0FrontInputs(f,m,x.value)&&same(x.value,r.value),"all160B frame exact OWN independent conversion/copies");
        expect(x.intact()&&r.intact()&&same(f,before),"frame canaries/controls preserved");
        expect(std::memcmp(x.value.inputs.data(),f.raw.data(),20)==0,"five continuous raw bits preserved");
        const auto& q=x.value.categories;if(q[0]<2u&&q[1]<2u&&q[2]<2u)frameCategoryMask|=1u<<(q[0]+2u*(q[1]+2u*q[2]));
        ++frames;comparedBytes+=sizeof(Frame);
    }
}
void rejectedControls(){
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY}){
        for(unsigned slot=0;slot<12;++slot){auto f=patterned<Front>();const auto f0=f;auto b=patterned<Back>();const auto b0=b;
            const bool ok=slot<8?mac::deliverLeadPath0FrontCurrent(slot,bad,f):mac::deliverLeadPath0BackCurrent(slot-8,bad,b);
            expect(!ok&&same(f,f0)&&same(b,b0),"nonfinite callback preserves entire outputs");++controlGuards;}
        for(unsigned slot=0;slot<8;++slot){Front f{};f.raw[slot]=bad;auto out=patterned<Frame>();const auto before=out;
            expect(!mac::assembleLeadPath0FrontInputs(f,frontData,out)&&same(out,before),"nonfinite raw frame rejects before writes");++controlGuards;}
    }
    for(unsigned slot:{8u,9u,~0u}){auto f=patterned<Front>();const auto before=f;expect(!mac::deliverLeadPath0FrontCurrent(slot,.5f,f)&&same(f,before),"front invalid slot preserves output");++controlGuards;}
    for(unsigned slot:{4u,5u,~0u}){auto b=patterned<Back>();const auto before=b;expect(!mac::deliverLeadPath0BackCurrent(slot,.5f,b)&&same(b,before),"back invalid slot preserves output");++controlGuards;}
    for(float bad:{2.f,2.5f,65536.f,std::numeric_limits<float>::max()})for(unsigned slot=5;slot<8;++slot){Front f{};f.raw[slot]=bad;auto out=patterned<Frame>();const auto before=out;
        expect(!mac::assembleLeadPath0FrontInputs(f,frontData,out)&&same(out,before),"out-of-range category preserves all160B");++controlGuards;}
}
template<unsigned Layers>amps::LeadNeuralState initialStage(unsigned seed,bool poison){
    amps::LeadNeuralState s{};auto& c=s.condition;
    for(unsigned i=0;i<288;++i){
        c.targetScale[i]=poison||i>=Layers*96?word(0x7fc10000u+seed*512u+i):sample(i,seed);
        c.targetOffset[i]=poison||i>=Layers*96?word(0xffc10000u+seed*512u+i):sample(i+288,seed);
        c.currentScale[i]=i<Layers*96?sample(i+576,seed):word(0x7fc20000u+seed*512u+i);
        c.currentOffset[i]=i<Layers*96?sample(i+864,seed):word(0xffc20000u+seed*512u+i);
    }
    for(unsigned i=0;i<48;++i)s.recurrent.hidden[i]=i<Layers*16?sample(i+1152,seed):word(0x7fc30000u+seed*512u+i);
    for(unsigned i=0;i<128;++i)s.recurrent.scratch[i]=poison?word(0xffc40000u+seed*512u+i):sample(i+1200,seed);
    for(unsigned i=0;i<32;++i)s.features[i]=poison?word(0x7fc50000u+seed*512u+i):sample(i+1328,seed);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=poison?word(0xffc50000u+seed*512u+i):sample(i+1360,seed);
    return s;
}
State initial(unsigned seed,bool poison=true){
    State s{};s.front=initialStage<2>(seed,poison);s.back=initialStage<1>(seed+1,poison);
    s.frontFrame.categories.fill(0xe5e5e5e5u);
    for(auto& f:s.frontFrame.embedding)f=word(0x7fc61000u);
    for(auto& f:s.frontFrame.inputs)f=word(0xffc61000u);
    s.outputGain={.375f,1.125f,96.f};s.polarityGain={1.f,-1.f,64.f};return s;
}
void controls(unsigned id,Front& f,Back& b,bool callbacks=false){
    Front desired{};Back back{};
    for(unsigned i=0;i<5;++i)desired.raw[i]=((id/2+i*3)%10)*.125f-.0625f;
    for(unsigned i=5;i<8;++i)desired.raw[i]=((id>>(i-5))&1u)?1.75f:.75f;
    for(unsigned i=0;i<4;++i)back.raw[i]=((id+i*5)%11)*.125f-.125f;
    f={};b={};
    if(callbacks){
        Front r{};Back rb{};
        for(unsigned i=0;i<8;++i){expect(mac::deliverLeadPath0FrontCurrent(i,desired.raw[i],f),"stream front callback accepted");referenceFront(i,desired.raw[i],r);}
        for(unsigned i=0;i<4;++i){expect(mac::deliverLeadPath0BackCurrent(i,back.raw[i],b),"stream back callback accepted");referenceBack(i,back.raw[i],rb);}
        expect(same(f,r)&&same(b,rb),"stream all12 raw/gain callbacks exact OWN");++callbackBlocks;comparedBytes+=sizeof(Front)+sizeof(Back);
    }else{
        f=desired;b=back;
        // Explicit prepared scalars include signs/rounding probes. They do not
        // assert constructor/public-control bindings or production defaults.
        constexpr float a[]{.0312500037f,.78125006f,1.03124988f,-.43750003f};
        constexpr float c[]{1.33333337f,2.12500024f,-.87500006f,.17782794f};
        f.postGain=a[id%4];b.preGain=c[(id/3)%4];b.postGain=a[(id+1)%4];
    }
}
Levels levels(unsigned id){constexpr float a[]{.17782794f,1.03125012f,-.78125006f,0.f,-0.f,2.12500024f};constexpr float b[]{7.07945776f,.37500003f,1.18750012f,-.62500006f,0.f,-0.f};return {a[id%6],b[(id/2)%6]};}
Audio input(unsigned id){Audio a{};for(unsigned i=0;i<32;++i)a[i]=sample(i+id*32,41)*2.f;
    if(id%11==0)a.fill(0.f);if(id%11==1){a.fill(-0.f);a[id%32]=.375f;}
    if(id%11==2)for(unsigned i=0;i<32;++i)a[i]=word((i+1u)|((i&1u)<<31));return a;
}
void gainEvent(State& a,State& b,unsigned block,unsigned variant){
    if(block%5)return;constexpr float remaining[]{0.f,1.f,16.f,31.f,32.f,33.f,64.f,96.f,256.f};
    a.outputGain.target=(block&1u)?-.87500006f:1.18750012f;a.outputGain.remainingSamples=remaining[(block/5+variant)%9];
    a.polarityGain.target=(block&2u)?-1.f:1.f;a.polarityGain.remainingSamples=remaining[(block/5+variant+4)%9];
    b.outputGain=a.outputGain;b.polarityGain=a.polarityGain;
}
float multiply(float a,float b){float r;asm volatile("fmul %s0,%s1,%s2":"=w"(r):"w"(a),"w"(b));return r;}
void scale(Audio& a,float k){for(auto& v:a)v=multiply(v,k);}
template<unsigned Inputs,unsigned Layers>void referenceCondition(const float* in,const amps::LeadStageModelData<Inputs,Layers>& m,amps::LeadNeuralState& s){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),s.condition.targetScale.data(),s.condition.targetOffset.data()};
    ownedMacLeadPath0ConditionerReference(in,p,Inputs,Layers);
}
void referenceNetwork(Audio& audio,const amps::NetworkWeights& m,amps::LeadNeuralState& s,unsigned layers){
    auto& c=s.condition;
    const void* p[]{m.input.data(),m.recurrentFirst.data(),m.inputUpper.data(),m.recurrentUpper.data(),m.output.data(),m.biases.data(),&m.outputBias,
        c.targetScale.data(),c.targetOffset.data(),c.currentScale.data(),c.currentOffset.data(),s.recurrent.hidden.data(),s.recurrent.scratch.data()};
    ownedMacLeadPath0NetworkReference(audio.data(),audio.data(),p,layers);
}
void referenceGain(Audio& a,GainState& g){std::array<float,3> n{g.current,g.target,g.remainingSamples};ownedMacMonoGain::process(a.data(),n.data());g={n[0],n[1],n[2]};}
enum class Alternative{correct,merge,inputAfterFront,reverseGains,staleConditions,swapBackCompensations};
void reference(const Audio& in,Audio& out,const Front& f,const Back& b,Levels l,const Models& model,State& s,Alternative alt=Alternative::correct){
    out=in;if(alt!=Alternative::inputAfterFront)scale(out,l.inputLinear);
    ownedMacLeadPath0InputFrameReference(f.raw.data(),model.front.embeddings.data(),&s.frontFrame);
    if(alt!=Alternative::staleConditions)referenceCondition(s.frontFrame.inputs.data(),model.front,s.front);
    referenceNetwork(out,model.front.network,s.front,2);
    if(alt==Alternative::inputAfterFront)scale(out,l.inputLinear);
    const float pre=alt==Alternative::swapBackCompensations?b.postGain:b.preGain;
    const float post=alt==Alternative::swapBackCompensations?b.preGain:b.postGain;
    if(alt==Alternative::merge)scale(out,multiply(f.postGain,pre));else{scale(out,f.postGain);scale(out,pre);}
    if(alt!=Alternative::staleConditions)referenceCondition(b.raw.data(),model.back,s.back);
    referenceNetwork(out,model.back.network,s.back,1);
    if(alt==Alternative::merge)scale(out,multiply(post,l.outputLinear));else{scale(out,post);scale(out,l.outputLinear);}
    if(alt==Alternative::reverseGains){referenceGain(out,s.polarityGain);referenceGain(out,s.outputGain);}else{referenceGain(out,s.outputGain);referenceGain(out,s.polarityGain);}
}
void prepass(const Front& f,const Back& b,const Models& m,State& a,State& r){
    expect(mac::assembleLeadPath0FrontInputs(f,m.front,a.frontFrame),"explicit OWN preceding frame");
    expect(mac::updateLeadPath0FrontCondition(a.frontFrame.inputs,m.front,a.front),"explicit OWN preceding front condition");
    expect(mac::updateLeadPath0BackCondition(b.raw,m.back,a.back),"explicit OWN preceding back condition");
    ownedMacLeadPath0InputFrameReference(f.raw.data(),m.front.embeddings.data(),&r.frontFrame);
    referenceCondition(r.frontFrame.inputs.data(),m.front,r.front);referenceCondition(b.raw.data(),m.back,r.back);
    expect(same(a,r),"preceding conditioner snapshot all11576B exact OWN independent A64");++snapshots;comparedBytes+=sizeof(State);
}
template<unsigned Layers>bool finiteActive(const amps::LeadNeuralState& s){
    for(unsigned i=0;i<Layers*96;++i)if(!std::isfinite(s.condition.targetScale[i])||!std::isfinite(s.condition.targetOffset[i])||!std::isfinite(s.condition.currentScale[i])||!std::isfinite(s.condition.currentOffset[i]))return false;
    for(unsigned i=0;i<Layers*16;++i)if(!std::isfinite(s.recurrent.hidden[i]))return false;
    for(float f:s.recurrent.scratch)if(!std::isfinite(f))return false;
    for(float f:s.features)if(!std::isfinite(f))return false;
    for(float f:s.hyperScratch)if(!std::isfinite(f))return false;return true;
}
bool finiteState(const State& s){
    if(!finiteActive<2>(s.front)||!finiteActive<1>(s.back))return false;
    for(float f:s.frontFrame.inputs)if(!std::isfinite(f))return false;return true;
}
template<unsigned Layers>bool tails(const amps::LeadNeuralState& a,const amps::LeadNeuralState& b){
    for(const auto pair:{std::array<const float*,2>{a.condition.targetScale.data(),b.condition.targetScale.data()},
        std::array<const float*,2>{a.condition.targetOffset.data(),b.condition.targetOffset.data()},
        std::array<const float*,2>{a.condition.currentScale.data(),b.condition.currentScale.data()},
        std::array<const float*,2>{a.condition.currentOffset.data(),b.condition.currentOffset.data()}})
        if(std::memcmp(pair[0]+Layers*96,pair[1]+Layers*96,(288-Layers*96)*4)!=0)return false;
    return std::memcmp(a.recurrent.hidden.data()+Layers*16,b.recurrent.hidden.data()+Layers*16,(48-Layers*16)*4)==0;
}
void streams(const Models& model,unsigned variant,bool alias,std::uint64_t mode){
    Guarded<State>a,r;a.value=r.value=initial(13+variant);
    for(unsigned block=0;block<32;++block){
        Front f;Back b;controls(block+variant*11,f,b,variant==0);const auto f0=f;const auto b0=b;const auto l=levels(block+variant*7);
        gainEvent(a.value,r.value,block,variant);if(block%4==1)prepass(f,b,model,a.value,r.value);
        if(block==0){expect(!finiteState(a.value),"first body gets old NaN targets/features/scratches/frame without preceding cleanup");++poisonEntries;}
        const auto before=a.value;const auto in=input(block+variant*11);AudioSpan source(block%4),dest((block+1)%4);std::memcpy(source.data(),in.data(),128);const auto destBefore=dest.value;
        auto* out=alias?source.data():dest.data();Audio expected{};reference(in,expected,f,b,l,model,r.value);
        expect(mac::processLeadPath0ActiveBlock32(source.data(),out,f,b,l,model.front,model.back,a.value),"prepared path0 body accepted");
        expect(same(a.value,r.value)&&std::memcmp(out,expected.data(),128)==0,"whole11576B state and128B audio exact independent OWN reference");
        const auto& c=a.value.frontFrame.categories;
        if(c[0]<2u&&c[1]<2u&&c[2]<2u)categoryMask|=1u<<(c[0]+2u*(c[1]+2u*c[2]));
        comparedBytes+=sizeof(State)+128;++blocks;
        expect(tails<2>(before.front,a.value.front)&&tails<1>(before.back,a.value.back),"all inactive condition/hidden tails byte-preserved");
        expect(a.intact()&&r.intact()&&source.intact()&&dest.intact(),"all body/audio canaries intact");
        expect(same(f,f0)&&same(b,b0),"all raw currents and compensation scalars preserved");
        expect(alias?same(dest.value,destBefore):std::memcmp(source.data(),in.data(),128)==0,"unused output or disjoint input preserved");
        expect(finiteState(a.value),"admitted written active neural/frame/scratch state finite");for(unsigned i=0;i<32;++i)expect(std::isfinite(out[i]),"admitted output finite");expect(fpcr()==mode,"caller FPCR preserved");
    }
}
void witnesses(const Models& model,std::uint64_t mode){
    for(unsigned id=0;id<6;++id){
        Front f;Back b;controls(3+id,f,b);Levels l{1.03125012f,.78125006f};const auto in=input(7+id);
        const auto before=initial(61+id,false);auto actual=before;Audio out{};
        expect(mac::processLeadPath0ActiveBlock32(in.data(),out.data(),f,b,l,model.front,model.back,actual),"witness body accepted");
        auto correct=before;Audio expected{};reference(in,expected,f,b,l,model,correct);
        expect(same(actual,correct)&&same(out,expected),"witness full state/audio exact OWN");comparedBytes+=sizeof(State)+128;++blocks;
        for(auto alt:{Alternative::merge,Alternative::inputAfterFront,Alternative::reverseGains,Alternative::staleConditions,Alternative::swapBackCompensations}){
            auto wrong=before;Audio wrongAudio{};reference(in,wrongAudio,f,b,l,model,wrong,alt);
            const bool different=std::memcmp(wrongAudio.data(),out.data(),128)!=0;
            if(alt==Alternative::merge)mergeWitnesses+=different;if(alt==Alternative::inputAfterFront)inputOrderWitnesses+=different;
            if(alt==Alternative::reverseGains)gainOrderWitnesses+=different;if(alt==Alternative::staleConditions)staleWitnesses+=different;
            if(alt==Alternative::swapBackCompensations)swapWitnesses+=different;
            expect(finiteState(wrong),"alternative witness active arithmetic remains finite");
        }
        expect(fpcr()==mode,"witness FPCR preserved");
    }
}
void guardsFor(const Models& model,std::uint64_t mode){
    Guarded<State>s;Guarded<Audio>in,out;Front f;Back b;controls(1,f,b);auto l=levels(1);in.value=input(17);s.value=initial(91);
    const auto reject=[&](const float* ip,float* op,const Models& m){
        const auto before=s.value;const auto outBefore=out.value;const auto inBefore=in.value;const auto f0=f;const auto b0=b;
        expect(!mac::processLeadPath0ActiveBlock32(ip,op,f,b,l,m.front,m.back,s.value),"invalid body input rejected");
        expect(same(s.value,before)&&same(out.value,outBefore)&&same(in.value,inBefore)&&same(f,f0)&&same(b,b0),"body guard preserves state/audio/controls before any write");
        expect(s.intact()&&in.intact()&&out.intact(),"body guard canaries");expect(fpcr()==mode,"body guard FPCR preserved");++bodyGuards;
    };
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY}){
        for(auto& v:in.value){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(auto& v:f.raw){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(auto& v:b.raw){const float old=v;v=bad;reject(in.value.data(),out.value.data(),model);v=old;}
        for(float* v:{&l.inputLinear,&f.postGain,&b.preGain,&b.postGain,&l.outputLinear,&s.value.outputGain.current,&s.value.outputGain.target,&s.value.outputGain.remainingSamples,&s.value.polarityGain.current,&s.value.polarityGain.target,&s.value.polarityGain.remainingSamples}){
            const float old=*v;*v=bad;reject(in.value.data(),out.value.data(),model);*v=old;}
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
    reject(f.raw.data(),out.value.data(),model);reject(in.value.data(),f.raw.data(),model);
    reject(b.raw.data(),out.value.data(),model);reject(in.value.data(),b.raw.data(),model);
    auto m=model;f.raw[5]=f.raw[6]=f.raw[7]=0.f;
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY})for(unsigned i=0;i<16;++i){const float old=m.front.embeddings[i];m.front.embeddings[i]=bad;reject(in.value.data(),out.value.data(),m);m.front.embeddings[i]=old;}
}
template<unsigned Inputs,unsigned Layers>void synthetic(amps::LeadStageModelData<Inputs,Layers>& m,unsigned seed){
    auto& n=m.network;
    for(unsigned i=0;i<48;++i)n.input[i]=sample(i,seed);for(unsigned i=0;i<768;++i)n.recurrentFirst[i]=sample(i+48,seed);
    if constexpr(Layers==2)for(unsigned i=0;i<768;++i){n.inputUpper[i]=sample(i+816,seed);n.recurrentUpper[i]=sample(i+1584,seed);}
    for(unsigned i=0;i<16;++i)n.output[i]=sample(i+2352,seed);for(unsigned i=0;i<Layers*96;++i)n.biases[i]=sample(i+2368,seed);n.outputBias=.03125f;
    for(unsigned i=0;i<m.hyperWeights.size();++i)m.hyperWeights[i]=sample(i,seed+1);for(unsigned i=0;i<96;++i)m.hyperBias[i]=sample(i,seed+2);
    for(unsigned i=0;i<m.scaleMatrix.size();++i){m.scaleMatrix[i]=sample(i,seed+3);m.offsetMatrix[i]=sample(i,seed+4);}
    for(unsigned i=0;i<Layers*96;++i){m.scaleBias[i]=sample(i,seed+5);m.offsetBias[i]=sample(i,seed+6);}
    for(unsigned i=0;i<128;++i)m.embeddings[i]=float(i+1)*.03125f;
}
template<unsigned Inputs,unsigned Layers>void poisonInactive(amps::LeadStageModelData<Inputs,Layers>& m){
    for(auto& f:m.initialHidden)f=word(0x7fc45678);
    if constexpr(Inputs==4)for(auto& f:m.embeddings)f=word(0xffc56789);
    constexpr unsigned usedUpper=Layers==2?768:0;
    for(unsigned i=usedUpper;i<1536;++i){m.network.inputUpper[i]=word(0x7fc60000u+i);m.network.recurrentUpper[i]=word(0xffc60000u+i);}
    for(unsigned i=Layers*96;i<288;++i)m.network.biases[i]=word(0x7fc70000u+i);
}
} // namespace
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<std::array<Guarded<Models>,3>>();for(auto& m:*models){m.value.front=frontData;m.value.back=backData;}
    auto& zero=(*models)[1].value;zero.front={};zero.back={};zero.front.network.outputBias=.3125f;zero.back.network.outputBias=-.21875f;
    synthetic((*models)[2].value.front,71);synthetic((*models)[2].value.back,79);
    for(auto& m:*models){poisonInactive(m.value.front);poisonInactive(m.value.back);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Models));
    observeHeap=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(mode);directControls();inputFrames((*models)[2].value.front);rejectedControls();
        for(auto& m:*models)for(unsigned v=0;v<2;++v)for(bool alias:{false,true})streams(m.value,v,alias,mode);
        witnesses((*models)[0].value,mode);guardsFor((*models)[0].value,mode);
    }
    observeHeap=false;
    expect(blocks==780&&snapshots==192&&poisonEntries==24&&callbackBlocks==384,"complete fixed body/preceding/callback stream corpus");
    expect(deliveries==2640&&frames==6912&&controlGuards==196&&bodyGuards==622,"complete direct controls/frames/rejection corpus");
    expect(categoryMask==255u&&frameCategoryMask==255u,"all8 category rows through both frame and complete body");
    expect(mergeWitnesses&&gainOrderWitnesses&&inputOrderWitnesses&&staleWitnesses&&swapWitnesses,"each deliberately wrong body wiring has raw-audio witnesses");
    expect(news==0&&deletes==0,"zero observed C++ new/delete in numeric corpus");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Models))==hashes[i],"full models immutable including inactive NaN payloads");
    std::printf("checks=%llu failures=%llu direct_callbacks=%llu input_frames=%llu control_rejected=%llu active_blocks=%llu stage_frames=%llu preceding_snapshots=%llu body_rejected=%llu compared_bytes=%llu poison_entries=%llu callback_blocks=%llu category_mask=%u frame_category_mask=%u merge_witnesses=%llu gain_order_witnesses=%llu input_order_witnesses=%llu stale_condition_witnesses=%llu swapped_compensation_witnesses=%llu new=%llu delete=%llu Source_calls=0\n",checks,failures,deliveries,frames,controlGuards,blocks,blocks*64,snapshots,bodyGuards,comparedBytes,poisonEntries,callbackBlocks,categoryMask,frameCategoryMask,mergeWitnesses,gainOrderWitnesses,inputOrderWitnesses,staleWitnesses,swapWitnesses,news.load(),deletes.load());
    return failures?1:0;
}
