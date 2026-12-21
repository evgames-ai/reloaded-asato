#include "MacReverbBInputFixture.hpp"
#if !defined(B_INPUT_TEST_SPY) || (B_INPUT_TEST_SPY!=0 && B_INPUT_TEST_SPY!=1)
#error "B_INPUT_TEST_SPY must be explicitly zero or one"
#endif

namespace b_input_test {
unsigned wrapperEntries=0;
bool finalCall(GuardedAudio& audio,Box& mono,l::ReverbProcessingState& state,l::ReverbProcessingContext& context) {
    ++wrapperEntries;
    return call([&]{return reverb_b_input_test::finalPair(audio.left.data(),audio.right.data(),mono.samples.data(),bState(state),context);});
}
void contextSuccess(const l::ReverbProcessingContext& c) {
    check(c.profile==Profile::experimentalMacPrimitives&&c.valid&&!c.requiresPrepare,"success context changed");
}
void contextRejected(const l::ReverbProcessingContext& c) {
    check(c.profile==Profile::experimentalMacPrimitives&&!c.valid&&c.requiresPrepare,"OWN rejection latch/profile");
}

#if B_INPUT_TEST_SPY
// Fakes are confined to this executable. They are a receiver/publication
// trace, not a numerical oracle for all of networkB or a native failure claim.
struct Trace {
    l::ReverbProcessingState* state=nullptr;
    GuardedAudio* audio=nullptr;
    float* expectedMono=nullptr;
    bool whole=false;
    unsigned rejected=99,filters=0,finish=0,doubled=0;
    std::array<l::LateFilter*,8> owners{};
    std::array<l::LateFilter,8> initial{};
    std::array<bool,8> seen{};
    Block originalL{},originalR{};
    float g=0,firstG=1;
    const float* finishMono=nullptr;
    const char* failure=nullptr;
};
inline Trace* active=nullptr;
void observe(bool ok,const char* message) noexcept {
    if(active&&!ok&&!active->failure)active->failure=message;
}
float filterMarker(unsigned id,unsigned i) noexcept {
    const float v=float(id+1)*.125f+float(i)*0x1p-10f;return id&1?-v:v;
}
std::array<float,2> historyMarker(unsigned id) noexcept {
    return {{.25f+float(id)*0x1p-5f,-.125f-float(id)*0x1p-6f}};
}
float monoMarker(unsigned i) noexcept {return i==0?value(0x80000000):-.25f-float(i)*0x1p-9f;}
float diffuseMarker(unsigned i) noexcept {return i==0?value(0x80000000):.375f+float(i)*0x1p-10f;}
void seedSpyFilter(l::LateFilter& f,unsigned id,float scale) {
    seedRealFilter(f,id,0);f.scale=scale;
    f.coefficients={{value(0x3f000000u+id*0x1000u),.125f,-.0625f,.125f,-.03125f}};
    f.history={{float(id+1)*0x1p-9f,-float(id+1)*0x1p-10f,value(0x7fc20000u+id),value(0xff800000)}};
}
Block markedScaled(const Trace& t,unsigned id,bool shared) noexcept {
    Block out;const float g=id>=2?t.firstG:t.g;
    for(unsigned i=0;i<32;++i) {
        out[i]=mul(t.initial[id].scale,filterMarker(id,i));
        if(shared)out[i]=mul(g,out[i]);
    }
    return out;
}
void initializeTrace(Trace& t,GuardedState& state,GuardedAudio& a,Box* mono,unsigned scenario,bool whole=false) {
    t={};t.state=&state.state;t.audio=&a;t.whole=whole;t.expectedMono=mono?mono->samples.data():nullptr;
    t.originalL=a.left;t.originalR=a.right;t.g=value(bindingG[scenario]);t.firstG=.625f;
    auto* p=bState(state.state);
    t.owners[0]=&at<l::LateFilter>(p,finalFilterOffset);t.owners[1]=&at<l::LateFilter>(p,finalFilterOffset+60);
    if(whole) {
        t.owners[2]=&at<l::LateFilter>(p,0x2d238);t.owners[3]=&at<l::LateFilter>(p,0x2d238+60);
        auto& network=at<l::LateNetworkBState>(p,0x140);
        for(unsigned id=4;id<8;++id)t.owners[id]=&network.filters[id-4];
    }
    for(unsigned id=0;id<(whole?8u:2u);++id) {
        const float scale=id<2?value(localScales[scenario][id]):id==2?.5f:id==3?-.75f:1.f;
        seedSpyFilter(*t.owners[id],id,scale);t.initial[id]=*t.owners[id];
    }
    at<float>(p,sharedOffset)=t.g;
    if(whole)at<float>(p,0x2d2b0)=t.firstG;
}
void patchHistory(l::ReverbProcessingState& state,unsigned channel,unsigned id) {
    const auto h=historyMarker(id);auto& f=finalFilter(state,channel);f.history[0]=h[0];f.history[1]=h[1];
}
bool checkedSpy(tapeMac::WriteBlock32 audio,tapeMac::BiquadView view) noexcept {
    if(!active)return false;
    auto& t=*active;
    if(!audio.data||audio.frames!=32||!view.coefficients||!view.history) {
        observe(false,"invalid checked biquad view");return false;
    }
    const auto bits=word(view.coefficients->b0);
    if(bits<0x3f000000u||(bits-0x3f000000u)%0x1000u) {observe(false,"unknown filter tag");return false;}
    const unsigned id=(bits-0x3f000000u)/0x1000u;
    if(id>=8||!t.owners[id]) {observe(false,"wrong filter owner");return false;}
    constexpr std::array<unsigned,8> sequence{{2,3,0,1,4,5,6,7}};
    observe(t.filters<(t.whole?8u:2u)&&id==(t.whole?sequence[std::min(t.filters,7u)]:t.filters),"filter receiver/order");
    observe(!t.seen[id],"duplicate checked recurrence");t.seen[id]=true;++t.filters;
    const auto& c=t.initial[id].coefficients;
    const std::array<float,5> copied{{view.coefficients->b0,view.coefficients->b1,view.coefficients->b2,view.coefficients->a1,view.coefficients->a2}};
    for(unsigned j=0;j<5;++j)observe(word(copied[j])==word(c[j]),"coefficient snapshot binding");
    observe(word(view.history->z1)==word(t.initial[id].history[0])&&word(view.history->z2)==word(t.initial[id].history[1]),"independent history snapshot binding");
    if(id<4) {
        const bool right=id&1;observe(audio.data==(right?t.audio->right.data():t.audio->left.data()),"filter channel pointer");
        const auto input=id>=2?(right?t.originalR:t.originalL):t.whole?markedScaled(t,right?3u:2u,true):(right?t.originalR:t.originalL);
        for(unsigned i=0;i<32;++i)observe(word(audio.data[i])==word(input[i]),"checked recurrence input stage/frame");
        if(right) {
            const unsigned left=id-1;const auto h=historyMarker(left);
            observe(word(t.owners[left]->history[0])==word(h[0])&&word(t.owners[left]->history[1])==word(h[1]),"L history not published before R recurrence");
            const auto expected=markedScaled(t,left,true);
            for(unsigned i=0;i<32;++i)observe(word(t.audio->left[i])==word(expected[i]),"L local/shared not complete before R recurrence");
        }
    }
    if(id==t.rejected)return false; // Deliberate retained OWN transactional refusal.
    for(unsigned i=0;i<32;++i)audio.data[i]=filterMarker(id,i);
    const auto h=historyMarker(id);view.history->z1=h[0];view.history->z2=h[1];return true;
}
void finishSpy(float* mono,const float* left,float* right,float g) noexcept {
    if(!active)return;auto& t=*active;
    observe(t.finish++==0&&t.doubled==0,"finish count/order");
    observe(t.filters==(t.whole?4u:2u),"finish before last R recurrence");
    observe(left==t.audio->left.data()&&right==t.audio->right.data(),"finish L/R identities");
    observe(mono&&(!t.expectedMono||mono==t.expectedMono),"finish mono destination");
    observe(disjoint(mono,128,left,128)&&disjoint(mono,128,right,128)&&disjoint(left,128,right,128),"finish buffer alias");
    observe(disjoint(mono,128,&t.state->bytes,sizeof(t.state->bytes))
            &&disjoint(left,128,&t.state->bytes,sizeof(t.state->bytes))
            &&disjoint(right,128,&t.state->bytes,sizeof(t.state->bytes)),"finish aliases OWN state");
    observe(word(g)==word(t.g)&&word(at<float>(bState(*t.state),sharedOffset))==word(t.g),"immutable gR by-value binding");
    const auto expectedL=markedScaled(t,0,true),expectedR=markedScaled(t,1,false);
    for(unsigned c=0;c<2;++c) {
        const auto h=historyMarker(c);
        observe(word(t.owners[c]->history[0])==word(h[0])&&word(t.owners[c]->history[1])==word(h[1]),"both histories not published before finish");
    }
    if(!mono||!left||!right)return;
    for(unsigned i=0;i<32;++i) {
        observe(word(left[i])==word(expectedL[i])&&word(right[i])==word(expectedR[i]),"finish Lshared/Rlocal32 including tail8");
        right[i]=mul(g,expectedR[i]);mono[i]=monoMarker(i);
    }
    t.finishMono=mono;
}
void doubleSpy(float* diffuse,const float* mono) noexcept {
    if(!active)return;auto& t=*active;
    observe(t.whole&&t.finish==1&&t.doubled++==0,"double after finish exactly once");
    observe(mono==t.finishMono&&diffuse&&disjoint(diffuse,128,mono,128),"double exact mono/destination binding");
    observe(disjoint(diffuse,128,&t.state->bytes,sizeof(t.state->bytes)),"double aliases state");
    if(!mono||!diffuse)return;
    for(unsigned i=0;i<32;++i) {observe(word(mono[i])==word(monoMarker(i)),"double consumed wrong mono frame");diffuse[i]=diffuseMarker(i);}
}
void verifyTrace(const Trace& t,unsigned filters,unsigned finish,unsigned doubled) {
    if(t.failure)std::fprintf(stderr,"B input trace: %s\n",t.failure);
    check(!t.failure,"B-input receiver/publication trace");
    check(t.filters==filters&&t.finish==finish&&t.doubled==doubled,"spy visit counts");
}
void bindingFinalPairs() {
    for(unsigned scenario=0;scenario<4;++scenario) {
        auto actual=freshState();auto a=audio(scenario);auto mono=box();Trace t;
        initializeTrace(t,*actual,a,&mono,scenario);auto expected=std::make_unique<GuardedState>(*actual);
        auto expectedAudio=a;const auto left=markedScaled(t,0,true),right=markedScaled(t,1,true);
        expectedAudio.left=left;expectedAudio.right=right;
        patchHistory(expected->state,0,0);patchHistory(expected->state,1,1);
        l::ReverbProcessingContext context;prepare(context);active=&t;
        const bool ok=finalCall(a,mono,actual->state,context);active=nullptr;
        check(ok,"binding finalpair refused");verifyTrace(t,2,1,0);contextSuccess(context);
        compareState(*actual,*expected);check(image(a)==image(expectedAudio),"binding finalpair complete audio");
        for(unsigned i=0;i<32;++i)check(word(mono.samples[i])==word(monoMarker(i)),"finish mono publication");
        canaries(a);guards(mono);
    }
    for(unsigned refused=0;refused<2;++refused) {
        auto actual=freshState();auto a=audio(17+refused);auto mono=box();Trace t;
        initializeTrace(t,*actual,a,&mono,0);t.rejected=refused;
        auto expected=std::make_unique<GuardedState>(*actual);auto expectedAudio=a;const auto monoBefore=image(mono);
        if(refused==1) {patchHistory(expected->state,0,0);expectedAudio.left=markedScaled(t,0,true);}
        l::ReverbProcessingContext context;prepare(context);active=&t;
        const bool ok=finalCall(a,mono,actual->state,context);active=nullptr;
        check(!ok,"injected checked refusal ignored");verifyTrace(t,refused+1,0,0);contextRejected(context);
        compareState(*actual,*expected);check(image(a)==image(expectedAudio)&&image(mono)==monoBefore,"checked refusal prefix changed");
        canaries(a);guards(mono);
    }
}
void bindingWholeB() {
    auto actual=freshState();auto* p=bState(actual->state);
    auto& storage=at<l::LateNetworkBStorage>(p,0x140);l::initializeLateNetworkB(storage);
    auto& network=l::lateNetworkBState(storage);
    network.modulationScale=3;network.oscillatorX=.5f;network.oscillatorY=-.25f;network.oscillatorIncrement=.0625f;
    network.previousModulation={{.25f,-.125f}};network.inputDiffusion1=.25f;
    network.inputDiffusion2=.375f;network.modulatedDiffusion=.25f;network.feedback=.25f;network.tankDiffusion=.5f;
    for(unsigned j=0;j<network.rings.size();++j) {
        auto& r=network.rings[j];r.writeIndex=r.size-17;
        for(unsigned i=0;i<r.size;++i)r.samples[i]=j==1?0.f:float(int((i*13+j)%31)-15)*0x1p-10f;
    }
    const auto descriptors=network.rings;auto a=audio(23);Trace t;
    initializeTrace(t,*actual,a,nullptr,0,true);
    l::ReverbProcessingContext context;prepare(context);active=&t;++wrapperEntries;
    const bool ok=call([&]{return reverb_b_input_test::algorithm(a.left.data(),a.right.data(),p,context);});active=nullptr;
    check(ok,"binding whole algorithmB refused");verifyTrace(t,8,1,1);contextSuccess(context);
    const auto& ring=network.rings[1];const auto start=descriptors[1].writeIndex;
    // Ring1 delayed cells were explicitly +0 and coefficient positive. Its
    // retained split -product+input is therefore an identity, including -0.
    for(unsigned i=0;i<ring.size;++i) {
        const unsigned relative=(i+ring.size-start)%ring.size;
        const auto expected=relative<32?word(diffuseMarker(relative)):0u;
        check(word(ring.samples[i])==expected,"double output did not reach first allpass ring1");
    }
    for(unsigned j=0;j<network.rings.size();++j) {
        const auto& r=network.rings[j];const auto& old=descriptors[j];
        check(r.samples==old.samples&&r.size==old.size,"networkB ring descriptor changed");
        check(r.writeIndex==(old.writeIndex+(j?32u:0u))%r.size,"networkB ring index publication");
    }
    guards(*actual);canaries(a);
}
#else
void realFinalPairs() {
    for(unsigned p=0;p<12;++p)for(auto g:realG) {
        auto actual=realFixture(p,g);auto expected=std::make_unique<GuardedState>(*actual);
        if(p==0) {
            check(word(finalFilter(actual->state,0).history[0])==0xbbc00000u
                  &&word(finalFilter(actual->state,0).history[1])==0xbb000000u
                  &&word(finalFilter(actual->state,1).history[0])==0xbb000000u
                  &&word(finalFilter(actual->state,1).history[1])==0x3bc00000u,"literal signed history seeds at p0");
        }
        if(p==3||p==10)check(word(finalFilter(actual->state,1).history[1])==0x80000000u,"literal Rz2 negative-zero seed at p3/p10");
        l::ReverbProcessingContext context;prepare(context);
        for(unsigned warm=0;warm<4;++warm) {
            auto a=audio(warm);realInputs(a,p,warm);auto expectedAudio=a;auto mono=box();
            const auto oracle=finalPairReference(expected->state,a);
            expectedAudio.left=oracle.left;expectedAudio.right=oracle.right;
            check(finalCall(a,mono,actual->state,context),"real finalpair refused finite fixture");
            contextSuccess(context);compareState(*actual,*expected);
            check(image(a)==image(expectedAudio),"real finalpair allL/R/guards");
            equal(mono.samples,oracle.mono,"real finalpair allmono");canaries(a);guards(mono);
        }
    }
}
void realRefusals() {
    for(unsigned refused=0;refused<2;++refused) {
        auto actual=realFixture(0,realG[0]);finalFilter(actual->state,refused).coefficients[1]=value(0x7fc54321);
        auto expected=std::make_unique<GuardedState>(*actual);auto a=audio(refused);realInputs(a,0,0);
        auto expectedAudio=a;auto mono=box();const auto monoBefore=image(mono);
        if(refused==1) {
            expectedAudio.left=filterReference(a.left,finalFilter(expected->state,0));
            const float g=at<float>(bState(expected->state),sharedOffset);
            for(auto& s:expectedAudio.left)s=mul(g,s);
        }
        l::ReverbProcessingContext context;prepare(context);
        check(!finalCall(a,mono,actual->state,context),"real invalid coefficient was accepted");contextRejected(context);
        compareState(*actual,*expected);check(image(a)==image(expectedAudio)&&image(mono)==monoBefore,"real OWN transactional refusal prefix");
        canaries(a);guards(mono);
    }
}
#endif
} // namespace b_input_test

