#include "NativeMidiPresetLibrary.h"
#include "../storage/RecoveredPresetKey.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <limits>
#include <map>
#include <set>

namespace reloaded::app::midiHost
{
namespace
{
const juce::Identifier catalogType {"midiPresetCatalog"}, entryType {"preset"};
const juce::Identifier versionProperty {"version"}, keyProperty {"key"}, locationProperty {"location"}, labelProperty {"label"};

bool parseKey (const juce::var& value, std::uint64_t& result)
{
    if (value.isInt() || value.isInt64())
    {
        const auto signedValue = static_cast<juce::int64> (value);
        std::memcpy (&result, &signedValue, sizeof result);
        return true;
    }
    if (! value.isString()) return false;
    const auto text = value.toString();
    if (text.isEmpty()) return false;
    bool negative = false;
    int position = 0;
    if (text[0] == '-' || text[0] == '+')
    {
        negative = text[0] == '-';
        position = 1;
    }
    if (position == text.length()) return false;
    const auto maximum = std::uint64_t (INT64_MAX) + std::uint64_t (negative);
    std::uint64_t magnitude = 0;
    for (; position < text.length(); ++position)
    {
        const auto c = text[position];
        if (c < '0' || c > '9') return false;
        const auto digit = std::uint64_t (c - '0');
        if (magnitude > maximum / 10 || (magnitude == maximum / 10 && digit > maximum % 10)) return false;
        magnitude = magnitude * 10 + digit;
    }
    result = negative ? std::uint64_t (0) - magnitude : magnitude;
    return true;
}

juce::String keyText (std::uint64_t key)
{
    juce::int64 signedValue;
    std::memcpy (&signedValue, &key, sizeof key);
    return juce::String (signedValue);
}

bool isFullNativePath (const juce::String& path)
{
   #if JUCE_WINDOWS
    return std::filesystem::path (path.toWideCharPointer()).is_absolute();
   #else
    return path.startsWithChar ('/');
   #endif
}

juce::String pathIndexKey (const juce::String& path)
{
   #if JUCE_WINDOWS
    return path.toLowerCase();
   #else
    return path;
   #endif
}

bool relativeIdentity (const juce::String& text)
{
    if (text.isEmpty() || text.startsWithChar ('/') || text.endsWithChar ('/') || text.contains ("//")) return false;
   #if JUCE_WINDOWS
    if (text.containsAnyOf ("\\:")) return false;
   #endif
    const auto parts = juce::StringArray::fromTokens (text, "/", "");
    for (const auto& part : parts)
    {
        if (part.isEmpty() || part == "." || part == "..") return false;
       #if JUCE_WINDOWS
        if (part.endsWithChar ('.') || part.endsWithChar (' ')) return false;
       #endif
    }
    return true;
}

juce::String labelFor (const juce::File& file)
{
    auto label = file.getFileNameWithoutExtension();
    return label.isEmpty() ? file.getFileName() : label;
}

std::uint64_t newKey (const juce::File& file)
{
    const auto fullPath = file.getFullPathName();
    return reloaded::midi::storage::originalPresetPathKeyUtf8 (fullPath.toRawUTF8());
}

struct Index
{
    std::map<std::uint64_t, std::size_t> keys;
    std::map<juce::String, std::size_t> locations, paths;

    juce::Result add (const Entry& entry, std::size_t index)
    {
        if (! keys.emplace (entry.key, index).second) return juce::Result::fail ("Duplicate preset key or key collision");
        if (! locations.emplace (entry.location, index).second) return juce::Result::fail ("Duplicate preset location");
        if (! paths.emplace (pathIndexKey (entry.file.getFullPathName()), index).second) return juce::Result::fail ("Duplicate resolved preset path");
        return juce::Result::ok();
    }

