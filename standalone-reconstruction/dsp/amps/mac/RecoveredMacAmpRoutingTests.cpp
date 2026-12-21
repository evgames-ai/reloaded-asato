#include "RecoveredMacAmpRouting.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace {
bool track=false;unsigned long newCalls=0,deleteCalls=0,checks=0,blocks=0;
void check(bool ok,const char* label) {
    ++checks;if(!ok){std::fprintf(stderr,"FAIL %s at check%lu\n",label,checks);std::abort();}
}
std::uint32_t bits(float x){std::uint32_t w;std::memcpy(&w,&x,4);return w;}
bool same(float x,float y){return bits(x)==bits(y);}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void setFpcr(std::uint64_t x){asm volatile("msr fpcr,%0\n\tisb"::"r"(x):"memory");}
using namespace reloaded::dsp;
using namespace reloaded::dsp::amps::mac;
struct Diagnostic {
    unsigned calls=0;float marker=1.f;bool constant=true;
    std::array<float,32> input{};
};
void diagnostic(float* x,void* raw) noexcept {
    auto& c=*static_cast<Diagnostic*>(raw);++c.calls;
    std::memcpy(c.input.data(),x,128);
    for(unsigned i=0;i<32;++i)x[i]=c.constant?c.marker:x[i]*c.marker;
}
struct Fixture {
    std::uint64_t before=0x123456789abcdef0ull;
    MacAmpRoutingState state{};
    std::uint64_t after=0xfedcba9876543210ull;
    std::array<Diagnostic,3> diagnostics{};
    std::array<MacAmpActiveBody32,3> bodies{};
    Fixture(unsigned active=0) {
        state.currentModel=state.requestedModel=active;
        for(unsigned i=0;i<3;++i) {
            state.modelFade[i]={i==active?1.f:0.f,i==active?1.f:0.f,0.f};
            state.fadeTiming[i]={1000.f,32.f};
            diagnostics[i].marker=float(10+i);bodies[i]={diagnostic,&diagnostics[i]};
        }
    }
    void canaries()const {
        check(before==0x123456789abcdef0ull&&after==0xfedcba9876543210ull,"state canaries");
    }
};
struct Audio {
    std::uint32_t before=0xdeadbeef;
    std::array<float,32> x{};
    std::uint32_t after=0xabcdef01;
    void fill(float x){this->x.fill(x);}
    void canaries()const{check(before==0xdeadbeef&&after==0xabcdef01,"audio canaries");}
};
void process(Fixture& f,Audio& a) {
    const auto control=fpcr();
    check(processMacAmpRoutingBlock32(a.x.data(),f.bodies,f.state),"routing accepted");
    ++blocks;check(fpcr()==control,"FPCR preserved");f.canaries();a.canaries();
}
void transitions() {
    for(unsigned old=0;old<3;++old)for(unsigned next=0;next<3;++next)if(next!=old) {
        Fixture f(old);Audio a;a.fill(1.f);
        check(requestMacAmpModel(float(next),f.state),"request accepted");
        check(f.state.currentModel==old&&f.state.requestedModel==next&&f.state.pending==1,"request waits for fade");
        check(same(f.state.modelFade[old].remainingSamples,32.f),"old fade32");
        process(f,a);
        check(f.diagnostics[old].calls==1&&f.diagnostics[next].calls==0,"only old body through fadeout");
        check(same(a.x[0],float(10+old))&&same(a.x[31],float(10+old)*.03125f),"fadeout endpoints");
        check(f.state.currentModel==next&&f.state.pending==0,"tail commits next");
        check(same(f.state.modelFade[next].target,1.f)&&same(f.state.modelFade[next].remainingSamples,32.f),"tail schedules fadein");
        for(const auto& h:f.state.alignment)check(h.writeIndex==32&&same(h.samples[0],1.f)&&same(h.samples[31],1.f),"all rings advance before body");
        a.fill(1.f);process(f,a);
        check(f.diagnostics[old].calls==1&&f.diagnostics[next].calls==1,"next body begins next block");
        check(same(a.x[0],0.f)&&same(a.x[31],float(10+next)*.96875f),"fadein endpoints");
        a.fill(1.f);process(f,a);
        for(float sample:a.x)check(same(sample,float(10+next)),"new steady output");
        for(unsigned i=0;i<3;++i)check(f.diagnostics[i].calls==(i==old?1u:i==next?2u:0u),"inactive body not advanced");
    }
}
void eventOrder() {
    Fixture f;auto& s=f.state;
    for(unsigned i=0;i<3;++i){s.fadeTiming[i]={1000.f,float((i+1)*32)};s.modelFade[i]={1.f,1.f,0.f};}
    s.modelFade[2]={0.f,0.f,0.f};
    check(requestMacAmpModel(2.f,s),"distinct timing request");
    check(same(s.modelFade[0].remainingSamples,32.f)&&same(s.modelFade[1].remainingSamples,64.f),"per-fade timing tuples");
    check(same(s.modelFade[2].target,0.f)&&same(s.modelFade[2].remainingSamples,0.f),"incoming tuple not scheduled early");
    check(requestMacAmpModel(2.f,s)&&s.currentModel==2&&s.pending==0,"same requested commits pending first");
    check(same(s.modelFade[2].remainingSamples,96.f),"incoming uses its own third timing");
    s.modelFade[2]={.25f,1.f,77.f};
    check(requestMacAmpModel(2.f,s)&&same(s.modelFade[2].remainingSamples,77.f),"duplicate preserves countdown");
    Fixture reverse;check(requestMacAmpModel(1.f,reverse.state),"first request");
    check(requestMacAmpModel(0.f,reverse.state),"reverse before block");
    check(reverse.state.currentModel==1&&reverse.state.requestedModel==0&&reverse.state.pending==1,"pending commit precedes reversal");
    Audio a;a.fill(1.f);process(reverse,a);
    check(reverse.diagnostics[1].calls==1&&reverse.diagnostics[0].calls==0,"reversal calls previously committed model");
    check(reverse.state.currentModel==0&&reverse.state.pending==0,"reverse tail commit");
    Fixture noPending;noPending.state.requestedModel=1;noPending.state.modelFade[0]={0.f,0.f,0.f};
    a.fill(1.f);process(noPending,a);
    check(noPending.state.currentModel==1&&noPending.diagnostics[1].calls==0,"tail switch independent of pending byte");
    Fixture clamp;
    check(requestMacAmpModel(-10.f,clamp.state)&&clamp.state.requestedModel==0,"selector clamps low");
    check(requestMacAmpModel(.99f,clamp.state)&&clamp.state.requestedModel==0,"selector floors fractional");
    check(requestMacAmpModel(10.f,clamp.state)&&clamp.state.requestedModel==2,"selector clamps high");
}
void defaultFadeLedger() {
    Fixture f;for(auto& timing:f.state.fadeTiming)timing={48000.f,50.f};
    for(unsigned m=0;m<3;++m) {
        f.state.alignment[m].writeIndex=17+m;
        for(unsigned i=0;i<128;++i)f.state.alignment[m].samples[i]=float(int(i)-64)*.0078125f;
    }
    const auto histories=f.state.alignment;
    check(requestMacAmpModel(1.f,f.state),"default50ms request");
    check(std::memcmp(histories.data(),f.state.alignment.data(),sizeof(histories))==0,"request preserves warm histories and indices");
    check(same(f.state.modelFade[0].remainingSamples,2400.f),"source default50ms countdown");
    Audio a;
    for(unsigned block=0;block<75;++block) {
        a.fill(1.f);process(f,a);
        check(f.diagnostics[0].calls==block+1&&f.diagnostics[1].calls==0,"75block fadeout body ledger");
        check(f.state.currentModel==(block<74?0u:1u),"switch after final fadeout block");
    }
    check(same(f.state.modelFade[0].current,0.f)&&same(f.state.modelFade[1].remainingSamples,2400.f),"handoff schedules full incoming50ms");
    for(unsigned block=0;block<75;++block) {
        a.fill(1.f);process(f,a);
        check(f.diagnostics[0].calls==75&&f.diagnostics[1].calls==block+1,"75block fadein body ledger");
        if(block==0)check(same(a.x[0],0.f),"default incoming first sample silent");
    }
    check(same(f.state.modelFade[1].current,1.f)&&same(f.state.modelFade[1].remainingSamples,0.f),"default incoming settles after75blocks");
    a.fill(1.f);process(f,a);for(float x:a.x)check(same(x,11.f),"default settled body output");
}
void alignmentAndSum() {
    for(unsigned model=0;model<3;++model) {
        Fixture f(model);for(auto& c:f.diagnostics){c.constant=false;c.marker=1.f;}
        for(unsigned i=0;i<3;++i)f.state.alignment[i].delaySamples=3+128*i;
        Audio a;
        for(unsigned block=0;block<8;++block) {
            a.fill(0.f);if(block==0)a.x[0]=1.f;process(f,a);
            for(unsigned i=0;i<32;++i)check(same(a.x[i],block==0&&i==3?1.f:0.f),"exactly one alignment delay");
            for(const auto& h:f.state.alignment)check(h.writeIndex==((block+1)*32)%128,"inactive ring index");
        }
        for(unsigned i=0;i<3;++i)check(f.diagnostics[i].calls==(i==model?8u:0u),"alignment inactive body count");
    }
    Fixture f(2);for(auto& c:f.diagnostics){c.constant=false;c.marker=1.f;}
    for(auto& g:f.state.modelFade)g={1.f,1.f,0.f};
    f.state.alignment[0].delaySamples=1;f.state.alignment[0].samples[127]=1e20f;
    f.state.alignment[1].delaySamples=1;f.state.alignment[1].samples[127]=-1e20f;
    Audio a;a.fill(1.f);process(f,a);check(same(a.x[0],1.f),"separate sum ordered0 then1 then2");
}
void invalidInputs() {
    Fixture f;Audio a;a.fill(1.f);auto state=f.state;const auto audio=a.x;
    auto unchanged=[&]{check(std::memcmp(&state,&f.state,sizeof(state))==0&&std::memcmp(audio.data(),a.x.data(),128)==0,"invalid input nonmutation");};
    check(!processMacAmpRoutingBlock32(nullptr,f.bodies,f.state),"reject null");unchanged();
    check(!processMacAmpRoutingBlock32(f.state.alignment[0].samples.data(),f.bodies,f.state),"reject state/audio overlap");unchanged();
    alignas(4) std::array<unsigned char,132> unaligned{};
    check(!processMacAmpRoutingBlock32(reinterpret_cast<float*>(unaligned.data()+1),f.bodies,f.state),"reject misaligned");unchanged();
    const auto fn=f.bodies[2].process;f.bodies[2].process=nullptr;
    check(!processMacAmpRoutingBlock32(a.x.data(),f.bodies,f.state),"reject absent body");unchanged();f.bodies[2].process=fn;
    for(unsigned kind=0;kind<7;++kind) {
        f.state=state;
        if(kind==0)f.state.currentModel=3;
        if(kind==1)f.state.requestedModel=3;
        if(kind==2)f.state.pending=2;
        if(kind==3)f.state.alignment[2].writeIndex=128;
        if(kind==4)f.state.modelFade[1].target=std::numeric_limits<float>::quiet_NaN();
        if(kind==5)f.state.fadeTiming[0].sampleRate=std::numeric_limits<float>::infinity();
        if(kind==6)f.state.fadeTiming[2]={1e30f,1e30f};
        auto invalid=f.state;
        check(!processMacAmpRoutingBlock32(a.x.data(),f.bodies,f.state),"reject explicit invalid state");
        check(std::memcmp(&invalid,&f.state,sizeof(invalid))==0,"invalid state unchanged");
        check(!requestMacAmpModel(2.f,f.state)&&std::memcmp(&invalid,&f.state,sizeof(invalid))==0,"invalid request state unchanged");
    }
    f.state=state;
    check(!requestMacAmpModel(std::numeric_limits<float>::quiet_NaN(),f.state),"reject NaN selector");unchanged();
    a.x[7]=std::numeric_limits<float>::infinity();const auto nonfinite=a.x;
    check(!processMacAmpRoutingBlock32(a.x.data(),f.bodies,f.state),"reject nonfinite audio");
    check(std::memcmp(nonfinite.data(),a.x.data(),128)==0&&std::memcmp(&state,&f.state,sizeof(state))==0,"nonfinite audio unchanged");
}
void realtime() {
    Fixture f;Audio a;
    const auto nc=newCalls,dc=deleteCalls;track=true;
    for(unsigned block=0;block<4096;++block) {
        if(block%127==0)check(requestMacAmpModel(float((block/127)%3),f.state),"RT request");
        a.fill(.125f);process(f,a);
    }
    track=false;check(newCalls==nc&&deleteCalls==dc,"zero RT new/delete");
    unsigned calls=0;for(const auto& c:f.diagnostics)calls+=c.calls;
    check(calls==4096,"one callback each RT block");
}
}
void* operator new(std::size_t n){if(track)++newCalls;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track)++deleteCalls;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
int main() {
    const auto original=fpcr();
    for(auto mode:{std::uint64_t(0),std::uint64_t(0x01000000)}) {
        setFpcr(mode);transitions();eventOrder();defaultFadeLedger();alignmentAndSum();invalidInputs();realtime();check(fpcr()==mode,"test mode preserved");
    }
    setFpcr(original);
    std::printf("{\"passed\":true,\"scope\":\"OWN source-static routing composition; no original wrapper execution or runtime selection\",\"checks\":%lu,\"blocks\":%lu,\"fp_modes\":2,\"rt_blocks\":8192,\"new_calls\":%lu,\"delete_calls\":%lu}\n",checks,blocks,newCalls,deleteCalls);
}
