#include "RecoveredInputGate.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace reloaded::dsp::gate;
namespace {void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}}
int main(){try{
    InputGateState s;require(resetInputGate(s,48000.f,1.f/6.f),"Default gate reset failed");
    const float initial=s.thresholdSmoother.gain.current;
    require(initial!=s.thresholdSmoother.gain.target&&s.thresholdSmoother.gain.remainingSamples==480.f,"Threshold startup ramp was lost");
    std::array<float,32> detector{},audio{};float quietGain=1.f;
    for(unsigned block=0;block<64;++block){detector.fill(0.f);renderInputGateGainBlock32(detector.data(),s);quietGain=detector.back();}
    require(quietGain<.05f,"Silent detector did not attenuate");
    for(unsigned block=0;block<64;++block){detector.fill(1.f);renderInputGateGainBlock32(detector.data(),s);}
    require(detector.back()==1.f,"Loud detector did not open gate");
    detector.fill(1.f);audio.fill(.001f);const auto input=detector;
    processInputGateBlock32(audio.data(),detector.data(),s);
    require(detector==input&&audio[31]==.001f,"Separate detector routing changed input1 or used audio as detector");
    for(unsigned block=0;block<1800;++block){detector.fill(0.f);renderInputGateGainBlock32(detector.data(),s);
        for(float gain:detector)require(std::isfinite(gain)&&gain>=0.f&&gain<=1.f,"Gain outside finite0..1");}
    const float released=detector.back();require(released<.05f,"Gate failed to close after detector release");
    InputGateState low,high;require(resetInputGate(low,48000.f,0.f)&&resetInputGate(high,48000.f,1.f),"Threshold endpoint prepare failed");
    std::array<float,32> lowGain,highGain;
    for(unsigned block=0;block<64;++block){lowGain.fill(.001f);highGain.fill(.001f);
        renderInputGateGainBlock32(lowGain.data(),low);renderInputGateGainBlock32(highGain.data(),high);}
    require(lowGain.back()>.9f&&highGain.back()<.05f,"Threshold endpoint behavior is inconsistent");
    const auto saved=s;require(!setInputGateThresholdNormalized(s,std::numeric_limits<float>::quiet_NaN()),"NaN threshold accepted");
    require(!resetInputGate(s,0.f,.5f)&&std::memcmp(&s,&saved,sizeof(s))==0,"Rejected gate settings mutated state");
    std::cout<<"{\"status\":\"PASS\",\"state_bytes\":"<<sizeof(s)<<",\"startup_ramp_samples\":480,\"silence_gain\":"<<quietGain
             <<",\"released_gain\":"<<released<<",\"low_threshold_quiet_gain\":"<<lowGain.back()<<",\"high_threshold_quiet_gain\":"<<highGain.back()<<"}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
