#include "MidiHostEngine.h"
#include "SessionState.h"
#include <iostream>
#include <stdexcept>

using namespace reloaded;
using namespace reloaded::app;
int main(int argc,char** argv){try{
    if(argc<3)throw std::runtime_error("Expected project root and report");
    const juce::File root(juce::String::fromUTF8(argv[1]));unsigned checks=0;
    const auto require=[&](bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);};
    contracts::ParameterCatalog catalog;require(catalog.load(root.getChildFile(".work/windows-analysis/standalone-xml")).wasOk(),"catalog");
    contracts::PresetDocument document;const auto file=root.getChildFile(".work/windows-installer/full-carved/commonappdata/Neural DSP/Archetype Mateus Asato/Default.xml");
    require(document.load(file).wasOk(),"preset");const auto originalBytes=document.toBytes();
    MidiHostEngine engine;engine.configure(catalog);require(engine.parameterTargets().size()==136,"136 MIDI targets");
    midi::storage::MidiMapDocument map;require(map.copyFromTree(juce::ValueTree("midiMap")).wasOk(),"empty map");
    auto add=[&](std::uint32_t id,juce::String type,juce::String target,int data1=74,int data2=75,juce::var value=juce::var{}){
        midi::storage::MidiRoute route;route.type=type;route.target=target;route.data1=data1;route.data2=data2;route.value=value;
        require(map.appendRoute(id,route).wasOk(),"append");engine.rebuild(map);
    };
    auto dispatch=[&](std::initializer_list<std::uint8_t> bytes){return engine.dispatch(bytes.begin(),bytes.size());};
    auto apply=[&](const MidiHostEngine::Batch& batch){for(const auto& entry:batch.commands)require(engine.applyParameter(entry.command,document).wasOk(),"apply parameter");};
    add(1,"cc_absolute","inputGain");
    auto batch=dispatch({0xb0,74,127});require(batch.result.handled&&batch.commands.size()==1,"absolute delivery");apply(batch);
    require(document.getValue("/parameters:inputGain").toString().getFloatValue()==24.f,"absolute max");
    require(dispatch({0xb1,74,0}).commands.empty(),"channel isolation");
    batch=dispatch({0xb0,74,0});apply(batch);require(document.getValue("/parameters:inputGain").toString().getFloatValue()==-24.f,"absolute min");
    add(2,"cc_relative","inputGain",76);
    batch=dispatch({0xb0,76,65});require(batch.commands[0].command.increment==1,"relative center64");apply(batch);
    float expected=0.f;const auto* input=engine.targetForID("inputGain");
    require(input&&midi::parameters::applyIncrement(input->mapping,-24.f,1,expected),"independent increment");
    require(document.getValue(input->path).toString().getFloatValue()==expected,"mapped physical increment");
    add(3,"cc_toggle","ampCabLinked",77);
    document.setValue("ampCabLinkedState",false);apply(dispatch({0xb0,77,1}));
    require(document.getValue("ampCabLinkedState").toString()=="true","logical bool mapping must not invert DSP bypass/link");
    const auto toggleLow=dispatch({0xb0,77,0});require(toggleLow.result.handled&&toggleLow.commands.empty(),"handled without command");
    add(4,"note_gate","gateActive",60);
    apply(dispatch({0x90,60,100}));require(document.getValue("/parameters:gateActive").toString()=="true","note gate on");
    apply(dispatch({0x90,60,0}));require(document.getValue("/parameters:gateActive").toString()=="false","raw note-on-zero releases gate");
    apply(dispatch({0x90,60,1}));apply(dispatch({0x80,60,64}));require(document.getValue("/parameters:gateActive").toString()=="false","note-off releases gate");
    add(5,"pc_value","ampType",9,0,2);apply(dispatch({0xc0,9}));require(document.getValue("selectedAmp").toString()=="2","two-byte PC and externalID alias");
    add(6,"cc_value","inputGain",80,0,-12.0);add(7,"cc_value","inputGain",80,0,9.0);
    batch=dispatch({0xb0,80,127});require(batch.commands.size()==2,"overlapping routes delivered");apply(batch);
    require(document.getValue("/parameters:inputGain").toString().getFloatValue()==-12.f,"reverse dispatch order");
    add(8,"cc_toggle","metronomePlayActive",81);
    require(document.getValue("/parameters/metronomeParameters:metronomePlayActive").isVoid(),"session-only bool initially absent");
    apply(dispatch({0xb0,81,1}));require(document.getValue("/parameters/metronomeParameters:metronomePlayActive").toString()=="true","typed stopped default used for absent metronome value");
    add(9,"cc_preset","-9223372036854775808",82);
    batch=dispatch({0xb0,82,1});require(batch.commands.size()==1&&batch.commands[0].command.target==0x8000000000000000ull&&!batch.commands[0].unresolvedPreset,"64bit signed preset key preserved");
    engine.rebuild(map,{9});batch=dispatch({0xb0,82,1});require(batch.result.handled&&batch.commands[0].unresolvedPreset&&batch.commands[0].command.target==0x8000000000000000ull,"foreign preset must remain unresolved even with numeric collision");
    require(map.routeAt(8).target=="-9223372036854775808","host tickets rewrote source preset target");
    add(10,"cc_action","tapTempo",83);
    batch=dispatch({0xb0,83,1});require(batch.commands.size()==1&&batch.commands[0].command.type==midi::CommandType::action&&batch.commands[0].command.target==5,"original action enum includes empty entry");
    require(engine.dispatch(std::array<std::uint8_t,3>{{0xb0,83,1}}.data(),3,true).commands.empty(),"learned message routed twice");
    // Loading another preset must not discard the separate Mac session map.
    const auto routesBefore=map.toBytes();require(document.load(file).wasOk(),"reload preset");
    require(map.toBytes()==routesBefore&&dispatch({0xb0,74,127}).commands.size()==1,"preset reload replaced global session routes");
    juce::ValueTree state("midiState");state.setProperty("version",1,nullptr);state.appendChild(map.mapTree(),nullptr);
    juce::ValueTree previous("reloadedStandaloneSession"),legacy("midiBindings"),unknown("futureSessionData");
    previous.setProperty("version",1,nullptr);previous.setProperty("audioDeviceXml","<device preserved='yes'/>",nullptr);previous.appendChild(unknown,nullptr);
    auto saved=updatedSession(previous,originalBytes,legacy,nullptr,state);auto savedAgain=updatedSession(saved,originalBytes,legacy,nullptr,state);
    require(saved.isEquivalentTo(savedAgain)&&midiStateFromSession(saved).getChildWithName("midiMap").isEquivalentTo(map.mapTree()),"native MIDI session duplicated or changed rows");
    require(saved.getChildWithName("futureSessionData").isValid()&&saved.getProperty("audioDeviceXml")==previous.getProperty("audioDeviceXml"),"MIDI persistence lost unknown/device state");
    midi::storage::MidiMapDocument restored;require(restored.copyFromTree(midiStateFromSession(saved).getChildWithName("midiMap")).wasOk(),"restore native routes");
    require(restored.toBytes()==map.toBytes(),"native session route bytes changed");
    juce::MemoryBlock decoded;require(decoded.fromBase64Encoding(saved.getProperty("presetData").toString())&&decoded==originalBytes,"MIDI session save changed user preset bytes");
    midi::storage::MidiMapDocument guiFixture;require(guiFixture.copyFromTree(juce::ValueTree("midiMap")).wasOk(),"GUI fixture map");
    midi::storage::MidiRoute guiFixtureRoute;guiFixtureRoute.target="inputGain";guiFixtureRoute.data1=74;
    require(guiFixture.appendRoute(1,guiFixtureRoute).wasOk(),"GUI fixture route");const auto guiFixtureBytes=guiFixture.toBytes();
    require(juce::File(juce::String::fromUTF8(argv[2])).getSiblingFile("midi-ui-import-fixture.midimap").replaceWithData(guiFixtureBytes.getData(),guiFixtureBytes.getSize()),"GUI fixture write");
    const bool guiSession=argc>=8;
    if(guiSession){
        const auto savedXml=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(argv[3])));
        require(savedXml!=nullptr,"GUI session XML");const auto gui=juce::ValueTree::fromXml(*savedXml);require(supportedSession(gui),"GUI session version");
        const auto guiState=midiStateFromSession(gui);require(guiState.hasType("midiState")&&guiState.getChildWithName("midiMap").isValid(),"GUI binary MIDI envelope");
        midi::storage::MidiMapDocument guiMap;require(guiMap.copyFromTree(guiState.getChildWithName("midiMap")).wasOk(),"GUI MIDI decode");
        require(guiMap.numRoutes()==1&&guiMap.routeAt(0).type=="cc_absolute"&&guiMap.routeAt(0).target=="inputGain"&&guiMap.routeAt(0).data1==74,"GUI control edits not persisted");
        juce::MemoryBlock packageBytes;require(juce::File(juce::String::fromUTF8(argv[4])).loadFileAsData(packageBytes),"GUI MIDI export read");
        require(contracts::ValueTreePreflight(packageBytes.getData(),packageBytes.getSize()).valid(),"GUI MIDI export binary format");
        const auto package=juce::ValueTree::readFromData(packageBytes.getData(),packageBytes.getSize());
        require(package.hasType("reloadedMidiMappings")&&package.getChildWithName("midiState").isEquivalentTo(guiState),"GUI export and saved MIDI differ");
        juce::MemoryBlock beforePreset,afterPreset;
        require(juce::File(juce::String::fromUTF8(argv[5])).loadFileAsData(beforePreset)&&juce::File(juce::String::fromUTF8(argv[6])).loadFileAsData(afterPreset),"GUI preset exports read");
        require(beforePreset==afterPreset,"GUI mapping edits changed user preset bytes");
        juce::MemoryBlock savedPreset;require(savedPreset.fromBase64Encoding(gui.getProperty("presetData").toString())&&savedPreset==beforePreset,"GUI MIDI save changed embedded user preset");
        const auto previousXml=juce::XmlDocument::parse(juce::File(juce::String::fromUTF8(argv[7])));require(previousXml!=nullptr,"GUI prior session read");
        const auto previous=juce::ValueTree::fromXml(*previousXml);
        require(gui.getProperty("audioDeviceXml")==previous.getProperty("audioDeviceXml")&&gui.getChildWithName("midiBindings").isEquivalentTo(previous.getChildWithName("midiBindings")),"GUI MIDI save lost devices or legacy mapping fields");
    }
    auto* result=new juce::DynamicObject();result->setProperty("passed",true);result->setProperty("checks",int(checks));result->setProperty("parameter_targets",136);
    result->setProperty("gui_saved_session_checked",guiSession);
    result->setProperty("routes",map.numRoutes());result->setProperty("scope","Native Mac model/session adapter with recovered MIDI dispatcher, numeric mappings and storage; no physical MIDI or Windows service execution");
    const auto json=juce::JSON::toString(juce::var(result),true);require(juce::File(juce::String::fromUTF8(argv[2])).replaceWithText(json),"report write");std::cout<<json<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"MIDI host: "<<error.what()<<'\n';return 1;}}
