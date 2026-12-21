#pragma once

#include "RecoveredTapeProcessing.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {struct FilterMath;}

namespace reloaded::dsp::timefx::tape {

inline constexpr std::size_t tapeBlockSize = 32;
inline constexpr std::size_t tapeModulationRingSize = 768;
inline constexpr std::size_t tapeModulationTableSize = 9805;

struct ModulationFilter {
    float sampleRate, frequency, q, gain;
    std::uint32_t type;
    float scale;
    std::array<float,5> coefficients; // b0,b1,b2,a1,a2
    std::array<float,4> history; // z1,z2 and two retained source fields
};

struct TapeModulationModel {
    float sampleRate, wowLevel, flutterDepth, wowGain, shape;
    std::int32_t wowTableIndex;
    float wowPhase, phaseIncrement, flutterPhase;
    std::uint32_t flutterTableIndex;
    std::array<ModulationFilter,3> filters;
    std::uint32_t wowPointIndex;
    std::array<float,4> wowPoints;
    std::array<std::uint8_t,0x78> parameterData;
    std::int32_t wowTableSize, wowTablePadding;
    const float* wowTable;
    std::int32_t flutterTableSizeCopy, flutterTableSize;
    const float* flutterTable;
};

struct TapeWowFlutterState {
    std::array<std::uint8_t,0x88> parameterPrefix;
    TapeModulationModel model;
    std::uint32_t writeIndex, ringSize;
    float* ring;
    std::array<float,tapeModulationRingSize> ringStorage;
};

static_assert(sizeof(ModulationFilter)==0x3c);
static_assert(offsetof(TapeModulationModel,filters)==0x28);
static_assert(offsetof(TapeModulationModel,wowPointIndex)==0xdc);
static_assert(offsetof(TapeModulationModel,wowTable)==0x170);
static_assert(offsetof(TapeModulationModel,flutterTable)==0x180);
static_assert(sizeof(TapeModulationModel)==0x188);
static_assert(offsetof(TapeWowFlutterState,model)==0x88);
static_assert(offsetof(TapeWowFlutterState,writeIndex)==0x210);
static_assert(offsetof(TapeWowFlutterState,ring)==0x218);
static_assert(offsetof(TapeWowFlutterState,ringStorage)==0x220);
static_assert(sizeof(TapeWowFlutterState)==0xe20);

// Immutable original tables from PE VAs 0x145c65810 / 0x145c6f150.
const std::array<float,tapeModulationTableSize>& recoveredWowTable() noexcept;
const std::array<float,tapeModulationTableSize>& recoveredFlutterTable() noexcept;

// Restore pointers after moving/copying/deserializing a state. No allocation.
void bindTapeWowFlutterStorage(TapeWowFlutterState&) noexcept;

// Exact processing entry 0x14061ae30 and its two generators 0x142184260 /
// 0x142183dd0. This is the actual TapeDelay's wow/flutter conditioning stage,
// not its four echo heads, feedback, saturation, tone or final mix.
// 32 mono floats, disjoint from state. Phase [0,144], increment [0,144],
// valid table/ring indices and bounded finite filter states are preconditions.
void processTapeWowFlutterBlock32(float* mono,TapeWowFlutterState&) noexcept;
void renderTapeWowBlock32(float* output,TapeModulationModel&) noexcept;
void renderTapeFlutterBlock32(float* output,TapeModulationModel&) noexcept;

// Original callback 0x14061ab40: stores raw level, flutterDepth=min(raw,.5)*.09.
// Source level domain [0,3]; full Tape entry corpus additionally covers1..3.
// Returns false without mutation for other inputs.
bool setTapeModulationLevel(TapeWowFlutterState&,float rawLevel) noexcept;

// Actual model prepare 0x142184830 and shape/filter setter 0x142184560.
// Shape uses the source's four 3-point curves and scalar parameters retained
// at model +0xf0..+0x160. This API supports the original constructor profile;
// use initializeTapeModulationParameters first for a new object.
void initializeTapeModulationParameters(TapeModulationModel&) noexcept;
bool setTapeModulationShape(TapeModulationModel&,float shape) noexcept;
// Only the three coefficient designs use the selected Mac graph. Shape, curves,
// supplied amplitudes and lifecycle policy remain the existing OWN calculations.
// The optional OWN provider is call-local and disjoint from model/state. Null
// selects systemFilterMath for Mac; a failed provider never selects PE instead.
// False preserves histories and the failing/later coefficient arrays; earlier
// parameter prefixes and completed filter coefficients may remain published.
bool setTapeModulationShapeForProfile(TapeModulationModel&,float shape,
    TapeProcessingProfile,
    const ::reloaded::dsp::experimental::mac_room_prepare_v1::FilterMath* suppliedMath=nullptr) noexcept;
bool prepareTapeModulationModel(TapeModulationModel&,float sampleRate) noexcept;

// Fresh usable source-profile wrapper: zero state, original tables/parameter
// curves, real model prepare and real level/shape callbacks, clear 768 ring.
// Outer TapeDelay construction, echo heads and final mixing stay separate.
bool resetRecoveredTapeWowFlutter(TapeWowFlutterState&,float sampleRate=48000.0f,
                                  float level=.5f,float shape=.5f) noexcept;

// Native reset/preparation wrapper. It binds original tables, clears histories,
// and accepts the three recovered filter configurations plus observed generator
// fields. It does not claim to replace source's full parameter/filter designer.
struct TapeModulationPreparation {
    std::array<ModulationFilter,3> filters;
    float wowLevel=1.0f, flutterDepth=.09f, wowGain=1.0f;
    float shape=.5f, phaseIncrement=1.0f;
    float sampleRate=48000.0f;
};
bool prepareTapeWowFlutter(TapeWowFlutterState&,const TapeModulationPreparation&) noexcept;

} // namespace reloaded::dsp::timefx::tape
