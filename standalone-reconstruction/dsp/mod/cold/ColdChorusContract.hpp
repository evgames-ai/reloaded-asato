#pragma once
#include "../RecoveredModChorus.hpp"
#include "../RecoveredModClock.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include "../../compressor/RecoveredCrtTanh.hpp"
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::mod::cold_reference {
// Independent numeric transcription for this oracle only. This does not
// replace production preparation or claim to construct a framework object.
inline float word(std::uint32_t b){float f;std::memcpy(&f,&b,4);return f;}
inline void initializeContract(ModChorusState&s,ModClockState&clock){
 s=ModChorusState{};s.sampleRate=48000;s.nativeRate=s.intensity=s.frequency=1;
 s.oscillator.increment=1.f/48000.f;
 s.baseRamp={.1f,word(0x3fcbb7e4),word(0x375b9c42),.5f,(.001f*.1f)*48000.f,word(0x35a0003e),1};
 s.depthRamp={2,word(0x3da2f983),word(0x398938ec),.5f,(.001f*.1f)*48000.f,word(0x35a0003e),1};
 s.thirdRamp={100,word(0x3ad09b89),word(0x3c53b1ea),.5f,0,word(0x35a0003e),1};
 s.delay.capacities.fill(4096);s.delay.cursors.fill(0);s.delay.feedback=0;s.delay.history.fill(0);
 s.delay.coefficients={1,0,0,1,0,0};
 const auto filter=[](RecoveredFilterState&f,RecoveredFilterType type,float hz,float q,float gain,float scale){f.sampleRate=48000;setRecoveredFilter(f,type,hz,q,gain,scale);};
 filter(s.highpass,RecoveredFilterType::highpassFirst,115,word(0x3f35c28f),1,1);
 filter(s.highShelf,RecoveredFilterType::highShelfFirst,800,.5f,amps::pow10ForAudio(word(0xbe70a3d7)),1);
 filter(s.inputLowpass,RecoveredFilterType::lowpassSecond,5900,word(0x3f35c28f),1,1);
 filter(s.outputLowpass,RecoveredFilterType::lowpassSecond,5900,word(0x3f35c28f),1,amps::pow10ForAudio(-.1f));
 s.shapeScale=1.f/((compressor::crtTanh(2.5f)*word(0x3dccccd0))*.4f+.9f);
 s.saturationBaseline=compressor::crtTanh(word(0x3f05a1cb));
 s.wet.positiveStep=s.dry.positiveStep=s.wet.factor=s.dry.factor=word(0x3bda740e);
 s.wet.negativeStep=s.dry.negativeStep=word(0xbbda740e);
 prepareModClock(clock,48000,1);
}
inline void prepareContract(float fs,ModChorusState&s,ModClockState&clock){
 setModClockSampleRate(clock,fs);s.sampleRate=fs;s.frequency=clock.freeHertz;s.oscillator.increment=clock.increment;
 for(auto*f:{&s.highpass,&s.highShelf,&s.inputLowpass,&s.outputLowpass}){
  f->sampleRate=fs;setRecoveredFilter(*f,f->type,f->frequency,f->q,f->linearGain,f->postScale);f->history.fill(0);
 }
 s.ring.fill(0);s.delay.history.fill(0);resetModClockPhase(clock);s.oscillator.phase=clock.phase;
}
inline void deliverPrivateControls(float rate,float intensity,float db,unsigned mode,
                                   ModChorusState&s,ModClockState&clock){
 // Original private registry order0..8. Sync0,note13,algorithm0 are fixed.
 s.nativeRate=rate;setModClockSynced(clock,0,nullptr);setModClockNoteIndex(clock,13);
 s.intensity=intensity;s.algorithm=0;setModChorusMixMode(mode,s);
 setModChorusLevel(6,db-3,s);setModChorusLevel(7,db-5,s);setModChorusLevel(8,db-6,s);
}
}
