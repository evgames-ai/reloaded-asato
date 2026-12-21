#include "RecoveredState.h"
#include <iostream>
#include <stdexcept>
#include <set>

int main (int argc, char** argv)
{
    using namespace reloaded::contracts;
    if (argc < 3) { std::cerr << "usage: state-tests PROJECT_ROOT REPORT_JSON\n"; return 2; }
    const juce::File root (juce::String::fromUTF8 (argv[1]));
    int loaded = 0, byteExact = 0, nativeByteExact = 0, edited = 0, rejectedPrefixes = 0;
    juce::Array<juce::var> failures;
    const auto require = [&] (bool pass, const juce::String& why)
    {
        if (! pass) { failures.add (why); std::cerr << why << '\n'; }
        return pass;
    };
    ParameterCatalog catalog;
    require (catalog.load (root.getChildFile ("models")).wasOk(), "catalog load");
    require (catalog.parameters().size() == 164, "164 parameter declarations");
    if (const auto* gain = catalog.find ("/parameters:inputGain"))
        require (gain->hasRange && gain->minimum == -24.0 && gain->maximum == 24.0
                 && gain->defaultValue == "0.0", "input gain range/default from model");
    else require (false, "input gain spec missing");
    if(const auto* tempo=catalog.find("/parameters/fxParameters/delay:delayTempo"))
        require(tempo->step==.1,"delay tempo model step is separate from UI increment");
    else require(false,"delay tempo spec missing");
    if(const auto* active=catalog.find("/parameters/metronomeParameters:metronomePlayActive"))
        require(active->type=="boolProperty"&&!active->hasDeclaredDefault,"metronome bool type recovered without inventing misspelled default");
    else require(false,"metronome active spec missing");
    std::set<juce::String> midiTargets;
    for(const auto& spec:catalog.parameters())if(spec.midiEnabled)
        require(spec.externalID.isNotEmpty()&&midiTargets.insert(spec.externalID).second,
                "unique original MIDI target ID "+spec.path);
    for(const auto& alias:std::initializer_list<std::pair<juce::String,juce::String>>{
        {"/parameters/pedalParameters:sectionActive","pedalsActive"},
        {"/parameters/ampParameters:sectionActive","ampActive"},
        {"ampCabLinkedState","ampCabLinked"},{"selectedAmp","ampType"},
        {"/parameters/eqParameters:sectionActive","eqActive"},
        {"/parameters/cabParameters:sectionActive","cabActive"},
        {"selectedCab","cabType"},{"/parameters/fxParameters:sectionActive","fxActive"}})
    {
        const auto* spec=catalog.find(alias.first);
        require(spec!=nullptr&&spec->externalID==alias.second,"original parameter ID alias "+alias.first);
    }
    auto presets = root.getChildFile ("presets")
        .findChildFiles (juce::File::findFiles, true, "*.xml");
    require (presets.size() == 219, "219 supplied presets");
    presets.sort();
    for (const auto& file : presets)
    {
        juce::MemoryBlock original;
        file.loadFileAsData (original);
        PresetDocument document;
        if (! require (document.load (file).wasOk(), "load " + file.getFileName())) continue;
        ++loaded;
        if (require (original == document.toBytes(), "unchanged bytes " + file.getFileName())) ++byteExact;
        // Force the native JUCE writer through every property, avoiding the
        // original-byte cache. This exercises binary storage independently.
        PresetDocument nativeRoundtrip;
        require (nativeRoundtrip.copyFromTree (document.tree()).wasOk(), "copy valid tree");
        if (require (original == nativeRoundtrip.toBytes(), "native bytes " + file.getFileName())) ++nativeByteExact;
        const auto before = document.tree();
        auto expected = before.createCopy();
        auto parameterNode = expected.getChildWithName ("appModel").getChildWithName ("subModels")
            .getChildWithName ("parameters");
        parameterNode.setProperty ("inputGain", "-7.25", nullptr);
        require (document.setValue ("/parameters:inputGain", "-7.25").wasOk(), "set input gain");
        const auto bytes = document.toBytes();
        PresetDocument restored;
        if (require (restored.loadData (bytes.getData(), bytes.getSize()).wasOk(), "edited readback")
            && require (restored.getValue ("/parameters:inputGain").toString() == "-7.25", "edited scalar")
            && require (restored.tree().isEquivalentTo (expected), "all unrelated fields retained " + file.getFileName()))
            ++edited;
    }
    PresetDocument defaults;
    require (defaults.createDefaults (catalog).wasOk(), "declared defaults create valid tree");
    for (const auto& spec : catalog.parameters())
        if (spec.persistedInPreset && spec.hasDeclaredDefault && ! spec.type.isEmpty())
            require (defaults.getValue (spec.path).toString() == spec.defaultValue, "default " + spec.path);
    auto withUnknown = defaults.tree();
    auto unknownNode = juce::ValueTree ("futureExtension");
    const juce::uint8 opaque[] { 0, 17, 255, 128, 0, 42 };
    unknownNode.setProperty ("binaryPayload", juce::var (opaque, sizeof (opaque)), nullptr);
    unknownNode.setProperty ("unknownString", "unrecognised future field", nullptr);
    withUnknown.addChild (unknownNode, -1, nullptr);
    require (defaults.copyFromTree (withUnknown).wasOk(), "import extension tree");
    require (defaults.setValue ("selectedAmp", "2").wasOk(), "appModel property path");
    require (defaults.getValue ("/appModel:selectedAmp").toString() == "2", "appModel alias");
    auto unknownBytes = defaults.toBytes();
    PresetDocument unknownReadback;
    require (unknownReadback.loadData (unknownBytes.getData(), unknownBytes.getSize()).wasOk(), "load unknown fields");
    require (unknownReadback.tree().getChildWithName ("futureExtension").isEquivalentTo (unknownNode), "unknown fields retained");
    const auto saved = juce::File (juce::String::fromUTF8 (argv[2])).getSiblingFile ("unknown-fields-roundtrip.preset.xml");
    require (unknownReadback.save (saved).wasOk(), "file save");
    PresetDocument fromSavedFile;
    require (fromSavedFile.load (saved).wasOk() && fromSavedFile.tree().isEquivalentTo (unknownReadback.tree()), "file save/read tree");
    // Check every truncation point of one supplied preset; none may be
    // mistaken for a successfully recovered partial ValueTree.
    if (! presets.isEmpty())
    {
        juce::MemoryBlock reference;
        presets[0].loadFileAsData (reference);
        PresetDocument invalid;
        for (size_t n = 0; n < reference.getSize(); ++n)
            if (require (invalid.loadData (reference.getData(), n).failed(), "truncated prefix " + juce::String (n)))
                ++rejectedPrefixes;
    }
    auto* report = new juce::DynamicObject;
    report->setProperty ("platform", "macOS ARM64 native; JUCE 9.0.5 storage tests");
    report->setProperty ("loaded_presets", loaded);
    report->setProperty ("unchanged_byte_exact", byteExact);
    report->setProperty ("forced_native_write_byte_exact", nativeByteExact);
    report->setProperty ("edited_full_tree_preservation", edited);
    report->setProperty ("truncated_prefixes_rejected", rejectedPrefixes);
    report->setProperty ("failures", failures);
    report->setProperty ("passed", failures.isEmpty());
    report->setProperty ("limitation", "Storage and reconstruction tests; original Windows app acceptance and audio/MIDI behavior unobserved");
    const auto json = juce::JSON::toString (juce::var (report), true);
    std::cout << json << '\n';
    juce::File (juce::String::fromUTF8 (argv[2])).replaceWithText (json + "\n");
    return failures.isEmpty() ? 0 : 1;
}
