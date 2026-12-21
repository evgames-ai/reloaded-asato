// Test-only physical-leaf spies. This exact candidate Mac CPP is compiled
// into this executable separately; none of these definitions enter RecoveredDsp
// or the renderer. Numeric work uses the already-qualified Comp leaf and the
// same OWN A64 Mono implementation on two independent pre-state clones.
#include "MacReverbTestSupport.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include "compressor/mac/RecoveredMacCompBiquad.hpp"
#include "amps/mac/RecoveredMacStereoGain.hpp"
#include "amps/mac/MacMonoGainOwnedA64.hpp"
#include "timefx/RecoveredEarlyReflections.hpp"
#include <algorithm>
#include <limits>

namespace dispatch {
using namespace reverb_test;
struct Event {char kind;unsigned id;};
struct FilterCall {bool visited=false,success=false;std::array<float,5> coefficients{};std::array<float,2> before{},after{};};
struct GainCall {bool visited=false;d::GainState before{},after{};Block leftBefore{},rightBefore{},leftAfter{},rightAfter{};};
inline std::array<Event,64> events{};
inline std::array<FilterCall,26> filterCalls{};
inline std::array<GainCall,14> gainCalls{};
inline unsigned eventCount=0,filterCount=0,gainCount=0,failAt=std::numeric_limits<unsigned>::max();
inline bool bad=false;
void observe(bool ok)noexcept{if(!ok)bad=true;}
void event(char kind,unsigned id)noexcept{if(eventCount<events.size())events[eventCount++]={kind,id};else bad=true;}
void clear(unsigned failure=std::numeric_limits<unsigned>::max()){events={};filterCalls={};gainCalls={};eventCount=filterCount=gainCount=0;failAt=failure;bad=false;}
std::array<Event,32> expected(unsigned mode,unsigned& count){
    std::array<Event,32> result{};count=0;
    const auto add=[&](char kind,unsigned id){result[count++]={kind,id};};
    add('G',0);
    if(mode==0){for(unsigned i:{4u,8u,5u,9u,6u,10u,7u,11u})add('F',i);for(unsigned i=12;i<18;++i)add('F',i);add('G',8);add('G',9);}
    if(mode==1){for(unsigned i=18;i<26;++i)add('F',i);add('G',10);add('G',11);}
    add('G',12);add('G',13);add('G',1);add('G',2);
    add('F',0);add('F',1);add('G',3);add('F',2);add('F',3);add('G',4);
    add('G',5);add('G',6);add('G',7);return result;
}
std::array<float,5> gainImage(GainRef g){return {{*g.fs,*g.ms,*g.current,*g.target,*g.remaining}};}
void verify(l::ReverbProcessingState& state,
            const std::array<std::array<float,4>,26>& beforeHist,
            const std::array<std::array<float,5>,14>& beforeGains,
            unsigned mode,unsigned failure){
    check(!bad,"physical spy tag/state/domain failure");
    unsigned expectedCount=0;auto wanted=expected(mode,expectedCount);
    unsigned filterOrdinal=0,terminal=expectedCount;
    for(unsigned i=0;i<expectedCount;++i)if(wanted[i].kind=='F'&&filterOrdinal++==failure){terminal=i+1;break;}
    check(eventCount==terminal,"missing/extra selected primitive visit");
    for(unsigned i=0;i<terminal;++i)check(events[i].kind==wanted[i].kind&&events[i].id==wanted[i].id,"wrong source-derived owner/channel/order");
    auto ff=filters(state);
    for(unsigned i=0;i<ff.size();++i){
        const auto& call=filterCalls[i];
        check(word((*ff[i].history)[2])==word(beforeHist[i][2])&&word((*ff[i].history)[3])==word(beforeHist[i][3]),"unused filter histories changed");
        for(unsigned k=0;k<4;++k)check(word(*ff[i].metadata[k])==0x7fc03300u+i*4+k,"unused filter producer metadata changed");
        check(*ff[i].type==0xface0000u+i,"unused filter type changed");
        if(call.visited){
            check(word(call.coefficients[0])==0x3f000000u+i*0x1000u&&call.coefficients[1]==.125f&&call.coefficients[2]==-.0625f&&call.coefficients[3]==.125f&&call.coefficients[4]==-.03125f,"coefficient mapping differs");
            for(unsigned k=0;k<2;++k)check(word(call.before[k])==word(beforeHist[i][k]),"initial history mapped incorrectly");
        }
        for(unsigned k=0;k<2;++k)check(word((*ff[i].history)[k])==word(call.success?call.after[k]:beforeHist[i][k]),"history publication/failure prefix differs");
    }
    auto gg=gains(state);
    for(unsigned i=0;i<gg.size();++i){
        auto now=gainImage(gg[i]);const auto& call=gainCalls[i];
        check(word(now[0])==word(beforeGains[i][0])&&word(now[1])==word(beforeGains[i][1])&&word(now[3])==word(beforeGains[i][3]),"gain wrote Fs/ms/target");
        if(call.visited){check(word(call.before.current)==word(beforeGains[i][2])&&word(call.before.target)==word(beforeGains[i][3])&&word(call.before.remainingSamples)==word(beforeGains[i][4]),"gain initial state mapping");}
        check(word(now[2])==word(call.visited?call.after.current:beforeGains[i][2])&&word(now[4])==word(call.visited?call.after.remainingSamples:beforeGains[i][4]),"gain advanced twice or published wrong state");
    }
}
void suppliedOwnersAndPrefixes(){
    auto owner=std::make_unique<l::RecoveredReverb>();auto reference=std::make_unique<l::RecoveredReverb>();
    for(unsigned mode:{0u,1u,2u}){
        const unsigned visited=mode==0?18u:mode==1?12u:4u;
        for(unsigned failure=0;failure<=visited;++failure){
            check(owner->prepare(48000.f,settings()),"spy fixture owner prepare");
            check(reference->prepare(48000.f,settings()),"spy Early reference prepare");
            auto& state=Access::frame(*owner);auto& ref=Access::frame(*reference);suppliedFixture(state,mode);suppliedFixture(ref,mode);
            auto ff=filters(state);auto gg=gains(state);
            std::array<std::array<float,4>,26> beforeHist{};std::array<std::array<float,5>,14> beforeGains{};
            for(unsigned i=0;i<ff.size();++i)beforeHist[i]=*ff[i].history;
            for(unsigned i=0;i<gg.size();++i)beforeGains[i]=gainImage(gg[i]);
            auto a=audio(0);const auto original=a;auto expectedInput=a;
            std::array<float,3> gl{{*gg[0].current,*gg[0].target,*gg[0].remaining}},gr=gl;
            ownedMacMonoGain::process(expectedInput.left.data(),gl.data());ownedMacMonoGain::process(expectedInput.right.data(),gr.data());
            auto expectedEarly=expectedInput;
            d::timefx::processEarlyReflectionsBlock32(expectedEarly.left.data(),expectedEarly.right.data(),at<d::timefx::EarlyReflectionsState>(ref,0x61ea0));
            l::ReverbProcessingContext context;prepare(context);clear(failure);
            const bool ok=call([&]{return l::processRecoveredReverbBlock32(a.left.data(),a.right.data(),state,context);});
            check(ok==(failure==visited),"controlled leaf failure did not propagate");
            verify(state,beforeHist,beforeGains,mode,failure);
            check(image(gainCalls[0].leftBefore)==image(original.left)&&image(gainCalls[0].rightBefore)==image(original.right),"input pair mapping");
            if(ok){
                check(gainCount==12u-(mode==2?2u:0u)&&filterCount==visited,"stable-mode semantic count");
                check(image(gainCalls[1].leftBefore)==image(expectedEarly.left)&&image(gainCalls[1].rightBefore)==image(expectedEarly.right),"saved Early pair mapping");
                check(image(gainCalls[5].leftBefore)==image(original.left)&&image(gainCalls[5].rightBefore)==image(original.right),"original pair lost before input gain/latency");
                check(image(gainCalls[6].leftBefore)==image(expectedInput.left)&&image(gainCalls[6].rightBefore)==image(expectedInput.right),"post-input dry pair mapping");
                check(image(gainCalls[7].leftBefore)==image(gainCalls[4].leftAfter)&&image(gainCalls[7].rightBefore)==image(gainCalls[4].rightAfter),"suffix dry gains changed working pair");
            }else{
                check(!context.valid&&context.requiresPrepare,"failed leaf did not latch metadata");
                const auto frozen=image(Access::object(*owner));const auto frozenAudio=image(a);const auto calls=eventCount;
                check(!call([&]{return l::processRecoveredReverbBlock32(a.left.data(),a.right.data(),state,context);}),"rejected epoch reran DSP");
                check(image(Access::object(*owner))==frozen&&image(a)==frozenAudio&&eventCount==calls,"rejected epoch mutated state/audio or visited a leaf");
            }
            canaries(a);
        }
    }
}
} // namespace dispatch

