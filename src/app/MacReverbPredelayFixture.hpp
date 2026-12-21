#pragma once
#include "MacReverbEarlyFixture.hpp"
#include "timefx/late/mac/RecoveredMacReverbPredelayProcessing.hpp"
#include "amps/mac/MacMonoGainOwnedA64.hpp"
#include "amps/mac/MacMonoGainTestCases.hpp"

namespace predelay_test {
using namespace reverb_test;
using State=d::timefx::CrossfadePredelay;
using Smoother=d::timefx::Smoother20;
constexpr unsigned capacity=16384;
constexpr std::array<unsigned,4> phases{{0,16352,16367,16383}};
struct GuardedState {
    std::array<std::uint32_t,4> before;
    State state;
    std::array<std::uint32_t,4> after;
};
struct GuardedEarly {
    std::array<std::uint32_t,4> before;
    d::timefx::EarlyReflectionsState state;
    std::array<std::uint32_t,4> after;
};
template<class T>void guards(T& state) {
    state.before.fill(0x13572468);state.after.fill(0xfdb97531);
}
template<class T>void checkGuards(const T& state) {
    for(auto x:state.before)check(x==0x13572468,"state prefix guard");
    for(auto x:state.after)check(x==0xfdb97531,"state suffix guard");
}
inline std::unique_ptr<GuardedState> fixture(unsigned phase,unsigned seed) {
    auto out=std::make_unique<GuardedState>();guards(*out);auto& s=out->state;
    s.sampleRate=48000.f;s.writeIndex=phases[phase];s.pending=0;
    s.padding={{0x3a,0x55,0xc7}};s.activeHead=seed&1;s.delay={{7+phase,47+phase*3}};
    s.gains[0]={48000.f,100.f,.25f,.9f,960.f};
    s.gains[1]={44100.f,101.f,-.5f,.25f,31.f};
    for(unsigned i=0;i<capacity;++i)
        s.ring[i]=float(int((i*13+seed*7)%127)-63)*0x1p-10f;
    return out;
}
inline std::array<Block,2> readHeads(const State& s) {
    std::array<Block,2> result{};
    // Independent per-cell modulo model,not the candidate's masked loop.
    for(unsigned h=0;h<2;++h)for(unsigned i=0;i<32;++i)
        result[h][i]=s.ring[(s.writeIndex+capacity-s.delay[h]%capacity+i)%capacity];
    return result;
}
inline void gainReference(Block& samples,Smoother& s) {
    std::array<float,3> semantic{{s.current,s.target,s.remainingSamples}};
    ownedMacMonoGain::process(samples.data(),semantic.data());
    s.current=semantic[0];s.remainingSamples=semantic[2];
}
inline void retainedHandoff(State& s) {
    if(s.pending==0)return;
    const auto& selected=s.gains[s.activeHead];
    constexpr float epsilon=0x1.4f8b58p-17f;
    const bool complete=!(std::fabs(selected.target-selected.current)>epsilon)
                        || selected.remainingSamples<=0.f;
    if(!complete)return;
    s.activeHead=1-s.activeHead;
    auto& g=s.gains[s.activeHead];
    d::GainState semantic{g.current,g.target,g.remainingSamples};
    const d::GainTiming timing{g.sampleRate,g.smoothingMilliseconds};
    // Explicit inherited OWN setter dependency,not Source1ed3d28 proof.
    d::setGainTarget(semantic,timing,1.f);
    g.current=semantic.current;g.target=semantic.target;
    g.remainingSamples=semantic.remainingSamples;s.pending=0;
}
inline void publish(Block& audio,State& s,const Block& original,
                    const std::array<Block,2>& heads) {
    const unsigned start=s.writeIndex;
    for(unsigned i=0;i<32;++i)s.ring[(start+i)%capacity]=original[i];
    s.writeIndex=(start+32)%capacity;
    for(unsigned i=0;i<32;++i)audio[i]=early_test::add(heads[1][i],heads[0][i]);
}
inline void reference(Block& audio,State& s) {
    const Block original=audio;auto heads=readHeads(s);
    gainReference(heads[0],s.gains[0]);gainReference(heads[1],s.gains[1]);
    retainedHandoff(s);publish(audio,s,original,heads);
}
inline void compare(const GuardedState& actual,const GuardedState& expected,
                    const GuardedAudio& audio,const GuardedAudio& expectedAudio) {
    checkGuards(actual);canaries(audio);
    check(std::memcmp(&actual.state,&expected.state,sizeof(State))==0,
          "predelay whole state/ring/metadata");
    check(image(audio)==image(expectedAudio),"predelay whole IO/guards");
}
inline void seed(Smoother& g,const ownedMacMonoGain::CaseSeed& value) {
    g.current=value.current;g.target=value.target;g.remainingSamples=value.remaining;
}
inline void beforeBlock(unsigned id,unsigned block,Smoother& g) {
    d::GainState semantic{g.current,g.target,g.remainingSamples};
    ownedMacMonoGain::beforeBlock(id,block,semantic);
    g.current=semantic.current;g.target=semantic.target;
    g.remainingSamples=semantic.remainingSamples;
}
inline early_test::Model earlyReference(d::timefx::EarlyReflectionsState& s,
                                        const GuardedAudio& original) {
    early_test::Model model;model.out=original;
    for(unsigned i=0;i<32;++i)
        s.monoScratch[i]=early_test::mul(
            early_test::mul(early_test::add(original.left[i],original.right[i]),.5f),.25f);
    reference(s.monoScratch,s.predelay);
    auto& taps=s.taps;
    // Reuse only independently written per-cell helpers,never old expected().
    early_test::write(taps.ringLeft,taps.writeLeft,s.monoScratch);
    early_test::write(taps.ringRight,taps.writeRight,s.monoScratch);
    s.leftScratch.fill(0.f);s.rightScratch.fill(0.f);
    for(unsigned tap=0;tap<16;++tap) {
        auto& record=model.taps[tap];
        record.left=early_test::read(taps.ringLeft,taps.readLeft[tap]);
        record.right=early_test::read(taps.ringRight,taps.readRight[tap]);
        record.gainL=taps.gainLeft[tap];record.gainR=taps.gainRight[tap];
        for(unsigned i=0;i<32;++i) {
            s.leftScratch[i]=early_test::fused(record.left[i],record.gainL,s.leftScratch[i]);
            s.rightScratch[i]=early_test::fused(record.right[i],record.gainR,s.rightScratch[i]);
        }
    }
    model.out.left=s.leftScratch;model.out.right=s.rightScratch;return model;
}
inline float marker(unsigned head,unsigned frame) {
    return head?-.5f-float(frame)*0x1p-9f:.125f+float(frame)*0x1p-10f;
}
struct SpyContext {
    State* owner=nullptr;unsigned calls=0;
    std::array<Block,2> input{};
    std::array<d::GainState,2> snapshots{};
    std::array<float,2> currents{{1.25f,-.75f}},remaining{{31.5f,64.f}};
};
inline SpyContext* context=nullptr;
inline void spy(float* audio,d::GainState& gain) {
    check(context&&context->calls<2,"exactly two gain calls");
    auto& c=*context;const unsigned h=c.calls;const auto& expected=c.snapshots[h];
    check(word(gain.current)==word(expected.current)
          &&word(gain.target)==word(expected.target)
          &&word(gain.remainingSamples)==word(expected.remainingSamples),
          "ordered independent smoother snapshot");
    for(unsigned i=0;i<32;++i)
        check(word(audio[i])==word(c.input[h][i]),"ordered head/frame/ring input");
    if(h==1) {
        check(word(c.owner->gains[0].current)==word(c.currents[0])
              &&word(c.owner->gains[0].remainingSamples)==word(c.remaining[0]),
              "head0 state published before head1");
        check(word(c.owner->gains[0].target)==word(c.snapshots[0].target),
              "head0 temporary target must not leak");
        check(word(c.owner->gains[1].current)==word(c.snapshots[1].current)
              &&word(c.owner->gains[1].remainingSamples)==word(c.snapshots[1].remainingSamples),
              "head1 owner advanced before its call");
    }
    for(unsigned i=0;i<32;++i)audio[i]=marker(h,i);
    gain.current=c.currents[h];gain.remainingSamples=c.remaining[h];
    gain.target=-1000.f-float(h); // Deliberate test-only snapshot mutation.
    ++c.calls;
}
} // namespace predelay_test
