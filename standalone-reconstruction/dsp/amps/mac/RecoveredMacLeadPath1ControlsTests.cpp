#include "RecoveredMacLeadPath1Controls.hpp"
#include "RecoveredMacStarParameter.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

extern "C" float ownedMacLeadPath1ControlCurveReference(float,const float*) noexcept;
extern "C" void ownedMacLeadPath1InputFrameReference(const float*,const float*,void*) noexcept;

namespace {
namespace amps=reloaded::dsp::amps;
namespace mac=amps::mac;
using amps::LeadAlternateFrontModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "MacLeadPath1ControlSourceWords.inc"
using Front=mac::LeadPath1FrontControlValues;
using Back=mac::LeadPath1BackControlValues;
using Frame=mac::LeadPath1FrontInputFrame;
using Nodes=std::array<mac::StarParameter64,12>;
std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,deliveries=0,frames=0,guards=0,ticks=0,passes=0,bytes=0;
unsigned long long categoryWitnesses=0,operationOrderWitnesses=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
std::uint32_t bits(float value){return std::bit_cast<std::uint32_t>(value);}
float word(std::uint32_t value){return std::bit_cast<float>(value);}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t before=fpcr();~RestoreFp(){fpcr(before);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x63);after.fill(0xe7);}
    bool intact()const{for(auto b:before)if(b!=0x63)return false;for(auto b:after)if(b!=0xe7)return false;return true;}
};
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>T patterned(){T value;std::memset(&value,0xa5,sizeof value);return value;}
std::array<float,22> points(const std::array<std::uint32_t,22>& words){
    std::array<float,22> p{};for(unsigned i=0;i<22;++i)p[i]=word(words[i]);return p;
}
const auto frontPoints=points(frontSlot0Words),back1Points=points(backSlot1Words),back2Points=points(backSlot2Words);
void referenceFront(unsigned slot,float current,Front& value){
    value.raw[slot]=current;
    if(slot==0)value.postGain=ownedMacLeadPath1ControlCurveReference(current,frontPoints.data());
}
void referenceBack(unsigned slot,float current,Back& value){
    value.raw[slot]=current;
    if(slot==1)value.postGain=ownedMacLeadPath1ControlCurveReference(current,back1Points.data());
    if(slot==2)value.preGain=ownedMacLeadPath1ControlCurveReference(current,back2Points.data());
}
void compareDelivery(unsigned slot,float current,bool front){
    if(front){
        Guarded<Front> a,b;a.value=b.value=patterned<Front>();
        referenceFront(slot,current,b.value);
        expect(mac::deliverLeadPath1FrontCurrent(slot,current,a.value)&&same(a.value,b.value),"front callback all36B vs OWN A64/system math");
        expect(a.intact()&&b.intact(),"front callback canaries");bytes+=sizeof(Front);
    }else{
        Guarded<Back> a,b;a.value=b.value=patterned<Back>();
        referenceBack(slot,current,b.value);
        expect(mac::deliverLeadPath1BackCurrent(slot,current,a.value)&&same(a.value,b.value),"back callback all24B vs OWN A64/system math");
        expect(a.intact()&&b.intact(),"back callback canaries");bytes+=sizeof(Back);
    }
    ++deliveries;
}
void directDeliveries(){
    std::array<float,120> currents{};unsigned count=0;
    for(float v:{-std::numeric_limits<float>::max(),-4.f,-1.f,-.1f,-0.f,0.f,word(1),word(0x80000001),word(0x007fffff),word(0x00800000),1.5f,4.f,std::numeric_limits<float>::max()})currents[count++]=v;
    for(unsigned p=0;p<11;++p){const float x=frontPoints[p*2];currents[count++]=std::nextafterf(x,-INFINITY);currents[count++]=x;currents[count++]=std::nextafterf(x,INFINITY);}
    for(unsigned p=0;p<64;++p)currents[count++]=(static_cast<int>(p*37u%257u)-64)*0x1p-7f;
    for(unsigned i=0;i<count;++i){for(unsigned s=0;s<8;++s)compareDelivery(s,currents[i],true);for(unsigned s=0;s<4;++s)compareDelivery(s,currents[i],false);}
}
void compareFrame(const Front& value,const LeadAlternateFrontModelData& model){
    Guarded<Frame> a,b;a.value=b.value=patterned<Frame>();
    ownedMacLeadPath1InputFrameReference(value.raw.data(),model.embeddings.data(),&b.value);
    expect(mac::assembleLeadPath1FrontInputs(value,model,a.value)&&same(a.value,b.value),"Raw21 +3 categories +embedding cache all160B vs OWN A64");
    expect(a.intact()&&b.intact(),"frame canaries");
    expect(std::memcmp(a.value.inputs.data(),value.raw.data(),20)==0,"five continuous raw floats copied bit-exactly");
    ++frames;bytes+=sizeof(Frame);
}
void inputFrames(const LeadAlternateFrontModelData& synthetic){
    const std::array<float,12> categories{-std::numeric_limits<float>::max(),-4.f,-1.f,-0.f,word(0x80000001),0.f,word(1),.499f,.501f,std::nextafterf(1.f,0.f),1.f,std::nextafterf(2.f,0.f)};
    for(unsigned model=0;model<2;++model)for(unsigned a=0;a<12;++a)for(unsigned b=0;b<12;++b)for(unsigned c=0;c<12;++c){
        Front value{};value.raw={-.125f,-0.f,word(1),1.125f,.7654321f,categories[a],categories[b],categories[c]};
        value.postGain=word(0x7fc12345); // Irrelevant unread field must not gate the assembly.
        const auto before=value;
        compareFrame(value,model?synthetic:frontData);
        expect(same(value,before),"assembly preserves all front controls/gain");
        if(value.raw[5]>.5f&&value.raw[5]<1.f)++categoryWitnesses;
    }
}
void rejected(){
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY}){
        for(unsigned slot=0;slot<12;++slot){
            auto f=patterned<Front>();const auto f0=f;auto b=patterned<Back>();const auto b0=b;
            const bool accepted=slot<8?mac::deliverLeadPath1FrontCurrent(slot,bad,f):mac::deliverLeadPath1BackCurrent(slot-8,bad,b);
            expect(!accepted&&same(f,f0)&&same(b,b0),"nonfinite callback rejects before any mutation");++guards;
        }
        for(unsigned slot=0;slot<8;++slot){
            Front f{};f.raw[slot]=bad;auto out=patterned<Frame>();const auto before=out;
            expect(!mac::assembleLeadPath1FrontInputs(f,frontData,out)&&same(out,before),"nonfinite raw frame rejects atomically");++guards;
        }
    }
    for(unsigned slot:{8u,9u,~0u}){auto f=patterned<Front>();const auto before=f;expect(!mac::deliverLeadPath1FrontCurrent(slot,.5f,f)&&same(f,before),"invalid front slot rejects");++guards;}
    for(unsigned slot:{4u,5u,~0u}){auto b=patterned<Back>();const auto before=b;expect(!mac::deliverLeadPath1BackCurrent(slot,.5f,b)&&same(b,before),"invalid back slot rejects");++guards;}
    for(float bad:{2.f,2.5f,65536.f,std::numeric_limits<float>::max()})for(unsigned slot=5;slot<8;++slot){
        Front f{};f.raw[slot]=bad;auto out=patterned<Frame>();const auto before=out;
        expect(!mac::assembleLeadPath1FrontInputs(f,frontData,out)&&same(out,before),"category bounds guard preserves entire160B");++guards;
    }
}
Nodes initialNodes(unsigned seed){
    Nodes ns{};constexpr unsigned steps[]{0,1,2,7,96,256};
    for(unsigned i=0;i<12;++i){auto& n=ns[i];n.steps=steps[(i+seed)%6];n.mode=i>=5&&i<8?1u:0u;n.dirty=0;n.current=n.target=i>=5&&i<8?0.f:.25f;n.increment=0.f;
        n.declaredDefault=.37f;n.minimum=-1.f;n.maximum=2.f;n.skew=.51f;
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(0x61+i+j);
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(0xb1+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(0xd1+j);
    }return ns;
}
void composedPasses(){
    for(unsigned seed=0;seed<4;++seed){
        Guarded<Nodes> a,b;a.value=b.value=initialNodes(seed);
        Front af{},bf{};Back ab{},bb{};
        for(unsigned i=0;i<8;++i){mac::deliverLeadPath1FrontCurrent(i,a.value[i].current,af);referenceFront(i,b.value[i].current,bf);}
        for(unsigned i=0;i<4;++i){mac::deliverLeadPath1BackCurrent(i,a.value[8+i].current,ab);referenceBack(i,b.value[8+i].current,bb);}
        for(unsigned pass=0;pass<257;++pass){
            if(pass==0||pass==73||pass==128){
                for(unsigned i=0;i<12;++i){float target=(static_cast<int>((seed*7+i*11+pass)%101)-8)*.01f;
                    if(i>=5&&i<8)target=((i+seed+pass)&1u)?1.75f:.75f;
                    if(pass==73)target=a.value[i].target; // Dirty duplicate must retain source restart semantics.
                    ownedStarReference::target(&b.value[i],target);
                    expect(mac::setStarParameter64Target(a.value[i],target)&&same(a.value[i],b.value[i]),"composed OWN target/dirty restart all64B");
                }
            }
            for(unsigned i=0;i<12;++i){
                float ac=word(0x7fc23456),bc=ac;const bool present=(pass+i+seed)%11!=0;
                const bool ar=pass==193?mac::forceStarParameter64(a.value[i],ac,present):mac::advanceStarParameter64(a.value[i],ac,present);
                const bool br=ownedStarReference::tick(&b.value[i],bc,present,pass==193?1u:0u);
                expect(ar==br&&bits(ac)==bits(bc)&&same(a.value[i],b.value[i]),"composed tick all64B+emission vs independent OWN A64");
                if(ar){const bool accepted=i<8?mac::deliverLeadPath1FrontCurrent(i,ac,af):mac::deliverLeadPath1BackCurrent(i-8,ac,ab);expect(accepted,"finite emitted callback accepted");}
                if(br){if(i<8)referenceFront(i,bc,bf);else referenceBack(i-8,bc,bb);}
                ++ticks;bytes+=64;
            }
            expect(same(af,bf)&&same(ab,bb),"all12 routed callbacks preserve front36/back24B");
            bytes+=sizeof(Front)+sizeof(Back);
            compareFrame(af,frontData); // Even on an entirely clean pass.
            expect(a.intact()&&b.intact(),"composed nodes canaries");++passes;
        }
    }
}
void orderWitness(){
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(const auto* p:{&frontPoints,&back1Points,&back2Points})for(unsigned i=1;i<4096;++i){
        const float value=i*0x1p-12f;
        unsigned j=1;while(j<10&&value>(*p)[j*2])++j;
        const float width=(*p)[j*2]-(*p)[(j-1)*2];
        const float height=(*p)[j*2+1]-(*p)[(j-1)*2+1];
        const float delta=value-(*p)[(j-1)*2];
        const float divided=height/width;
        const float product=divided*delta;
        const float wrongDb=product+(*p)[(j-1)*2+1];
        const float wrong=::__exp10f(wrongDb*.05f);
        const float correct=ownedMacLeadPath1ControlCurveReference(value,p->data());
        if(bits(wrong)!=bits(correct))++operationOrderWitnesses;
    }
}
}

void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;
    auto synthetic=frontData;
    for(unsigned i=0;i<128;++i)synthetic.embeddings[i]=(static_cast<int>(i)-64)*0x1p-7f;
    observeHeap=true;
    for(auto environment:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(environment);directDeliveries();inputFrames(synthetic);rejected();composedPasses();orderWitness();
        expect(fpcr()==environment,"inherits and preserves caller FPCR");
    }
    observeHeap=false;
    expect(categoryWitnesses>0,"category truncation differs from round near0.5");
    expect(operationOrderWitnesses>0,"FMUL before FDIV has raw-bit witnesses vs divide-first");
    expect(news==0&&deletes==0,"no C++ new/delete in numeric/control operations");
    std::printf("checks=%llu failures=%llu direct_callbacks=%llu frames=%llu rejected=%llu node_ticks=%llu composed_passes=%llu compared_bytes=%llu category_witnesses=%llu operation_order_witnesses=%llu new=%llu delete=%llu Source_calls=0\n",checks,failures,deliveries,frames,guards,ticks,passes,bytes,categoryWitnesses,operationOrderWitnesses,news.load(),deletes.load());
    return failures?1:0;
}
