#pragma once
#include "RecoveredTapePrimitives.hpp"
#include <vector>

namespace reloaded::dsp::timefx::tape {
struct TapeModeHead {
    float timeRatio,pan,level,widthPan,timeWidthOffset;
};
const std::array<TapeModeHead,4>& recoveredTapeMode(unsigned mode) noexcept;
float recoveredTapeSyncRatio(unsigned note) noexcept;

// Owns the actual four-head ring/readers and the raw fourth-head feedback.
// This is a composable stage of 0x14061e5e0: its input must already have
// passed the gate/wow/drive/filter conditioning. Full entry proof is separate.
class TapeHeadBank {
public:
    TapeHeadBank()=default;
    TapeHeadBank(const TapeHeadBank&)=delete;
    TapeHeadBank& operator=(const TapeHeadBank&)=delete;
    bool prepare(float sampleRate,float timeMilliseconds=500.0f,unsigned mode=0,
                 float width=1.0f,float feedbackPercent=40.0f);
    void reset() noexcept;
    bool setTimeMilliseconds(float,bool snap=false) noexcept;
    bool setMode(unsigned,bool snap=false) noexcept;
    bool setWidth(float,bool snap=false) noexcept;
    bool setFeedbackPercent(float,bool snap=false) noexcept;
    // Source's free/DAW/tap note computation; tempo acquisition/tap-history
    // timing belongs to the outer controller and does not run in this class.
    bool setSyncTime(unsigned note,float tempo,bool snap=false) noexcept;
    void addFeedbackToInputBlock32(float* mono) noexcept;
    void processConditionedBlock32(const float* mono,float* left,float* right) noexcept;
    const TapeRingDescriptor& ringState() const noexcept{return ring;}
    const std::array<TapeFractionalReader,4>& readerState() const noexcept{return readers;}
    const std::array<TapeHeadParameters,4>& headState() const noexcept{return heads;}
    const std::array<float,32>& rawFeedbackState() const noexcept{return feedback;}
    const SourceGain20& feedbackGainState() const noexcept{return feedbackGain;}
private:
    void refresh(bool snap) noexcept;
    TapeRingDescriptor ring{};
    std::vector<float> storage;
    std::array<TapeFractionalReader,4> readers{};
    std::array<TapeHeadParameters,4> heads{};
    std::array<float,32> feedback{};
    SourceGain20 feedbackGain{};
    float rate=48000,time=500,width=1;
    unsigned mode=0;
};
} // namespace reloaded::dsp::timefx::tape