    std::optional<std::size_t> matching (const juce::String& location, const juce::File& file) const
    {
        if (const auto found = locations.find (location); found != locations.end()) return found->second;
        if (const auto found = paths.find (pathIndexKey (file.getFullPathName())); found != paths.end()) return found->second;
        return std::nullopt;
    }
};
} // namespace

juce::Result PresetLibrary::resolve (const juce::File& root, const juce::String& location, juce::File& file)
{
    if (location.startsWith ("bundle:"))
    {
        const auto relative = location.substring (7);
        if (! relativeIdentity (relative)) return juce::Result::fail ("Invalid bundle-relative preset location");
        file = root.getChildFile (relative);
    }
    else
    {
        if (! isFullNativePath (location)) return juce::Result::fail ("External preset location must be a full native path");
        file = juce::File (location);
    }
    if (file.getFullPathName().isEmpty()) return juce::Result::fail ("Empty preset path");
    return juce::Result::ok();
}

juce::String PresetLibrary::locationFor (const juce::File& file) const
{
    const auto path = file.getFullPathName();
    auto prefix = factoryDirectory.getFullPathName();
    const auto separator = juce::File::getSeparatorChar();
    if (! prefix.endsWithChar (separator)) prefix += separator;
    if (pathIndexKey (path).startsWith (pathIndexKey (prefix)))
    {
        const auto relative = path.substring (prefix.length()).replaceCharacter (separator, '/');
        if (relativeIdentity (relative)) return "bundle:" + relative;
    }
    return path;
}

juce::Result PresetLibrary::configure (juce::File root, juce::ValueTree saved)
{
    if (! isFullNativePath (root.getFullPathName()) || root.existsAsFile())
        return juce::Result::fail ("Factory preset root must be a directory path");
    auto candidate = saved.isValid() ? saved.createCopy() : juce::ValueTree (catalogType);
    if (saved.isValid())
    {
        const auto version = candidate.getProperty (versionProperty);
        if (! candidate.hasType (catalogType) || (! version.isInt() && ! version.isInt64())
            || static_cast<juce::int64> (version) != 1)
            return juce::Result::fail ("Unsupported MIDI preset catalog type or version");
    }
    else
        candidate.setProperty (versionProperty, 1, nullptr);

    std::vector<Entry> next;
    Index index;
    for (auto child : candidate)
    {
        if (! child.hasType (entryType)) continue;
        Entry entry;
        if (! child.hasProperty (keyProperty) || ! parseKey (child.getProperty (keyProperty), entry.key))
            return juce::Result::fail ("Preset key must be an exact signed decimal64 value");
        if (! child.getProperty (locationProperty).isString()) return juce::Result::fail ("Preset location must be a string");
        entry.location = child.getProperty (locationProperty).toString();
        if (auto result = resolve (root, entry.location, entry.file); result.failed()) return result;
        if (child.hasProperty (labelProperty) && ! child.getProperty (labelProperty).isString())
            return juce::Result::fail ("Preset label must be a string");
        entry.label = child.hasProperty (labelProperty) ? child.getProperty (labelProperty).toString() : labelFor (entry.file);
        if (entry.label.isEmpty()) return juce::Result::fail ("Preset label must not be empty");
        entry.available = entry.file.existsAsFile();
        if (auto result = index.add (entry, next.size()); result.failed()) return result;
        next.push_back (std::move (entry));
    }
    factoryDirectory = std::move (root);
    metadata = std::move (candidate);
    items = std::move (next);
    configured = true;
    return juce::Result::ok();
}

juce::Result PresetLibrary::reconcile (const std::vector<juce::File>& files)
{
    if (! configured) return juce::Result::fail ("MIDI preset library is not configured");
    auto candidates = items;
    Index index;
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        candidates[i].available = candidates[i].file.existsAsFile();
        if (auto result = index.add (candidates[i], i); result.failed()) return result;
    }
    std::vector<std::size_t> order;
    std::set<juce::String> suppliedLocations, suppliedPaths;
    std::set<std::size_t> selected;
    for (const auto& file : files)
    {
        if (! isFullNativePath (file.getFullPathName()) || file.isDirectory())
            return juce::Result::fail ("Empty or nonabsolute preset path");
        const auto location = locationFor (file);
        if (! suppliedLocations.insert (location).second || ! suppliedPaths.insert (pathIndexKey (file.getFullPathName())).second)
            return juce::Result::fail ("Duplicate supplied preset path");
        auto matched = index.matching (location, file);
        if (! matched)
        {
            Entry entry {newKey (file), location, labelFor (file), file, file.existsAsFile()};
            if (entry.label.isEmpty()) return juce::Result::fail ("Preset path has no label");
            if (auto result = index.add (entry, candidates.size()); result.failed()) return result;
            matched = candidates.size();
            candidates.push_back (std::move (entry));
        }
        if (! selected.insert (*matched).second) return juce::Result::fail ("Supplied paths resolve to the same preset entry");
        order.push_back (*matched);
    }
    for (std::size_t i = 0; i < candidates.size(); ++i)
        if (! selected.count (i)) order.push_back (i);
    std::vector<Entry> next;
    next.reserve (candidates.size());
    for (auto position : order) next.push_back (std::move (candidates[position]));
    auto tree = treeFor (next);
    items = std::move (next);
    metadata = std::move (tree);
    return juce::Result::ok();
}

