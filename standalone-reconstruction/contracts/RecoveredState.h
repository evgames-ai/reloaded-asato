#pragma once

// Reconstructed from the shipped Windows model/map declarations and preset bytes.
// This preserves state; it does not implement the DSP or the original MIDI engine.
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>
#include <map>
#include <vector>

namespace reloaded::contracts
{
struct ParameterSpec
{
    juce::String path, name, externalID, group, type, defaultValue, textConversion, source;
    juce::String mappingType, tags;
    double minimum = 0.0, maximum = 1.0, skew = 1.0, step = 0.0;
    bool hasRange = false, hasDeclaredDefault = false, external = false, midiEnabled = true;
    bool standaloneOnly = false, persistedInPreset = false, modelAmbiguous = false;
    std::vector<std::pair<juce::String, juce::String>> enumValues;
    std::map<juce::String, juce::String> graphTargets;
};

class ParameterCatalog
{
public:
    juce::Result load (const juce::File& xmlDirectory)
    {
        specs.clear();
        struct ModelProperty { std::unique_ptr<juce::XmlElement> xml; juce::String source, tags; };
        std::map<juce::String, std::vector<ModelProperty>> properties;
        std::unique_ptr<juce::XmlElement> parameterMap;
        juce::String mapSource;
        auto files = xmlDirectory.findChildFiles (juce::File::findFiles, false, "*.xml");
        files.sort();
        for (const auto& file : files)
        {
            auto xml = juce::XmlDocument::parse (file);
            if (! xml) continue;
            if (xml->hasTagName ("parametersMap"))
            {
                if (parameterMap) return juce::Result::fail ("Multiple parametersMap resources");
                parameterMap = std::move (xml);
                mapSource = file.getFullPathName();
                continue;
            }
            if (! xml->hasTagName ("modelDefinition")) continue;
            if (auto* props = xml->getChildByName ("properties"))
                for (auto* prop : props->getChildIterator())
                    if (prop->hasAttribute ("id"))
                        properties[prop->getStringAttribute ("id")].push_back (
                            { std::make_unique<juce::XmlElement> (*prop), file.getFullPathName(),
                              prop->getStringAttribute ("tags", xml->getStringAttribute ("tags")) });
        }
        if (! parameterMap) return juce::Result::fail ("Missing parametersMap XML resource");
        for (auto* group : parameterMap->getChildIterator())
            for (auto* entry : group->getChildIterator())
            {
                if (! entry->hasAttribute ("property")) continue;
                ParameterSpec spec;
                spec.path = entry->getStringAttribute ("property");
                auto id = spec.path.containsChar (':') ? spec.path.fromLastOccurrenceOf (":", false, false) : spec.path;
                spec.externalID = entry->getStringAttribute ("externalID", id);
                spec.name = entry->getStringAttribute ("externalName", entry->getStringAttribute ("externalID", id));
                spec.group = group->getStringAttribute ("name", group->getStringAttribute ("id"));
                spec.mappingType = entry->getTagName();
                spec.source = mapSource;
                spec.external = entry->getBoolAttribute ("external", false);
                spec.midiEnabled = entry->getBoolAttribute ("enableMidi", true);
                spec.standaloneOnly = entry->getBoolAttribute ("standaloneOnly", false);
                for (auto* target : entry->getChildIterator())
                    spec.graphTargets[target->getTagName()] = target->getStringAttribute ("params");
                if (auto it = properties.find (id); it != properties.end() && ! it->second.empty())
                {
                    const auto& matched = it->second.front();
                    const auto& model = *matched.xml;
                    spec.source += "; " + matched.source;
                    spec.type = model.getTagName();
                    spec.defaultValue = model.getStringAttribute ("default");
                    spec.hasDeclaredDefault = model.hasAttribute("default");
                    spec.hasRange = model.hasAttribute ("min") && model.hasAttribute ("max");
                    spec.minimum = model.getDoubleAttribute ("min");
                    spec.maximum = model.getDoubleAttribute ("max", 1.0);
                    spec.skew = model.getDoubleAttribute ("skew", 1.0);
                    spec.step = model.getDoubleAttribute ("step", 0.0);
                    spec.textConversion = model.getStringAttribute ("textConversion");
                    spec.tags = matched.tags;
                    spec.persistedInPreset = juce::StringArray::fromTokens (matched.tags, ", ", "").contains ("preset");
                    if (auto* enums = model.getChildByName ("enumValues"))
                        for (auto* v : enums->getChildIterator())
                            spec.enumValues.emplace_back (v->getStringAttribute ("value"), v->getStringAttribute ("name"));
                    for (const auto& other : it->second)
                        if (other.xml->getTagName() != model.getTagName()
                            || other.xml->getStringAttribute ("default") != spec.defaultValue
                            || other.xml->getStringAttribute ("min") != model.getStringAttribute ("min")
                            || other.xml->getStringAttribute ("max") != model.getStringAttribute ("max"))
                            spec.modelAmbiguous = true;
                }
                specs.push_back (std::move (spec));
            }
        if (specs.empty()) return juce::Result::fail ("Empty parametersMap resource");
        return juce::Result::ok();
    }

