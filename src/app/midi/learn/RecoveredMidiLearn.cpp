#include "RecoveredMidiLearn.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::midi::learn {
namespace {
constexpr auto minimumTime=std::numeric_limits<std::int64_t>::min();
constexpr std::uint32_t bit(unsigned type) noexcept {return std::uint32_t(1)<<type;}
constexpr std::uint32_t pairs=bit(4)|bit(11)|bit(18);
constexpr std::uint32_t values=bit(6)|bit(13)|bit(19);
constexpr std::uint32_t gates=bit(5)|bit(12);
constexpr std::uint32_t toggles=bit(3)|bit(10)|bit(17);
constexpr std::uint32_t presetIncrements=bit(8)|bit(15)|bit(21);
constexpr std::uint32_t presets=bit(7)|bit(14)|bit(20);
constexpr std::uint32_t actions=bit(9)|bit(16)|bit(22);
constexpr std::uint32_t parameters=bit(1)|bit(2)|bit(3)|bit(4)|bit(5)|bit(6)|
    bit(10)|bit(11)|bit(12)|bit(13)|bit(17)|bit(18)|bit(19);
constexpr bool contains(std::uint32_t mask,unsigned type) noexcept {
    return type<32 && (mask&bit(type))!=0;
}
std::int32_t parameter(const LearnTarget& t) noexcept {
    const auto kind=static_cast<unsigned>(t.kind);
    return kind>=1 && kind<=5?static_cast<std::int32_t>(t.target): -1;
}
void clearHistory(LearnState& s) noexcept {s.historyCount=0;s.lastTimestamp=minimumTime;}
unsigned findAfter(const LearnState& s,std::int64_t time) noexcept {
    // Includes the source sentinel/last-time fast path, even for INT64_MIN.
    if(time>=s.lastTimestamp)return s.historyCount;
    unsigned i=0;while(i<s.historyCount && s.history[i].timestamp<=time)++i;
    return i;
}
void erase(LearnState& s,unsigned first,unsigned end) noexcept {
    if(first>=end)return;
    const auto removed=end-first;
    for(unsigned i=end;i<s.historyCount;++i)s.history[i-removed]=s.history[i];
    s.historyCount-=removed;
    s.lastTimestamp=s.historyCount?s.history[s.historyCount-1].timestamp:minimumTime;
}
std::int64_t window(double units) noexcept {
    const double scaled=units*2.;
    // vcvttsd2si returns integer-indefinite for NaN/infinity/out-of-range.
    if(!(scaled>=-0x1p63 && scaled<0x1p63))return minimumTime;
    return static_cast<std::int64_t>(scaled);
}
std::int64_t subtractWrapped(std::int64_t a,std::int64_t b) noexcept {
    const auto bits=static_cast<std::uint64_t>(a)-static_cast<std::uint64_t>(b);
    std::int64_t result;std::memcpy(&result,&bits,sizeof result);return result;
}
unsigned family(const Message& m) noexcept {return m.bytes[0]&0xf0u;}
bool noteOn(const Message& m) noexcept {return m.size>=3 && family(m)==0x90 && m.bytes[2]!=0;}
bool noteOff(const Message& m) noexcept {
    return m.size>=3 && (family(m)==0x80 || (family(m)==0x90 && m.bytes[2]==0));
}
std::uint8_t number(const Message& m) noexcept {return m.size>=2?m.bytes[1]:0;}
std::uint8_t value(const Message& m) noexcept {return m.size>=3?m.bytes[2]:0;}
std::uint32_t familyTypes(unsigned f) noexcept {
    if(f==0xb0)return 0x3feu; // 1..9
    if(f==0xc0)return 0x7e0000u; // 17..22
    return 0x1fc00u; // 10..16
}
std::uint32_t conflicts(unsigned f) noexcept {
    if(f==0xb0)return bit(7)|bit(8);
    if(f==0xc0)return bit(20)|bit(21);
    return bit(14)|bit(15);
}
void filter(LearnResult& r,std::uint32_t types,std::uint8_t channel=255,
    std::uint8_t key=255,std::int32_t param=-1,float v=-1.f,std::int32_t inc=0) noexcept {
    auto& rule=r.removals[r.removalCount++];
    rule.typeMask=types;rule.channel=channel;rule.number=key;
    rule.parameter=param;rule.value=v;rule.increment=inc;
}
void finish(LearnResult& r,LearnState& s,RouteType type,std::uint8_t channel,
    std::uint8_t key,std::uint8_t key2=255) noexcept {
    auto& c=r.candidate;c.type=type;c.enabled=1;c.channel=channel;c.data1=key;c.data2=key2;
    c.value=-1.f;c.increment=0;c.target=static_cast<std::uint32_t>(s.target.target);
    const auto t=static_cast<unsigned>(type);
    if(contains(values,t))c.value=s.target.value;
    if(contains(presetIncrements,t)){c.target=0;c.increment=s.target.increment;}
    if(contains(presets,t)){c.target=s.target.target;c.value=1.f;}
    if(contains(actions,t)){c.value=1.f;c.data2=0;}
    r.complete=true;r.consumed=true;
}
void pair(LearnResult& r,LearnState& s,unsigned f,RouteType type,
    std::uint8_t channel,std::uint8_t a,std::uint8_t b) noexcept {
    if(!s.options.allowMultipleBindings){
        filter(r,familyTypes(f),channel,a);filter(r,familyTypes(f),channel,b);
    }
    if(!s.options.keepExistingTargetBindings)filter(r,pairs,255,255,parameter(s.target));
    filter(r,conflicts(f),channel,a);filter(r,conflicts(f),channel,b);
    finish(r,s,type,channel,a,b);
}
void single(LearnResult& r,LearnState& s,unsigned f,std::uint8_t channel,std::uint8_t key) noexcept {
    RouteType type=RouteType::none;
    switch(s.target.kind){
    case TargetKind::preset:{
        if(f==0xc0 && s.target.target==0)return;
        filter(r,familyTypes(f),channel,key);
        auto& rule=r.removals[r.removalCount++];rule.kind=RemovalKind::presetKey;rule.target=s.target.target;
        finish(r,s,f==0xc0?RouteType::pcPreset:(f==0xb0?RouteType::ccPreset:RouteType::notePreset),channel,key);
        return;
    }
    case TargetKind::presetIncrement:
        filter(r,familyTypes(f),channel,key);
        filter(r,presetIncrements,255,255,-1,-1.f,s.target.increment);
        finish(r,s,f==0xc0?RouteType::pcPresetIncrement:(f==0xb0?RouteType::ccPresetIncrement:RouteType::notePresetIncrement),channel,key);
        return;
    case TargetKind::parameterGate:
        if(f==0xc0)return;
        type=f==0xb0?RouteType::ccGate:RouteType::noteGate;break;
    case TargetKind::parameterValue:
        type=f==0xc0?RouteType::pcValue:(f==0xb0?RouteType::ccValue:RouteType::noteValue);break;
    case TargetKind::parameterToggle:
        type=f==0xc0?RouteType::pcToggle:(f==0xb0?RouteType::ccToggle:RouteType::noteToggle);break;
    case TargetKind::action:
        type=f==0xc0?RouteType::pcAction:(f==0xb0?RouteType::ccAction:RouteType::noteAction);break;
    default:return;
    }
    if(!s.options.allowMultipleBindings)filter(r,familyTypes(f),channel,key);
    if(!s.options.keepExistingTargetBindings){
        if(s.target.kind==TargetKind::action){
            auto& rule=r.removals[r.removalCount++];rule.kind=RemovalKind::actionId;
            rule.target=static_cast<std::uint32_t>(s.target.target);
        }else{
            const auto mask=s.target.kind==TargetKind::parameterGate?gates:
                (s.target.kind==TargetKind::parameterToggle?toggles:values);
            filter(r,mask,255,255,parameter(s.target),s.target.kind==TargetKind::parameterValue?s.target.value:-1.f);
        }
    }
    filter(r,conflicts(f),channel,key);finish(r,s,type,channel,key);
}
void program(LearnResult& r,LearnState& s) noexcept {
    if(s.historyCount<2)return;
    const auto& a=s.history[0];const auto& b=s.history[1];
    if(a.size<2 || b.size<2 || family(a)!=0xc0 || family(b)!=0xc0)return;
    const auto channel=std::uint8_t(a.bytes[0]&15);
    if(number(a)==number(b)){single(r,s,0xc0,channel,number(a));return;}
    if(s.target.kind==TargetKind::parameterGate || s.target.kind==TargetKind::parameterToggle || parameter(s.target)==-1)return;
    pair(r,s,0xc0,RouteType::pcDecInc,channel,number(a),number(b));
}
void control(LearnResult& r,LearnState& s) noexcept {
    if(s.historyCount<2)return;
    const auto& a=s.history[0];const auto& b=s.history[1];
    if(family(a)!=0xb0 || family(b)!=0xb0)return;
    const auto channel=std::uint8_t(a.bytes[0]&15),ka=number(a),kb=number(b);
    const auto threshold=s.options.ccThreshold;
    if(s.historyCount==2){
        if(ka==kb && ((value(a)>=threshold && value(b)==0)||(value(b)>=threshold && value(a)==0)))single(r,s,0xb0,channel,ka);
        return;
    }
    if(s.historyCount<4)return;
    const auto& c=s.history[2];const auto& d=s.history[3];
    if(family(c)!=0xb0 || family(d)!=0xb0 || parameter(s.target)==-1)return;
    if(ka==kb && number(c)==number(d)){
        if(ka!=number(c))return;
        if(!s.options.allowMultipleBindings)filter(r,familyTypes(0xb0),channel,ka);
        if(!s.options.keepExistingTargetBindings)filter(r,bit(1),255,255,parameter(s.target));
        filter(r,conflicts(0xb0),channel,ka);finish(r,s,RouteType::ccAbsolute,channel,ka);return;
    }
    if(ka==number(c) && kb==number(d) && ka!=kb && value(a)>=threshold &&
       value(b)>=threshold && value(c)==0 && value(d)==0)pair(r,s,0xb0,RouteType::ccDecInc,channel,ka,kb);
}
void note(LearnResult& r,LearnState& s) noexcept {
    if(!s.historyCount)return;
    const auto& a=s.history[0];
    if(noteOff(a)){clearHistory(s);return;}
    if(s.historyCount<2)return;
    const auto& b=s.history[1];
    const auto channel=std::uint8_t(a.bytes[0]&15),ka=number(a),kb=number(b);
    if(s.historyCount==2 && noteOn(a) && noteOff(b) && ka==kb){single(r,s,0x80,channel,ka);return;}
    if(s.historyCount<4 || ka==kb || parameter(s.target)==-1)return;
    const auto& c=s.history[2];const auto& d=s.history[3];
    if(noteOn(a) && noteOn(b) && noteOff(c) && noteOff(d) && ka==number(c) && kb==number(d))
        pair(r,s,0x80,RouteType::noteDecInc,channel,ka,kb);
}
}

