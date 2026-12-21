#pragma once
#include "RecoveredTapeCore.hpp"

namespace reloaded::dsp::timefx::tape {
// Exact layout of entry61db40's cropped DSP subobject (full object+0x548).
struct TapeDelayState {
    std::array<std::uint8_t,0xc0> gainParameters;
    SourceGain20 driveCompensation,polarity;
    std::array<TapeStereoBand,3> tone;
    TapeCoreState core;
    std::array<std::uint8_t,0x40> inputController;
    TapeTwoBandMonoState inputFilters;
    std::array<std::uint8_t,0x40> bypassController;
    std::uint32_t bypassFlag;
    SourceGain20 bypassDry,input;
    float mix;
    SourceGain20 delayedDry,wet;
    std::int32_t latency;
    std::uint32_t latencyIndex;
    std::array<std::array<float,128>,4> latencyRings;
};
static_assert(offsetof(TapeDelayState,core)==0x6a0);
static_assert(offsetof(TapeDelayState,inputFilters)==0x1eb8);
static_assert(offsetof(TapeDelayState,bypassFlag)==0x2248);
static_assert(offsetof(TapeDelayState,bypassDry)==0x224c);
static_assert(offsetof(TapeDelayState,input)==0x2260);
static_assert(offsetof(TapeDelayState,delayedDry)==0x2278);
static_assert(offsetof(TapeDelayState,latencyRings)==0x22a8);
static_assert(sizeof(TapeDelayState)==0x2aa8);

void processTapeDelayBlock32(float* left,float* right,TapeDelayState&,
                             TapeSaturationArena&) noexcept;
bool processTapeDelayBlock32(float* left,float* right,TapeDelayState&,
                             TapeSaturationArena&,TapeProcessingContext&) noexcept;

struct TapeDelayObject {
    std::array<std::uint8_t,0x548> controller;
    TapeDelayState dsp;
    std::array<std::uint8_t,0x1c0> profileAndTap;
};
static_assert(offsetof(TapeDelayObject,dsp)==0x548);
static_assert(sizeof(TapeDelayObject)==0x31b0);

struct TapeDelaySettings {
    bool active=false;
    float mix=.5f,tempo=120.0f,timeMilliseconds=500.0f;
    std::uint32_t mode=0,syncMode=1,syncNote=13;
    float feedback=.5f,tapeModulation=.5f,tapeDrive=0.0f,treble=.5f,bass=.5f,width=1.0f;
};
// Actual controller61c9f0 and nested numeric callbacks, without calls through
// recovered PE function pointers. Does not read the system clock or host tempo.
void updateRecoveredTapeController(TapeDelayObject&,bool force=false) noexcept;

class RecoveredTapeDelay {
public:
    // Allocates the maximum96kHz ring once. Construct outside audio callbacks.
    RecoveredTapeDelay();
    RecoveredTapeDelay(const RecoveredTapeDelay&)=delete;
    RecoveredTapeDelay&operator=(const RecoveredTapeDelay&)=delete;
    // Same-rate reuse follows the recovered numeric prepare sequence, then
    // forces pending controls. First prepare/rate changes initialize fresh.
    // Source tap timestamp side effects and original allocators are excluded.
    // No allocation/deallocation after construction in any of these methods.
    bool prepare(float sampleRate,const TapeDelaySettings& settings={}) noexcept;
    // Explicit partial numerical selection; legacy two-argument prepare selects PE.
    bool prepare(float sampleRate,const TapeDelaySettings&,TapeProcessingProfile) noexcept;
    // Explicit fresh numeric ownership for invalid-state recovery. This is
    // separate from source reused prepare/reset and reuses all storage.
    bool reinitializeForSettings(const TapeDelaySettings&) noexcept;
    bool resetForSettings(const TapeDelaySettings&) noexcept;
    bool setSettings(const TapeDelaySettings&) noexcept;
    bool setHostTempo(float beatsPerMinute) noexcept;
    // Legacy return type retained. New profile clients must consume checked status.
    void processBlock32(float* left,float* right) noexcept;
    bool processBlock32Checked(float* left,float* right) noexcept;
    bool processingProfileSupported()const noexcept{return tapeProcessingSupported(processing);}
    bool processingRequiresExplicitPrepare()const noexcept{return processing.requiresPrepare;}
    TapeProcessingProfile processingProfile()const noexcept{return processing.profile;}
    bool acceptProcessingProfile(TapeProcessingProfile requested)noexcept{return requestTapeProcessingProfile(requested,processing);}
    // Source numeric reset: clear audio buffers and snap selected gains;
    // preserve model/recurrence, readers, cursors and parameter queues.
    void reset() noexcept;
    const TapeDelaySettings& settings()const noexcept{return selected;}
    const TapeDelayObject& state()const noexcept{return object;}
    const TapeSaturationArena& saturationArena()const noexcept{return arena;}
private:
    friend struct MacTapeIntegrationTestAccess;
    bool prepareNumeric(float sampleRate,const TapeDelaySettings&,TapeProcessingProfile) noexcept;
    TapeProcessingContext processing;
    bool initializeCold(float sampleRate,const TapeDelaySettings&,TapeProcessingProfile) noexcept;
    void advanceParameters(bool force=false) noexcept;
    TapeDelayObject object{};
    TapeSaturationArena arena{};
    std::array<TapeFractionalReader,4> readers{};
    std::vector<float> ring;
    TapeDelaySettings selected{};
    float rate=48000.0f;
    bool ready=false;
};
}
