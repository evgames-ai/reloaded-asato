#include "RecoveredRoomPrimitives.hpp"

namespace reloaded::dsp::cab {
void processRoomAllpassBlock32(const float* input,float* output,RoomAllpassState& s)noexcept{
    // Original coefficient and operation order, not a replacement reverb.
    for(unsigned i=0;i<32;++i){
        const float delayed=s.ring[s.readIndex];
        const float feedback=s.coefficient*delayed;
        const float written=input[i]-feedback;
        const float feedforward=s.coefficient*written;
        const float result=feedforward+delayed;
        s.ring[s.writeIndex]=written;output[i]=result;
        s.readIndex=(s.readIndex+1u)&255u;s.writeIndex=(s.writeIndex+1u)&255u;
    }
}
void processRoomDampingBlock32(float* samples,RoomDampingState& s)noexcept{
    float oldInput=s.previousInput,oldOutput=s.previousOutput,oldIntermediate=s.previousIntermediate;
    for(unsigned i=0;i<32;++i){
        const float x=samples[i];
        const float firstFeed=s.firstB0*x+s.firstB1*oldInput;
        const float intermediate=firstFeed-s.firstA1*oldIntermediate;
        const float secondFeed=s.secondB0*intermediate+s.secondB1*oldIntermediate;
        const float output=secondFeed-s.secondA1*oldOutput;
        samples[i]=output;oldInput=x;oldIntermediate=intermediate;oldOutput=output;
    }
    s.previousInput=oldInput;s.previousIntermediate=oldIntermediate;s.previousOutput=oldOutput;
}
} // namespace reloaded::dsp::cab
