#include "MacReverbPredelayFixture.hpp"
#if !defined(PRED_TEST_SPY) || (PRED_TEST_SPY!=0 && PRED_TEST_SPY!=1)
#error PRED_TEST_SPY must be explicitly zero or one
#endif

#if PRED_TEST_SPY
namespace reloaded::dsp::amps::mac {
void processMonoGainBlock32(float* audio,GainState& gain) noexcept {
    ::predelay_test::spy(audio,gain);
}
}
#endif
namespace predelay_test {
inline void runCandidate(GuardedAudio& audio,State& state) {
    call([&] {d::timefx::late::mac::processMacReverbPredelayBlock32(audio.left.data(),state);return true;});
}
#if PRED_TEST_SPY
void bindingCases() {
    for(unsigned phase=0;phase<phases.size();++phase)for(unsigned active=0;active<2;++active) {
        auto actual=fixture(phase,active),expected=std::make_unique<GuardedState>(*actual);
        auto audio=reverb_test::audio(phase+active),expectedAudio=audio;
        auto& state=actual->state;state.activeHead=active;expected->state.activeHead=active;
        SpyContext spyState;spyState.owner=&state;spyState.input=readHeads(state);
        std::array<Block,2> marked{};
        for(unsigned h=0;h<2;++h) {
            const auto& g=state.gains[h];
            spyState.snapshots[h]={g.current,g.target,g.remainingSamples};
            expected->state.gains[h].current=spyState.currents[h];
            expected->state.gains[h].remainingSamples=spyState.remaining[h];
            for(unsigned i=0;i<32;++i)marked[h][i]=marker(h,i);
        }
        publish(expectedAudio.left,expected->state,audio.left,marked);
        context=&spyState;runCandidate(audio,state);context=nullptr;
        check(spyState.calls==2,"one call per head");
        compare(*actual,*expected,audio,expectedAudio);
    }
}
#else
void corpusCases() {
    const auto cases=ownedMacMonoGain::fixedCases();
    for(unsigned id=0;id<cases.size();++id)for(unsigned phase=0;phase<phases.size();++phase) {
        auto actual=fixture(phase,id);
        seed(actual->state.gains[0],cases[id]);
        seed(actual->state.gains[1],cases[(id+19)%64]);
        auto expected=std::make_unique<GuardedState>(*actual);
        for(unsigned block=0;block<4;++block) {
            for(unsigned h=0;h<2;++h) {
                const unsigned caseId=h?(id+19)%64:id;
                beforeBlock(caseId,block,actual->state.gains[h]);
                beforeBlock(caseId,block,expected->state.gains[h]);
            }
            auto audio=reverb_test::audio(block);
            audio.left=ownedMacMonoGain::input(id+phase*7,block);
            auto expectedAudio=audio;reference(expectedAudio.left,expected->state);
            runCandidate(audio,actual->state);
            compare(*actual,*expected,audio,expectedAudio);
        }
    }
}
void literalCases() {
    for(unsigned which=0;which<3;++which) {
        auto actual=fixture(0,0);auto& s=actual->state;s.ring.fill(1.f);
        s.gains[1].current=s.gains[1].target=s.gains[1].remainingSamples=0.f;
        auto& g=s.gains[0];
        g.current=which?0.f:value(0x3f800001);
        g.target=which?1.f:value(0x40000020);
        g.remainingSamples=which==0?128.f:which==1?32.f:1.f;
        auto expected=std::make_unique<GuardedState>(*actual);
        auto audio=reverb_test::audio(),expectedAudio=audio;
        audio.left.fill(1.f);expectedAudio=audio;
        reference(expectedAudio.left,expected->state);runCandidate(audio,s);
        compare(*actual,*expected,audio,expectedAudio);
        check(word(g.current)==(which==0?0x3fa00011u:which==1?0x3f800000u:0x42000000u),
              "independent analytic endpoint");
        check(word(g.remainingSamples)==(which?0u:0x42c00000u),"analytic countdown");
        if(which==0) {
            check(word(audio.left[0])==0x3f800001u
                  &&word(audio.left[1])==0x3f810001u,"literal Mac roundedDelta witness");
            Block split;split.fill(1.f);
            d::GainState pe{value(0x3f800001),value(0x40000020),128.f};
            d::processGainBlock32(split.data(),pe);
            check(word(split[1])==0x3f810002u,"independent old PE split-control witness");
        }
    }
}
void handoffCases() {
    for(unsigned which=0;which<7;++which)for(unsigned active=0;active<2;++active) {
        auto actual=fixture(which%4,which);auto& s=actual->state;s.activeHead=active;
        s.pending=which==0?0:which==6?2:1;
        auto& selected=s.gains[active];selected.current=1.f;selected.target=0.f;
        selected.remainingSamples=which==1?64.f:32.f;
        if(which>=3) {selected.current=which==4?.25f:0.f;selected.remainingSamples=which==3?-32.f:0.f;}
        auto& next=s.gains[1-active];next.current=.125f;next.target=.5f;next.remainingSamples=240.f;
        if(which==5){next.current=.25f;next.target=1.f;next.remainingSamples=96.f;}
        auto expected=std::make_unique<GuardedState>(*actual);
        for(unsigned block=0;block<3;++block) {
            auto audio=reverb_test::audio(which+block),expectedAudio=audio;
            reference(expectedAudio.left,expected->state);runCandidate(audio,s);
            compare(*actual,*expected,audio,expectedAudio);
            if(block==0) {
                check(s.activeHead==(which<2?active:1-active),"literal head transition");
                check(s.pending==(which==1?1:0),"literal pending transition");
                if(which==5)
                    check(word(s.gains[1-active].remainingSamples)==word(64.f),
                          "already-target setter must not restart countdown");
            }
        }
    }
}
void wholeEarlyCases() {
    for(unsigned phase=0;phase<early_test::boundaries.size();++phase)for(unsigned which=0;which<4;++which) {
        auto actual=std::make_unique<GuardedEarly>();guards(*actual);
        actual->state=*early_test::fixture(phase);
        actual->state.opaquePrefix.fill(0xa7);
        auto& p=actual->state.predelay;
        const float currents[4][2]{{value(0x3f800001),0.f},{.25f,-.5f},{0.f,1.f},{1.f,.125f}};
        const float targets[4][2]{{value(0x40000020),0.f},{.9f,.25f},{1.f,0.f},{0.f,.75f}};
        const float remains[4][2]{{128.f,0.f},{32.5f,31.f},{64.f,33.f},{32.f,960.f}};
        for(unsigned h=0;h<2;++h) {
            p.gains[h].current=currents[which][h];p.gains[h].target=targets[which][h];
            p.gains[h].remainingSamples=remains[which][h];
        }
        if(which==0)p.ring.fill(1.f);
        auto expected=std::make_unique<GuardedEarly>(*actual);
        for(unsigned block=0;block<3;++block) {
            auto audio=reverb_test::audio(which+block);
            const auto model=earlyReference(expected->state,audio);
            call([&] {d::timefx::late::mac::processMacReverbEarlyBlock32(
                audio.left.data(),audio.right.data(),actual->state);return true;});
            checkGuards(*actual);canaries(audio);
            check(std::memcmp(&actual->state,&expected->state,sizeof(actual->state))==0,
                  "real Early whole state and predelay route");
            check(image(audio)==image(model.out),"real Early whole IO/guards");
            if(which==0&&block==0)
                check(word(actual->state.monoScratch[1])==0x3f810001u,
                      "Early must reach Mac predelay roundedDelta graph");
        }
    }
}
#endif
}
int main() {
    try {
        const auto saved=reverb_test::fpcr();
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}) {
            reverb_test::FpScope scope(mode);
#if PRED_TEST_SPY
            predelay_test::bindingCases();
#else
            predelay_test::corpusCases();predelay_test::literalCases();
            predelay_test::handoffCases();predelay_test::wholeEarlyCases();
#endif
        }
        reverb_test::check(reverb_test::fpcr()==saved,"FPCR scope restored");
        std::printf("%u predelay %s checks; OWN typed fields/handoff policy only; no Original/PCM/ABI claim\n",
                    reverb_test::checks,PRED_TEST_SPY?"receiver/publication":"real A64 and Early integration");
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());return 1;
    }
}
