#include "RecoveredProteinMono.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace reloaded::dsp::drives;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool finite(const std::array<float,32>& audio){for(auto x:audio)if(!std::isfinite(x))return false;return true;}
}
int main() {
    try {
        ProteinMonoState state;
        ProteinParameters controls;
        controls.bypassed=true;prepareProteinMono(state,48000.f,controls);
        std::array<float,32> original,audio;
        for(unsigned i=0;i<32;++i)original[i]=std::sin(float(i)*.3f)*.1f;
        audio=original;processProteinMonoBlock32(audio.data(),state);
        check(std::memcmp(original.data(),audio.data(),sizeof(audio))==0,"Prepared Protein bypass must be exact dry audio");
        check(state.dryDelay.writeIndex==32,"Protein ring must advance in bypass");
        for(auto x:state.active.recurrent.hidden)check(x==0.f,"Protein network must stop advancing in bypass");
        check(state.active.filters[0].biquad.b0==state.active.filters[0].biquad.b1
              &&state.active.filters[0].biquad.b2==0.f&&state.active.filters[0].biquad.a2==0.f,
              "Prepared lowpass must be the recovered first-order circuit");

        controls.bypassed=false;prepareProteinMono(state,48000.f,controls);
        controls.volume=1.f;setProteinParameters(state,controls);
        check(state.active.volumeMagnitude.target==1.f&&state.active.volumeMagnitude.remainingSamples==960.f,
              "Protein volume must schedule20ms recovered gain");
        controls.bypassed=true;setProteinParameters(state,controls);
        check(state.currentActive==1&&state.desiredActive==0&&state.wetMix.remainingSamples==2400.f,
              "Protein bypass must first fade wet over50ms");
        for(unsigned block=0;block<151;++block){audio=original;processProteinMonoBlock32(audio.data(),state);check(finite(audio),"Protein bypass fade must remain finite");}
        check(state.currentActive==0&&std::memcmp(original.data(),audio.data(),sizeof(audio))==0,
              "Protein bypass must complete both fades and return exact dry");
        controls.bypassed=false;setProteinParameters(state,controls);
        setProteinBypassed(state,true);
        check(state.currentActive==1&&state.desiredActive==0&&state.transitioning==1,
              "Protein bypass reversal must preserve original callback ordering");

        ProteinMonoState a,b,changed;
        prepareProteinMono(a,44100.f,{.6f,.4f,.7f,.2f,false});
        prepareProteinMono(b,44100.f,{.6f,.4f,.7f,.2f,false});
        prepareProteinMono(changed,44100.f,{.6f,.4f,.7f,.8f,false});
        check(a.active.filters[2].biquad.b0!=changed.active.filters[2].biquad.b0,
              "MidBoost must change the109Hz recovered peak coefficients");
        double difference=0.;
        for(unsigned block=0;block<128;++block) {
            std::array<float,32>x,y,z;
            for(unsigned i=0;i<32;++i)x[i]=y[i]=z[i]=std::sin(float(block*32+i)*.015f)*.01f;
            processProteinMonoBlock32(x.data(),a);processProteinMonoBlock32(y.data(),b);processProteinMonoBlock32(z.data(),changed);
            check(finite(x)&&finite(z),"Prepared Protein response must remain finite");
            check(std::memcmp(x.data(),y.data(),sizeof(x))==0,"Prepared Protein continuation must be deterministic");
            for(unsigned i=0;i<32;++i)difference+=std::fabs(x[i]-z[i]);
        }
        check(difference>0.0001,"MidBoost must affect sustained processed audio");
        std::cout<<"PASS Protein prepare, real filter shape, level, bypass completion/reversal, MidBoost response and deterministic sustained audio\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
