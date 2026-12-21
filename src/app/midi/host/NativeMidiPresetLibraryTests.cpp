#include "NativeMidiPresetLibrary.h"
#include "../storage/RecoveredPresetKey.hpp"
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
std::uint64_t keyFor (const juce::File& file)
{
    const auto full = file.getFullPathName();
    return reloaded::midi::storage::originalPresetPathKeyUtf8 (full.toRawUTF8());
}
juce::String decimal (std::uint64_t key)
{
    juce::int64 number;
    std::memcpy (&number, &key, sizeof key);
    return juce::String (number);
}
juce::ValueTree catalog()
{
    juce::ValueTree root ("midiPresetCatalog");
    root.setProperty ("version", 1, nullptr);
    return root;
}
juce::ValueTree preset (std::uint64_t key, juce::String location, juce::String label)
{
    juce::ValueTree entry ("preset");
    entry.setProperty ("key", decimal (key), nullptr);
    entry.setProperty ("location", location, nullptr);
    entry.setProperty ("label", label, nullptr);
    return entry;
}
juce::ValueTree binaryRoundTrip (const juce::ValueTree& tree)
{
    juce::MemoryOutputStream out;
    tree.writeToStream (out);
    return juce::ValueTree::readFromData (out.getData(), out.getDataSize());
}
} // namespace