    const std::vector<ParameterSpec>& parameters() const noexcept { return specs; }
    const ParameterSpec* find (const juce::String& path) const
    {
        for (const auto& spec : specs) if (spec.path == path) return &spec;
        return nullptr;
    }

private:
    std::vector<ParameterSpec> specs;
};

// Structural preflight is deliberately stricter than ValueTree::readFromData,
// which may return a partially populated tree for truncated input.
class ValueTreePreflight
{
public:
    ValueTreePreflight (const void* bytes, size_t size)
        : data (static_cast<const juce::uint8*> (bytes)), length (size) {}

    bool valid()
    {
        return data != nullptr && length > 0 && length <= 16 * 1024 * 1024
            && node (0) && position == length;
    }

private:
    const juce::uint8* data;
    size_t length, position = 0, nodes = 0;

    bool integer (size_t& result)
    {
        if (position == length) return false;
        auto n = data[position++];
        if ((n & 0x80) || n > 4 || length - position < n) return false;
        result = 0;
        for (unsigned i = 0; i < n; ++i) result |= size_t (data[position++]) << (8 * i);
        return true;
    }

    bool string()
    {
        const auto start = position;
        while (position < length && data[position] != 0) ++position;
        if (position == length || position == start) return false;
        ++position;
        return true;
    }

    bool variant (int depth)
    {
        size_t n = 0;
        if (depth > 64 || ! integer (n) || n > length - position) return false;
        if (n == 0) return true;
        auto end = position + n;
        const auto marker = data[position++];
        if (marker == 7)
        {
            size_t count = 0;
            if (! integer (count) || count > length - position) return false;
            for (size_t i = 0; i < count; ++i) if (! variant (depth + 1)) return false;
            return position == end;
        }
        // Only the stable JUCE serialisable variant markers are accepted.
        if (marker < 1 || marker > 8) return false;
        if ((marker == 1 && n != 5) || ((marker == 2 || marker == 3 || marker == 9) && n != 1)
            || ((marker == 4 || marker == 6) && n != 9)
            || (marker == 5 && (n < 2 || data[end - 1] != 0))) return false;
        position = end;
        return true;
    }

    bool node (int depth)
    {
        size_t count = 0;
        if (depth > 64 || ++nodes > 65536 || ! string() || ! integer (count) || count > 65536) return false;
        for (size_t i = 0; i < count; ++i) if (! string() || ! variant (0)) return false;
        if (! integer (count) || count > 65536) return false;
        for (size_t i = 0; i < count; ++i) if (! node (depth + 1)) return false;
        return true;
    }
};

class PresetDocument
{
public:
    juce::Result load (const juce::File& file)
    {
        juce::MemoryBlock bytes;
        if (file.getSize() > 16 * 1024 * 1024 || ! file.loadFileAsData (bytes))
            return juce::Result::fail ("Cannot read preset (maximum 16 MiB)");
        return loadData (bytes.getData(), bytes.getSize());
    }

    juce::Result loadData (const void* data, size_t bytes)
    {
        if (! ValueTreePreflight (data, bytes).valid())
            return juce::Result::fail ("Invalid, truncated or unsupported binary ValueTree preset");
        auto parsed = juce::ValueTree::readFromData (data, bytes);
        if (! isPreset (parsed)) return juce::Result::fail ("Expected asato-X ValueTree with appModel child");
        document = parsed;
        original.replaceAll (data, bytes);
        dirty = false;
        return juce::Result::ok();
    }

    juce::Result copyFromTree (const juce::ValueTree& treeToCopy)
    {
        if (! isPreset (treeToCopy)) return juce::Result::fail ("Expected asato-X ValueTree with appModel child");
        document = treeToCopy.createCopy();
        original.reset();
        dirty = true;
        return juce::Result::ok();
    }

    juce::Result save (const juce::File& file) const
    {
        if (! document.isValid()) return juce::Result::fail ("No loaded preset");
        const auto bytes = toBytes();
        if (! file.replaceWithData (bytes.getData(), bytes.getSize()))
            return juce::Result::fail ("Cannot write preset");
        return juce::Result::ok();
    }

