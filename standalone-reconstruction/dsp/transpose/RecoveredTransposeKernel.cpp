#include "RecoveredTransposeKernel.hpp"
#include "../amps/RecoveredParameterMapping.hpp"
#include <cmath>
#include <cstring>
namespace reloaded::dsp::transpose {
void bindTransposeKernelStorage(TransposeKernelState& s)noexcept{s.reader.ring=s.ring.data();}
void resetTransposeKernel(TransposeKernelState& s)noexcept{
    s.writeIndex=8191;s.ring.fill(0.f);
    s.reader.remaining=0;s.reader.inverseLength=1.f;s.reader.capturedPeriod=1;s.reader.capturedFraction=0.f;
    s.reader.backwards=0;s.reader.speedInteger=1;s.reader.speedFraction=0.f;
    s.reader.readIndex=(s.writeIndex+128)&8191;s.reader.readFraction=0.f;s.reader.ringSize=8192;bindTransposeKernelStorage(s);
    prepareTransposeFilterBank(s.filters);
    s.detector.signs.fill(0);s.detector.differences.fill(0);s.detector.incoming.fill(0.f);
    s.detector.signWord=0;s.detector.incomingCount=0;s.detector.selectedLag=1;
    s.detector.periodSamples=1;s.detector.periodFraction=0.f;
}
bool setTransposeKernelSemitones(TransposeKernelState& s,float semitones)noexcept{
    if(!std::isfinite(semitones)||semitones< -12.f||semitones>12.f)return false;
    s.semitones=std::floor(semitones+.5f);
    const float combined=s.cents*.01f+s.semitones;
    s.ratio=amps::crtParameterExp((combined*.083333336f)*.6931472f);
    s.reader.desiredRatio=s.ratio;return true;
}
bool prepareTransposeKernel48k(TransposeKernelState& s,float semitones)noexcept{
    if(!std::isfinite(semitones)||semitones< -12.f||semitones>12.f)return false;
    s=TransposeKernelState{};resetTransposeKernel(s);return setTransposeKernelSemitones(s,semitones);
}
void processTransposeKernel32(float* samples,TransposeKernelState& s)noexcept{
    std::memcpy(s.original.data(),samples,128);std::memcpy(s.filtered.data(),samples,128);
    processTransposeFilterBank32(s.filtered.data(),s.filters);
    for(unsigned i=0;i<4;++i){s.decimated[i]=s.filtered[i*8];s.detector.incoming[s.detector.incomingCount++]=s.decimated[i];}
    s.detector.incomingCount&=7;
    if(s.detector.incomingCount==0)processTransposeDetector(s.detector);
    s.periodCache=s.detector.periodSamples;s.fractionCache=s.detector.periodFraction;
    s.processingPeriod=s.detector.periodSamples;s.processingFraction=s.fractionCache;
    for(unsigned i=0;i<32;++i){s.ring[s.writeIndex]=samples[i];
        samples[i]=readTransposeGrain(s.reader,s.writeIndex,s.processingPeriod,s.processingFraction);
        s.writeIndex=(s.writeIndex-1)&8191;}
    for(unsigned i=0;i<32;++i)samples[i]=(samples[i]-s.original[i])*s.blend+s.original[i];
}
} // namespace reloaded::dsp::transpose
