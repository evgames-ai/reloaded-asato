#include "RecoveredModDelay.hpp"

namespace reloaded::dsp::mod {
void processModDelayBlock32(float* audio,float* controls,float* ring,ModDelayState& s) noexcept {
    const auto& c=s.coefficients;
    auto write=s.cursors[0];const auto mask=s.capacities[0]-1u;
    float previousDelay=s.history[0],previousFirst=s.history[1];
    float previousSecondInput=s.history[2],previousSecond=s.history[3];
    for(unsigned i=0;i<32;++i){
        const float position=controls[i]-1.f;controls[i]=position;
        const auto integral=static_cast<std::int32_t>(position);
        const float fraction=(position-float(integral))+1.f;
        const auto read=std::uint32_t(integral)-1u+write;
        const float delayed=(1.f-fraction)*ring[(read-1u)&mask]+fraction*ring[read&mask];
        const float first=(previousDelay*c[1]+delayed*c[0])-previousFirst*c[2];
        const float second=(first*c[3]+previousSecondInput*c[4])-previousSecond*c[5];
        ring[write]=second*s.feedback+audio[i];audio[i]=second;
        previousDelay=delayed;previousFirst=first;previousSecondInput=first;previousSecond=second;
        write=(write+1u)&mask;
    }
    s.history[0]=previousDelay;s.history[1]=previousFirst;
    s.history[2]=previousSecondInput;s.history[3]=previousSecond;
    for(unsigned i=0;i<4;++i)s.cursors[i]=(s.capacities[i]-1u)&(s.cursors[i]+32u);
}
}