void resetMidiLearn(LearnState& s,const LearnOptions& options) noexcept {
    const auto saved=options;s=LearnState{};s.options=saved;
}
void setMidiLearnTarget(const LearnTarget& target,LearnState& s) noexcept {
    const auto& old=s.target;
    const bool equalValue=old.value==target.value || std::isnan(old.value) || std::isnan(target.value);
    if(old.kind==target.kind && old.target==target.target && old.increment==target.increment && equalValue)return;
    s.target=target;
}
void beginMidiLearn(const LearnTarget& target,LearnState& s) noexcept {setMidiLearnTarget(target,s);s.active=true;}
void setMidiLearnActive(bool active,LearnState& s) noexcept {s.active=active;}

LearnResult processMidiLearn(const std::uint8_t* bytes,std::size_t count,std::int64_t time,LearnState& s) noexcept {
    LearnResult result;
    if(!s.active || s.target.kind==TargetKind::none || !bytes || (count!=2 && count!=3))return result;
    const auto f=bytes[0]&0xf0u;
    if(f!=0x80 && f!=0x90 && f!=0xb0 && f!=0xc0)return result;
    const auto first=findAfter(s,minimumTime),end=findAfter(s,subtractWrapped(time,window(s.options.unitsPerSecond)));
    if(first<end)erase(s,first,end);
    if(s.historyCount>4)erase(s,0,s.historyCount-4);
    const auto insertion=findAfter(s,time);
    for(auto i=s.historyCount;i>insertion;--i)s.history[i]=s.history[i-1];
    Message incoming;incoming.timestamp=time;incoming.size=static_cast<std::uint8_t>(count);
    std::memcpy(incoming.bytes.data(),bytes,count);s.history[insertion]=incoming;
    if(insertion==s.historyCount)s.lastTimestamp=time;
    ++s.historyCount;
    for(unsigned i=1;i<s.historyCount;++i)if((s.history[i].bytes[0]&15)!=(s.history[0].bytes[0]&15))return result;
    if(f==0xc0)program(result,s);
    else if(f==0xb0)control(result,s);
    else if(f==0x80 || (f==0x90 && incoming.bytes[2]==0))note(result,s);
    if(result.complete){clearHistory(s);if(s.options.stopAfterLearning)s.active=false;}
    return result;
}

