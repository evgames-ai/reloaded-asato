#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>
#include "../contracts/RecoveredState.h"

namespace reloaded::app {
// Own session/MIDI schema version, not a general numeric conversion. Writers
// emit integer1; XML erases variant kinds and may retain decimal1.0. Compare
// native numeric kinds directly and parse strings without floating rounding,
// prefix acceptance, or narrowing to32bits. Exponents are not a writer format.
inline bool isExactStorageVersionOne(const juce::var& value)
{
    if(value.isInt()||value.isInt64())return static_cast<juce::int64>(value)==1;
    if(value.isDouble())return static_cast<double>(value)==1.0;
    if(!value.isString())return false;
    const auto text=value.toString().trim();
    auto cursor=text.getCharPointer();
    if(*cursor=='+')++cursor;
    while(*cursor=='0')++cursor;
    if(*cursor!='1')return false;
    ++cursor;
    if(cursor.isEmpty())return true;
    if(*cursor!='.')return false;
    ++cursor;
    if(cursor.isEmpty())return false;
    while(!cursor.isEmpty())if(cursor.getAndAdvance()!='0')return false;
    return true;
}

// Session data belongs to this native app. Preserve device configuration and
// unknown fields when an inspection session explicitly saves a preset change.
inline bool supportedSession(const juce::ValueTree& tree)
{
    return tree.hasType("reloadedStandaloneSession")
        && isExactStorageVersionOne(tree.getProperty("version",0));
}

inline juce::File nativeSessionFile(const juce::File& userLibrary)
{
    return userLibrary.getChildFile("Application Support/Reloaded/Standalone/user-session.xml");
}

inline constexpr auto legacySessionReadError = "Could not open the previous session. The original file was kept.";
inline constexpr auto legacySessionCopyError = "Could not migrate the previous session. The original file was kept.";

inline bool isLegacySessionMigrationError (const juce::String& message)
{
    return message == legacySessionReadError || message == legacySessionCopyError;
}

inline juce::Result migrateLegacySession(const juce::File& legacy,const juce::File& destination)
{
    if(destination.exists()||!legacy.existsAsFile())return juce::Result::ok();
    const auto xml=legacy.getSize()<=32*1024*1024?juce::XmlDocument::parse(legacy):nullptr;
    if(!xml||!supportedSession(juce::ValueTree::fromXml(*xml)))
        return juce::Result::fail (legacySessionReadError);
    const auto created=destination.getParentDirectory().createDirectory();
    if (created.failed())
    {
        juce::Logger::writeToLog ("Legacy session directory: " + created.getErrorMessage());
        return juce::Result::fail (legacySessionCopyError);
    }
    juce::TemporaryFile temporary(destination);
    if(!legacy.copyFileTo(temporary.getFile())||!temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail (legacySessionCopyError);
    return juce::Result::ok();
}

inline int inputRoutingFromSession(const juce::ValueTree& session,int fallback)
{
    const auto saved=session.getProperty("inputRouting").toString();
    for(int route=0;route<4;++route)if(saved==juce::String(route))return route;
    return fallback;
}

inline juce::String restoreAudioDevices(juce::AudioDeviceManager& devices, const juce::XmlElement* settings)
{
    if (settings == nullptr || !settings->hasTagName("DEVICESETUP"))
        return devices.initialiseWithDefaultDevices(0, 2);

    // The manager can choose default endpoints after a saved device disappears.
    // Keep a disabled direction disabled during that fallback.
    const auto restoreChannels = [settings] (const char* deviceName, const char* channelMask)
    {
        const auto mask = settings->getStringAttribute(channelMask).trim();
        const bool channelsDisabled = mask.isNotEmpty() && mask.containsOnly("0");
        const bool deviceDisabled = settings->getStringAttribute("audioDeviceName").isEmpty()
            && settings->hasAttribute(deviceName) && settings->getStringAttribute(deviceName).isEmpty();
        return channelsDisabled || deviceDisabled ? 0 : 2;
    };

    return devices.initialise(restoreChannels("audioInputDeviceName", "audioDeviceInChans"),
                              restoreChannels("audioOutputDeviceName", "audioDeviceOutChans"),
                              settings, true);
}

inline void appendMidiInputIfMissing(juce::XmlElement& settings, const juce::XmlElement& input)
{
    const auto identifier = input.getStringAttribute("identifier");
    const auto name = input.getStringAttribute("name");
    for (const auto* stored : settings.getChildWithTagNameIterator("MIDIINPUT"))
    {
        const auto storedIdentifier = stored->getStringAttribute("identifier");
        const bool matches = identifier.isNotEmpty() && storedIdentifier.isNotEmpty()
            ? identifier == storedIdentifier
            : name.isNotEmpty() && name == stored->getStringAttribute("name");
        if (matches)
            return;
    }
    settings.addChildElement(new juce::XmlElement(input));
}

// The device manager can serialize a fresh selection before it has reopened
// the remembered MIDI inputs. Keep records for inputs it could not find.
inline void preserveDisconnectedMidiInputs(juce::XmlElement& current,
                                           const juce::String& previousSettings,
                                           const juce::Array<juce::MidiDeviceInfo>& available)
{
    const auto previous = juce::XmlDocument::parse(previousSettings);
    if (previous == nullptr || !previous->hasTagName("DEVICESETUP") || !current.hasTagName("DEVICESETUP"))
        return;

    for (const auto* input : previous->getChildWithTagNameIterator("MIDIINPUT"))
    {
        const auto identifier = input->getStringAttribute("identifier");
        const auto name = input->getStringAttribute("name");
        if (identifier.isEmpty() && name.isEmpty())
            continue;

        // The manager also resolves older settings and changed IDs by name.
        // Its current selection decides whether an available input is enabled.
        const auto matches = [&] (const juce::MidiDeviceInfo& device) {
            return (identifier.isNotEmpty() && identifier == device.identifier)
                || (name.isNotEmpty() && name == device.name);
        };
        if (std::any_of(available.begin(), available.end(), matches))
            continue;

        appendMidiInputIfMissing(current, *input);
    }
}

// XML attributes erase ValueTree variant kinds. Keep the complete MIDI tree
// in JUCE's binary stream encoding, including unknown properties/children.
// Existing direct-tree sessions are accepted for the one-time migration.
inline juce::ValueTree midiStateFromSession(const juce::ValueTree& session)
{
    const auto stored=session.getChildWithName("midiState");
    if(!stored.hasProperty("storageVersion"))return stored.createCopy();
    if(isExactStorageVersionOne(stored.getProperty("storageVersion",0))){
        juce::MemoryBlock data;
        if(stored.getProperty("valueTreeData").toString().length()<=24*1024*1024
           &&data.fromBase64Encoding(stored.getProperty("valueTreeData").toString())&&data.getSize()<=16*1024*1024
           &&contracts::ValueTreePreflight(data.getData(),data.getSize()).valid()){
            const auto decoded=juce::ValueTree::readFromData(data.getData(),data.getSize());
            if(decoded.hasType("midiState"))return decoded;
        }
    }
    // Unsupported/corrupt envelopes remain opaque and read-only in the host.
    return stored.createCopy();
}

inline juce::ValueTree updatedSession(const juce::ValueTree& previous,
                                     const juce::MemoryBlock& preset,
                                     const juce::ValueTree& midiBindings,
                                     const juce::XmlElement* audioDevice,
                                     const juce::ValueTree& midiState={},int inputRouting=-1)
{
    if(previous.isValid()&&!supportedSession(previous))return {};
    auto saved=previous.isValid()?previous.createCopy():juce::ValueTree("reloadedStandaloneSession");
    saved.setProperty("version",1,nullptr);
    saved.setProperty("presetData",preset.toBase64Encoding(),nullptr);
    if(juce::isPositiveAndBelow(inputRouting,4))saved.setProperty("inputRouting",inputRouting,nullptr);
    if(audioDevice!=nullptr)saved.setProperty("audioDeviceXml",audioDevice->toString(),nullptr);
    for(int i=saved.getNumChildren();--i>=0;)
        if(saved.getChild(i).hasType("midiBindings"))saved.removeChild(i,nullptr);
    saved.appendChild(midiBindings.createCopy(),nullptr);
    if(midiState.isValid()){
        for(int i=saved.getNumChildren();--i>=0;)
            if(saved.getChild(i).hasType("midiState"))saved.removeChild(i,nullptr);
        if(midiState.hasProperty("storageVersion"))saved.appendChild(midiState.createCopy(),nullptr);
        else{
            juce::MemoryOutputStream bytes;midiState.writeToStream(bytes);
            juce::ValueTree envelope("midiState");envelope.setProperty("storageVersion",1,nullptr);
            envelope.setProperty("valueTreeData",bytes.getMemoryBlock().toBase64Encoding(),nullptr);
            saved.appendChild(envelope,nullptr);
        }
    }
    return saved;
}
}
