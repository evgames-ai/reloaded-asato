#include "RecoveredMidiMap.hpp"
#include "CompileMidiRoute.hpp"
#include "RecoveredPresetKey.hpp"
#include "../../../contracts/RecoveredState.h"
#include <iostream>
#include <stdexcept>

using namespace reloaded::midi::storage;
namespace {
int checks=0;
void require(bool value,const juce::String& why){++checks;if(!value)throw std::runtime_error(why.toStdString());}
juce::MemoryBlock bytes(const juce::ValueTree& tree){juce::MemoryOutputStream out;tree.writeToStream(out);return out.getMemoryBlock();}
juce::ValueTree mapOf(juce::ValueTree root){return root.getChildWithName("appModel").getChildWithName("subModels").getChildWithName("midiMap");}
juce::ValueTree makeRoot(){
 juce::ValueTree root("asato-X"),app("appModel"),sub("subModels"),map("midiMap"),future("futureRoot");
 root.setProperty("name","Original preset name",nullptr);root.setProperty("version","0.5.0",nullptr);root.setProperty("isFavorite",false,nullptr);
 app.setProperty("selectedAmp","2",nullptr);sub.addChild(map,-1,nullptr);map.addChild(juce::ValueTree("subModels"),-1,nullptr);map.addChild(juce::ValueTree("listElements"),-1,nullptr);
 map.setProperty("futureMapProperty",juce::int64(4294967295ll),nullptr);app.addChild(sub,-1,nullptr);root.addChild(app,-1,nullptr);
 const unsigned char payload[]{0,255,42,0,128};future.setProperty("opaque",juce::var(payload,sizeof(payload)),nullptr);root.addChild(future,-1,nullptr);return root;
}
}
int main(int argc,char**argv){try{
 const auto project=argc>1?juce::File(juce::String::fromUTF8(argv[1])):juce::File(__FILE__).getParentDirectory().getParentDirectory().getParentDirectory().getParentDirectory().getParentDirectory();
 int supplied=0,byteExact=0,edited=0,variantCases=0,sentinelTypes=0;auto original=makeRoot();const auto originalBytes=bytes(original);MidiMapDocument doc;
 require(doc.copyFromTree(original).wasOk(),"copy whole preset");require(doc.toBytes()==originalBytes,"initial full bytes");
 require(midiTypes().size()==22&&midiActions().size()==5,"original22types/5nonemptyactions");
 auto schema=juce::XmlDocument::parse(project.getChildFile(".work/windows-analysis/standalone-xml/525f810-modelDefinition.xml"));require(schema!=nullptr,"original schemaXML");int xmlTypes=0;
 for(auto* property:schema->getChildByName("properties")->getChildIterator())if(property->getStringAttribute("id")=="type")for(auto* choice:property->getChildByName("enumValues")->getChildIterator()){
  require(xmlTypes<int(midiTypes().size())&&choice->getStringAttribute("value")==midiTypes()[std::size_t(xmlTypes)].id&&choice->getStringAttribute("name")==midiTypes()[std::size_t(xmlTypes)].label,"22 native type spellings/order/labels fromXML");++xmlTypes;}
 require(xmlTypes==22,"allXMLtypes inspected");
 std::vector<MidiParameterTarget> targets{{"inputGain","/parameters:inputGain",17,{reloaded::midi::parameters::ParameterKind::continuous,-24,24,0,1,0}},
  {"gateActive","/parameters:gateActive",19,{reloaded::midi::parameters::ParameterKind::boolean,0,1,0,1,0}},
  {"ampType","selectedAmp",21,{reloaded::midi::parameters::ParameterKind::enumeration,0,2,0,1,3}}};
 for(std::size_t i=0;i<midiTypes().size();++i){const auto& type=midiTypes()[i];MidiRoute row;row.type=type.id;row.midiChannel=int(i%16);row.data1=int(i+10);row.data2=127;
  row.target=type.targetKind==TargetKind::action?"delayTapTempo":type.targetKind==TargetKind::preset?"-1234567890123456":"inputGain";
  row.value=type.targetKind==TargetKind::presetStep?juce::var("-1"):juce::var("0");
  require(doc.appendRoute(i==21?UINT32_MAX:std::uint32_t(i),row).wasOk(),"append22:"+type.id);
  auto stored=doc.routeAt(int(i));require(stored.hasRoutingID&&stored.routingID==(i==21?UINT32_MAX:i),"uint32 identity");require(stored.recognizedDefinition&&stored.diagnostics.isEmpty(),"original row definition/ranges");
  require(stored.raw.getProperty("routingID").isString(),"new scalar storage uses strings");require(stored.raw.getProperty("_xml_").toString()=="midiRoutingModel.xml"&&stored.raw.getChildWithName("subModels").isValid(),"list model shape");
  const auto compiled=compileMidiRoute(stored,targets);require(compiled.compiled,"compile22:"+type.id+":"+compiled.diagnostic);require(unsigned(compiled.routing.route.type)==i+1,"XML-to-native enum order");require(compiled.routing.id==stored.routingID&&compiled.routing.route.channel==i%16,"compilerID/channel");
  if(type.targetKind==TargetKind::parameter){require(compiled.routing.route.target==17&&compiled.routing.route.increment==0,"parameter local target");require(compiled.routing.route.value==((i==5||i==12||i==18)?.5f:0.f),"value-only normalization");}
  if(type.targetKind==TargetKind::preset){std::uint64_t key=0;require(parsePresetTarget(row.target,key)&&compiled.routing.route.target==key&&compiled.routing.route.value==1,"preset64 target");}
  if(type.targetKind==TargetKind::presetStep)require(compiled.routing.route.target==0&&compiled.routing.route.increment==-1&&compiled.routing.route.value==0,"preset step fields");
  if(type.targetKind==TargetKind::action)require(compiled.routing.route.target==6&&compiled.routing.route.data2==0&&compiled.routing.route.value==1,"empty enum shifts action IDs");
 }
 // Native learner candidate:255 means no second key for exactly15 observed
 // simple types. It is not a generic expansion of the MIDI key range.
 MidiMapDocument sentinel;require(sentinel.copyFromTree(juce::ValueTree("midiMap")).wasOk(),"sentinel fixture map");
 for(std::size_t i=0;i<midiTypes().size();++i){const auto& type=midiTypes()[i];const auto ordinal=int(i+1);bool compatible=false;
  for(int native:{1,3,5,6,7,8,10,12,13,14,15,17,19,20,21})compatible=compatible||ordinal==native;
  require(isValidMidiData2(type.id,255)==compatible,"source learner sentinel type mask");
  MidiRoute candidate;candidate.type=type.id;candidate.target=type.targetKind==TargetKind::action?"tapTempo":type.targetKind==TargetKind::preset?"-1234567890123456":"inputGain";candidate.data1=7;candidate.data2=255;candidate.value=type.targetKind==TargetKind::presetStep?juce::var("-1"):juce::var("0");
  const auto before=sentinel.toBytes();const auto result=sentinel.appendRoute(std::uint32_t(100+i),candidate);
  require(result.wasOk()==compatible,"commit learner candidate data2=255:"+type.id);
  if(compatible){++sentinelTypes;const auto decoded=sentinel.routeAt(sentinel.numRoutes()-1);require(decoded.data2==255&&decoded.diagnostics.isEmpty()&&decoded.raw.getProperty("data2").toString()=="255","sentinel persists exactly255");const auto projection=compileMidiRoute(decoded,targets);require(projection.compiled&&projection.routing.route.data2==255,"sentinel preserved in compiled byte");auto encodedSentinel=sentinel.toBytes();MidiMapDocument back;require(back.loadData(encodedSentinel.getData(),encodedSentinel.getSize()).wasOk()&&back.toBytes()==encodedSentinel&&back.routeAt(back.numRoutes()-1).data2==255,"sentinel full-tree byte roundtrip");}
  else require(sentinel.toBytes()==before,"incompatible255 rejected atomically");
  for(int other:{-1,128,254,256}){candidate.data2=other;const auto frozenSentinel=sentinel.toBytes();require(sentinel.appendRoute(1000+std::uint32_t(i),candidate).failed()&&sentinel.toBytes()==frozenSentinel,"not a broad byte-range relaxation");}
  candidate.data1=255;candidate.data2=0;require(sentinel.appendRoute(2000+std::uint32_t(i),candidate).failed(),"data1 remains7bit");
 }
 require(sentinelTypes==15&&sentinel.numRoutes()==15,"all15 qualified sentinel types");
 juce::NamedValueSet retain;retain.set("enabled",false);require(sentinel.patchRoute(100,retain).wasOk()&&sentinel.routeAt(0).data2==255,"unrelated edit retains sentinel");
 juce::NamedValueSet toRelative;toRelative.set("type","cc_relative");auto beforeType=sentinel.toBytes();require(sentinel.patchRoute(100,toRelative).failed()&&sentinel.toBytes()==beforeType,"relative type-only change cannot inherit255");toRelative.set("data2",0);require(sentinel.patchRoute(100,toRelative).wasOk()&&compileMidiRoute(sentinel.routeAt(0),targets).compiled,"relative joint type/data2 patch");
 juce::NamedValueSet toAction;toAction.set("type","cc_action");toAction.set("target","tapTempo");beforeType=sentinel.toBytes();require(sentinel.patchRoute(102,toAction).failed()&&sentinel.toBytes()==beforeType,"action type-only change cannot inherit255");toAction.set("data2",0);require(sentinel.patchRoute(102,toAction).wasOk()&&compileMidiRoute(sentinel.routeAt(1),targets).routing.route.data2==0,"action joint type/data2 patch");
 juce::NamedValueSet toPair;toPair.set("type","cc_dec_inc");toPair.set("data2",255);beforeType=sentinel.toBytes();require(sentinel.patchRoute(104,toPair).failed()&&sentinel.toBytes()==beforeType,"pair cannot keep sentinel as second key");toPair.set("data2",64);require(sentinel.patchRoute(104,toPair).wasOk()&&compileMidiRoute(sentinel.routeAt(2),targets).routing.route.data2==64,"pair requires real second key");
 auto legacy=sentinel.tree();auto legacyRows=legacy.getChildWithName("listElements");legacyRows.getChild(0).setProperty("data2","255",nullptr);legacyRows.getChild(0).setProperty("legacyUnknown","retained",nullptr);MidiMapDocument legacyDocument;require(legacyDocument.copyFromTree(legacy).wasOk()&&legacyDocument.toBytes()==bytes(legacy),"legacy incompatible255 retained byteexact");require(legacyDocument.routeAt(0).data2==255&&!legacyDocument.routeAt(0).diagnostics.isEmpty()&&!compileMidiRoute(legacyDocument.routeAt(0),targets).compiled,"legacy invalid combo visible but not compiled");juce::NamedValueSet legacyPatch;legacyPatch.set("target","gateActive");require(legacyDocument.patchRouteAt(0,legacyPatch).wasOk()&&legacyDocument.routeAt(0).data2==255&&legacyDocument.routeAt(0).raw.getProperty("legacyUnknown").toString()=="retained","unrelated legacy edit never normalizes255");
 require(bytes(original)==originalBytes,"editor never mutates input preset");
 auto withUnknown=doc.tree();auto row=mapOf(withUnknown).getChildWithName("listElements").getChild(5);row.setProperty("futureFlag",true,nullptr);row.setProperty("unknown64",juce::int64(-5000000000ll),nullptr);row.setProperty("value",juce::var(juce::Array<juce::var>{juce::var(42),juce::var("true"),juce::var(juce::Array<juce::var>{juce::var(2.5),juce::var(false)})}),nullptr);row.addChild(juce::ValueTree("futureRouteChild"),-1,nullptr);
 require(doc.copyFromTree(withUnknown).wasOk(),"copy unknown fields/var array");const auto frozen=doc.toBytes();
 auto escaped=doc.routeAt(5);escaped.value.getArray()->set(0,999);require(doc.toBytes()==frozen&&int(doc.routeAt(5).value[0])==42,"decoded var detached from editor");
 auto escapedTree=doc.tree();mapOf(escapedTree).getChildWithName("listElements").getChild(5).getProperty("value").getArray()->set(0,888);require(doc.toBytes()==frozen&&int(doc.routeAt(5).value[0])==42,"returned tree variants detached");
 juce::NamedValueSet patch;patch.set("midiChannel",15);patch.set("data1",127);require(doc.patchRoute(5,patch).wasOk(),"edit original row byID");auto expected=withUnknown.createCopy();auto expectedRow=mapOf(expected).getChildWithName("listElements").getChild(5);expectedRow.setProperty("midiChannel","15",nullptr);expectedRow.setProperty("data1","127",nullptr);require(doc.toBytes()==bytes(expected),"only supplied fields changed");
 require(doc.routeAt(5).value.isArray()&&doc.routeAt(5).raw.getProperty("futureFlag").isBool(),"variants retained after scalar patch");
 auto prior=doc.toBytes();juce::NamedValueSet bad;bad.set("midiChannel",16);require(doc.patchRouteAt(0,bad).failed()&&doc.toBytes()==prior,"invalid channel is atomic");bad.clear();bad.set("routingID",juce::int64(UINT32_MAX));require(doc.patchRouteAt(0,bad).failed()&&doc.toBytes()==prior,"duplicate ID is atomic");bad.clear();bad.set("newInventedType",1);require(doc.patchRouteAt(0,bad).failed()&&doc.toBytes()==prior,"no invented fields");
 MidiRoute invalid;invalid.type="invented_relative_mode";require(doc.appendRoute(1000,invalid).failed()&&doc.toBytes()==prior,"no invented mapping types");
 std::uint32_t next=99;require(doc.nextUnusedRoutingID(UINT32_MAX,next).wasOk()&&next==21,"uint32 wrap allocation helper skips used IDs");
 require(doc.removeRoute(UINT32_MAX).wasOk()&&doc.numRoutes()==21,"remove unsigned max ID");
 MidiMapDocument restored;auto encoded=doc.toBytes();require(restored.loadData(encoded.getData(),encoded.getSize()).wasOk()&&restored.toBytes()==encoded,"edited full tree byte roundtrip");
 require(restored.loadData(encoded.getData(),encoded.getSize()-1).failed()&&restored.toBytes()==encoded,"failed load retains previous doc");
 const unsigned char binaryValue[]{0,254,0,128};
 for(const auto& value:std::vector<juce::var>{juce::var{},juce::var(-123),juce::var(juce::int64(4294967295ll)),juce::var(true),juce::var(false),juce::var(-0.125),juce::var("unchanged string"),juce::var(binaryValue,sizeof(binaryValue)),juce::var(juce::Array<juce::var>{juce::var(true),juce::var("true"),juce::var(7)})}){
  juce::NamedValueSet p;p.set("value",value);require(restored.patchRouteAt(0,p).wasOk(),"store originalvarvalue kinds");auto data=restored.toBytes();MidiMapDocument copy;require(copy.loadData(data.getData(),data.getSize()).wasOk(),"variant roundtrip");auto back=copy.routeAt(0).value;require(back.hasSameTypeAs(value),"varvalue kind retained");juce::MemoryOutputStream left,right;back.writeToStream(left);value.writeToStream(right);require(left.getMemoryBlock()==right.getMemoryBlock(),"varvalue bytes retained");++variantCases;
 }
 auto duplicates=restored.tree();auto rows=mapOf(duplicates).getChildWithName("listElements");auto duplicate=rows.getChild(0).createCopy();rows.addChild(duplicate,-1,nullptr);require(restored.copyFromTree(duplicates).wasOk(),"preserve duplicate imported IDs");auto duplicateBytes=restored.toBytes();require(restored.removeRoute(0).failed()&&restored.toBytes()==duplicateBytes,"ambiguousID not silently chosen");require(restored.removeRouteAt(rows.getNumChildren()-1).wasOk(),"explicit index can remove duplicate");
 for(std::uint32_t id=2;id<=6;++id)require(originalActionID(originalActionName(id))==id,"originalactionindex+1");require(originalActionID("")==1&&originalActionID("unknown")==0,"empty/notfound action IDs");
 std::uint64_t preset=0;require(parsePresetTarget("9223372036854775807",preset)&&preset==std::uint64_t(INT64_MAX),"positive signed64 key");require(parsePresetTarget("-9223372036854775808",preset)&&preset==0x8000000000000000ull,"negative signed64 key bits");require(!parsePresetTarget("9223372036854775808",preset)&&!parsePresetTarget("path/preset.xml",preset)&&!parsePresetTarget("123junk",preset),"strict host preset parse boundary");
 require(originalPresetPathKeyUtf8("")==0&&originalPresetPathKeyUtf8("abc")==999494ull,"native101 UTF8 key basics");
 for(const auto* path:{"C:\\ProgramData\\Neural DSP\\Archetype Mateus Asato\\Default.xml",u8"C:\\Presets\\São João\\Som limpo.xml",u8"C:\\音色\\🎸.xml"})require(originalPresetPathKeyUtf8(path)==std::uint64_t(juce::String::fromUTF8(path).hashCode64()),"pinnedJUCEhash matches recovered original path key");
 MidiMapDocument mapOnly;require(mapOnly.copyFromTree(juce::ValueTree("midiMap")).wasOk(),"map-only container");MidiRoute only;only.target="inputGain";require(mapOnly.appendRoute(7,only).wasOk()&&mapOnly.mapTree().getChildWithName("subModels").isValid(),"explicit new map has source containers");
 auto files=project.getChildFile(".work/windows-installer/full-carved/commonappdata/Neural DSP/Archetype Mateus Asato").findChildFiles(juce::File::findFiles,true,"*.xml");files.sort();require(files.size()==219,"219 provided presets");
 for(const auto& file:files){juce::MemoryBlock raw;require(file.loadFileAsData(raw),"read provided preset");MidiMapDocument presetDoc;require(presetDoc.loadData(raw.getData(),raw.getSize()).wasOk(),"load provided ValueTree");++supplied;require(presetDoc.numRoutes()==0,"provided listElements empty");require(presetDoc.toBytes()==raw,"untouched preset byteexact");++byteExact;auto before=presetDoc.tree();MidiRoute added;added.target="inputGain";require(presetDoc.appendRoute(UINT32_MAX,added).wasOk(),"append to provided preset");require(presetDoc.removeRoute(UINT32_MAX).wasOk(),"remove from provided preset");require(presetDoc.toBytes()==bytes(before),"append-remove preserves entire original tree");++edited;}
 auto* report=new juce::DynamicObject;report->setProperty("passed",true);report->setProperty("checks",checks);report->setProperty("provided_presets",supplied);report->setProperty("unchanged_byte_exact",byteExact);report->setProperty("append_remove_full_tree_roundtrip",edited);report->setProperty("variant_value_cases",variantCases);report->setProperty("original_types",22);report->setProperty("learned_data2_sentinel_types",sentinelTypes);report->setProperty("scope","JUCE schema/serialization and bounded compiler tests, including exact255 learner sentinel for15types; original Windows model-validator/serializer persistence not runtime executed");auto json=juce::JSON::toString(juce::var(report),true);std::cout<<json<<'\n';if(argc>2)require(juce::File(juce::String::fromUTF8(argv[2])).replaceWithText(json+"\n"),"reportwrite");
 }catch(const std::exception& e){std::cerr<<"FAIL:"<<e.what()<<'\n';return 1;}}
