#pragma once
#include "Runtime.h"
#include "../contracts/RecoveredState.h"

namespace reloaded::app {
inline KernelAudio::Routing routingFromDocument(const contracts::PresetDocument& document,KernelAudio::Routing current)
{
    const auto selected=document.getValue("selectedMode");
    if(selected.isVoid())return current; // Factory presets omit session-only routing.
    if(selected.toString().getIntValue()==1)return KernelAudio::Routing::stereoDual;
    return current==KernelAudio::Routing::stereoDual?KernelAudio::Routing::monoLeft:current;
}
inline juce::Result setInputRouting(contracts::PresetDocument& document,KernelAudio& audio,KernelAudio::Routing route)
{
    const auto result=document.setValue("selectedMode",route==KernelAudio::Routing::stereoDual?1:0);
    if(result.wasOk())audio.routing.store(route);
    return result;
}
inline juce::Result applyDocumentInputRouting(const contracts::PresetDocument& document,KernelAudio& audio)
{
    audio.routing.store(routingFromDocument(document,audio.routing.load()));
    return juce::Result::ok();
}
}
