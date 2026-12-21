#include "RecoveredTapePrimitives.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <cstring>
namespace reloaded::dsp::timefx::tape {
void prepareTapeMonoBand(TapeSourceBand& b,float rate,RecoveredFilterType type,
    float frequency,float q,float linearGain,float postScale,float gainDb) noexcept {
    b.filter.sampleRate=rate;b.filter.frequency=frequency;b.filter.q=q;b.filter.gain=linearGain;
    b.filter.type=static_cast<std::uint32_t>(type);b.filter.scale=postScale;
    const auto c=makeRecoveredFilterCoefficients(type,frequency,q,linearGain,rate);
    std::memcpy(b.filter.coefficients.data(),&c,sizeof(c));b.filter.history.fill(0);
    std::memcpy(b.parameters.data()+0x128,&gainDb,4);
    b.gain={rate,10,0,0,0};setTapeSourceGainTarget(b.gain,amps::pow10ForAudio(gainDb*.05f));
    snapTapeSourceGain(b.gain);
}
void setTapeStereoBandCoefficients(TapeStereoBand& b,RecoveredFilterType type,
    float frequency,float q,float gain) noexcept {
    for(auto& f:b.filters){
        f.frequency=frequency;f.q=q;f.gain=gain;f.type=static_cast<std::uint32_t>(type);f.scale=1.0f;
        const auto c=makeRecoveredFilterCoefficients(type,frequency,q,gain,f.sampleRate);
        std::memcpy(f.coefficients.data(),&c,sizeof(c));
    }
}
void prepareTapeStereoBand(TapeStereoBand& b,float rate,RecoveredFilterType type,
    float frequency,float q,float gain,float db) noexcept {
    for(auto& f:b.filters){f.sampleRate=rate;f.history.fill(0);}
    setTapeStereoBandCoefficients(b,type,frequency,q,gain);
    std::memcpy(b.parameters.data()+0x128,&db,4);
    b.gain={rate,10,0,0,0};setTapeSourceGainTarget(b.gain,amps::pow10ForAudio(db*.05f));snapTapeSourceGain(b.gain);
}
}
