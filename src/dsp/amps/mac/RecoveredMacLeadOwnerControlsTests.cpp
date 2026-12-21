#include "RecoveredMacLeadOwnerControls.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

extern "C" float ownedMacLeadTaperReference(float,const float*) noexcept;
extern "C" void ownedMacLeadSelectorReference(void*,float) noexcept;
extern "C" int ownedMacGainLinearTarget(void*,float) noexcept;
namespace {
namespace mac=reloaded::dsp::amps::mac;
using State=mac::LeadOwnerControlState;using Node=mac::StarParameter64;
#include "MacLeadOwnerControlSourceData.inc"
std::atomic<bool> observe{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,directCalls=0,stages=0,forces=0,events=0,rejected=0,comparedBytes=0,referenceGainCalls=0;
unsigned long long upperTaperWitnesses=0,duplicatePendingWitnesses=0,reversalWitnesses=0,roundWitnesses=0,rampResidues=0;
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof a)==0;}
float word(std::uint32_t w){return std::bit_cast<float>(w);}
std::uint32_t bits(float v){return std::bit_cast<std::uint32_t>(v);}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct Guarded{
    std::array<unsigned char,64> before{};T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x75);after.fill(0x9b);}
    bool intact()const{for(auto c:before)if(c!=0x75)return false;for(auto c:after)if(c!=0x9b)return false;return true;}
};
std::array<Node*,67> nodes(State& s){
    std::array<Node*,67> result{};unsigned k=0;
    for(auto& n:s.external)result[k++]=&n;for(auto& g:s.mono)for(auto& n:g)result[k++]=&n;
    for(auto& g:s.front)for(auto& n:g)result[k++]=&n;for(auto& g:s.back)for(auto& n:g)result[k++]=&n;
    for(auto& g:s.audio)for(auto& n:g)result[k++]=&n;return result;
}
float sample(unsigned i,unsigned seed){return (int((1664525u*(i+seed*37u)+1013904223u)>>21)-1024)*0x1p-13f;}
State initial(unsigned seed){
    State s{};auto ns=nodes(s);constexpr unsigned steps[]{0,1,2,7,96,256,0xffffffffu};
    for(unsigned i=0;i<ns.size();++i){auto& n=*ns[i];
        n.mode=(i+seed)%4;n.steps=steps[(i+seed)%7];n.remaining=(i*3+seed)%11;n.dirty=(i+seed)%3==0?0u:((i+seed)%3==1?1u:0x80u);
        n.target=sample(i,seed);n.current=sample(i+67,seed);n.increment=sample(i+134,seed)*.01f;
        n.declaredDefault=word(0x7fc10000u+i);n.minimum=word(0xffc10000u+i);n.maximum=-.75f;n.skew=word(0x7fc20000u+i);
        for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte((i+seed*3+j)&255u);
        for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(0xa0u+j);
        for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(0xb0u+j);
    }
    s.selector.requested=seed&1u;s.selector.current=(seed>>1)&1u;s.selector.pending=seed%4==0?0u:seed%4==1?1u:seed%4==2?7u:255u;
    constexpr float target[]{0.f,1.f,.25f,-.25f};
    for(unsigned p=0;p<2;++p){s.selector.timing[p]={p?44100.f:48000.f,(seed+p)%3==0?.33333334f:3.5f};s.selector.fade[p]={p?.75f:.375f,target[(seed+p)%4],float(32*(seed%8+1))};}
    s.selector.opaque={std::byte(0x16),std::byte(0x37),std::byte(0x58)};
    s.opaqueTail={std::byte(0x79),std::byte(0x9a),std::byte(0xbb),std::byte(0xdc)};return s;
}
bool metadata(State before,State after){
    const auto a=nodes(before),b=nodes(after);
    for(unsigned i=0;i<a.size();++i){const auto* x=reinterpret_cast<const unsigned char*>(a[i]);const auto* y=reinterpret_cast<const unsigned char*>(b[i]);
        if(std::memcmp(x,y,40)||std::memcmp(x+45,y+45,7))return false;}
    return same(before.selector.timing,after.selector.timing)&&same(before.selector.opaque,after.selector.opaque)
        &&same(before.opaqueTail,after.opaqueTail)&&bits(before.selector.fade[0].current)==bits(after.selector.fade[0].current)
        &&bits(before.selector.fade[1].current)==bits(after.selector.fade[1].current);
}
std::array<float,6> taperPoints(){std::array<float,6> result{};for(unsigned i=0;i<6;++i)result[i]=word(sourceTaperWords[i]);return result;}
const auto points=taperPoints();
float rounded(float value){float r;asm("frinta %s0,%s1":"=w"(r):"w"(value));return r;}
Node& local(State& s,unsigned path,unsigned index){if(index<8)return s.front[path][index];if(index<12)return s.back[path][index-8];return s.audio[path][index-12];}
void refPublic(State& s,unsigned id,float value){ownedStarReference::target(&s.external[sourcePublicDestinations[id-13]],value);}
void refExternal(State& s,unsigned slot,float value){
    if(slot==3){ownedMacLeadSelectorReference(&s.selector,value);return;}
    const auto k=sourceExternalDestinations[slot];
    // Two independent evaluations, matching the retained callback, versus
    // production's one pure evaluation reused under exclusive storage.
    for(unsigned p=0;p<2;++p)ownedStarReference::target(&s.mono[p][k],slot==7?ownedMacLeadTaperReference(value,points.data()):value);
    if(slot==6)ownedStarReference::target(&s.audio[2][0],rounded(value)>0.f?-2.f:-5.f);
}
void refMono(State& s,unsigned path,unsigned slot,float value){
    for(auto index:sourceMonoDestinations[slot])if(index!=255)ownedStarReference::target(&local(s,path,index),value);
}
void refStage(State& s,bool external,unsigned path,bool force){
    const unsigned count=external?13:12;
    for(unsigned i=0;i<count;++i){auto& n=external?s.external[i]:s.mono[path][i];float value;
        if(!ownedStarReference::tick(&n,value,true,force?1u:0u))continue;
        if(external)refExternal(s,i,value);else refMono(s,path,i,value);}
}
void compare(const Guarded<State>& a,const Guarded<State>& r,const State& before,std::uint64_t mode){
    expect(same(a.value,r.value),"whole4344B exact independent OWN routing/selector/math");
    expect(a.intact()&&r.intact(),"all control-state canaries intact");
    expect(metadata(before,a.value),"all67descriptor/opaque/mode/steps and selector timing/gain-current bytes preserved");
    expect(fpcr()==mode,"caller FPCR preserved");comparedBytes+=sizeof(State);
}
void direct(std::uint64_t mode){
    std::array<float,128> currents{};unsigned count=0;
    for(float v:{-std::numeric_limits<float>::max(),-4.f,-1.f,-.5f,std::nextafterf(-.5f,0.f),-0.f,0.f,word(1),word(0x80000001),word(0x00800000),.249f,.499f,.5f,std::nextafterf(.5f,1.f),.75f,1.f,1.75f,4.f,std::numeric_limits<float>::max()})currents[count++]=v;
    for(float x:{0.f,word(0x3e4ccccd),1.f}){currents[count++]=std::nextafterf(x,-INFINITY);currents[count++]=x;currents[count++]=std::nextafterf(x,INFINITY);}
    for(unsigned i=0;i<64;++i)currents[count++]=(int(i*37u%257u)-32)*0x1p-7f;
    expect(count==92,"fixed direct finite/boundary/subnormal corpus");
    for(unsigned c=0;c<count;++c)for(unsigned family=0;family<3;++family){
        const unsigned n=family==0?10:family==1?13:24;
        for(unsigned i=0;i<n;++i){Guarded<State>a,r;a.value=r.value=initial(c+i);const auto before=a.value;const float v=currents[c];bool ok;
            if(family==0){refPublic(r.value,13+i,v);ok=mac::forwardLeadPublicCurrent(13+i,v,a.value);}
            else if(family==1){refExternal(r.value,i,v);ok=mac::deliverLeadExternalCurrent(i,v,a.value);}
            else{refMono(r.value,i/12,i%12,v);ok=mac::deliverLeadMonoCurrent(i/12,i%12,v,a.value);}
            expect(ok,"valid finite normal callback accepted");compare(a,r,before,mode);++directCalls;
            if(family==1&&i==7&&v>word(0x3e4ccccd)&&v<1.f)upperTaperWitnesses+=bits(a.value.mono[0][6].target)!=bits(v);
        }
    }
}
void applyStage(Guarded<State>& a,Guarded<State>& r,bool external,unsigned path,bool force,std::uint64_t mode){
    const auto before=a.value;refStage(r.value,external,path,force);
    const bool ok=external?(force?mac::forceLeadExternal13(a.value):mac::advanceLeadExternal13(a.value))
        :(force?mac::forceLeadMono12(path,a.value):mac::advanceLeadMono12(path,a.value));
    expect(ok,"finite complete control stage accepted");compare(a,r,before,mode);++stages;forces+=force;
}
void publicEvent(Guarded<State>& a,Guarded<State>& r,unsigned id,float value,std::uint64_t mode){
    const auto before=a.value;refPublic(r.value,id,value);
    expect(mac::forwardLeadPublicCurrent(id,value,a.value),"physical public-current event accepted");compare(a,r,before,mode);++events;
}
void profile(State& s){
    constexpr unsigned eModes[]{0,0,0,2,2,2,2,0,0,0,0,0,0};constexpr unsigned mModes[]{0,0,0,2,2,2,0,0,0,0,0,0};
    for(unsigned i=0;i<13;++i){s.external[i].mode=eModes[i];s.external[i].steps=i==0?96:0;}
    for(auto& group:s.mono)for(unsigned i=0;i<12;++i){group[i].mode=mModes[i];group[i].steps=0;}
}
void programs(std::uint64_t mode){
    for(unsigned seed=0;seed<4;++seed){Guarded<State>a,r;a.value=initial(41+seed);profile(a.value);r.value=a.value;
        for(unsigned block=0;block<160;++block){
            if(block%17==0)for(unsigned id=13;id<=22;++id){float value=((block+id*3+seed*7)%17)*.0625f-.0625f;
                if(id==15||id==16)value=((block/17+id+seed)&1u)?1.75f:.75f;
                publicEvent(a,r,id,value,mode);}
            if(block==3||block==4)publicEvent(a,r,13,a.value.external[0].target,mode);
            if(block%31==0)for(unsigned id:{2u,3u,4u}){const float v=id==3?(((block/31+seed)&1u)?1.f:0.f):.125f*float((block+id+seed)%9);
                expect(mac::setStarParameter64Target(a.value.external[id],v),"explicit caller-owned internal target event");ownedStarReference::target(&r.value.external[id],v);}
            const bool force=block==83||block==127;
            applyStage(a,r,true,0,force,mode);applyStage(a,r,false,0,force,mode);applyStage(a,r,false,1,force,mode);
        }
    }
}
void selectorCases(std::uint64_t mode){
    const auto run=[&](State state,float value){Guarded<State>a,r;a.value=r.value=state;refExternal(r.value,3,value);
        expect(mac::deliverLeadExternalCurrent(3,value,a.value),"selector discriminating valid case accepted");compare(a,r,state,mode);return a.value;};
    auto s=initial(1);s.selector.pending=1;s.selector.requested=1;s.selector.current=0;s.selector.fade[1].target=.25f;
    const auto d=run(s,1.f);expect(d.selector.current==1&&d.selector.pending==0&&d.selector.fade[1].target==1.f,"old pending commits/reactivates on duplicate incoming request");++duplicatePendingWitnesses;
    const auto calls=referenceGainCalls;const auto r=run(s,0.f);
    expect(r.selector.current==1&&r.selector.requested==0&&r.selector.pending==1&&r.selector.fade[1].target==0.f&&referenceGainCalls==calls+2,"reversal performs old reactivation then new deactivation,without countdown gating");++reversalWitnesses;
    s=initial(2);s.selector.pending=0;s.selector.current=s.selector.requested=0;
    const auto q=run(s,.25f);expect(q.selector.requested==0&&same(q,s),"FCVTAS before signed-positive selector boolean");++roundWitnesses;
    Guarded<State>a,b;a.value=b.value=initial(7);const auto before=a.value;refExternal(b.value,6,.25f);
    expect(mac::deliverLeadExternalCurrent(6,.25f,a.value),"E6 fractional current accepted");compare(a,b,before,mode);
    expect(a.value.audio[2][0].target==-5.f,"FRINTA before -2/-5 compensation boolean");++roundWitnesses;
    for(float near:{0.f,-0.f,word(1),word(0x80000001),word(0x3727c5ac),-word(0x3727c5ac)}){
        auto z=initial(3);z.selector.pending=0;z.selector.current=z.selector.requested=0;
        z.selector.fade[0]={word(0x7fc12345),near,word(0xffc12345)};z.selector.timing[0]={word(0x7fc23456),INFINITY};
        const auto out=run(z,1.f);
        expect(same(out.selector.fade[0],z.selector.fade[0])&&out.selector.pending==1,"epsilon duplicate preserves target/current/remaining bits and ignores invalid timing");
    }
    // Other current/requested values are handled exactly by the normal signed
    // comparisons; the control layer does not invent an enum clamp.
    for(int current:{-7,2,17})for(int requested:{-3,2,19}){auto z=initial(9);z.selector.current=current;z.selector.requested=requested;z.selector.pending=255;run(z,.75f);}
}
void ramp(std::uint64_t mode){
    Guarded<State>a,r;a.value=initial(13);profile(a.value);for(auto& n:a.value.external)n.dirty=0;
    auto& e=a.value.external[0];e.target=e.current=0.f;e.increment=0.f;e.remaining=0;r.value=a.value;
    publicEvent(a,r,13,1.f,mode);
    for(unsigned i=0;i<96;++i)applyStage(a,r,true,0,false,mode);
    expect(a.value.external[0].remaining==0&&a.value.external[0].dirty!=0&&a.value.external[0].current!=a.value.external[0].target,"96 FADD ticks retain dirty and a nonzero float residue");++rampResidues;
    applyStage(a,r,true,0,false,mode);
    expect(a.value.external[0].dirty==0&&a.value.external[0].current==1.f,"97th tick emits exact target and clears dirty");
    a.value.external[0].dirty=r.value.external[0].dirty=1;a.value.external[0].remaining=r.value.external[0].remaining=7;
    publicEvent(a,r,13,1.f,mode);expect(a.value.external[0].remaining==96,"dirty duplicate restarts96 at E0,not public or Monos");
}
enum class Call{publicCurrent,externalCurrent,monoCurrent,externalAdvance,externalForce,monoAdvance,monoForce};
bool actual(Call kind,State& s,unsigned id,unsigned path,float value){
    switch(kind){case Call::publicCurrent:return mac::forwardLeadPublicCurrent(id,value,s);case Call::externalCurrent:return mac::deliverLeadExternalCurrent(id,value,s);
    case Call::monoCurrent:return mac::deliverLeadMonoCurrent(path,id,value,s);case Call::externalAdvance:return mac::advanceLeadExternal13(s);case Call::externalForce:return mac::forceLeadExternal13(s);
    case Call::monoAdvance:return mac::advanceLeadMono12(path,s);case Call::monoForce:return mac::forceLeadMono12(path,s);}return false;
}
void reject(Call kind,State state,unsigned id,unsigned path,float value,std::uint64_t mode){
    Guarded<State>s;s.value=state;expect(!actual(kind,s.value,id,path,value),"invalid control operation rejected");
    expect(same(s.value,state)&&s.intact(),"rejection preserves all4344B and canaries");expect(fpcr()==mode,"rejection FPCR preserved");++rejected;
}
void guards(std::uint64_t mode){
    const auto base=initial(23);
    for(float bad:{word(0x7fc12345),word(0xffc12345),INFINITY,-INFINITY}){
        for(unsigned id=13;id<=22;++id)reject(Call::publicCurrent,base,id,0,bad,mode);
        for(unsigned id=0;id<13;++id)reject(Call::externalCurrent,base,id,0,bad,mode);
        for(unsigned p=0;p<2;++p)for(unsigned id=0;id<12;++id)reject(Call::monoCurrent,base,id,p,bad,mode);
        // Late second-target failures after a valid first target was staged.
        for(unsigned field=0;field<3;++field){auto s=base;auto& n=s.mono[1][0];(field==0?n.target:field==1?n.current:n.increment)=bad;reject(Call::externalCurrent,s,0,0,.5f,mode);}
        auto s=base;s.back[0][2].increment=bad;reject(Call::monoCurrent,s,10,0,.5f,mode);
        s=base;s.external[12].target=bad;reject(Call::externalForce,s,0,0,.5f,mode);
        s=base;s.front[1][0].current=bad;reject(Call::monoForce,s,0,1,.5f,mode);
    }
    for(unsigned id:{0u,12u,23u,24u,~0u})reject(Call::publicCurrent,base,id,0,.5f,mode);
    for(unsigned id:{13u,14u,~0u})reject(Call::externalCurrent,base,id,0,.5f,mode);
    for(unsigned id:{12u,13u,~0u})reject(Call::monoCurrent,base,id,0,.5f,mode);
    for(unsigned p:{2u,~0u})for(auto kind:{Call::monoCurrent,Call::monoAdvance,Call::monoForce})reject(kind,base,0,p,.5f,mode);
    auto s=base;s.mono[1][6].current=std::numeric_limits<float>::max();reject(Call::externalCurrent,s,7,0,-std::numeric_limits<float>::max(),mode);
    s=base;s.external[0].current=-std::numeric_limits<float>::max();reject(Call::publicCurrent,s,13,0,std::numeric_limits<float>::max(),mode);
    s=base;s.external[0].current=s.external[0].increment=std::numeric_limits<float>::max();s.external[0].mode=0;s.external[0].remaining=1;s.external[0].dirty=1;
    reject(Call::externalAdvance,s,0,0,.5f,mode);
    // Resolve old pending successfully without reading its timing (near1),
    // then reject new outgoing scheduling on that invalid timing. No partial
    // current/requested/pending or first-gain mutation may escape staging.
    s=base;s.selector.pending=1;s.selector.current=1;s.selector.requested=0;s.selector.fade[0].target=1.f;
    s.selector.timing[0].sampleRate=word(0x7fc34567);reject(Call::externalCurrent,s,3,0,1.f,mode);
}
} // namespace