int main (int argc, char** argv)
{
    using namespace reloaded::app::midiHost;
    unsigned checks = 0;
    juce::File directory;
    const auto require = [&] (bool condition, const char* message)
    {
        ++checks;
        if (! condition) throw std::runtime_error (message);
    };
    const auto ok = [&] (juce::Result result, const char* message)
    {
        ++checks;
        if (result.failed()) throw std::runtime_error (std::string (message) + ": " + result.getErrorMessage().toStdString());
    };
    try
    {
        auto source = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (__FILE__)).getParentDirectory();
        for (int i = 0; i < 4; ++i) source = source.getParentDirectory();
        auto base = argc > 1 ? juce::File (juce::String::fromUTF8 (argv[1]))
                            : source.getChildFile (".work/standalone-reconstruction/midi/host/preset-library");
        directory = base.getChildFile ("files-" + juce::Uuid().toString());
        require (! directory.exists(), "Private fixture directory already exists");
        ok (directory.createDirectory(), "Create private fixture directory");
        const auto factoryA = directory.getChildFile ("BundleA/Presets");
        const auto factoryB = directory.getChildFile ("MovedBundle/Presets");
        const auto external = directory.getChildFile ("External");
        const auto make = [&] (const juce::File& file)
        {
            ok (file.getParentDirectory().createDirectory(), "Create private fixture parent");
            require (! file.exists(), "Fixture must never overwrite a file");
            require (file.replaceWithText ("Private catalog fixture, not a product preset."), "Create private fixture file");
        };
        const auto alpha = factoryA.getChildFile ("Factory/Alpha.xml");
        const auto beta = factoryA.getChildFile ("Factory/Beta.xml");
        const auto duplicate = external.getChildFile ("Alpha.xml");
        const auto unicode = external.getChildFile (juce::String::fromUTF8 ("Caf\xc3\xa9 \xf0\x9f\x8e\xb8.xml"));
        make (alpha); make (beta); make (duplicate); make (unicode);

        PresetLibrary library;
        std::uint64_t output = 777;
        require (! library.toTree().isValid() && ! library.stepped ({}, 1), "Unconfigured reads should be empty");
        require (library.addFile (alpha, output).failed() && output == 777, "Unconfigured add mutated key");
        require (library.reconcile ({alpha}).failed(), "Unconfigured reconcile accepted");
        ok (library.configure (factoryA), "Configure empty library");
        require (library.entries().empty() && library.toTree().hasType ("midiPresetCatalog"), "New catalog shape");
        ok (library.reconcile ({beta, alpha}), "Populate factory files in caller order");
        require (library.entries().size() == 2 && library.entries()[0].file == beta && library.entries()[1].file == alpha, "Factory caller order changed");
        const auto alphaKey = keyFor (alpha), betaKey = keyFor (beta);
        require (alphaKey != betaKey && library.keyForFile (alpha) == alphaKey && library.keyForFile (beta) == betaKey, "New key does not match original full-path hash");
        require (library.find (alphaKey)->location == "bundle:Factory/Alpha.xml", "Factory identity is not bundle-relative");
        require (library.uniqueName ("Alpha") == alphaKey && ! library.uniqueName ("alpha"), "Exact available label lookup");
        ok (library.addFile (duplicate, output), "Add external duplicate label");
        const auto duplicateKey = output;
        require (duplicateKey == keyFor (duplicate) && duplicateKey != alphaKey, "Same filename in two folders collapsed keys");
        require (! library.uniqueName ("Alpha"), "Duplicate available name should be ambiguous");
        require (library.find (duplicateKey)->location == duplicate.getFullPathName(), "External identity is not full POSIX");
        ok (library.addFile (unicode, output), "Add unicode external file");
        require (output == keyFor (unicode) && library.keyForFile (unicode) == output, "Unicode full-path key changed");
        const auto unicodeKey = output;
        const auto count = library.entries().size();
        ok (library.addFile (alpha, output), "Re-add existing identity");
        require (output == alphaKey && library.entries().size() == count, "Existing identity was reassigned or duplicated");

        require (library.stepped ({}, 1) == betaKey && library.stepped ({}, -1) == unicodeKey, "Unknown step fallback endpoints");
        require (! library.stepped ({}, 0), "Unknown zero step should not select a preset");
        require (library.stepped (betaKey, -1) == betaKey && library.stepped (unicodeKey, 1) == unicodeKey, "Step endpoint clamp");
        require (library.stepped (alphaKey, 0) == alphaKey, "Known zero step changed current");
        require (library.stepped (betaKey, INT32_MAX) == unicodeKey && library.stepped (unicodeKey, INT32_MIN) == betaKey, "Extreme step arithmetic overflowed");

        auto saved = library.toTree();
        saved.setProperty ("futureRootSetting", "retained", nullptr);
        juce::ValueTree future ("futureCatalogNode");
        const unsigned char bytes[] {0, 255, 42, 0, 128};
        future.setProperty ("payload", juce::var (bytes, sizeof bytes), nullptr);
        saved.addChild (future, 1, nullptr);
        auto alphaNode = saved.getChild (0);
        for (auto node : saved)
            if (node.hasType ("preset") && node.getProperty ("location") == "bundle:Factory/Alpha.xml") alphaNode = node;
        alphaNode.setProperty ("futureEntrySetting", 99, nullptr);
        juce::ValueTree nested ("futureEntryChild");
        nested.setProperty ("keep", true, nullptr);
        alphaNode.appendChild (nested, nullptr);
        const auto relocatedAlpha = factoryB.getChildFile ("Factory/Alpha.xml");
        const auto relocatedBeta = factoryB.getChildFile ("Factory/Beta.xml");
        make (relocatedAlpha); make (relocatedBeta);
        require (keyFor (relocatedAlpha) != alphaKey, "Move fixture must produce a different fresh path hash");
        PresetLibrary moved;
        ok (moved.configure (factoryB, binaryRoundTrip (saved)), "Load catalog after bundle relocation");
        require (moved.keyForFile (relocatedAlpha) == alphaKey && moved.find (alphaKey)->file == relocatedAlpha
            && moved.find (alphaKey)->available, "Bundle relocation changed persisted key");
        require (moved.keyForFile (duplicate) == duplicateKey && moved.find (duplicateKey)->file == duplicate, "External path moved with bundle");
        saved.setProperty ("futureRootSetting", "caller-mutated", nullptr);
        alphaNode.setProperty ("futureEntrySetting", -1, nullptr);
        ok (moved.reconcile ({relocatedAlpha, relocatedBeta}), "Reconcile moved factory order");
        auto preserved = moved.toTree();
        require (preserved.getProperty ("futureRootSetting") == "retained", "Caller mutated owned root metadata");
        require (preserved.getChildWithName ("futureCatalogNode").getProperty ("payload").getBinaryData() != nullptr
            && *preserved.getChildWithName ("futureCatalogNode").getProperty ("payload").getBinaryData()
                == juce::MemoryBlock (bytes, sizeof bytes), "Unknown root binary data was lost");
        auto movedAlphaNode = preserved.getChild (0);
        require (movedAlphaNode.getProperty ("location") == "bundle:Factory/Alpha.xml"
            && int (movedAlphaNode.getProperty ("futureEntrySetting")) == 99
            && bool (movedAlphaNode.getChildWithName ("futureEntryChild").getProperty ("keep")), "Entry metadata did not follow its key on reorder");
        auto copy = moved.toTree(); copy.setProperty ("futureRootSetting", "returned-mutated", nullptr);
        require (moved.toTree().getProperty ("futureRootSetting") == "retained", "Returned tree aliases library metadata");

        const auto hiddenDuplicate = external.getChildFile ("temporarily-absent.bin");
        require (duplicate.moveFileTo (hiddenDuplicate), "Make external fixture absent without deleting it");
        ok (moved.reconcile ({relocatedAlpha, relocatedBeta}), "Refresh absent external entry");
        require (moved.find (duplicateKey) && ! moved.find (duplicateKey)->available && moved.keyForFile (duplicate) == duplicateKey, "Missing saved entry was removed or remains executable");
        require (moved.uniqueName ("Alpha") == alphaKey, "Unavailable duplicate blocks unique available name");
        require (moved.stepped (duplicateKey, 1) == alphaKey && moved.stepped (duplicateKey, -1) == unicodeKey, "Unavailable current should use unknown fallback");
        output = 777;
        const auto beforeMissing = moved.toTree();
        require (moved.addFile (duplicate, output).failed() && output == 777 && moved.toTree().isEquivalentTo (beforeMissing), "Missing add changed catalog or output key");
        require (hiddenDuplicate.moveFileTo (duplicate), "Restore external fixture");
        ok (moved.addFile (duplicate, output), "Restore previously missing identity");
        require (output == duplicateKey && moved.find (duplicateKey)->available, "Restored file received a new identity");

        auto signedCatalog = catalog();
        constexpr std::uint64_t keys[] {0, 0x7fffffffffffffffull, 0x8000000000000000ull, 0xffffffffffffffffull};
        for (int i = 0; i < 4; ++i) signedCatalog.appendChild (preset (keys[i], "bundle:Missing" + juce::String(i) + ".xml", "Signed" + juce::String(i)), nullptr);
        PresetLibrary signedLibrary;
        ok (signedLibrary.configure (factoryB, signedCatalog), "Load signed64 edge keys");
        auto signedRoundTrip = binaryRoundTrip (signedLibrary.toTree());
        const char* expected[] {"0", "9223372036854775807", "-9223372036854775808", "-1"};
        for (int i = 0; i < 4; ++i)
        {
            require (signedLibrary.find (keys[i]) && ! signedLibrary.find (keys[i])->available, "Signed key truncated");
            require (signedRoundTrip.getChild(i).getProperty("key").isString()
                && signedRoundTrip.getChild(i).getProperty("key").toString() == expected[i], "Signed decimal serialization changed key bits");
        }
        require (! signedLibrary.stepped ({}, 1) && ! signedLibrary.uniqueName ("Signed0"), "All-missing catalog became executable");
        PresetLibrary signedReload;
        ok (signedReload.configure (factoryB, signedRoundTrip), "Reload serialized signed keys");
        require (signedReload.find (0x8000000000000000ull) && signedReload.find (UINT64_MAX), "Signed64 roundtrip lost upper bits");

        const auto originalTree = moved.toTree();
        const auto reject = [&] (const juce::ValueTree& invalid, const char* message)
        {
            require (moved.configure (factoryB, invalid).failed() && moved.toTree().isEquivalentTo (originalTree), message);
        };
        auto invalid = catalog(); invalid.setProperty ("version", 2, nullptr); reject (invalid, "Unknown version accepted or mutated state");
        invalid = juce::ValueTree ("otherRoot"); invalid.setProperty("version",1,nullptr); reject (invalid, "Wrong root accepted");
        invalid = catalog(); invalid.removeProperty("version",nullptr); reject (invalid, "Missing version accepted");
        invalid = catalog(); invalid.setProperty("version",1.0,nullptr); reject (invalid, "Floating version accepted");
        const auto rejectKey = [&] (juce::var key)
        {
            auto root = catalog(); auto node = preset(1,"bundle:Invalid.xml","Invalid");
            node.setProperty("key",key,nullptr);root.appendChild(node,nullptr);reject(root,"Invalid signed64 metadata key accepted");
        };
        for (const auto* key : {"", "+", "-", "1junk", " 1", "1 ", "9223372036854775808", "-9223372036854775809", "18446744073709551615"}) rejectKey(juce::String(key));
        rejectKey(1.0); rejectKey(true);
        for (const auto* location : {"", "relative.xml", "C:\\Factory\\Alpha.xml", "bundle:", "bundle:/absolute.xml", "bundle:../escape.xml", "bundle:folder/../escape.xml", "bundle:folder//file.xml", "bundle:./file.xml"})
        {
            invalid=catalog();invalid.appendChild(preset(1,location,"Invalid"),nullptr);reject(invalid,"Invalid location accepted");
        }
        invalid=catalog();auto row=preset(1,"bundle:Invalid.xml","Invalid");row.setProperty("label",42,nullptr);invalid.appendChild(row,nullptr);reject(invalid,"Nonstring label accepted");
        invalid=catalog();row=preset(1,"bundle:Invalid.xml","Invalid");row.removeProperty("key",nullptr);invalid.appendChild(row,nullptr);reject(invalid,"Missing key accepted");
        invalid=catalog();invalid.appendChild(preset(1,"bundle:A.xml","A"),nullptr);invalid.appendChild(preset(1,"bundle:B.xml","B"),nullptr);reject(invalid,"Duplicate metadata keys accepted");
        invalid=catalog();invalid.appendChild(preset(1,"bundle:A.xml","A"),nullptr);invalid.appendChild(preset(2,"bundle:A.xml","B"),nullptr);reject(invalid,"Duplicate metadata locations accepted");
        invalid=catalog();invalid.appendChild(preset(1,"bundle:Factory/Alpha.xml","A"),nullptr);invalid.appendChild(preset(2,relocatedAlpha.getFullPathName(),"B"),nullptr);reject(invalid,"Duplicate resolved paths accepted");
        require (moved.reconcile({relocatedAlpha,relocatedAlpha}).failed() && moved.toTree().isEquivalentTo(originalTree), "Duplicate input paths changed catalog");
        require (moved.reconcile({factoryB}).failed() && moved.toTree().isEquivalentTo(originalTree), "Directory accepted as discovered preset");
        require (moved.configure(relocatedAlpha).failed() && moved.toTree().isEquivalentTo(originalTree), "File accepted as factory root");

        auto collision = catalog();
        collision.appendChild(preset(keyFor(relocatedBeta),"bundle:Factory/Alpha.xml","Alpha"),nullptr);
        PresetLibrary collisionLibrary;
        ok(collisionLibrary.configure(factoryB,collision),"Configure induced future key collision");
        const auto beforeCollision=collisionLibrary.toTree();output=777;
        require(collisionLibrary.addFile(relocatedBeta,output).failed()&&output==777
            &&collisionLibrary.toTree().isEquivalentTo(beforeCollision),"Hash collision on add silently reassigned a key");
        require(collisionLibrary.reconcile({relocatedBeta}).failed()&&collisionLibrary.toTree().isEquivalentTo(beforeCollision),"Hash collision on reconcile mutated catalog");

        const auto windowsKey=reloaded::midi::storage::originalPresetPathKeyUtf8("C:\\Factory\\Alpha.xml");
        require(windowsKey!=alphaKey&&!moved.find(windowsKey),"Windows key was remapped by a similar name");
        auto unavailable=catalog();unavailable.appendChild(preset(windowsKey,"bundle:Missing/Alpha.xml","Alpha"),nullptr);
        PresetLibrary noSimilarity;
        ok(noSimilarity.configure(factoryB,unavailable),"Configure explicit unresolved saved identity");
        ok(noSimilarity.reconcile({relocatedAlpha}),"Reconcile same label at a different location");
        require(noSimilarity.entries().size()==2&&!noSimilarity.find(windowsKey)->available
            &&noSimilarity.keyForFile(relocatedAlpha)==keyFor(relocatedAlpha),"Similar label reused unresolved imported identity");

        juce::DynamicObject::Ptr report=new juce::DynamicObject();
        report->setProperty("passed",true);report->setProperty("checks",int(checks));
        report->setProperty("fixture_directory",directory.getFullPathName());
        report->setProperty("original_windows_app_executed",false);
        report->setProperty("preset_stepping_policy","Explicit native Mac clamp policy, not a Windows equivalence claim");
        const auto json=juce::JSON::toString(juce::var(report.get()),true);
        if(argc>2)require(juce::File(juce::String::fromUTF8(argv[2])).replaceWithText(json+"\n"),"Write private test result");
        std::cout<<json<<'\n';
    }
    catch(const std::exception& error)
    {
        std::cerr<<"FAILED after "<<checks<<" checks: "<<error.what()<<"; fixtures: "<<directory.getFullPathName()<<'\n';
        return 1;
    }
}
