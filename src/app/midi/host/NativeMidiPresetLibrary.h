#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <cstdint>
#include <optional>
#include <vector>

namespace reloaded::app::midiHost
{
struct Entry
{
    std::uint64_t key = 0;
    juce::String location, label;
    juce::File file;
    bool available = false;
};

// Message/worker-thread catalog, with no audio-thread or concurrent access.
// New keys use originalPresetPathKeyUtf8(full native path), including its raw
// 64 bits. Existing saved keys survive factoryRoot relocation through the
// explicit "bundle:<relative/path>" identity. No name-based reassociation of
// imported Windows keys is performed.
class PresetLibrary
{
public:
    using Entry = ::reloaded::app::midiHost::Entry;

    // The default invalid tree creates a new catalog. A supplied tree must be
    // midiPresetCatalog version1. Owned child type "preset": key (signed
    // decimal64 string), location (bundle-relative or full native path), label.
    // Unknown fields/children are retained in copies; failures are atomic.
    juce::Result configure (juce::File factoryRoot, juce::ValueTree savedCatalog = {});

    // Caller-provided order is used first; unlisted saved entries follow in
    // their previous order. Missing entries survive with available=false.
    // Duplicate supplied paths/metadata and key collisions are rejected.
    juce::Result reconcile (const std::vector<juce::File>& files);

    const std::vector<Entry>& entries() const noexcept { return items; }
    const Entry* find (std::uint64_t) const noexcept;
    juce::Result addFile (juce::File, std::uint64_t& key);
    std::optional<std::uint64_t> keyForFile (juce::File) const;

    // Exact, case-sensitive label lookup among available entries only. A
    // duplicate label returns nullopt. This is not an imported-key resolver.
    std::optional<std::uint64_t> uniqueName (juce::String) const;

    // Explicit Mac policy: available entries, clamp at endpoints. Unknown or
    // unavailable current -> first for positive / last for negative delta;
    // unknown current and delta0 -> nullopt. Known delta0 keeps the current.
    std::optional<std::uint64_t> stepped (std::optional<std::uint64_t> current,
                                        std::int32_t delta) const noexcept;
    juce::ValueTree toTree() const;

private:
    juce::File factoryDirectory;
    juce::ValueTree metadata;
    std::vector<Entry> items;
    bool configured = false;

    juce::String locationFor (const juce::File&) const;
    static juce::Result resolve (const juce::File& root, const juce::String& location, juce::File&);
    juce::ValueTree treeFor (const std::vector<Entry>&) const;
};
} // namespace reloaded::app::midiHost
