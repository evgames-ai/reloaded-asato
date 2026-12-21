#include "RecoveredCabIR.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
#include "CabData.inc"
const std::uint32_t* words(Cabinet cabinet,unsigned mic,unsigned grid) noexcept {
    return recoveredCabWords+((unsigned(cabinet)*10+mic)*18+grid)*1024;
}
float sample(const std::uint32_t* data,unsigned index) noexcept {
    float value;std::memcpy(&value,data+index,4);return value;
}
}
bool copyStockImpulse(Cabinet cabinet,unsigned mic,unsigned distance,unsigned position,
                      std::array<float,impulseLength>& destination) noexcept {
    if(unsigned(cabinet)>=3||mic>=10||distance>=3||position>=6)return false;
    std::memcpy(destination.data(),words(cabinet,mic,distance*6+position),sizeof(destination));
    return true;
}
void setPosition(PositionState& s,float value) noexcept {
    const float difference=value-s.position;
    s.targetPosition=value;s.positionIncrement=difference*.0625f;s.remainingUpdates=16;
}
void setDistance(PositionState& s,float value) noexcept {
    const float difference=value-s.distance;
    s.targetDistance=value;s.distanceIncrement=difference*.0625f;s.remainingUpdates=16;
}
bool renderStockImpulse(Cabinet cabinet,unsigned mic,PositionState& s,
                        std::array<float,impulseLength>& output) noexcept {
    const float distanceGrid=2.f*s.distance;
    const auto row=int(std::fmax(std::floor(distanceGrid),0.f));
    const float distanceFraction=std::fmax(distanceGrid-float(row),0.f);
    const float positionGrid=5.f*s.position;
    const auto column=int(std::fmax(std::floor(positionGrid),0.f));
    const float positionFraction=std::fmax(positionGrid-float(column),0.f);
    const float positionOther=1.f-positionFraction;
    const int first=6*row+column;
    std::array<int,4> indices{first,first+1,6*(row+1)+column,6*(row+1)+column+1};
    std::array<float,4> weights;
    unsigned count;
    if(row+1<3) {
        const float distanceOther=1.f-distanceFraction;
        weights={positionOther*distanceOther,distanceOther*positionFraction,
                 positionOther*distanceFraction,positionFraction*distanceFraction};
        count=4;
    }else {
        weights[0]=positionOther;weights[1]=positionFraction;count=2;
    }
    output.fill(0.f);
    for(unsigned corner=0;corner<count;++corner) {
        const auto grid=unsigned(indices[corner]<18?indices[corner]:17);
        const auto* data=words(cabinet,mic,grid);
        for(unsigned i=0;i<1024;++i) {
            const float product=weights[corner]*sample(data,i);
            output[1023-i]=product+output[1023-i];
        }
    }
    const bool pending=s.remainingUpdates!=0;
    if(!pending) {
        s.distance=s.targetDistance;s.position=s.targetPosition;
        s.positionIncrement=s.distanceIncrement=0.f;
    }else {
        s.distance=std::fmax(s.distanceIncrement+s.distance,0.f);
        s.position=std::fmax(s.positionIncrement+s.position,0.f);
        --s.remainingUpdates;
    }
    return pending;
}
} // namespace reloaded::dsp::cab