    juce::MemoryBlock toBytes() const
    {
        if (! dirty && original.getSize() > 0) return original;
        juce::MemoryOutputStream stream;
        if (document.isValid()) document.writeToStream (stream);
        return stream.getMemoryBlock();
    }

    juce::ValueTree tree() const { return document.createCopy(); }
    juce::String getName() const { return document.getProperty ("name").toString(); }
    bool isValid() const noexcept { return document.isValid(); }

    juce::var getValue (const juce::String& path) const
    {
        juce::String property;
        auto node = resolve (path, property, false);
        return node.isValid() ? node.getProperty (juce::Identifier (property)) : juce::var{};
    }

    juce::Result setValue (const juce::String& path, const juce::var& value)
    {
        juce::String property;
        auto node = resolve (path, property, true);
        if (! node.isValid() || property.isEmpty()) return juce::Result::fail ("Invalid preset parameter path");
        // All observed appModel properties use string variants, including booleans
        // and numeric values. Preserve that storage convention and unknown fields.
        const auto old = node.getProperty (juce::Identifier (property));
        juce::var stored (value);
        if (old.isString() || old.isVoid())
            stored = value.isBool() ? juce::String (static_cast<bool> (value) ? "true" : "false") : value.toString();
        node.setProperty (juce::Identifier (property), stored, nullptr);
        dirty = true;
        return juce::Result::ok();
    }

    juce::Result createDefaults (const ParameterCatalog& catalog)
    {
        document = juce::ValueTree ("asato-X");
        // Reconstructed defaults use the current version string observed in
        // three supplied presets. This is not an implementation of migrations.
        document.setProperty ("version", "1.1.0", nullptr);
        document.setProperty ("name", "Model defaults", nullptr);
        document.setProperty ("isFavorite", false, nullptr);
        juce::ValueTree app ("appModel");
        app.addChild (juce::ValueTree ("subModels"), -1, nullptr);
        document.addChild (app, -1, nullptr);
        original.reset();
        dirty = true;
        for (const auto& spec : catalog.parameters())
            if (spec.persistedInPreset && spec.hasDeclaredDefault && ! spec.type.isEmpty())
                if (auto result = setValue (spec.path, spec.defaultValue); result.failed()) return result;
        // Named structural containers present even when their preset-tagged
        // property set is empty. This is a declared model default, not Default.xml.
        for (auto path : { "/fixedParameters:__placeholder", "/meters:__placeholder",
                           "/parameters/tunerParameters:__placeholder",
                           "/parameters/metronomeParameters:__placeholder", "/midiMap:__placeholder" })
        {
            juce::String unused;
            auto container = resolve (path, unused, true);
            if (juce::String (path).startsWith ("/midiMap"))
                container.addChild (juce::ValueTree ("listElements"), -1, nullptr);
        }
        return juce::Result::ok();
    }

private:
    juce::ValueTree document;
    juce::MemoryBlock original;
    bool dirty = false;

    static bool isPreset (const juce::ValueTree& candidate)
    {
        return candidate.hasType ("asato-X") && candidate.getChildWithName ("appModel").isValid();
    }

    juce::ValueTree resolve (const juce::String& path, juce::String& property, bool create) const
    {
        if (! document.isValid() || path.isEmpty()) return {};
        auto node = document.getChildWithName ("appModel");
        auto modelPath = juce::String{};
        property = path;
        if (path.containsChar (':'))
        {
            modelPath = path.upToLastOccurrenceOf (":", false, false);
            property = path.fromLastOccurrenceOf (":", false, false);
        }
        if (property.isEmpty() || property.containsAnyOf ("/:") || modelPath.containsChar (':')) return {};
        auto segments = juce::StringArray::fromTokens (modelPath, "/", "");
        segments.removeEmptyStrings();
        if (! segments.isEmpty() && segments[0] == "appModel") segments.remove (0);
        for (const auto& segment : segments)
        {
            auto children = node.getChildWithName ("subModels");
            if (! children.isValid() && create)
            {
                children = juce::ValueTree ("subModels");
                node.addChild (children, -1, nullptr);
            }
            auto next = children.getChildWithName (juce::Identifier (segment));
            if (! next.isValid() && create && children.isValid())
            {
                next = juce::ValueTree (juce::Identifier (segment));
                next.addChild (juce::ValueTree ("subModels"), -1, nullptr);
                children.addChild (next, -1, nullptr);
            }
            if (! next.isValid()) return {};
            node = next;
        }
        return node;
    }
};
} // namespace reloaded::contracts
