#include "RecoveredCabFIR.hpp"
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
float dot(const float* a,const float* b,unsigned count) noexcept {
    std::array<float,8> lanes{};
    const unsigned vectorEnd=count-(count&7u);
    for(unsigned i=0;i<vectorEnd;i+=8)
        for(unsigned j=0;j<8;++j) {
            const float product=a[i+j]*b[i+j];lanes[j]=product+lanes[j];
        }
    const float p0=lanes[4]+lanes[0],p1=lanes[5]+lanes[1];
    const float p2=lanes[6]+lanes[2],p3=lanes[7]+lanes[3];
    const float h0=p0+p1,h1=p2+p3;
    float sum=h0+h1;
    for(unsigned i=vectorEnd;i<count;++i){const float product=a[i]*b[i];sum=product+sum;}
    return sum;
}
// Source adds the vector reduction to the existing output BEFORE scalar tails.
float addDot(float previous,const float* a,const float* b,unsigned count) noexcept {
    const unsigned vectorEnd=count-(count&7u);
    float sum=dot(a,b,vectorEnd)+previous;
    for(unsigned i=vectorEnd;i<count;++i){const float product=a[i]*b[i];sum=product+sum;}
    return sum;
}
}
void processFIRBlock32(const float* input,float* output,FIRState& state) noexcept {
    for(unsigned frame=0;frame<32;++frame)
        output[frame]=addDot(0.f,state.history.data()+state.index+1+frame,
                             state.reversedImpulse.data(),31-frame);
    auto history=(state.index+32)&2047u;
    for(unsigned block=0;block<31;++block) {
        for(unsigned frame=0;frame<32;++frame)
            output[frame]=dot(state.history.data()+history,
                state.reversedImpulse.data()+block*32+31-frame,32)+output[frame];
        history=(history+32)&2047u;
    }
    for(unsigned frame=0;frame<32;++frame)
        output[frame]=addDot(output[frame],input,
            state.reversedImpulse.data()+1023-frame,frame+1);
    const auto write=(state.index-1024)&2047u;
    std::memcpy(state.history.data()+write,input,128);
    state.index=(state.index+32)&2047u;
}
} // namespace reloaded::dsp::cab
