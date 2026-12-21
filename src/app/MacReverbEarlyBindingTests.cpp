// Compiled twice: real library integration, and a separately compiled exact
// EarlyProcessing TU with one test-only arithmetic spy. No spy enters DSP lib.
#include "MacReverbEarlyFixture.hpp"
#ifndef EARLY_TEST_SPY
#define EARLY_TEST_SPY 0
#endif

namespace early_test {
inline const Model* model=nullptr;
inline State* actual=nullptr;
inline unsigned calls=0;
inline const char* bad=nullptr;
inline void observe(bool ok,const char* why)noexcept{if(!ok&&!bad)bad=why;}
void run(){
    // Literal sentinel transitions discriminate a modulo-index implementation.
    check(advance(16352)==16384&&advance(16384)==32&&advance(16367)==15,"Early model sentinel control");
    for(unsigned phase=0;phase<boundaries.size();++phase){
        auto state=fixture(phase);auto reference=std::make_unique<State>(*state);auto io=audio(phase);
        const auto wanted=expected(*reference,io,EARLY_TEST_SPY!=0);
        model=&wanted;actual=state.get();calls=0;bad=nullptr;
        call([&]{l::mac::processMacReverbEarlyBlock32(io.left.data(),io.right.data(),*state);return true;});
        if(bad)std::fprintf(stderr,"Early spy: %s\n",bad);
        check(!bad,"Early source-derived tap receiver trace differs");
        if(EARLY_TEST_SPY)check(calls==16,"Early missing/extra tap arithmetic calls");
        for(unsigned i=0;i<32;++i){check(word(io.left[i])==word(wanted.out.left[i]),"Early final L publication");check(word(io.right[i])==word(wanted.out.right[i]),"Early final R publication");}
        check(image(*state)==image(*reference),"Early OWN-policy state/gain/ring/head/scratch bytes differ");
        canaries(io);model=nullptr;actual=nullptr;
    }
}
}

#if EARLY_TEST_SPY
namespace reloaded::dsp::timefx::late::mac::arithmetic {
void accumulateEarlyTapBlock32(float* left,float* right,const float* tapL,
    const float* tapR,float gainL,float gainR)noexcept{
    using namespace early_test;const unsigned tap=calls++;
    if(!model||!actual||tap>=16){observe(false,"extra/unknown Early tap");return;}
    const auto& record=model->taps[tap];
    observe(left==actual->leftScratch.data()&&right==actual->rightScratch.data()&&left!=right,"Early output L/R scratch receiver");
    observe(word(gainL)==word(record.gainL)&&word(gainR)==word(record.gainR),"Early separate gain owner/order");
    for(unsigned i=0;i<32;++i){
        observe(word(tapL[i])==word(record.left[i])&&word(tapR[i])==word(record.right[i]),"Early tap ring/head/frame binding");
        observe(word(left[i])==word(tap?marker(tap-1,false,i):0.f)&&word(right[i])==word(tap?marker(tap-1,true,i):0.f),"Early +0 seed/previous accumulation/order");
        left[i]=marker(tap,false,i);right[i]=marker(tap,true,i);
    }
}
}
#endif
int main(){try{
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){reverb_test::FpScope scope(mode);early_test::run();}
    std::printf("%u Early %s checks; retained OWN mono/predelay/copy policy, no native Early/Original/PCM claim\n",reverb_test::checks,EARLY_TEST_SPY?"test-only receiver/publication":"real FMA integration/A64");return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
