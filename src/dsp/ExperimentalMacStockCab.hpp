#pragma once
#include "cab/RecoveredStockCab.hpp"
#include "cab/RecoveredCabRoom.hpp"
#include "cab/RecoveredCustomCab.hpp"
#include <array>
#include <cstdint>
#include <memory>

namespace reloaded::dsp::experimental {

// Owns the cabinet, custom IR and Room state for the ARM64 callback.
// The caller supplies physical parameters after mapping and preset restore.
// Construct/destroy outside audio. Exclusive owner-thread use, distinct live
// 32-float L/R buffers and the recovered leaves' RN FP domain are required.
class MacStockCabinet final {
public:
    MacStockCabinet();
    ~MacStockCabinet();
    MacStockCabinet(const MacStockCabinet&)=delete;
    MacStockCabinet& operator=(const MacStockCabinet&)=delete;
    MacStockCabinet(MacStockCabinet&&)=delete;
    MacStockCabinet& operator=(MacStockCabinet&&)=delete;

    // Exactly 48 kHz, three banks per side, finite axes, pan, levels and Room sends.
    // Explicit OWN prepared-snapshot policy; see BRIDGE_POLICY.md. No allocation.
    bool preparePhysical(float fs,const cab::StockCabParameters&,
                         const std::array<cab::RoomSendParameters,2>&) noexcept;
    // Queues changed physical bank records; callbacks run once at the next32.
    // Invalid inputs latch process unsupported until a valid explicit prepare.
    bool setPhysicalParameters(const cab::StockCabParameters&,
                               const std::array<cab::RoomSendParameters,2>&) noexcept;

    // Alternate OWN transport for ONLY the two already-projected level fields.
    // Two preallocated common N=0 records defer fanout to the three bank-level
    // records of each side. All other fields retain the physical API policy.
    // Channel prepare reads EXISTING bank levels; afterward force common, then
    // force banks. This is not proof of the first native prepare/caller order.
    // Explicit prepare selects the mode; a snapshot cannot change it.
    bool prepareCommonLevels(float fs,const cab::StockCabParameters&,
                             const std::array<cab::RoomSendParameters,2>&) noexcept;
    bool setCommonLevelParameters(const cab::StockCabParameters&,
                                  const std::array<cab::RoomSendParameters,2>&) noexcept;

    // Slots 0–2 are left and 3–5 are right. A loaded mono IR feeds both
    // FIRs in its bank. An unavailable payload clears the stored impulse.
    bool setCustomImpulse(unsigned slot,const cab::CustomIRPayload& payload) noexcept;

    // Narrow allocation-free investigative observation; OWN fields, not ABI.
    // The unused common records are preserved in physical mode. A rejected
    // snapshot latches ready=false until prepare, including wrong-mode calls.
    enum class ParameterMode : std::uint8_t {unprepared,physical,commonLevels};
    struct LevelRecordState {
        float requested=0.f,current=0.f,increment=0.f;
        std::uint32_t transitionSamples=0,remaining=0;
        bool dirty=false;
    };
    struct LevelState {
        ParameterMode mode=ParameterMode::unprepared;
        bool ready=false;
        std::array<LevelRecordState,2> common{};
        std::array<std::array<LevelRecordState,3>,2> bank{};
        std::array<std::array<float,3>,2> amplitudeCache{};
        // Per bank: current,target,remainingSamples of sharedLevelPhase.
        std::array<std::array<std::array<float,3>,3>,2> sharedLevelPhase{};
    };
    LevelState levelState() const noexcept;
    // Mix the selected Room return before the shared stereo output gains.
    // False preserves caller audio but can retain state/work changes.
    bool processStereoBlock32(float* left,float* right) noexcept;
    bool assetsReady() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace reloaded::dsp::experimental
