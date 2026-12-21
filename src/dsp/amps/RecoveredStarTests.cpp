#include "RecoveredStar.hpp"
#include "RecoveredAmpPower.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
void require(bool value,const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
std::uint32_t bits(float value) {
    std::uint32_t result;
    std::memcpy(&result,&value,4);
    return result;
}
}
int main() {
    try {
        const StarControls distinct {.1f,.6f,.2f,.3f,.4f,.5f,2.f};
        const auto order=distinct.networkOrder();
        require(order==std::array<float,7>{{starGainControl(.1f),.2f,.3f,.4f,.5f,.6f,2.f}},
                "Star native control permutation changed");
        require(starGainControl(0.f)==.1f && starGainControl(.2f)==.2f && starGainControl(1.f)==1.f,
                "Original gain control remapping changed");
        require(bits(starCompensationDecibels(0.f))==0xc2895c29u,
                "Star compensation first point changed");
        require(std::abs(starCompensationDecibels(1.f))<1e-6f,
                "Star compensation final point changed");

        // Original full model1 mono path, default controls, native mode0,
        // freshly loaded state, 0dB output, one impulse block. Source output,
        // corpus and hashes preserved in star-reference/mono-golden/.
        constexpr std::uint32_t expected[32] {
            0xaf5c1b0e,0xb03fced2,0xb0aa6356,0xb0dc226c,0xb0eb51e3,0xb0dd9f7e,0xb0be8ad7,0xb098e681,
            0xb0687040,0xb0291763,0xafed3bf8,0xafa16311,0xaf55dd68,0xaf0a7c84,0xaeafc127,0xae5b0e1d,
            0xae064d95,0xada24093,0xad415a41,0xace37ffc,0xac843fba,0xac1805fa,0xabacddd1,0xab42825a,
            0xaad89d55,0xaa6ec5af,0xaa023ef7,0xa98c993d,0xa9161bda,0xa89e63db,0xa824ffd1,0xa7a96e55
        };
        StarMonoState mono;
        prepareStarMono(48000.f,StarControls{},0.f,mono);
        float samples[32]{1.f};
        processStarMonoBlock32(samples,mono);
        for (unsigned i=0;i<32;++i)
            require(bits(samples[i])==expected[i],"Original Star mono impulse golden changed");
        require(mono.alignment.writeIndex==32 && mono.alignment.samples[0]==1.f,
                "Star alignment copy order changed");
        require(mono.outputGain.current==1.f && mono.polarityGain.current==1.f,
                "Star prepare must reset output smoothers");
        setStarMonoOutputDecibels(-12.f,mono);
        require(mono.outputGain.target==pow10ForAudio(-12.f*.05f) && mono.outputGain.remainingSamples==960.f,
                "Star output level/ramp target changed");
        processStarMonoBlock32(samples,mono);
        require(mono.outputGain.remainingSamples==928.f,"Star output smoother did not advance32");

        StarNeuralState a,b;
        const auto controls=distinct.networkOrder();
        prepareStarNeural(controls,a); b=a;
        float input[32],inplace[32],separate[32];
        for (unsigned i=0;i<32;++i) input[i]=inplace[i]=.02f*std::sin(float(i));
        processStarNeuralBlock32(inplace,inplace,a);
        processStarNeuralBlock32(input,separate,b);
        require(std::memcmp(inplace,separate,sizeof(inplace))==0 && std::memcmp(&a,&b,sizeof(a))==0,
                "Star network in-place processing changed");
        prepareStarNeural(controls,b);
        require(b.condition.currentScale[0]==0.f && b.condition.currentOffset[0]==0.f,
                "Star loader smoothing currents changed");
        for (unsigned i=0;i<48;++i)
            require(b.recurrent.hidden[i]==starModelData().initialHidden[i],"Star initial hidden table skipped");

        StarControls live;
        prepareStarMono(96000.f,live,-12.f,mono);
        mono.alignment.delaySamples=31;
        std::array<float,32> previousFeatures{};
        for (unsigned block=0;block<256;++block) {
            if (block%32==0) {
                live.gain=float(block)/256.f;
                live.master=.25f+live.gain*.5f;
                live.mode=float((block/32)%3);
                setStarMonoControls(live,mono);
                setStarMonoOutputDecibels(-24.f+live.gain*24.f,mono);
            }
            for (unsigned i=0;i<32;++i) samples[i]=.05f*std::sin(float(block*32+i)*.031f);
            processStarMonoBlock32(samples,mono);
            for (float sample:samples) require(std::isfinite(sample),"Star produced nonfinite audio across controls");
            if (block==31) previousFeatures=mono.neural.features;
            if (block==32) require(mono.neural.features!=previousFeatures,"Star mode/gain update was ignored");
        }
        prepareStarMono(48000.f,StarControls{},0.f,mono);
        require(mono.alignment.writeIndex==0 && mono.alignment.samples[31]==0.f,
                "Star reprepare leaked alignment history");
        std::cout<<checks<<" Star checks passed\n";
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
