#pragma once
#include "RecoveredTuner.hpp"
#include <cstring>
namespace reloaded::dsp::tuner {
using TunerRawProcessor=std::array<std::uint8_t,0x290>;
template<class T>void rawPut(std::uint8_t* p,std::size_t at,const T& v){std::memcpy(p+at,&v,sizeof(T));}
template<class T>T rawGet(const std::uint8_t* p,std::size_t at){T v;std::memcpy(&v,p+at,sizeof(T));return v;}
inline void writeTunerDetector(std::uint8_t* raw,TunerDetectorState& s){
    std::memcpy(raw,&s.core,0x148);
    const std::array<float*,3> buffers{{s.window.data(),s.difference.data(),s.normalized.data()}};
    for(unsigned i=0;i<3;++i){float* begin=buffers[i];float* end=begin+624;rawPut(raw,8+i*24,begin);rawPut(raw,16+i*24,end);rawPut(raw,24+i*24,end);}
}
inline void readTunerDetector(const std::uint8_t* raw,TunerDetectorState& s){
    std::memcpy(&s.core,raw,0x148);s.core.reservedVectorWords={};
}
inline void writeTunerProcessor(TunerRawProcessor& raw,TunerState& s){
    raw.fill(0);auto* p=raw.data();writeTunerDetector(p+0xe8,s.detector);
    rawPut(p,0xc8,s.muteTiming);rawPut(p,0xd0,s.muteGain);
    rawPut(p,0xdc,s.controls.referenceFrequency);p[0xe0]=s.mute;p[0xe1]=s.enabled;
    rawPut(p,0x230,s.snapshot);rawPut(p,0x240,s.analysisSampleRate);
    rawPut(p,0x248,s.publicationCounter);rawPut(p,0x24c,s.publicationInterval);rawPut(p,0x250,s.decimation);
    rawPut(p,0x254,s.muteTiming.sampleRate);rawPut(p,0x26c,s.inputFilter);rawPut(p,0x280,s.filterHistory);
    const float postScale=1.f;rawPut(p,0x268,postScale);
}
inline void readTunerProcessor(const TunerRawProcessor& raw,TunerState& s){
    const auto* p=raw.data();readTunerDetector(p+0xe8,s.detector);s.muteGain=rawGet<GainState>(p,0xd0);
    s.mute=p[0xe0];s.enabled=p[0xe1];s.snapshot=rawGet<TunerSnapshot>(p,0x230);
    s.publicationCounter=rawGet<std::int32_t>(p,0x248);s.filterHistory=rawGet<std::array<float,2>>(p,0x280);
}
}