extern "C" void ownedMacLeadSelectorGainReference(void* raw,unsigned path,float value) noexcept {
    auto& s=*static_cast<mac::LeadPathSelectorControl*>(raw);const auto& t=s.timing[path];auto& g=s.fade[path];
    std::array<unsigned char,168> carrier{};const float tuple[]{t.sampleRate,t.smoothingMilliseconds,g.current,g.target,g.remainingSamples};
    std::memcpy(carrier.data()+128,tuple,20);ownedMacGainLinearTarget(carrier.data(),value);std::memcpy(&g,carrier.data()+136,12);++referenceGainCalls;
}
void* operator new(std::size_t n){if(observe.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&observe.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;observe=true;
    for(auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){fpcr(mode);direct(mode);programs(mode);selectorCases(mode);ramp(mode);guards(mode);}
    observe=false;
    expect(directCalls==8648&&forces==48,"fixed callback corpus and48 explicit force-stage entries complete");
    expect(upperTaperWitnesses&&duplicatePendingWitnesses==2&&reversalWitnesses==2&&roundWitnesses==4&&rampResidues==2,"taper/pending/reversal/conversion/ramp tests discriminate alternatives");
    expect(news==0&&deletes==0,"zero observed C++ new/delete across OWN numeric corpus");
    std::printf("checks=%llu failures=%llu direct_callbacks=%llu stage_entries=%llu force_entries=%llu public_events=%llu rejected=%llu compared_bytes=%llu reference_gain_calls=%llu upper_taper_witnesses=%llu duplicate_pending_witnesses=%llu reversal_witnesses=%llu conversion_witnesses=%llu ramp_residues=%llu state_bytes=%zu new=%llu delete=%llu Source_calls=0\n",checks,failures,directCalls,stages,forces,events,rejected,comparedBytes,referenceGainCalls,upperTaperWitnesses,duplicatePendingWitnesses,reversalWitnesses,roundWitnesses,rampResidues,sizeof(State),news.load(),deletes.load());
    return failures?1:0;
}
