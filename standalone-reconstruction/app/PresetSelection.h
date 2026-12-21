#pragma once
#include "../contracts/RecoveredState.h"
#include <array>
#include <cmath>

namespace reloaded::app {
enum class ProductSection : std::size_t { pedals, amplifier, cabinet, equalizer, postEffects };

inline constexpr const char* sectionActivityPath (ProductSection section)
{
    constexpr std::array paths {
        "/parameters/pedalParameters:sectionActive",
        "/parameters/ampParameters:sectionActive",
        "/parameters/cabParameters:sectionActive",
        "/parameters/eqParameters:sectionActive",
        "/parameters/fxParameters:sectionActive",
    };
    return paths[static_cast<std::size_t> (section)];
}

inline bool presetBoolean (const contracts::PresetDocument& document, const juce::String& path, bool fallback)
{
    const auto value = document.getValue (path);
    if (value.isVoid()) return fallback;
    if (value.isString())
    {
        const auto text = value.toString().trim();
        if (text.equalsIgnoreCase ("true")) return true;
        if (text.equalsIgnoreCase ("false")) return false;
    }
    return static_cast<bool> (value);
}

inline bool isSectionActive (const contracts::PresetDocument& document, ProductSection section)
{
    return presetBoolean (document, sectionActivityPath (section), true);
}

inline bool ampCabIsLinked(const contracts::PresetDocument& document) {
    const auto value=document.getValue("ampCabLinkedState").toString();
    // Despite the XML bool's name, the native enum is0=Linked,1=Unlinked.
    return !(value.equalsIgnoreCase("true")||value=="1");
}
inline int presetSelectionIndex(const contracts::PresetDocument& document,const juce::String& path,int fallback) {
    const auto value=document.getValue(path);
    const double scalar=value.isVoid()?fallback:static_cast<double>(value);
    return std::isfinite(scalar)?static_cast<int>(std::lround(juce::jlimit(0.f,2.f,static_cast<float>(scalar)))):fallback;
}
inline int effectiveCabinetIndex(const contracts::PresetDocument& document) {
    return ampCabIsLinked(document)?presetSelectionIndex(document,"selectedAmp",1)
                                   :presetSelectionIndex(document,"selectedCab",0);
}
// Deriving the effective choice never rewrites the stored unlinked selection.
} // namespace reloaded::app