const Entry* PresetLibrary::find (std::uint64_t key) const noexcept
{
    for (const auto& entry : items) if (entry.key == key) return &entry;
    return nullptr;
}

juce::Result PresetLibrary::addFile (juce::File file, std::uint64_t& key)
{
    if (! configured) return juce::Result::fail ("MIDI preset library is not configured");
    if (! file.existsAsFile()) return juce::Result::fail ("Preset file is not available");
    const auto location = locationFor (file);
    auto next = items;
    Index index;
    for (std::size_t i = 0; i < next.size(); ++i)
    {
        next[i].available = next[i].file.existsAsFile();
        if (auto result = index.add (next[i], i); result.failed()) return result;
    }
    const auto matched = index.matching (location, file);
    std::uint64_t selectedKey;
    if (matched)
        selectedKey = next[*matched].key;
    else
    {
        Entry entry {newKey (file), location, labelFor (file), file, true};
        if (auto result = index.add (entry, next.size()); result.failed()) return result;
        selectedKey = entry.key;
        next.push_back (std::move (entry));
    }
    auto tree = treeFor (next);
    items = std::move (next);
    metadata = std::move (tree);
    key = selectedKey;
    return juce::Result::ok();
}

std::optional<std::uint64_t> PresetLibrary::keyForFile (juce::File file) const
{
    if (! configured || file.getFullPathName().isEmpty()) return std::nullopt;
    const auto location = locationFor (file);
    const auto path = pathIndexKey (file.getFullPathName());
    for (const auto& entry : items)
        if (entry.location == location || pathIndexKey (entry.file.getFullPathName()) == path) return entry.key;
    return std::nullopt;
}

std::optional<std::uint64_t> PresetLibrary::uniqueName (juce::String label) const
{
    std::optional<std::uint64_t> result;
    for (const auto& entry : items)
        if (entry.available && entry.label == label)
        {
            if (result) return std::nullopt;
            result = entry.key;
        }
    return result;
}

std::optional<std::uint64_t> PresetLibrary::stepped (std::optional<std::uint64_t> current, std::int32_t delta) const noexcept
{
    std::int64_t count = 0, currentPosition = -1;
    for (const auto& entry : items)
        if (entry.available)
        {
            if (current && entry.key == *current) currentPosition = count;
            ++count;
        }
    if (count == 0 || (currentPosition < 0 && delta == 0)) return std::nullopt;
    const auto desired = currentPosition < 0 ? (delta > 0 ? std::int64_t (0) : count - 1)
        : std::clamp (currentPosition + static_cast<std::int64_t> (delta), std::int64_t (0), count - 1);
    std::int64_t position = 0;
    for (const auto& entry : items)
        if (entry.available && position++ == desired) return entry.key;
    return std::nullopt;
}

juce::ValueTree PresetLibrary::treeFor (const std::vector<Entry>& entries) const
{
    auto result = metadata.createCopy();
    if (! result.isValid()) result = juce::ValueTree (catalogType);
    result.setProperty (versionProperty, 1, nullptr);
    std::map<std::uint64_t, juce::ValueTree> previous;
    for (auto child : metadata)
    {
        std::uint64_t key;
        if (child.hasType (entryType) && parseKey (child.getProperty (keyProperty), key)) previous.emplace (key, child);
    }
    std::vector<juce::ValueTree> children;
    children.reserve (entries.size());
    for (const auto& entry : entries)
    {
        const auto found = previous.find (entry.key);
        auto node = found == previous.end() ? juce::ValueTree (entryType) : found->second.createCopy();
        node.setProperty (keyProperty, keyText (entry.key), nullptr);
        node.setProperty (locationProperty, entry.location, nullptr);
        node.setProperty (labelProperty, entry.label, nullptr);
        children.push_back (std::move (node));
    }
    std::size_t next = 0;
    for (int i = 0; i < result.getNumChildren();)
    {
        if (! result.getChild (i).hasType (entryType)) {++i; continue;}
        result.removeChild (i, nullptr);
        if (next < children.size()) result.addChild (children[next++], i++, nullptr);
    }
    while (next < children.size()) result.appendChild (children[next++], nullptr);
    return result;
}

juce::ValueTree PresetLibrary::toTree() const
{
    return configured ? treeFor (items) : juce::ValueTree{};
}
} // namespace reloaded::app::midiHost