bool matchesLearnRemoval(const Routing& routing,const RemovalRule& rule) noexcept {
    const auto& r=routing.route;const auto type=static_cast<unsigned>(r.type);
    if(rule.kind==RemovalKind::presetKey)return rule.target!=0 && contains(presets,type) && r.target==rule.target;
    if(rule.kind==RemovalKind::actionId)return static_cast<std::uint32_t>(rule.target)!=0 && contains(actions,type) &&
        static_cast<std::uint32_t>(r.target)==static_cast<std::uint32_t>(rule.target);
    if(rule.typeMask && !contains(rule.typeMask,type))return false;
    if(rule.parameter!=-1 && (!contains(parameters,type) || static_cast<std::int32_t>(r.target)!=rule.parameter))return false;
    if(rule.channel<16 && r.channel!=rule.channel)return false;
    // UCOMISS/JNE in the original accepts an unordered stored value here.
    if(contains(values,type) && rule.value>=0.f && rule.value<=1.f &&
       !std::isnan(r.value) && r.value!=rule.value)return false;
    if(contains(presetIncrements,type) && rule.increment!=0 && r.increment!=rule.increment)return false;
    if(rule.number<128){
        if(contains(pairs,type)){if(rule.number!=r.data1 && rule.number!=r.data2)return false;}
        else if(type>=1 && type<=22 && rule.number!=r.data1)return false;
    }
    return true;
}
} // namespace reloaded::midi::learn
