#include "RecoveredDriveNeuralBackend.hpp"
#include "../NativeMacFpScope.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/RecoveredMacDrive1981Numerics.hpp"
#include "../amps/mac/RecoveredMacMonoGain.hpp"
#include "mac/RecoveredMacProteinConditioner.hpp"
#include "../amps/mac/RecoveredMacLeadPath1ProjectionReset.hpp"
#include "../amps/mac/RecoveredMacLeadPath1Network.hpp"
#endif
namespace reloaded::dsp::drives {
namespace {
template<std::size_t N>bool finite(const std::array<float,N>& a)noexcept{for(float f:a)if(!std::isfinite(f))return false;return true;}
bool finite(const RecurrentState& s)noexcept{return finite(s.targetScale)&&finite(s.targetBias)&&finite(s.scale)&&finite(s.bias)&&finite(s.hidden);}
bool finite(const RecurrentWeights& w)noexcept{return finite(w.input)&&finite(w.recurrentFirst)&&finite(w.inputHigher)&&finite(w.recurrentHigher)&&finite(w.output)&&finite(w.biases)&&std::isfinite(w.outputBias);}
template<class C>bool reject(C& c)noexcept{c.supported=false;c.prepared=false;return false;}
bool environment()noexcept{
#if defined(__APPLE__) && defined(__aarch64__)
 return mac1981::supportsCurrentFpEnvironment();
#else
 return false;
#endif
}
template<class B>bool same(const B& a,const B& b)noexcept{return a.model==b.model&&a.activation.evaluate==b.activation.evaluate&&a.activation.context==b.activation.context&&a.initialSeed==b.initialSeed;}
template<class C,class B>bool begin(DriveNeuralProfile profile,float rate,const B& bindings,C& c)noexcept{
 const B chosen=bindings;RecurrentState seed{};
 const bool pe=profile==DriveNeuralProfile::windowsPe;
 const bool mac=profile==DriveNeuralProfile::experimentalMacNeural&&rate==48000.f&&environment()
    &&chosen.model&&chosen.activation.evaluate&&chosen.initialSeed&&finite(*chosen.initialSeed);
 if(mac)seed=*chosen.initialSeed;
 c={};c.profile=c.begunProfile=profile;c.sampleRate=c.begunSampleRate=rate;
 if(!pe&&!mac)return false;
 if(mac){c.bindings=c.begunBindings=chosen;c.seedSnapshot=seed;}
 c.begun=c.supported=true;return true;
}
template<class C>bool supported(const C& c)noexcept{
 if(!c.begun||!c.prepared||!c.supported||c.profile!=c.preparedProfile||c.profile!=c.begunProfile
    ||c.sampleRate!=c.begunSampleRate||!same(c.bindings,c.preparedBindings)||!same(c.bindings,c.begunBindings))return false;
 if(c.profile==DriveNeuralProfile::windowsPe)return true;
 return c.profile==DriveNeuralProfile::experimentalMacNeural&&c.sampleRate==48000.f&&environment()
     &&c.bindings.model&&c.bindings.activation.evaluate&&c.bindings.initialSeed;
}
template<class C>bool preparation(const C& c)noexcept{return c.begun&&c.supported&&!c.prepared&&c.profile==c.begunProfile&&c.sampleRate==c.begunSampleRate&&same(c.bindings,c.begunBindings)&&(c.profile==DriveNeuralProfile::windowsPe||(c.profile==DriveNeuralProfile::experimentalMacNeural&&c.sampleRate==48000.f&&environment()&&c.bindings.model&&c.bindings.activation.evaluate&&c.bindings.initialSeed));}
template<class C>void commit(C& c)noexcept{c.preparedProfile=c.profile;c.preparedBindings=c.bindings;c.prepared=true;}
#if defined(__APPLE__) && defined(__aarch64__)
bool refresh(const std::array<float,2>& in,RecurrentState& state,Drive1981NeuralContext& c)noexcept{
 const auto& w=c.bindings.model->conditioning;const NativeMacFpScope fp;
 return mac1981::conditionFeatures(in,{w.dense,w.denseBias},c.features,c.hyperScratch,
       {c.bindings.activation.evaluate,c.bindings.activation.context})
    &&mac1981::projectTargets(c.features,{w.projectionScale,w.projectionBias,w.baseScale,w.baseBias},{state.targetScale,state.targetBias});
}
bool refresh(const std::array<float,2>& in,RecurrentState& state,ProteinNeuralContext& c)noexcept{
 const auto& w=c.bindings.model->conditioning;const NativeMacFpScope fp;
 if(!mac::conditionFeatures(in,{w.dense,w.denseBias},c.features,c.hyperScratch,
      {c.bindings.activation.evaluate,c.bindings.activation.context}))return false;
 // Joined target-only32-feature program; no reset helper or Lead model data.
 if(!finite(w.projectionScale)||!finite(w.projectionBias)||!finite(w.baseScale)||!finite(w.baseBias))return false;
 amps::mac::projectLeadPath1Features({w.projectionScale,w.projectionBias,w.baseScale,w.baseBias},c.features,state);
 return finite(state.targetScale)&&finite(state.targetBias);
}
bool gainStorage(const float* samples,const GainState& state)noexcept{
 if(!samples)return false;
 const auto audio=reinterpret_cast<std::uintptr_t>(samples);
 const auto gain=reinterpret_cast<std::uintptr_t>(&state);
 constexpr auto bytes=32u*sizeof(float);
 constexpr auto limit=std::numeric_limits<std::uintptr_t>::max();
 if(audio%alignof(float)||gain%alignof(GainState)||audio>limit-bytes||gain>limit-sizeof(GainState))return false;
 return audio+bytes<=gain||gain+sizeof(GainState)<=audio;
}
bool finiteGain(const GainState& state)noexcept{
 return std::isfinite(state.current)&&std::isfinite(state.target)&&std::isfinite(state.remainingSamples);
}
template<class C>bool core(float* samples,RecurrentState& state,C& c)noexcept{
 if(!samples||!finite(state)||!finite(c.bindings.model->recurrent))return reject(c);
 for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return reject(c);
 const NativeMacFpScope fp;
 // Both retained drive callers pass this exact word; not a fitted argument.
 const std::uint32_t stepWord=0x3a83126fu;float step;std::memcpy(&step,&stepWord,4);
 amps::mac::processLeadPath1NetworkBlock32(samples,samples,c.bindings.model->recurrent,state,c.networkScratch,step);
 for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return reject(c);
 if(!finite(state)||!finite(c.networkScratch))return reject(c);return true;
}
#endif
// Per-Gain OWN failure boundary, never a transaction across the wet pair.
template<class C>bool wetGain(float* samples,GainState& state,C& c)noexcept{
 if(!supported(c))return reject(c);
 if(c.profile==DriveNeuralProfile::windowsPe){processGainBlock32(samples,state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
 if(!gainStorage(samples,state)||!finiteGain(state))return reject(c);
 std::array<float,32> work;
 for(unsigned i=0;i<32;++i){if(!std::isfinite(samples[i]))return reject(c);work[i]=samples[i];}
 auto next=state;
 amps::mac::processMonoGainBlock32(work.data(),next);
 if(!finiteGain(next))return reject(c);
 for(float value:work)if(!std::isfinite(value))return reject(c);
 // Used-intermediate finiteness remains a caller premise. This commit cannot
 // repair invalid earlier stages and deliberately preserves the target bits.
 std::memcpy(samples,work.data(),sizeof(work));
 state.current=next.current;state.remainingSamples=next.remainingSamples;return true;
#else
 return reject(c);
#endif
}
}
bool sameDriveNeuralBindings(const Drive1981NeuralBindings& a,const Drive1981NeuralBindings& b)noexcept{return same(a,b);}
bool sameDriveNeuralBindings(const ProteinNeuralBindings& a,const ProteinNeuralBindings& b)noexcept{return same(a,b);}
bool beginDrive1981NeuralPrepare(DriveNeuralProfile p,float r,const Drive1981NeuralBindings& b,Drive1981NeuralContext& c)noexcept{return begin(p,r,b,c);}
bool beginProteinNeuralPrepare(DriveNeuralProfile p,float r,const ProteinNeuralBindings& b,ProteinNeuralContext& c)noexcept{return begin(p,r,b,c);}
bool driveNeuralSupported(const Drive1981NeuralContext& c)noexcept{return supported(c);}
bool driveNeuralSupported(const ProteinNeuralContext& c)noexcept{return supported(c);}
bool prepareDrive1981Neural(const std::array<float,2>& in,RecurrentState& state,Drive1981NeuralContext& c)noexcept{
 if(!preparation(c))return reject(c);
 if(c.profile==DriveNeuralProfile::experimentalMacNeural){
#if defined(__APPLE__) && defined(__aarch64__)
  state=c.seedSnapshot;if(!refresh(in,state,c))return reject(c);
#else
  return reject(c);
#endif
 }commit(c);return true;
}
bool prepareProteinNeural(const std::array<float,2>& in,RecurrentState& state,ProteinNeuralContext& c)noexcept{
 if(!preparation(c))return reject(c);
 if(c.profile==DriveNeuralProfile::experimentalMacNeural){
#if defined(__APPLE__) && defined(__aarch64__)
  state=c.seedSnapshot;if(!refresh(in,state,c))return reject(c);
#else
  return reject(c);
#endif
 }commit(c);return true;
}
bool updateDrive1981Neural(const std::array<float,2>& in,RecurrentState& state,Drive1981NeuralContext& c)noexcept{
 if(!supported(c))return reject(c);if(c.profile==DriveNeuralProfile::windowsPe){std::array<float,16> f;const auto& w=recoveredDrive1981Weights().conditioning;evaluateDrive1981Conditioner(in.data(),w,f.data());updateDrive1981Targets(f.data(),w,state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
 if(!refresh(in,state,c))return reject(c);return true;
#else
 return reject(c);
#endif
}
bool updateProteinNeural(const std::array<float,2>& in,RecurrentState& state,ProteinNeuralContext& c)noexcept{
 if(!supported(c))return reject(c);if(c.profile==DriveNeuralProfile::windowsPe){conditionProteinNetwork(in[0],in[1],state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
 if(!refresh(in,state,c))return reject(c);return true;
#else
 return reject(c);
#endif
}
bool processDrive1981Neural(float* audio,RecurrentState& state,Drive1981NeuralContext& c)noexcept{
 if(!supported(c))return reject(c);if(c.profile==DriveNeuralProfile::windowsPe){processRecurrentBlock32(audio,recoveredDrive1981Weights().recurrent,state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
 return core(audio,state,c);
#else
 return reject(c);
#endif
}
bool processProteinNeural(float* audio,RecurrentState& state,ProteinNeuralContext& c)noexcept{
 if(!supported(c))return reject(c);if(c.profile==DriveNeuralProfile::windowsPe){processRecurrentBlock32(audio,recoveredProteinWeights().recurrent,state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
 return core(audio,state,c);
#else
 return reject(c);
#endif
}
bool processDriveWetGainBlock32(float* samples,GainState& state,Drive1981NeuralContext& c)noexcept{return wetGain(samples,state,c);}
bool processDriveWetGainBlock32(float* samples,GainState& state,ProteinNeuralContext& c)noexcept{return wetGain(samples,state,c);}
} // namespace reloaded::dsp::drives
