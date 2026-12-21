#pragma once
#include "RecoveredMidiMap.hpp"
#include "../core/RecoveredMidiCore.hpp"
#include "../parameters/RecoveredMidiParameters.hpp"

namespace reloaded::midi::storage {
struct MidiParameterTarget {
    // Original externalID(default property name), not display label/path.
    juce::String id,path;
    std::uint32_t localKey=0;
    parameters::ParameterMapping mapping;
};
struct CompiledMidiRoute {
    Routing routing{};
    TargetKind targetKind=TargetKind::unknown;
    juce::String targetID,diagnostic;
    bool compiled=false;
};
// The original enum has an empty entry at index0. Resolver141872a50 adds1:
// 1=empty,2=previous,3=next,4=select,5=globaltap,6=delaytap;0=notfound.
std::uint32_t originalActionID(const juce::String&) noexcept;
juce::String originalActionName(std::uint32_t);
// Clean signed base10 int64 targets supported by original14163a900. Returns
// the raw64bits; no path hashing, truncation to32bits or host preset lookup.
// Malformed/prefix-only/overflow targets are retained by storage but rejected
// here as an explicit Mac compilation boundary (CRT errno is not emulated).
bool parsePresetTarget(const juce::String&,std::uint64_t&) noexcept;
// Pure projection off the audio thread. It resolves externalID to caller-owned
// keys and applies toNormalized only for *_value, after bounded model parsing.
// Unknown rows/IDs/metadata or malformed values remain persisted but uncompiled.
CompiledMidiRoute compileMidiRoute(const MidiRoute&,const std::vector<MidiParameterTarget>&);
}
