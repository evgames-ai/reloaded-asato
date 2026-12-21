#include "RecoveredDrive1981Mono.hpp"
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace reloaded::dsp::drives;
namespace {
void check(bool pass,const char* message) {
    if(!pass)throw std::runtime_error(message);
}
bool finite(const std::array<float,32>& samples) {
    for(auto sample:samples)if(!std::isfinite(sample))return false;
    return true;
}
}

int main() {
    try {
        Drive1981MonoState state;
        Drive1981Parameters controls;
        controls.bypassed=true;
        prepareDrive1981Mono(state,48000.f,controls);
        std::array<float,32> original, audio;
        for(unsigned i=0;i<32;++i)original[i]=std::sin(float(i)*.4f)*.125f;
        audio=original;
        processDrive1981MonoBlock32(audio.data(),state);
        check(std::memcmp(original.data(),audio.data(),sizeof(audio))==0,
              "Prepared bypass must pass the mono dry signal exactly");
        check(state.dryDelay.writeIndex==32,"Dry ring must advance even when bypassed");
        for(auto value:state.recurrent.hidden)
            check(value==0.f,"Bypassed core must not advance the recurrent state");

        controls.bypassed=false;
        prepareDrive1981Mono(state,48000.f,controls);
        controls.volume=1.f;
        setDrive1981Parameters(state,controls);
        check(state.wetMagnitude.target==1.f&&state.wetMagnitude.remainingSamples==960.f,
              "Changed level must schedule the recovered 20ms volume smoother");
        controls.bypassed=true;
        setDrive1981Parameters(state,controls);
        check(state.currentActive==1&&state.desiredActive==0&&state.transitioning==1
              &&state.wetMix.target==0.f&&state.wetMix.remainingSamples==2400.f,
              "Bypass must first fade the active wet path over 50ms");
        for(unsigned i=0;i<75;++i) {
            audio=original;processDrive1981MonoBlock32(audio.data(),state);
            check(finite(audio),"Bypass fade must remain finite");
        }
        check(state.currentActive==0&&state.dryMix.target==1.f,
              "After wet fade completes, dry path must be activated and faded in");
        for(unsigned i=0;i<76;++i) {
            audio=original;processDrive1981MonoBlock32(audio.data(),state);
        }
        check(std::memcmp(original.data(),audio.data(),sizeof(audio))==0,
              "Completed bypass transition must converge to exact dry audio");

        controls.bypassed=false;
        setDrive1981Parameters(state,controls);
        check(state.currentActive==0&&state.desiredActive==1&&state.dryMix.target==0.f,
              "Enabling the effect must first fade the dry path");
        setDrive1981Bypassed(state,true);
        check(state.currentActive==1&&state.desiredActive==0&&state.transitioning==1
              &&state.wetMix.target==0.f,
              "Reversal during a fade must resolve the prior transition first");

        Drive1981MonoState a,b,other;
        prepareDrive1981Mono(a,48000.f,{.2f,.3f,.7f,false});
        prepareDrive1981Mono(b,48000.f,{.2f,.3f,.7f,false});
        prepareDrive1981Mono(other,48000.f,{.8f,.7f,.7f,false});
        double difference=0.;
        for(unsigned block=0;block<128;++block) {
            std::array<float,32> x,y,z;
            for(unsigned i=0;i<32;++i)
                x[i]=y[i]=z[i]=std::sin(float(block*32+i)*.017f)*.01f;
            processDrive1981MonoBlock32(x.data(),a);
            processDrive1981MonoBlock32(y.data(),b);
            processDrive1981MonoBlock32(z.data(),other);
            check(finite(x)&&finite(z),"Recovered weights must produce finite sustained audio");
            check(std::memcmp(x.data(),y.data(),sizeof(x))==0,
                  "The same recovered state must continue deterministically");
            for(unsigned i=0;i<32;++i)difference+=std::fabs(x[i]-z[i]);
        }
        check(difference>0.001,"Drive/Cut must affect the recovered conditioned network");
        std::cout<<"PASS Drive1981 initialization, parameter response, bypass completion/reversal, deterministic sustained audio\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
