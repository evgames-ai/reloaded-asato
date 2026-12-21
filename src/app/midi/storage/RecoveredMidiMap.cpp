#include "RecoveredMidiMap.hpp"
#include "../../../contracts/RecoveredState.h"
#include <cmath>
#include <limits>
#include <set>

namespace reloaded::midi::storage {
namespace {
juce::ValueTree detached(const juce::ValueTree& tree) {
    if(!tree.isValid())return {};
    juce::MemoryOutputStream bytes;tree.writeToStream(bytes);
    return juce::ValueTree::readFromData(bytes.getData(),bytes.getDataSize());
}
bool isRoot(const juce::ValueTree& tree) {
    return tree.hasType("midiMap")||tree.hasType("appModel")
        ||(tree.hasType("asato-X")&&tree.getChildWithName("appModel").isValid());
}
bool serializable(const juce::var& v,unsigned depth=0) {
    if(depth>64||(v.isObject()&&!v.isArray())||v.isMethod()||v.isUndefined())return false;
    if(auto* values=v.getArray())for(const auto& item:*values)if(!serializable(item,depth+1))return false;
    return true;
}
bool serializable(const juce::ValueTree& t,unsigned depth=0) {
    if(!t.isValid()||depth>64)return false;
    for(int i=0;i<t.getNumProperties();++i)if(!serializable(t.getProperty(t.getPropertyName(i))))return false;
    for(const auto& c:t)if(!serializable(c,depth+1))return false;
    return true;
}
bool unsignedInteger(const juce::var& value,std::uint32_t maximum,std::uint32_t& result) {
    if(value.isInt()||value.isInt64()) {
        const auto integer=static_cast<juce::int64>(value);
        if(integer<0||static_cast<juce::uint64>(integer)>maximum)return false;
        result=static_cast<std::uint32_t>(integer);return true;
    }
    if(value.isDouble()) {
        const auto d=static_cast<double>(value);
        if(!std::isfinite(d)||d<0||d>double(maximum)||std::floor(d)!=d)return false;
        result=static_cast<std::uint32_t>(d);return true;
    }
    if(!value.isString())return false;
    const auto text=value.toString().trim();if(text.isEmpty())return false;
    std::uint64_t integer=0;
    for(auto c:text){if(c<'0'||c>'9')return false;integer=integer*10+unsigned(c-'0');if(integer>maximum)return false;}
    result=static_cast<std::uint32_t>(integer);return true;
}
bool boolean(const juce::var& value,bool& result) {
    if(value.isBool()){result=bool(value);return true;}
    if(value.isString()){
        const auto s=value.toString().trim();
        if(s.equalsIgnoreCase("true")||s=="1"){result=true;return true;}
        if(s.equalsIgnoreCase("false")||s=="0"){result=false;return true;}
        return false;
    }
    std::uint32_t n=0;if(!unsignedInteger(value,1,n))return false;result=n!=0;return true;
}
juce::var numericLike(const juce::var& old,std::uint32_t n) {
    if(old.isInt64())return juce::var(juce::int64(n));
    if(old.isInt()&&n<=std::uint32_t(INT32_MAX))return juce::var(int(n));
    if(old.isInt()||old.isDouble())return old.isDouble()?juce::var(double(n)):juce::var(juce::int64(n));
    return juce::String(juce::uint64(n));
}
juce::Result validatePatch(const juce::ValueTree& row,const juce::NamedValueSet& fields,juce::NamedValueSet& stored) {
    const auto type=fields.contains("type")?fields["type"].toString():row.getProperty("type","cc_absolute").toString();
    for(int i=0;i<fields.size();++i){const auto key=fields.getName(i);const auto& value=fields.getValueAt(i);const auto old=row.getProperty(key);
        if(key==juce::Identifier("value")){if(!serializable(value))return juce::Result::fail("value is not a serializable JUCE variant");stored.set(key,value.clone());continue;}
        if(key==juce::Identifier("type")){
            if(!value.isString()||!findMidiType(value.toString()))return juce::Result::fail("Unknown original MIDI routing type");
            stored.set(key,value);continue;
        }
        if(key==juce::Identifier("target")){
            if(!value.isString())return juce::Result::fail("MIDI target must be a string");stored.set(key,value);continue;
        }
        if(key==juce::Identifier("enabled")){
            bool b=false;if(!boolean(value,b))return juce::Result::fail("enabled must be boolean");
            stored.set(key,old.isBool()?juce::var(b):juce::var(juce::String(b?"true":"false")));continue;
        }
        std::uint32_t maximum=0;
        if(key==juce::Identifier("routingID"))maximum=UINT32_MAX;
        else if(key==juce::Identifier("midiChannel"))maximum=15;
        else if(key==juce::Identifier("data1"))maximum=127;
        else if(key==juce::Identifier("data2"))maximum=255;
        else return juce::Result::fail("Not an editable routing field:"+key.toString());
        std::uint32_t n=0;if(!unsignedInteger(value,maximum,n))return juce::Result::fail("Invalid original MIDI range:"+key.toString());
        if(key==juce::Identifier("data2")&&!isValidMidiData2(type,int(n)))return juce::Result::fail("data2 is not a valid key or compatible learned sentinel");
        stored.set(key,numericLike(old,n));
    }
    if(fields.contains("type")&&!fields.contains("data2")&&row.hasProperty("data2")){
        std::uint32_t old=0;
        if(unsignedInteger(row.getProperty("data2"),255,old)&&old==255&&!isValidMidiData2(type,255))
            return juce::Result::fail("Changing this learned type requires a valid data2 key in the same patch");
    }
    return juce::Result::ok();
}
}
const std::vector<MidiTypeSpec>& midiTypes() {
    static const std::vector<MidiTypeSpec> types{
        {"cc_absolute","CC Absolute",TargetKind::parameter},{"cc_relative","CC Relative",TargetKind::parameter},
        {"cc_toggle","CC Toggle",TargetKind::parameter},{"cc_dec_inc","CC Dec+Inc",TargetKind::parameter},
        {"cc_gate","CC Gate",TargetKind::parameter},{"cc_value","CC Value",TargetKind::parameter},
        {"cc_preset","CC Preset",TargetKind::preset},{"cc_preset_inc","CC Preset Dec/Inc",TargetKind::presetStep},{"cc_action","CC Action",TargetKind::action},
        {"note_toggle","Note Toggle",TargetKind::parameter},{"note_dec_inc","Note Dec+Inc",TargetKind::parameter},
        {"note_gate","Note Gate",TargetKind::parameter},{"note_value","Note Value",TargetKind::parameter},
        {"note_preset","Note Preset",TargetKind::preset},{"note_preset_inc","Note Preset Dec/Inc",TargetKind::presetStep},{"note_action","Note Action",TargetKind::action},
        {"pc_toggle","PC Toggle",TargetKind::parameter},{"pc_dec_inc","PC Dec+Inc",TargetKind::parameter},{"pc_value","PC Value",TargetKind::parameter},
        {"pc_preset","PC Preset",TargetKind::preset},{"pc_preset_inc","PC Preset Dec/Inc",TargetKind::presetStep},{"pc_action","PC Action",TargetKind::action}
    };return types;
}
const MidiTypeSpec* findMidiType(const juce::String& id) noexcept {for(const auto& type:midiTypes())if(type.id==id)return &type;return nullptr;}
const std::vector<juce::String>& midiActions(){static const std::vector<juce::String> actions{"presetDecrement","presetIncrement","presetSelect","tapTempo","delayTapTempo"};return actions;}
bool isValidMidiData2(const juce::String& type,int value) noexcept {
    if(value>=0&&value<=127)return true;
    if(value!=255)return false;
    for(const auto* simple:{"cc_absolute","cc_toggle","cc_gate","cc_value","cc_preset","cc_preset_inc",
        "note_toggle","note_gate","note_value","note_preset","note_preset_inc",
        "pc_toggle","pc_value","pc_preset","pc_preset_inc"})if(type==simple)return true;
    return false;
}

juce::Result MidiMapDocument::copyFromTree(const juce::ValueTree& source) {
    if(!isRoot(source)||!serializable(source))return juce::Result::fail("Expected serializable asato-X/appModel/midiMap tree");
    juce::MemoryOutputStream bytes;source.writeToStream(bytes);
    return loadData(bytes.getData(),bytes.getDataSize());
}
juce::Result MidiMapDocument::loadData(const void* data,std::size_t size) {
    if(!contracts::ValueTreePreflight(data,size).valid())return juce::Result::fail("Invalid or unsupported binary ValueTree");
    auto candidate=juce::ValueTree::readFromData(data,size);
    if(!isRoot(candidate))return juce::Result::fail("Expected asato-X/appModel/midiMap root");
    root=candidate;original.replaceAll(data,size);dirty=false;return juce::Result::ok();
}
juce::MemoryBlock MidiMapDocument::toBytes()const {
    if(!dirty&&original.getSize())return original;
    juce::MemoryOutputStream bytes;if(root.isValid())root.writeToStream(bytes);return bytes.getMemoryBlock();
}
juce::ValueTree MidiMapDocument::tree()const{return detached(root);}
juce::ValueTree MidiMapDocument::mapTree()const{return detached(map(false));}
juce::ValueTree MidiMapDocument::map(bool create)const {
    if(root.hasType("midiMap")){
        auto m=root;if(create&&!m.getChildWithName("subModels").isValid())m.addChild(juce::ValueTree("subModels"),-1,nullptr);return m;
    }
    auto app=root.hasType("appModel")?root:root.getChildWithName("appModel");if(!app.isValid())return {};
    auto sub=app.getChildWithName("subModels");if(!sub.isValid()&&create){sub=juce::ValueTree("subModels");app.addChild(sub,-1,nullptr);}
    auto m=sub.getChildWithName("midiMap");if(!m.isValid()&&create&&sub.isValid()){m=juce::ValueTree("midiMap");m.addChild(juce::ValueTree("subModels"),-1,nullptr);sub.addChild(m,-1,nullptr);}return m;
}
juce::ValueTree MidiMapDocument::list(bool create)const {
    auto m=map(create);auto l=m.getChildWithName("listElements");if(!l.isValid()&&create&&m.isValid()){l=juce::ValueTree("listElements");m.addChild(l,-1,nullptr);}return l;
}
bool MidiMapDocument::hasMap()const noexcept{return map(false).isValid();}
int MidiMapDocument::numRoutes()const noexcept{return list(false).getNumChildren();}
MidiRoute MidiMapDocument::routeAt(int index)const {
    MidiRoute route;auto row=list(false).getChild(index);if(!row.isValid()){route.diagnostics.add("Missing routing row");return route;}
    route.listIndex=index;route.raw=detached(row);route.recognizedDefinition=row.getProperty("_xml_").toString()=="midiRoutingModel.xml";
    if(!route.recognizedDefinition)route.diagnostics.add("Unrecognized or missing original _xml_ definition");
    route.hasRoutingID=row.hasProperty("routingID")&&unsignedInteger(row.getProperty("routingID"),UINT32_MAX,route.routingID);
    if(!route.hasRoutingID)route.diagnostics.add("Missing or invalid uint32 routingID");
    if(row.hasProperty("enabled")&&!boolean(row.getProperty("enabled"),route.enabled)){route.enabled=false;route.diagnostics.add("Invalid enabled value");}
    if(row.hasProperty("type"))route.type=row.getProperty("type").toString();if(!findMidiType(route.type))route.diagnostics.add("Unknown original routing type");
    route.target=row.getProperty("target").toString();if(row.hasProperty("value"))route.value=route.raw.getProperty("value");
    for(auto field:{"midiChannel","data1","data2"}){std::uint32_t n=0;const bool second=juce::String(field)=="data2";const std::uint32_t maximum=juce::String(field)=="midiChannel"?15:(second?255:127);
        if(row.hasProperty(field)&&(!unsignedInteger(row.getProperty(field),maximum,n)||(second&&!isValidMidiData2(route.type,int(n)))))route.diagnostics.add("Invalid range:"+juce::String(field));
        if(juce::String(field)=="midiChannel")route.midiChannel=int(n);else if(juce::String(field)=="data1")route.data1=int(n);else route.data2=int(n);
    }
    return route;
}
std::vector<MidiRoute> MidiMapDocument::routes()const {std::vector<MidiRoute> result;for(int i=0;i<numRoutes();++i)result.push_back(routeAt(i));return result;}
juce::Result MidiMapDocument::uniqueIndex(std::uint32_t id,int& result)const {
    result=-1;for(int i=0;i<numRoutes();++i){const auto row=routeAt(i);if(row.hasRoutingID&&row.routingID==id){if(result!=-1)return juce::Result::fail("Ambiguous duplicate routingID");result=i;}}
    return result<0?juce::Result::fail("Unknown routingID"):juce::Result::ok();
}
juce::Result MidiMapDocument::patchRouteAt(int index,const juce::NamedValueSet& fields) {
    auto row=list(false).getChild(index);if(!row.isValid())return juce::Result::fail("Unknown routing row");juce::NamedValueSet stored;
    if(auto result=validatePatch(row,fields,stored);result.failed())return result;
    if(stored.contains("routingID")){std::uint32_t wanted=0;unsignedInteger(stored["routingID"],UINT32_MAX,wanted);
        for(int i=0;i<numRoutes();++i)if(i!=index){const auto other=routeAt(i);if(other.hasRoutingID&&other.routingID==wanted)return juce::Result::fail("routingID is already used");}}
    for(int i=0;i<stored.size();++i)row.setProperty(stored.getName(i),stored.getValueAt(i),nullptr);
    if(stored.size())dirty=true;return juce::Result::ok();
}
juce::Result MidiMapDocument::removeRouteAt(int index) {
    auto l=list(false);if(index<0||index>=l.getNumChildren())return juce::Result::fail("Unknown routing row");l.removeChild(index,nullptr);dirty=true;return juce::Result::ok();
}
juce::Result MidiMapDocument::patchRoute(std::uint32_t id,const juce::NamedValueSet& fields){int index=-1;auto result=uniqueIndex(id,index);return result.failed()?result:patchRouteAt(index,fields);}
juce::Result MidiMapDocument::removeRoute(std::uint32_t id){int index=-1;auto result=uniqueIndex(id,index);return result.failed()?result:removeRouteAt(index);}
juce::Result MidiMapDocument::appendRoute(std::uint32_t id,const MidiRoute& fields) {
    if(!isRoot(root))return juce::Result::fail("No loaded MIDI map document");
    for(const auto& row:routes())if(row.hasRoutingID&&row.routingID==id)return juce::Result::fail("routingID is already used");
    juce::NamedValueSet supplied,stored;supplied.set("routingID",juce::int64(id));supplied.set("enabled",fields.enabled);supplied.set("type",fields.type);supplied.set("target",fields.target);supplied.set("midiChannel",fields.midiChannel);supplied.set("data1",fields.data1);supplied.set("data2",fields.data2);supplied.set("value",fields.value);
    if(auto result=validatePatch({},supplied,stored);result.failed())return result;
    auto l=list(true);juce::String name="_"+juce::String(l.getNumChildren());unsigned suffix=0;
    while(l.getChildWithName(juce::Identifier(name)).isValid())name="_"+juce::String(l.getNumChildren()+int(++suffix));
    juce::ValueTree row{juce::Identifier(name)};for(int i=0;i<stored.size();++i)row.setProperty(stored.getName(i),stored.getValueAt(i),nullptr);
    row.setProperty("_xml_","midiRoutingModel.xml",nullptr);row.addChild(juce::ValueTree("subModels"),-1,nullptr);l.addChild(row,-1,nullptr);dirty=true;return juce::Result::ok();
}
juce::Result MidiMapDocument::nextUnusedRoutingID(std::uint32_t start,std::uint32_t& result)const {
    std::set<std::uint32_t> used;for(const auto& row:routes())if(row.hasRoutingID)used.insert(row.routingID);
    for(std::uint64_t offset=0;offset<=used.size();++offset){const auto candidate=std::uint32_t(start+std::uint32_t(offset));if(!used.count(candidate)){result=candidate;return juce::Result::ok();}}
    return juce::Result::fail("No unused routingID");
}
}
