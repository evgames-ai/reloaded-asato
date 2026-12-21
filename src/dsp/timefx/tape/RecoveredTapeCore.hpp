#pragma once
#include "RecoveredTapeHeads.hpp"
#include "RecoveredTapeSaturation.hpp"
#include "RecoveredTapeProcessing.hpp"
#include <vector>

namespace reloaded::dsp::timefx::tape {
struct TapeCoreState {
    std::array<std::uint8_t,0x40> feedbackController;
    TapeTwoBandMonoState filters;
    TapeSaturationState saturation;
    TapeWowFlutterState modulation;
    std::array<std::uint8_t,0x40> gateController;
    TapeGateState gate;
    std::array<TapeHeadParameters,4> heads;
    TapeRingDescriptor ring;
    std::array<TapeFractionalReader*,4> readers;
    std::array<float,32> feedback;
    SourceGain20 feedbackGain;
    std::uint32_t tail;
};
static_assert(offsetof(TapeCoreState,saturation)==0x390);
static_assert(offsetof(TapeCoreState,modulation)==0x5a8);
static_assert(offsetof(TapeCoreState,gate)==0x1408);
static_assert(offsetof(TapeCoreState,heads)==0x1428);
static_assert(offsetof(TapeCoreState,ring)==0x1708);
static_assert(offsetof(TapeCoreState,readers)==0x1720);
static_assert(offsetof(TapeCoreState,feedback)==0x1740);
static_assert(offsetof(TapeCoreState,feedbackGain)==0x17c0);
static_assert(sizeof(TapeCoreState)==0x17d8);

// Complete arithmetic processing entry61e5e0. Storage must be bound and
// prepared; all four reader targets must fit the actual allocated ring.
void processTapeCoreBlock32(float* left,float* right,TapeCoreState&,
                            TapeSaturationArena&) noexcept;
// Partial profile overload; PE delegates to the unchanged function above.
bool processTapeCoreBlock32(float* left,float* right,TapeCoreState&,
                            TapeSaturationArena&,TapeProcessingContext&) noexcept;

class TapeDelayCore {
public:
    TapeDelayCore()=default;
    TapeDelayCore(const TapeDelayCore&)=delete;
    TapeDelayCore&operator=(const TapeDelayCore&)=delete;
    bool prepare(float sampleRate,float timeMs=500.0f,unsigned mode=0,float width=1.0f,
        float feedbackPercent=40.0f,float modulation=.5f,float shape=.5f,float drive=.5f);
    void reset() noexcept;
    void processBlock32(float* left,float* right) noexcept;
    bool setTimeMilliseconds(float,bool snap=false) noexcept;
    bool setMode(unsigned,bool snap=false) noexcept;
    bool setWidth(float,bool snap=false) noexcept;
    bool setSyncTime(unsigned note,float tempo,bool snap=false) noexcept;
    bool setFeedbackPercent(float,bool snap=false) noexcept;
    bool setDrive(float normalized) noexcept;
    bool setModulation(float level,float shape) noexcept;
    const TapeCoreState& state()const noexcept{return dsp;}
    const TapeSaturationArena& saturationArena()const noexcept{return arena;}
private:
    void refresh(bool snap) noexcept;
    void bind() noexcept;
    TapeCoreState dsp{};
    TapeSaturationArena arena{};
    std::array<TapeFractionalReader,4> readers{};
    std::vector<float> ring;
    float rate=48000,time=500,width=1,feedbackPercent=40,drive=.5f,modulation=.5f,shape=.5f;
    unsigned mode=0;
    bool prepared=false;
};
}