namespace reloaded::dsp::timefx::tape::mac {
bool biquadBlock32(WriteBlock32 audio,BiquadView view) noexcept {
    using namespace dispatch;
    if(!view.coefficients||!view.history||audio.frames!=32||!audio.data){bad=true;return false;}
    const auto bits=word(view.coefficients->b0);
    if(bits<0x3f000000u||(bits-0x3f000000u)%0x1000u){bad=true;return false;}
    const unsigned id=(bits-0x3f000000u)/0x1000u;if(id>=26){bad=true;return false;}
    auto& record=filterCalls[id];observe(!record.visited);record.visited=true;
    record.coefficients={{view.coefficients->b0,view.coefficients->b1,view.coefficients->b2,view.coefficients->a1,view.coefficients->a2}};
    record.before={{view.history->z1,view.history->z2}};event('F',id);
    if(filterCount++==failAt)return false;
    reloaded::dsp::compressor::Biquad32State state{view.coefficients->b0,view.coefficients->b1,view.coefficients->b2,view.coefficients->a1,view.coefficients->a2,view.history->z1,view.history->z2};
    Block staged;std::copy_n(audio.data,32,staged.data());
    if(!reloaded::dsp::compressor::mac::processBiquadBlock32(staged.data(),state)){bad=true;return false;}
    std::copy_n(staged.data(),32,audio.data);view.history->z1=state.z1;view.history->z2=state.z2;
    record.after={{state.z1,state.z2}};record.success=true;return true;
}
}
namespace reloaded::dsp::amps::mac {
void processStereoGainBlock32(float* left,float* right,GainState& state) noexcept {
    using namespace dispatch;
    const auto bits=word(state.target);
    if(bits<0x3f200000u+488u||(bits-0x3f200000u-488u)%0x400u){bad=true;return;}
    const unsigned id=(bits-0x3f200000u-488u)/0x400u;if(id>=14){bad=true;return;}
    auto& record=gainCalls[id];observe(!record.visited&&left&&right&&left!=right);record.visited=true;record.before=state;event('G',id);++gainCount;
    std::copy_n(left,32,record.leftBefore.data());std::copy_n(right,32,record.rightBefore.data());
    GainState l=state,r=state;ownedMacMonoGain::process(left,&l.current);ownedMacMonoGain::process(right,&r.current);observe(std::memcmp(&l,&r,sizeof(l))==0);
    state.current=l.current;state.remainingSamples=l.remainingSamples;record.after=state;
    std::copy_n(left,32,record.leftAfter.data());std::copy_n(right,32,record.rightAfter.data());
}
}
int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){reverb_test::FpScope scope(mode);dispatch::suppliedOwnersAndPrefixes();}std::printf("%u Reverb source-derived dispatch/owner/prefix checks; test-only leaf spies, no Original/PCM or production-link claim\n",reverb_test::checks);return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
