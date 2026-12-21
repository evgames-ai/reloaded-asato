#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::cab {
inline constexpr unsigned cabinetCount=3,microphoneCount=10,distanceCount=3,
    positionCount=6,impulseLength=1024;
enum class Cabinet:unsigned { d30=0,star=1,vishnu=2 };
struct PositionState {
    float targetPosition=.5f,targetDistance=0.f,position=.5f,distance=0.f;
    float positionIncrement=0.f,distanceIncrement=0.f;
    std::int64_t remainingUpdates=0;
};
// Raw original recorded taps, in forward time order. Returns false for invalid
// indices; never synthesizes a substitute response.
bool copyStockImpulse(Cabinet,unsigned microphone,unsigned distance,unsigned position,
                      std::array<float,impulseLength>& destination) noexcept;
// Actual source callbacks6131c0/613200: 16 IR-update ticks, separate increments.
void setPosition(PositionState&,float normalized) noexcept;
void setDistance(PositionState&,float normalized) noexcept;
// Source614a80/614590/614180: bilinear grid, original summation order, reversed
// tap output. Valid cabinet/mic and finite normalized current/target positions
// required. Updates morph state AFTER rendering. Return is source pending flag.
bool renderStockImpulse(Cabinet,unsigned microphone,PositionState&,
                        std::array<float,impulseLength>& reversedDestination) noexcept;
} // namespace reloaded::dsp::cab
