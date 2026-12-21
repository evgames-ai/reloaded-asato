#include "NativeMidiController.h"
#include "SessionState.h"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace reloaded;
using namespace reloaded::app;
int main(int argc,char** argv){try{
    if(argc<3)throw std::runtime_error("Expected repository and evidence directory");
    unsigned checks=0;const auto require=[&](bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);};
    const auto ok=[&](const juce::Result& r,const char* s){++checks;if(r.failed())throw std::runtime_error(std::string(s)+": "+r.getErrorMessage().toStdString());};
    const auto treeBytes=[](const juce::ValueTree& tree){juce::MemoryOutputStream bytes;tree.writeToStream(bytes);return bytes.getMemoryBlock();};
    const juce::File root(juce::String::fromUTF8(argv[1])),evidence(juce::String::fromUTF8(argv[2]));
    ok(evidence.createDirectory(),"evidence directory");
    const auto fixtures=evidence.getChildFile("files-"+juce::Uuid().toString());ok(fixtures.createDirectory(),"private fixtures");
    contracts::ParameterCatalog catalog;ok(catalog.load(root.getChildFile("models")),"catalog");
    contracts::PresetDocument doc;ok(doc.load(root.getChildFile("presets/Default.xml")),"source preset");
    ok(doc.setValue("/parameters:inputGain",-12.),"alpha value");const auto alpha=fixtures.getChildFile("Alpha.xml");ok(doc.save(alpha),"alpha fixture");
    ok(doc.setValue("/parameters:inputGain",12.),"beta value");const auto beta=fixtures.getChildFile("Bank/Beta.xml");
    ok(beta.getParentDirectory().createDirectory(),"nested preset directory");ok(doc.save(beta),"beta fixture");
    ok(doc.load(alpha),"restore alpha");const auto initial=doc.toBytes();
    using Route=NativeMidiController::Route;
    auto route=[](juce::String type,juce::String target,int number=74,int second=75,juce::var value={}){Route r;r.type=type;r.target=target;r.data1=number;r.data2=second;r.value=value;return r;};
    NativeMidiController control(catalog,doc);ok(control.initialize(fixtures,{alpha,beta}),"initialize");control.loadedFile(alpha);
    auto add=[&](const Route& row){std::uint32_t id=0;ok(control.map().nextUnusedRoutingID(1,id),"new id");ok(control.map().appendRoute(id,row),"append route");control.rebuild();return control.map().numRoutes()-1;};
    auto send=[&](std::initializer_list<std::uint8_t> bytes,double ms=1000.){return control.process(bytes.begin(),bytes.size(),ms);};
    const auto alphaKeyForFile=control.presets().keyForFile(alpha),betaKeyForFile=control.presets().keyForFile(beta);
    require(alphaKeyForFile.has_value()&&betaKeyForFile.has_value(),"native preset catalog keys missing");
    const auto alphaKey=*alphaKeyForFile,betaKey=*betaKeyForFile;
    require(!control.isReadOnly()&&control.presets().find(betaKey)->location=="bundle:Bank/Beta.xml",
        "native preset catalog must use portable nested paths");
#if JUCE_WINDOWS
    const auto catalogState=control.presets().toTree();
    for (const auto* location : {R"(bundle:Bank\..\Beta.xml)", "bundle:Bank/.. /Beta.xml",
                                  "bundle:C:/Beta.xml", "C:Beta.xml", "/Beta.xml"})
    {
        auto invalid=catalogState.createCopy();
        invalid.getChild(1).setProperty("location",location,nullptr);
        midiHost::PresetLibrary library;
        require(library.configure(fixtures,invalid).failed(),"nonportable or incomplete Windows path accepted");
    }
    const auto external=fixtures.getSiblingFile(fixtures.getFileName()+"-external.xml");
    ok(doc.save(external),"external native path fixture");
    midiHost::PresetLibrary externalLibrary;
    ok(externalLibrary.configure(fixtures),"external native path catalog");
    ok(externalLibrary.reconcile({external}),"register external native path");
    ok(externalLibrary.configure(fixtures,externalLibrary.toTree()),"restore full Windows external path");
    require(externalLibrary.keyForFile(external).has_value(),"external native path key missing after restore");
#endif
    add(route("cc_absolute","inputGain"));auto event=send({0xb0,74,127});
    require(event.dispatch.handled&&event.parametersChanged==1&&event.editedAfterLastPreset,"parameter event and dirty");
    require(doc.getValue("/parameters:inputGain").toString().getDoubleValue()==24.,"parameter physical mapping");
    const auto beforeNoop=doc.toBytes();event=send({0xb0,74,127});require(event.parametersChanged==0&&doc.toBytes()==beforeNoop,"clamped no-op rewrote preset");
    add(route("cc_relative","inputGain",76));event=send({0xb0,76,64});require(event.dispatch.handled&&event.parametersChanged==0&&doc.toBytes()==beforeNoop,"relative center changed state");
    add(route("note_gate","gateActive",60));send({0x90,60,100});send({0x90,60,0});require(doc.getValue("/parameters:gateActive").toString()=="false","zero velocity release");
    send({0x90,60,100});send({0x80,60,64});require(doc.getValue("/parameters:gateActive").toString()=="false","raw note off release");
    add(route("cc_toggle","ampCabLinked",77));ok(doc.setValue("ampCabLinkedState",false),"linked bool");send({0xb0,77,1});require(doc.getValue("ampCabLinkedState").toString()=="true","bool alias was inverted");
    add(route("pc_value","ampType",9,0,2));send({0xc0,9});require(doc.getValue("selectedAmp").toString()=="2","PC value/enum alias");
    const auto rowsBeforePreset=control.map().toBytes();add(route("cc_preset",NativeMidiController::keyText(betaKey),78));const auto mapWithPreset=control.map().toBytes();
    event=send({0xb0,78,1});require(event.presetsChanged==1&&!event.editedAfterLastPreset,"known preset load");
    require(doc.getValue("/parameters:inputGain").toString().getDoubleValue()==12.&&control.map().toBytes()==mapWithPreset,"preset load discarded session map");
    add(route("cc_preset_inc",{},79,0,-1));event=send({0xb0,79,1});require(event.presetsChanged==1&&doc.toBytes()==initial,"previous preset");
    event=send({0xb0,79,1});require(event.presetsChanged==0&&doc.toBytes()==initial,"navigation clamp reloaded current preset");
    add(route("pc_preset_inc",{},8,0,1));event=send({0xc0,8});require(event.presetsChanged==1&&doc.getValue("/parameters:inputGain").toString().getDoubleValue()==12.,"next preset");
    // Reverse route order is collected before any preset callback. Both effects
    // occur in that order and the dirty result reflects edits after the load.
    add(route("cc_value","inputGain",80,0,-7.));add(route("cc_preset",NativeMidiController::keyText(alphaKey),80));
    event=send({0xb0,80,1});require(event.presetsChanged==1&&event.parametersChanged==1&&event.editedAfterLastPreset,"preset then parameter dirty order");
    require(doc.getValue("/parameters:inputGain").toString().getDoubleValue()==-7.,"batch lost parameter after load");
    add(route("cc_preset",NativeMidiController::keyText(betaKey),81));add(route("cc_value","inputGain",81,0,-3.));
    event=send({0xb0,81,1});require(event.presetsChanged==1&&event.parametersChanged==1&&!event.editedAfterLastPreset,"parameter then preset dirty order");
    require(doc.getValue("/parameters:inputGain").toString().getDoubleValue()==12.,"batch order changed");
    add(route("cc_action","tapTempo",82));add(route("cc_action","delayTapTempo",83));
    require(send({0xb0,82,1},5000).tapsChanged==0,"first global tap published");
    event=send({0xb0,82,1},5500);require(event.tapsChanged==1&&doc.getValue("/parameters:tapTempoBpm").toString().getDoubleValue()==120.,"global MIDI tap");
    require(send({0xb0,83,1},6000).tapsChanged==0,"tap histories shared");
    event=send({0xb0,83,1},6400);require(event.tapsChanged==1&&doc.getValue("/parameters/fxParameters/delay:delayTempo").toString().getDoubleValue()==150.,"delay MIDI tap");
    const auto atTaps=doc.toBytes();require(send({0xb0,82,0},6500).tapsChanged==0&&doc.toBytes()==atTaps,"low CC tap fired");
    require(control.validateForm(route("cc_toggle","inputGain")).failed(),"numeric toggle accepted");
    require(control.validateForm(route("cc_action","presetIncrement")).failed(),"unproven navigation action exposed");
    juce::var value;ok(control.parseEditorValue(route("cc_value","inputGain"),"-6,5",value),"Portuguese comma");require(value.toString()=="-6.5","comma parse");
    ok(control.parseEditorValue(route("note_value","gateActive"),juce::String::fromUTF8("não"),value),"Portuguese false");require(value.toString()=="false","false parse");
    const auto unchangedMap=control.map().toBytes();const auto unchangedDoc=doc.toBytes();
    send({0xb0,74,0},std::numeric_limits<double>::infinity());send({0xb0,74,0},-1);send({0xb0,74,0},double(INT64_MAX)/48.);
    require(control.map().toBytes()==unchangedMap&&doc.toBytes()==unchangedDoc,"invalid clock changed state");
    // An imported Windows key must stay foreign even if it happens to equal a
    // key already present in the native catalog.
    midi::storage::MidiMapDocument foreign;ok(foreign.copyFromTree(juce::ValueTree("midiMap")),"foreign map");ok(foreign.appendRoute(91,route("pc_preset",NativeMidiController::keyText(alphaKey),2)),"foreign route");
    const auto foreignBytes=foreign.toBytes();ok(control.importMappings(foreignBytes.getData(),foreignBytes.getSize()),"foreign import");
    require(control.isUnresolvedPreset(control.map().routeAt(0)),"foreign collision resolved by number");
    const auto beforeForeign=doc.toBytes();event=send({0xc0,2});require(event.presetsChanged==0&&event.error.isNotEmpty()&&doc.toBytes()==beforeForeign,"foreign key loaded native preset");
    const auto package=control.exportMappings();NativeMidiController restored(catalog,doc);ok(restored.initialize(fixtures,{alpha,beta}),"restore init");ok(restored.importMappings(package.getData(),package.getSize()),"own package import");
    require(restored.isUnresolvedPreset(restored.map().routeAt(0))&&restored.map().toBytes()==control.map().toBytes(),"unresolved flag or map lost on export");
    restored.routeSaved(0,false);require(restored.isUnresolvedPreset(restored.map().routeAt(0)),"unrelated edit rebound foreign preset");
    restored.routeSaved(0,true);require(!restored.isUnresolvedPreset(restored.map().routeAt(0)),"explicit reassignment failed");
    std::array<std::uint8_t,2> pc{{0xc0,2}};event=restored.process(pc.data(),pc.size(),8000);require(event.presetsChanged==1&&doc.toBytes()==initial,"reassigned preset failed");
    const auto state=restored.stateForSave();NativeMidiController reopened(catalog,doc);ok(reopened.initialize(fixtures,{alpha,beta},state),"saved MIDI session restore");
    require(reopened.stateForSave().isEquivalentTo(state),"MIDI session roundtrip changed");
    auto typed=state.createCopy();typed.setProperty("unknownInt",juce::int64(INT64_MAX),nullptr);typed.setProperty("unknownDouble",.123456789012345,nullptr);
    typed.setProperty("unknownBool",true,nullptr);const unsigned char payload[]{0,255,128,0,25};typed.setProperty("unknownBinary",juce::var(payload,sizeof payload),nullptr);
    const auto session=updatedSession({},doc.toBytes(),juce::ValueTree("midiBindings"),nullptr,typed);
    const auto xmlRestored=juce::ValueTree::fromXml(*session.createXml());
    require(midiStateFromSession(xmlRestored).isEquivalentTo(typed),"XML session erased original MIDI variant kinds");
    juce::ValueTree legacyDirect("reloadedStandaloneSession");legacyDirect.appendChild(typed.createCopy(),nullptr);
    require(midiStateFromSession(legacyDirect).isEquivalentTo(typed),"direct-tree MIDI session migration");
    auto corrupt=xmlRestored.createCopy();corrupt.getChildWithName("midiState").setProperty("valueTreeData","invalid",nullptr);
    const auto opaque=midiStateFromSession(corrupt);NativeMidiController corruptController(catalog,doc);
    require(corruptController.initialize(fixtures,{alpha,beta},opaque).failed()&&corruptController.isReadOnly(),"corrupt MIDI envelope accepted");
    const auto reSaved=updatedSession(corrupt,doc.toBytes(),juce::ValueTree("midiBindings"),nullptr,corruptController.stateForSave());
    require(reSaved.getChildWithName("midiState").isEquivalentTo(corrupt.getChildWithName("midiState")),"corrupt MIDI envelope was overwritten");
    juce::ValueTree emptyPackage("reloadedMidiMappings");emptyPackage.setProperty("version",1,nullptr);juce::MemoryOutputStream bad;emptyPackage.writeToStream(bad);
    const auto beforeBad=reopened.stateForSave();require(reopened.importMappings(bad.getData(),bad.getDataSize()).failed()&&reopened.stateForSave().isEquivalentTo(beforeBad),"malformed own package cleared mappings");
    auto future=state.createCopy();future.setProperty("version",2,nullptr);NativeMidiController futureController(catalog,doc);
    require(futureController.initialize(fixtures,{alpha,beta},future).failed()&&futureController.stateForSave().isEquivalentTo(future),"unknown MIDI session overwritten");
    const std::vector<juce::var> acceptedVersions {
        1,juce::int64(1),1.0,"1","1.0","1.000","01","+1"," +001.000 "
    };
    const std::vector<juce::var> rejectedVersions {
        "1future",1.9,"1.9","1.0future","1.0000000000000000000000000000000000001",
        juce::int64(0x100000001LL),"4294967297","18446744073709551617",
        0,2,-1,0.999999,"","1.","1e0","true",true,false,juce::var{},
        std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN()
    };
    const auto versionDoc=doc.toBytes();
    for(const auto& version:acceptedVersions){
        auto candidate=typed.createCopy();candidate.setProperty("version",version,nullptr);
        const auto originalCandidate=candidate.createCopy();NativeMidiController valid(catalog,doc);
        ok(valid.initialize(fixtures,{alpha,beta},candidate),"exact MIDI state version1");
        auto canonical=candidate.createCopy();canonical.setProperty("version",1,nullptr);
        require(!valid.isReadOnly()&&valid.stateForSave().isEquivalentTo(canonical)
            &&candidate.isEquivalentTo(originalCandidate)&&doc.toBytes()==versionDoc,"Exact MIDI version changed state/document");
        juce::ValueTree packet("reloadedMidiMappings");packet.setProperty("version",version,nullptr);
        packet.appendChild(typed.createCopy(),nullptr);juce::MemoryOutputStream encoded;packet.writeToStream(encoded);
        ok(valid.beginLearning(route("cc_action","tapTempo")),"arm learning before valid import");
        ok(valid.importMappings(encoded.getData(),encoded.getDataSize()),"exact MIDI package version1");
        require(!valid.isLearning()&&doc.toBytes()==versionDoc,"Valid MIDI package changed preset or did not stop learning");
    }
    for(const auto& version:rejectedVersions){
        auto candidate=typed.createCopy();candidate.setProperty("version",version,nullptr);
        NativeMidiController unsupported(catalog,doc);
        require(unsupported.initialize(fixtures,{alpha,beta},candidate).failed()&&unsupported.isReadOnly()
            &&treeBytes(unsupported.stateForSave())==treeBytes(candidate)&&doc.toBytes()==versionDoc,
            "Fractional/malformed MIDI state version was truncated to1");
        ok(reopened.beginLearning(route("cc_action","tapTempo")),"arm learning before rejected import");
        const auto beforeImport=reopened.stateForSave();const auto beforeExport=reopened.exportMappings();
        juce::ValueTree packet("reloadedMidiMappings");packet.setProperty("version",version,nullptr);
        packet.appendChild(typed.createCopy(),nullptr);juce::MemoryOutputStream encoded;packet.writeToStream(encoded);
        require(reopened.importMappings(encoded.getData(),encoded.getDataSize()).failed()
            &&reopened.stateForSave().isEquivalentTo(beforeImport)&&reopened.exportMappings()==beforeExport
            &&doc.toBytes()==versionDoc,"Unsupported package version mutated valid state");
        require(reopened.isLearning(),"Unsupported package version canceled active learning");
        packet.setProperty("version",1,nullptr);packet.removeAllChildren(nullptr);packet.appendChild(candidate.createCopy(),nullptr);
        juce::MemoryOutputStream badStateBytes;packet.writeToStream(badStateBytes);
        require(reopened.importMappings(badStateBytes.getData(),badStateBytes.getDataSize()).failed()
            &&reopened.stateForSave().isEquivalentTo(beforeImport)&&reopened.exportMappings()==beforeExport
            &&doc.toBytes()==versionDoc,"Unsupported nested state version mutated valid state");
        require(reopened.isLearning(),"Unsupported nested state version canceled active learning");
        reopened.cancelLearning();
    }
    // A surviving storageVersion marks an envelope, never a legacy state,
    // even when its outer fields deliberately also form a valid MIDI state.
    // Keep each import target independent so an accepted bad packet cannot
    // contaminate the next rejection witness.
    juce::MemoryOutputStream innerStateBytes;typed.writeToStream(innerStateBytes);
    unsigned opaqueEnvelopeFailures=0;
    const auto expectEnvelope=[&](bool valid,const char* text,int kind){
        ++checks;if(!valid){++opaqueEnvelopeFailures;std::cerr<<"Opaque envelope "<<kind<<": "<<text<<'\n';}
    };
    for(int kind=0;kind<3;++kind){
        auto envelope=typed.createCopy();
        envelope.setProperty("storageVersion",kind==0?juce::var(1.9):juce::var(1),nullptr);
        envelope.setProperty("valueTreeData",kind==1?juce::String("invalid"):innerStateBytes.getMemoryBlock().toBase64Encoding(),nullptr);
        envelope.setProperty("envelopeMarker","preserve",nullptr);
        const auto originalEnvelope=treeBytes(envelope);
        const auto outer=updatedSession({},doc.toBytes(),juce::ValueTree("midiBindings"),nullptr,envelope);
        const auto decoded=midiStateFromSession(outer);
        expectEnvelope(treeBytes(decoded)==(kind==2?treeBytes(typed):originalEnvelope),"Session envelope boundary differs",kind);
        NativeMidiController opaqueController(catalog,doc);
        expectEnvelope(opaqueController.initialize(fixtures,{alpha,beta},envelope).failed()
            &&opaqueController.isReadOnly()&&treeBytes(opaqueController.stateForSave())==originalEnvelope
            &&doc.toBytes()==versionDoc,"initialize accepted an enveloped state",kind);
        NativeMidiController packetTarget(catalog,doc);ok(packetTarget.initialize(fixtures,{alpha,beta},typed),"packet target baseline");
        ok(packetTarget.beginLearning(route("cc_action","tapTempo")),"packet target learning");
        const auto packetBefore=treeBytes(packetTarget.stateForSave()),packetExport=packetTarget.exportMappings();
        juce::ValueTree packet("reloadedMidiMappings");packet.setProperty("version",1,nullptr);packet.appendChild(envelope.createCopy(),nullptr);
        juce::MemoryOutputStream packetBytes;packet.writeToStream(packetBytes);
        const auto packetResult=packetTarget.importMappings(packetBytes.getData(),packetBytes.getDataSize());
        expectEnvelope(packetResult.failed(),"package accepted an enveloped state",kind);
        expectEnvelope(treeBytes(packetTarget.stateForSave())==packetBefore&&packetTarget.exportMappings()==packetExport
            &&doc.toBytes()==versionDoc,"package changed valid state",kind);
        expectEnvelope(packetTarget.isLearning(),"package canceled active learning",kind);
        NativeMidiController rawTarget(catalog,doc);ok(rawTarget.initialize(fixtures,{alpha,beta},typed),"raw target baseline");
        ok(rawTarget.beginLearning(route("cc_action","tapTempo")),"raw target learning");
        const auto rawBefore=treeBytes(rawTarget.stateForSave()),rawExport=rawTarget.exportMappings();
        expectEnvelope(rawTarget.importMappings(originalEnvelope.getData(),originalEnvelope.getSize()).failed()
            &&treeBytes(rawTarget.stateForSave())==rawBefore&&rawTarget.exportMappings()==rawExport
            &&rawTarget.isLearning()&&doc.toBytes()==versionDoc,"raw fallback accepted/mutated an envelope",kind);
    }
    // A same-named unknown property on a supported legacy map is not an
    // envelope. Preserve that established opaque-property import policy.
    auto legacyMap=typed.getChildWithName("midiMap").createCopy();
    legacyMap.setProperty("storageVersion","unrelated legacy field",nullptr);
    juce::MemoryOutputStream legacyMapBytes;legacyMap.writeToStream(legacyMapBytes);
    NativeMidiController legacyTarget(catalog,doc);ok(legacyTarget.initialize(fixtures,{alpha,beta},typed),"legacy map target");
    ok(legacyTarget.beginLearning(route("cc_action","tapTempo")),"legacy map learning");
    ok(legacyTarget.importMappings(legacyMapBytes.getData(),legacyMapBytes.getDataSize()),"legacy opaque-property import");
    require(legacyTarget.map().mapTree().getProperty("storageVersion")=="unrelated legacy field"
        &&!legacyTarget.isLearning()&&doc.toBytes()==versionDoc,"Legacy opaque property policy changed");
    if(opaqueEnvelopeFailures!=0)throw std::runtime_error("Opaque MIDI envelope contract failed");
    // Actual active learn integration, including consumed final event, recovered
    // target replacement, raw note release, and reuse of a learned mapping.
    NativeMidiController learned(catalog,doc);ok(learned.initialize(fixtures,{alpha,beta}),"learn init");
    ok(learned.beginLearning(route("cc_absolute","inputGain")),"arm continuous");
    for(int i=0;i<3;++i){const std::array<std::uint8_t,3>b{{0xb2,21,std::uint8_t(10+i)}};event=learned.process(b.data(),b.size(),9000+i*100);require(!event.learned&&learned.isLearning(),"continuous learn completed early");}
    const std::array<std::uint8_t,3> ccLearn{{0xb2,21,100}};const auto beforeLearn=doc.toBytes();event=learned.process(ccLearn.data(),ccLearn.size(),9300);
    require(event.learned&&!learned.isLearning()&&event.parametersChanged==0&&doc.toBytes()==beforeLearn,"learn final event not consumed");
    auto learnedRow=learned.map().routeAt(0);require(learnedRow.type=="cc_absolute"&&learnedRow.midiChannel==2&&learnedRow.data1==21&&learnedRow.data2==127,"learned continuous model legalizer");
    event=learned.process(ccLearn.data(),ccLearn.size(),9400);require(event.parametersChanged==1,"learned continuous cannot dispatch");
    ok(learned.beginLearning(route("note_gate","gateActive")),"arm gate");
    const std::array<std::uint8_t,3> on{{0x90,61,100}},off{{0x90,61,0}};
    require(!learned.process(on.data(),on.size(),10000).learned,"gate completed before release");
    event=learned.process(off.data(),off.size(),10100);require(event.learned&&learned.map().routeAt(event.learnedIndex).type=="note_gate","raw zero release learn");
    learned.process(on.data(),on.size(),10200);require(doc.getValue("/parameters:gateActive").toString()=="true","learned gate on");
    learned.process(off.data(),off.size(),10300);require(doc.getValue("/parameters:gateActive").toString()=="false","learned gate off");
    ok(learned.beginLearning(route("pc_value","ampType",0,0,1)),"arm PC constant");
    const std::array<std::uint8_t,2> program{{0xc4,12}};learned.process(program.data(),program.size(),11000);event=learned.process(program.data(),program.size(),11100);
    require(event.learned&&learned.map().routeAt(event.learnedIndex).type=="pc_value","learned PC constant");
    learned.process(program.data(),program.size(),11200);require(doc.getValue("selectedAmp").toString()=="1","learned constant physical value");
    ok(learned.beginLearning(route("cc_action","tapTempo")),"arm action");learned.cancelLearning();require(!learned.isLearning(),"cancel learn");
    NativeMidiController limited(catalog,doc);ok(limited.initialize(fixtures,{alpha,beta}),"limit init");
    for(std::uint32_t i=0;i<100;++i)ok(limited.map().appendRoute(i+1,route("cc_absolute","inputGain",int(i))),"fill limit");limited.rebuild();
    ok(limited.beginLearning(route("cc_action","tapTempo")),"learn at cap");
    const std::array<std::uint8_t,3> actionOn{{0xb7,110,127}},actionOff{{0xb7,110,0}};
    limited.process(actionOn.data(),actionOn.size(),12000);event=limited.process(actionOff.data(),actionOff.size(),12100);
    require(!event.learned&&!limited.isLearning()&&event.error.isNotEmpty()&&limited.map().numRoutes()==100,"learn cap did not consume/stop atomically");
    ok(limited.beginLearning(route("cc_absolute","inputGain")),"replace at cap");
    for(int i=0;i<4;++i){const std::array<std::uint8_t,3>b{{0xb7,111,std::uint8_t(10+i)}};event=limited.process(b.data(),b.size(),13000+i*100);}
    require(event.learned&&limited.map().numRoutes()==1&&limited.map().routeAt(0).data1==111,"removals were not applied before cap/append");
    require(futureController.isReadOnly()&&futureController.beginLearning(route("cc_action","tapTempo")).failed(),"unsupported state allowed learn");
    ok(doc.load(alpha),"navigation regression alpha");
    NativeMidiController navigation(catalog,doc);ok(navigation.initialize(fixtures,{alpha,beta},{},{},alpha),"explicit alpha initialization");
    ok(navigation.map().appendRoute(1,route("cc_preset_inc",{},90,0,1)),"navigation mapping");navigation.rebuild();
    ok(doc.load(beta),"navigation regression beta");navigation.loadedFile(beta);
    const auto betaState=navigation.stateForSave();const auto betaPackage=navigation.exportMappings();
    ok(doc.load(alpha),"navigation restore audio alpha");navigation.loadedFile(alpha);const auto alphaBytes=doc.toBytes();
    ok(navigation.importMappings(betaPackage.getData(),betaPackage.getSize()),"import beta map onto alpha audio");
    require(doc.toBytes()==alphaBytes&&navigation.stateForSave().getProperty("currentPresetKey").toString()==NativeMidiController::keyText(alphaKey),"mapping import changed current preset identity");
    const std::array<std::uint8_t,3> nextPreset{{0xb0,90,1}};
    require(navigation.process(nextPreset.data(),nextPreset.size(),15000).presetsChanged==1
        &&doc.getValue("/parameters:inputGain").toString().getDoubleValue()==12.,"next navigation used imported preset instead of audible preset");
    ok(doc.load(alpha),"explicit preset regression alpha");NativeMidiController explicitLaunch(catalog,doc);
    ok(explicitLaunch.initialize(fixtures,{alpha,beta},betaState,{},alpha),"explicit preset overrides old session key");
    require(explicitLaunch.stateForSave().getProperty("currentPresetKey").toString()==NativeMidiController::keyText(alphaKey),"old MIDI session overrode explicit preset");
    auto* report=new juce::DynamicObject();report->setProperty("passed",true);report->setProperty("checks",int(checks));report->setProperty("devices_opened",false);
    report->setProperty("scope","Native MIDI dispatcher, learn, mapping, presets, session and tap behavior with synthetic messages.");
    const auto json=juce::JSON::toString(juce::var(report),true);require(evidence.getChildFile("report.json").replaceWithText(json+"\n"),"write report");std::cout<<json<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"Native MIDI controller: "<<e.what()<<'\n';return 1;}}
