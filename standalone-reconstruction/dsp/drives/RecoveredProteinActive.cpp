#include "RecoveredProteinActive.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../NativeMacFpScope.hpp"
#include "../compressor/mac/RecoveredMacCompBiquad.hpp"
#endif

namespace reloaded::dsp::drives {
void processProteinActiveBlock32(float* samples,ProteinActiveState& state,
                                const ProteinWeights& weights) noexcept {
    const float parameters[]{state.tone,state.gain};
    std::array<float,32> conditioning;
    evaluateProteinConditioner(parameters,weights.conditioning,conditioning.data());
    updateProteinTargets(conditioning.data(),weights.conditioning,state.recurrent);
    processRecurrentBlock32(samples,weights.recurrent,state.recurrent);
    processGainBlock32(samples,state.volumeMagnitude);
    processGainBlock32(samples,state.volumePolarity);
    for(unsigned i=3;i--!=0;) {
        auto& filter=state.filters[i];
        compressor::processCompBiquadBlock32(samples,filter.biquad);
        for(unsigned j=0;j<32;++j)samples[j]=filter.linearGain*samples[j];
        processGainBlock32(samples,filter.postGain);
    }
    for(unsigned j=0;j<32;++j)samples[j]=state.outputGain*samples[j];
}

void processProteinActiveBlock32(float* samples,ProteinActiveState& state) noexcept {
    processProteinActiveBlock32(samples,state,recoveredProteinWeights());
}
} // namespace reloaded::dsp::drives

namespace reloaded::dsp::drives {
bool processProteinActiveBlock32(float* audio,ProteinActiveState& s,ProteinNeuralContext& c)noexcept{
 if(!driveNeuralSupported(c)||!audio){c.supported=c.prepared=false;return false;}
 if(c.profile==DriveNeuralProfile::windowsPe){processProteinActiveBlock32(audio,s);return true;}
 if(!updateProteinNeural({s.tone,s.gain},s.recurrent,c)||!processProteinNeural(audio,s.recurrent,c))return false;
 if(!processDriveWetGainBlock32(audio,s.volumeMagnitude,c)||!processDriveWetGainBlock32(audio,s.volumePolarity,c))return false;
 for(unsigned i=3;i--!=0;){
  auto& f=s.filters[i];
#if defined(__APPLE__) && defined(__aarch64__)
  {
      // The three recurrences need FZ to preserve the reference tail.
      const NativeMacFpScope fp;
      if(!compressor::mac::processBiquadBlock32(audio,f.biquad)){c.supported=c.prepared=false;return false;}
  }
#else
  c.supported=c.prepared=false;return false;
#endif
  for(unsigned j=0;j<32;++j)audio[j]=f.linearGain*audio[j];if(!processDriveGainBlock32(audio,f.postGain,c))return false;
 }
 for(unsigned j=0;j<32;++j)audio[j]=s.outputGain*audio[j];return true;
}
}
