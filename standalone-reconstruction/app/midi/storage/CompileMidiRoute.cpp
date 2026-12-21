#include "CompileMidiRoute.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace reloaded::midi::storage {
namespace {
bool signedDecimal(const juce::String& original,unsigned bits,std::int64_t& out) noexcept {
    auto s=original.trim();if(s.isEmpty())return false;bool negative=false;int i=0;
    if(s[0]=='-'||s[0]=='+'){negative=s[0]=='-';++i;}
    if(i==s.length())return false;
    const auto positive=bits==64?std::uint64_t(INT64_MAX):std::uint64_t(INT32_MAX);
    const auto maximum=positive+std::uint64_t(negative);std::uint64_t value=0;
    for(;i<s.length();++i){const auto c=s[i];if(c<'0'||c>'9')return false;const unsigned d=unsigned(c-'0');if(value>maximum/10||(value==maximum/10&&d>maximum%10))return false;value=value*10+d;}
    const auto raw=negative?std::uint64_t(0)-value:value;std::memcpy(&out,&raw,8);return true;
}
bool number(const juce::var& value,double& output) {
    if(value.isBool()){output=bool(value)?1.0:0.0;return true;}
    if(value.isInt()||value.isInt64()||value.isDouble()){output=double(value);return std::isfinite(output);}
    if(!value.isString())return false;const auto s=value.toString().trim();if(s.isEmpty())return false;
    const auto utf8=s.toRawUTF8();char* end=nullptr;output=std::strtod(utf8,&end);
    return end!=utf8&&*end==0&&std::isfinite(output);
}
bool modelNumber(const MidiParameterTarget& target,const juce::var& value,float& output) {
    using Kind=parameters::ParameterKind;const auto& m=target.mapping;
    if(!parameters::isValidMapping(m))return false;
    double numberValue=0;
    if(m.kind==Kind::boolean&&value.isString()){
        const auto s=value.toString().trim();
        if(s.equalsIgnoreCase("true"))numberValue=1;
        else if(s.equalsIgnoreCase("false"))numberValue=0;
        else if(!number(value,numberValue))return false;
    }else if(!number(value,numberValue))return false;
    if(m.kind==Kind::integer||m.kind==Kind::enumeration)numberValue=std::trunc(numberValue);
    if(m.kind==Kind::boolean){if(numberValue!=0&&numberValue!=1)return false;}
    else if(m.kind==Kind::enumeration){if(numberValue<0||numberValue>=m.enumCount)return false;}
    else if(numberValue<m.minimum||numberValue>m.maximum)return false;
    output=float(numberValue);return std::isfinite(output);
}
bool increment(const juce::var& value,std::int32_t& result) {
    if(value.isString()){std::int64_t n=0;if(!signedDecimal(value.toString(),32,n))return false;result=std::int32_t(n);return true;}
    double n=0;if(!number(value,n)||n<double(INT32_MIN)||n>double(INT32_MAX))return false;result=std::int32_t(n);return true;
}
}
std::uint32_t originalActionID(const juce::String& name) noexcept {
    if(name.isEmpty())return 1;
    const auto& actions=midiActions();for(std::size_t i=0;i<actions.size();++i)if(actions[i]==name)return std::uint32_t(i+2);return 0;
}
juce::String originalActionName(std::uint32_t id){return id>=2&&id<=6?midiActions()[id-2]:juce::String{};}
bool parsePresetTarget(const juce::String& text,std::uint64_t& out) noexcept {std::int64_t signedValue=0;if(!signedDecimal(text,64,signedValue))return false;std::memcpy(&out,&signedValue,8);return true;}
CompiledMidiRoute compileMidiRoute(const MidiRoute& row,const std::vector<MidiParameterTarget>& targets) {
    CompiledMidiRoute result;result.targetID=row.target;
    const auto fail=[&](const juce::String& why){result.diagnostic=why;return result;};
    if(!row.hasRoutingID)return fail("Missing or invalid uint32 routingID");
    if(!row.recognizedDefinition)return fail("Unrecognized original routing definition");
    if(!row.diagnostics.isEmpty())return fail(row.diagnostics.joinIntoString("; "));
    const auto* type=findMidiType(row.type);if(!type)return fail("Unknown original routing type");
    result.targetKind=type->targetKind;std::uint32_t ordinal=0;
    for(std::size_t i=0;i<midiTypes().size();++i)if(midiTypes()[i].id==row.type){ordinal=std::uint32_t(i+1);break;}
    auto& r=result.routing.route;result.routing.id=row.routingID;r.type=static_cast<RouteType>(ordinal);r.enabled=std::uint8_t(row.enabled);r.channel=std::uint8_t(row.midiChannel);r.data1=std::uint8_t(row.data1);r.data2=std::uint8_t(row.data2);r.value=0;r.increment=0;r.target=0;
    if(row.midiChannel<0||row.midiChannel>15||row.data1<0||row.data1>127||!isValidMidiData2(row.type,row.data2))return fail("Invalid original MIDI byte range or incompatible data2 sentinel");
    if(type->targetKind==TargetKind::parameter){
        const MidiParameterTarget* matched=nullptr;
        for(const auto& target:targets)if(target.id==row.target){if(matched)return fail("Ambiguous parameter externalID");matched=&target;}
        if(!matched)return fail("Unresolved parameter externalID");r.target=matched->localKey;
        if(ordinal==6||ordinal==13||ordinal==19){float modelValue=0;if(!modelNumber(*matched,row.value,modelValue))return fail("Unsupported or invalid typed model value");r.value=parameters::toNormalized(matched->mapping,modelValue);if(!std::isfinite(r.value))return fail("Nonfinite normalized value");}
    }else if(type->targetKind==TargetKind::preset){
        if(!parsePresetTarget(row.target,r.target))return fail("Preset target must be a signed decimal64 key");r.value=1;
    }else if(type->targetKind==TargetKind::presetStep){
        if(!increment(row.value,r.increment))return fail("Preset increment must fit signed32");
    }else if(type->targetKind==TargetKind::action){
        r.target=originalActionID(row.target);if(r.target<2)return fail("Unresolved or empty action target");r.data2=0;r.value=1;
    }else return fail("Unsupported target kind");
    result.compiled=true;return result;
}
}