#if B_INPUT_TEST_SPY
namespace reloaded::dsp::timefx::tape::mac {
bool biquadBlock32(WriteBlock32 audio,BiquadView view) noexcept {return ::b_input_test::checkedSpy(audio,view);}
}
namespace reloaded::dsp::timefx::late::mac::arithmetic {
void finishBInputBlock32(float* mono,const float* left,float* right,float g) noexcept {::b_input_test::finishSpy(mono,left,right,g);}
void doubleBInputBlock32(float* diffuse,const float* mono) noexcept {::b_input_test::doubleSpy(diffuse,mono);}
}
#endif
int main() {
    try {
        const auto saved=reverb_test::fpcr();
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}) {
            reverb_test::FpScope scope(mode);
#if B_INPUT_TEST_SPY
            b_input_test::bindingFinalPairs();b_input_test::bindingWholeB();
#else
            b_input_test::realFinalPairs();b_input_test::realRefusals();
#endif
        }
        reverb_test::check(reverb_test::fpcr()==saved,"B input FPCR scope restored");
        reverb_test::check(b_input_test::wrapperEntries==(B_INPUT_TEST_SPY?14u:388u),"frozen B input wrapper enumeration");
        std::printf("%u B-input %s checks;%u wrapperentries;OWN policy only,no Original/PCM\n",reverb_test::checks,
                    B_INPUT_TEST_SPY?"receiver/publication":"independent A64 finalpair",b_input_test::wrapperEntries);return 0;
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
