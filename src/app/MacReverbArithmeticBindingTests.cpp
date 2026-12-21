// Test-only receiver spies. Compiles the candidate MacProcessing separately;
// these definitions never enter RecoveredDsp or the normal renderer. This is
// a binding/publication trace, not a numerical Reverb or PCM oracle.
#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbArithmetic.hpp"
#include "timefx/late/mac/RecoveredMacReverbAMix.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include "amps/mac/RecoveredMacStereoGain.hpp"
#include <algorithm>

namespace binding {
using namespace reverb_test;
namespace math=l::mac::arithmetic;
struct Trace {
    l::LateNetworkAState* a=nullptr;
    l::LateNetworkBState* b=nullptr;
    std::array<unsigned,18> startA{};
    std::array<unsigned,13> startB{};
    std::array<unsigned,3> oscillators{};
    std::array<unsigned,6> modulation{};
    std::array<bool,26> filterSeen{};
    unsigned mode=0,amix=0,feedback=0,paired=0,taps=0,filters=0,gains=0;
    Block diffuseLeft{},diffuseRight{},diffuseB{};
    std::array<float*,2> tapOutputs{},amixOutputs{};
    const char* failure=nullptr;
};
inline Trace trace{};
void observe(bool ok,const char* text)noexcept{if(!ok&&!trace.failure)trace.failure=text;}
float mul(float a,float b)noexcept{float out;asm volatile("fmul %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
float add(float a,float b)noexcept{float out;asm volatile("fadd %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
bool equal(float a,float b)noexcept{return word(a)==word(b);}
float ringValue(unsigned network,unsigned ring,unsigned index)noexcept{
    const float tag=.25f+float(network*32+ring)*0x1p-7f;
    return tag+((network==0?ring>=14:ring>=7)?float(index)*0x1p-18f:0.f);
}
float readExpected(unsigned network,unsigned ring,unsigned delay,unsigned frame)noexcept{
    const auto& r=network==0?trace.a->rings[ring]:trace.b->rings[ring];
    const auto start=network==0?trace.startA[ring]:trace.startB[ring];
    const auto index=(start+r.size-delay+frame)%r.size;
    return ringValue(network,ring,index);
}
float filterTag(unsigned id,unsigned frame)noexcept{return float(id+1)*0x1p-5f+float(frame)*0x1p-12f;}
float feedbackTag(unsigned network,unsigned branch,unsigned frame)noexcept{return float(33+network*8+branch)*0x1p-5f+float(frame)*0x1p-12f;}
float modTag(unsigned id,unsigned frame)noexcept{return -float(id+1)*0x1p-3f-float(frame)*0x1p-11f;}
float oldX(unsigned id)noexcept{return float(id+1)*.125f;}
float oldY(unsigned id)noexcept{return -float(id+1)*.25f;}
float increment(unsigned id)noexcept{return float(id+1)*.0625f;}
math::OscillatorPair newOsc(unsigned id)noexcept{return {.5f+float(id)*.0625f,-.25f-float(id)*.03125f};}
float previous(unsigned id)noexcept{return id<4?float(id+1)*.0625f:-float(id-3)*.125f;}
float next(unsigned id)noexcept{const auto o=newOsc(id<4?id/2:2);return mul(id<4?3.f:5.f,id%2?o.y:o.x);}

float allpassValue(float input,float delayed,float coefficient)noexcept{
    const float write=add(-mul(coefficient,delayed),input);
    return add(mul(coefficient,write),delayed);
}
template<std::size_t N>void seed(std::array<l::LateRing,N>& rings,unsigned network,std::array<unsigned,N>& starts){
    for(unsigned j=0;j<N;++j){auto& ring=rings[j];check(ring.samples&&ring.size>32,"prepared receiver has no usable ring");
        starts[j]=ring.writeIndex=ring.size-17;
        for(unsigned i=0;i<ring.size;++i)ring.samples[i]=ringValue(network,j,i);
    }
}
void initialize(l::ReverbProcessingState& state,unsigned mode){
    trace={};trace.mode=mode;
    trace.a=&at<l::LateNetworkAState>(state,0xad0);
    trace.b=&at<l::LateNetworkBState>(state.bytes.data()+0x450+0x33ae0,0x140);
    auto& a=*trace.a;auto& b=*trace.b;
    seed(a.rings,0,trace.startA);seed(b.rings,1,trace.startB);
    a.oscillatorX=oldX(0);a.oscillatorY=oldY(0);a.oscillatorIncrement=increment(0);
    a.oscillator2X=oldX(1);a.oscillator2Y=oldY(1);a.oscillator2Increment=increment(1);
    b.oscillatorX=oldX(2);b.oscillatorY=oldY(2);b.oscillatorIncrement=increment(2);
    a.modulationScale=3;b.modulationScale=5;a.feedback=.125f;b.feedback=.25f;
    b.inputDiffusion1=.25f;b.inputDiffusion2=.375f;b.modulatedDiffusion=.25f;
    for(unsigned j=0;j<4;++j)a.previousModulation[j]=previous(j);
    for(unsigned j=0;j<2;++j)b.previousModulation[j]=previous(4+j);
    auto* ap=state.bytes.data()+0x450+0x240;
    auto* bp=state.bytes.data()+0x450+0x33ae0;
    for(auto offset:{0x278u,0x1b8u,0xf8u})at<float>(ap,offset)=1.f;
    for(auto offset:{0x2d2b0u,0x2d1f0u})at<float>(bp,offset)=1.f;
    for(unsigned i=0;i<32;++i){
        float left=ringValue(0,0,0),right=ringValue(0,1,0);
        for(unsigned j=0;j<4;++j){left=allpassValue(left,ringValue(0,2+j,0),.7f);right=allpassValue(right,ringValue(0,6+j,0),.7f);}
        trace.diffuseLeft[i]=left;trace.diffuseRight[i]=right;
        // Independent source mono graph after tagged filters20 and21.
        const float mono=add(mul(filterTag(21,i),.5f),add(mul(filterTag(20,i),.5f),0.f));
        float input=add(add(mono,0.f),mono);
        for(unsigned j=1;j<=4;++j)input=allpassValue(input,ringValue(1,j,0),j<=2?.25f:.375f);
        trace.diffuseB[i]=input;
    }
}
void verifyRingWrites(){
    auto& a=*trace.a;auto& b=*trace.b;
    constexpr unsigned rotation[]{3,0,1,2};
    for(unsigned id=0;id<6;++id){
        const bool active=id<4?trace.mode==0:trace.mode==1;
        check(trace.modulation[id]==unsigned(active),"modulated receiver visit count");
        if(!active)continue;
        const auto& ring=id<4?a.rings[10+id]:b.rings[5+id-4];
        const auto start=id<4?trace.startA[10+id]:trace.startB[5+id-4];
        const auto branch=id<4?rotation[id]:(id==4?1u:0u);
        const float coefficient=id<4?.7f:.25f;
        for(unsigned i=0;i<32;++i){
            const float expected=add(-mul(coefficient,modTag(id,i)),feedbackTag(id<4?0:1,branch,i));
            check(equal(ring.samples[(start+i)%ring.size],expected),"modulated allpass wrote wrong feedback branch/coefficient/order");
        }
    }
    for(unsigned j=0;j<a.rings.size();++j)check(a.rings[j].writeIndex==(trace.startA[j]+(trace.mode==0?32u:0u))%a.rings[j].size,"A ring index publication");
    // B ring0 is a prepared but unused predelay receiver in the retained OWN
    // processing policy. Do not require a new mutation or infer Native use.
    for(unsigned j=0;j<b.rings.size();++j)check(b.rings[j].writeIndex==(trace.startB[j]+(trace.mode==1&&j!=0?32u:0u))%b.rings[j].size,"B ring index publication");
}
void receivers(){
    auto owner=std::make_unique<l::RecoveredReverb>();
    for(unsigned mode:{0u,1u}){
        check(owner->prepare(48000.f,settings()),"binding fixture prepare");
        auto& state=Access::frame(*owner);suppliedFixture(state,mode);initialize(state,mode);
        auto& a=*trace.a;auto& b=*trace.b;
        const auto inactiveA=image(at<l::LateNetworkAStorage>(state,0xad0));
        const auto inactiveB=image(at<l::LateNetworkBStorage>(state.bytes.data()+0x450+0x33ae0,0x140));
        const auto beforeA=a.rings;const auto beforeB=b.rings;
        auto ff=filters(state);std::array<std::array<float,4>,26> history{};
        for(unsigned j=0;j<26;++j)history[j]=*ff[j].history;
        auto audioBlock=audio();l::ReverbProcessingContext context;prepare(context);
        check(call([&]{return l::processRecoveredReverbBlock32(audioBlock.left.data(),audioBlock.right.data(),state,context);}),"binding dispatcher rejected trace fixture");
        if(trace.failure)std::fprintf(stderr,"binding trace: %s\n",trace.failure);
        check(!trace.failure,"source-derived arithmetic receiver trace differs");
        check(context.valid&&!context.requiresPrepare,"binding success changed rejection latch");
        check(trace.amix==(mode==0?2u:0u)&&trace.feedback==(mode==0?4u:0u)&&trace.paired==(mode==1?1u:0u)&&trace.taps==(mode==1?14u:0u),"extra/missing arithmetic calls");
        check(trace.filters==(mode==0?18u:12u)&&trace.gains==12,"existing filter/gain receiver count");
        for(unsigned id=0;id<3;++id)check(trace.oscillators[id]==unsigned(mode==0?id<2:id==2),"oscillator visit count");
        for(unsigned j=0;j<4;++j)check(equal(a.previousModulation[j],mode==0?next(j):previous(j)),"A previous-modulation publication");
        for(unsigned j=0;j<2;++j)check(equal(b.previousModulation[j],mode==1?next(4+j):previous(4+j)),"B previous-modulation publication");
        const auto a0=mode==0?newOsc(0):math::OscillatorPair{oldX(0),oldY(0)};
        const auto a1=mode==0?newOsc(1):math::OscillatorPair{oldX(1),oldY(1)};
        const auto b0=mode==1?newOsc(2):math::OscillatorPair{oldX(2),oldY(2)};
        check(equal(a.oscillatorX,a0.x)&&equal(a.oscillatorY,a0.y)&&equal(a.oscillator2X,a1.x)&&equal(a.oscillator2Y,a1.y)&&equal(b.oscillatorX,b0.x)&&equal(b.oscillatorY,b0.y),"oscillator result published to wrong receiver");
        check(equal(a.oscillatorIncrement,increment(0))&&equal(a.oscillator2Increment,increment(1))&&equal(b.oscillatorIncrement,increment(2)),"oscillator increment changed");
        for(unsigned j=0;j<18;++j)check(a.rings[j].samples==beforeA[j].samples&&a.rings[j].size==beforeA[j].size,"A ring descriptor rebound");
        for(unsigned j=0;j<13;++j)check(b.rings[j].samples==beforeB[j].samples&&b.rings[j].size==beforeB[j].size,"B ring descriptor rebound");
        for(unsigned j=0;j<26;++j)check(image(*ff[j].history)==image(history[j]),"trace-only filter spy changed history");
        verifyRingWrites();canaries(audioBlock);
        if(mode==0)check(image(at<l::LateNetworkBStorage>(state.bytes.data()+0x450+0x33ae0,0x140))==inactiveB,"inactive B receiver/sample storage changed");
        else check(image(at<l::LateNetworkAStorage>(state,0xad0))==inactiveA,"inactive A receiver/sample storage changed");
    }
}
} // namespace binding

namespace reloaded::dsp::timefx::late::mac::arithmetic {
OscillatorPair oscillatorStep(float x,float y,float inc)noexcept{
    using namespace binding;
    for(unsigned id=0;id<3;++id)if(equal(x,oldX(id))&&equal(y,oldY(id))&&equal(inc,increment(id))){
        observe(trace.oscillators[id]++==0,"duplicate oscillator input receiver");return newOsc(id);
    }
    observe(false,"oscillator arguments do not identify an owned receiver");return {};
}
void modulatedRingBlock32(float* output,const LateRing& ring,std::int32_t delay,float prev,float following)noexcept{
    using namespace binding;
    constexpr std::int32_t delays[]{0x8fd,0xb56,0xc63,0x961,0x43c,0x5b8};
    unsigned id=6;
    for(unsigned j=0;j<4;++j)if(&ring==&trace.a->rings[10+j])id=j;
    for(unsigned j=0;j<2;++j)if(&ring==&trace.b->rings[5+j])id=4+j;
    if(id==6){observe(false,"unknown modulated ring descriptor");std::fill_n(output,32,0.f);return;}
    observe(trace.modulation[id]++==0,"duplicate modulated ring");
    observe(delay==delays[id]&&equal(prev,previous(id))&&equal(following,next(id)),"modulated delay/endpoint binding");
    for(unsigned i=0;i<32;++i)output[i]=modTag(id,i);
}
void pointSixAccumulateBlock32(float* accumulator,const float* input,bool subtract)noexcept{
    using namespace binding;
    constexpr unsigned rings[]{10,10,12,9,11,7,8,9,9,11,10,12,7,8};
    constexpr unsigned delays[]{0x1ad,0x129f,0xc93,0xc8a,0x6b7,0x12e,0xc0d,0x239,0x16d9,0x10d7,0xd4d,0xc3,0x21c,0x7bd};
    const auto id=trace.taps++;
    if(id>=14){observe(false,"extra point-six tap");return;}
    observe(subtract==(id%7>=3),"B tap sign/order");
    const unsigned channel=id/7;
    if(id%7==0)trace.tapOutputs[channel]=accumulator;
    observe(accumulator==trace.tapOutputs[channel],"B tap changed its channel accumulator");
    if(channel==1)observe(trace.tapOutputs[0]!=trace.tapOutputs[1],"B tap L/R accumulators alias");
    for(unsigned i=0;i<32;++i){observe(equal(input[i],readExpected(1,rings[id],delays[id],i)),"B tap ring/delay/frame binding");accumulator[i]=float(id+1)*.125f;}
}
void feedbackBlock32(float* branch,const float* input,float coefficient)noexcept{
    using namespace binding;
    const auto id=trace.feedback++;
    if(id>=4){observe(false,"extra A feedback block");return;}
    observe(equal(coefficient,.125f),"A feedback coefficient binding");
    const auto& diffuse=id%2==0?trace.diffuseLeft:trace.diffuseRight;
    for(unsigned i=0;i<32;++i){observe(equal(branch[i],filterTag(8+id,i))&&equal(input[i],diffuse[i]),"A feedback branch/diffuse binding");branch[i]=feedbackTag(0,id,i);}
}
void feedbackPairBlock32(float* a,float* b,const float* input,float coefficient)noexcept{
    using namespace binding;
    observe(trace.paired++==0&&equal(coefficient,.25f),"B paired feedback visit/coefficient");
    for(unsigned i=0;i<32;++i){
        observe(equal(a[i],readExpected(1,11,6000,i))&&equal(b[i],readExpected(1,12,0x13ed,i))&&equal(input[i],trace.diffuseB[i]),"B paired feedback branch/diffuse binding");
        a[i]=feedbackTag(1,0,i);b[i]=feedbackTag(1,1,i);
    }
}
void mixATapBlocks32(float* output,const FourTapBlocks& taps,bool rightChannel)noexcept{
    using namespace binding;
    constexpr unsigned left[]{0xc9,0x541,0x1e7,0x6f4};
    constexpr unsigned right[]{0x4b1,0x91,0x381,0x30c};
    observe(trace.amix++==unsigned(rightChannel),"A tap left/right call order");
    trace.amixOutputs[unsigned(rightChannel)]=output;
    if(rightChannel)observe(trace.amixOutputs[0]!=trace.amixOutputs[1],"A mix L/R outputs alias");
    for(unsigned j=0;j<4;++j)for(unsigned i=0;i<32;++i)observe(equal(taps[j][i],readExpected(0,14+j,rightChannel?right[j]:left[j],i)),"A tap ring/delay/channel binding");
    for(unsigned i=0;i<32;++i)output[i]=(rightChannel?-.5f:.5f)+float(i)*0x1p-10f;
}
} // namespace reloaded::dsp::timefx::late::mac::arithmetic

namespace reloaded::dsp::timefx::tape::mac {
bool biquadBlock32(WriteBlock32 audio,BiquadView view)noexcept{
    using namespace binding;
    if(!view.coefficients||!view.history||!audio.data||audio.frames!=32){observe(false,"invalid filter spy view");return false;}
    const auto bits=word(view.coefficients->b0);
    if(bits<0x3f000000u||(bits-0x3f000000u)%0x1000u){observe(false,"invalid filter tag");return false;}
    const auto id=(bits-0x3f000000u)/0x1000u;
    if(id>=26){observe(false,"unknown filter receiver");return false;}
    observe(!trace.filterSeen[id],"duplicate filter receiver");trace.filterSeen[id]=true;++trace.filters;
    if(id==12||id==13)for(unsigned i=0;i<32;++i)observe(equal(audio.data[i],(id==13?-.5f:.5f)+float(i)*0x1p-10f),"A mix output channel/publication binding");
    for(unsigned i=0;i<32;++i)audio.data[i]=filterTag(id,i);return true;
}
}
namespace reloaded::dsp::amps::mac {
void processStereoGainBlock32(float* left,float* right,GainState& state)noexcept{
    using namespace binding;
    ++trace.gains;const auto bits=word(state.target);
    if(bits<0x3f200000u+488u||(bits-0x3f200000u-488u)%0x400u){observe(false,"invalid gain receiver tag");return;}
    const unsigned id=(bits-0x3f200000u-488u)/0x400u;
    observe(id<14,"unknown gain receiver");
    if(id==11){
        observe(left==trace.tapOutputs[0]&&right==trace.tapOutputs[1],"B tap output L/R wet receiver binding");
        for(unsigned i=0;i<32;++i)observe(equal(left[i],.875f)&&equal(right[i],1.75f),"B tap output marker publication");
    }
}
}
int main(){try{
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){reverb_test::FpScope scope(mode);binding::receivers();}
    std::printf("%u Reverb arithmetic receiver/publication trace checks; test-only spies, no numeric/Original/PCM or production-link claim\n",reverb_test::checks);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
