#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <cstdint>
#include <vector>

namespace reloaded::midi::storage {
enum class TargetKind { parameter,preset,presetStep,action,unknown };
struct MidiTypeSpec {
    juce::String id,label;
    TargetKind targetKind=TargetKind::unknown;
};
const std::vector<MidiTypeSpec>& midiTypes();
const MidiTypeSpec* findMidiType(const juce::String&) noexcept;
const std::vector<juce::String>& midiActions();
// All types accept original XML data2 keys0..127. The qualified learner also
// emits255 as an unused-second-key sentinel for these15 simple types:
// 1,3,5,6,7,8,10,12,13,14,15,17,19,20,21. Pair/action/relative exclude255.
bool isValidMidiData2(const juce::String& type,int value) noexcept;

// A decoded view; raw retains the complete original node and variant kinds.
// Invalid/unknown imported rows remain available for inspection and persistence.
struct MidiRoute {
    int listIndex=-1;
    std::uint32_t routingID=0;
    bool hasRoutingID=false,enabled=true,recognizedDefinition=false;
    juce::String type="cc_absolute",target;
    int midiChannel=0,data1=0,data2=0; // Original storage channel0..15.
    juce::var value=juce::String{};
    juce::ValueTree raw;
    juce::StringArray diagnostics;
};

// Non-RT owning editor. It never binds/mutates the caller's live tree, opens a
// MIDI device, dispatches an action or replaces presets. Accepted roots are
// asato-X (whole preset), appModel, or midiMap; unrelated data is retained.
class MidiMapDocument {
public:
    juce::Result copyFromTree(const juce::ValueTree&);
    juce::Result loadData(const void*,std::size_t);
    juce::MemoryBlock toBytes() const;
    juce::ValueTree tree() const;
    juce::ValueTree mapTree() const;
    bool hasMap() const noexcept;
    int numRoutes() const noexcept;
    MidiRoute routeAt(int index) const;
    std::vector<MidiRoute> routes() const;
    // Patch only supplied known fields. Unedited fields/children/order and
    // IDs stay intact. Missing maps are created only by explicit append.
    juce::Result patchRouteAt(int index,const juce::NamedValueSet& fields);
    juce::Result removeRouteAt(int index);
    juce::Result patchRoute(std::uint32_t id,const juce::NamedValueSet& fields);
    juce::Result removeRoute(std::uint32_t id);
    // Uses original generic-list shape:_<index>,_xml_=midiRoutingModel.xml.
    // ID is explicit and must be unused. No random IDs or implicit migration.
    juce::Result appendRoute(std::uint32_t id,const MidiRoute& fields);
    juce::Result nextUnusedRoutingID(std::uint32_t start,std::uint32_t& result) const;
private:
    juce::ValueTree root;
    juce::MemoryBlock original;
    bool dirty=false;
    juce::ValueTree map(bool create) const;
    juce::ValueTree list(bool create) const;
    juce::Result uniqueIndex(std::uint32_t,int&) const;
};
}
