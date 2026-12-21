#include "MidiLearnCase.hpp"
#include <cstdlib>
#include <iostream>
#include <new>
using namespace reloaded::midi;
using namespace reloaded::midi::learn;
using namespace reloaded::midi::learn::reference;
namespace {
bool measuring=false;std::size_t allocated=0,deallocated=0;unsigned checks=0;
void check(bool condition,const char* message){++checks;if(!condition){std::cerr<<message<<'\n';std::exit(1);}}
LearnTarget target(TargetKind kind,std::uint64_t key=17,float v=.25f,int increment=-1){LearnTarget t;t.kind=kind;t.target=key;t.value=v;t.increment=increment;return t;}
LearnResult message(LearnState& s,std::int64_t time,std::uint8_t status,std::uint8_t key,std::uint8_t value=0){
    const std::array<std::uint8_t,3> bytes{{status,key,value}};
    return processMidiLearn(bytes.data(),(status&0xf0)==0xc0?2:3,time,s);
}
void fresh(LearnState& s,TargetKind kind,bool stop=true){LearnOptions o;o.stopAfterLearning=stop;resetMidiLearn(s,o);beginMidiLearn(target(kind),s);}
void collect(void* context,const Command&)noexcept{++*static_cast<unsigned*>(context);}
#include "MidiLearnGolden.inc"
}
void* operator new(std::size_t n){if(measuring)++allocated;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(measuring&&p)++deallocated;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    for(const auto& frozen:golden){
        Case c;Output expected;std::memcpy(&c,frozen.data(),sizeof c);std::memcpy(&expected,reinterpret_cast<const std::uint8_t*>(frozen.data())+sizeof c,sizeof expected);
        LearnState s;resetMidiLearn(s,options(c));s.target=c.target;s.active=(c.flags&1)!=0;Output actual;
        for(unsigned i=0;i<c.stepCount;++i)actual=portableStep(c.steps[i],c,s);
        check(std::memcmp(&actual,&expected,sizeof expected)==0,"Frozen original learner snapshot mismatch");
    }
    LearnState s;check(!s.active&&s.historyCount==0&&s.lastTimestamp==std::numeric_limits<std::int64_t>::min(),"Fresh state mismatch");
    s.options.unitsPerSecond=96000.;s.options.ccThreshold=64;resetMidiLearn(s,s.options);
    check(s.options.unitsPerSecond==96000.&&s.options.ccThreshold==64&&!s.active,"Aliased convenience-reset options lost");
    fresh(s,TargetKind::parameter);
    check(!message(s,0,0xb0,11,127).consumed,"First event consumed");
    check(!message(s,1,0xb0,11,0).complete,"Generic parameter classified as a switch");
    check(!message(s,2,0xb0,11,64).complete,"Third event classified");
    auto r=message(s,3,0xb0,11,32);check(r.complete&&r.consumed&&r.candidate.type==RouteType::ccAbsolute,"Four CC values not absolute");
    check(r.candidate.data2==255&&r.candidate.target==17&&r.candidate.value==-1.f,"Absolute native fields wrong");
    check(!s.active&&s.historyCount==0,"Success did not stop/clear");
    fresh(s,TargetKind::parameterToggle);check(!message(s,0,0xb0,11,127).complete,"Switch first completed");r=message(s,95999,0xb0,11,0);
    check(r.complete&&r.candidate.type==RouteType::ccToggle,"Within-window switch not learned");
    fresh(s,TargetKind::parameterToggle);message(s,0,0xb0,11,127);r=message(s,96000,0xb0,11,0);
    check(!r.complete&&s.historyCount==1,"Expiry must include exact two-second boundary");
    fresh(s,TargetKind::parameterToggle);message(s,0,0xb0,11,127);r=message(s,1,0xb1,11,0);
    check(!r.complete&&s.historyCount==2,"Mixed channels not retained/rejected");
    setMidiLearnActive(false,s);check(s.historyCount==2,"Disable cleared original history");
    setMidiLearnActive(true,s);beginMidiLearn(target(TargetKind::parameterValue),s);check(s.historyCount==2,"Target setter cleared original history");
    const auto previousTarget=s.target;auto changed=previousTarget;const std::uint32_t targetNaN=0x7fc98765;
    std::memcpy(&changed.value,&targetNaN,4);setMidiLearnTarget(changed,s);
    check(s.target.value==previousTarget.value,"Unordered target equality must keep previous context");
    changed.value=-0.f;setMidiLearnTarget(changed,s);changed.value=0.f;beginMidiLearn(changed,s);
    std::uint32_t zeroBits=0;std::memcpy(&zeroBits,&s.target.value,4);check(zeroBits==0x80000000u,"Equal signed-zero context must retain source bits");
    changed.target=99;setMidiLearnTarget(changed,s);check(s.target.target==99&&s.historyCount==2,"Changed context key not copied/history erased");
    fresh(s,TargetKind::action);
    for(int i=0;i<4;++i)check(!message(s,i,0xb0,11,std::uint8_t(i+1)).complete,"Action movement falsely learned");
    beginMidiLearn(target(TargetKind::parameter),s);r=message(s,4,0xb0,99,0);
    check(r.complete&&r.candidate.type==RouteType::ccAbsolute&&r.candidate.data1==11,"Fifth event should leave first four as classification evidence");
    fresh(s,TargetKind::parameterKind3);
    for(int i=0;i<8;++i)message(s,i,0x90|(i&1),std::uint8_t(20+i),1);
    check(s.historyCount==5&&s.history[0].timestamp==3&&s.history[4].timestamp==7,"History must keep four previous plus current");
    fresh(s,TargetKind::parameterKind3);message(s,10,0x90,10,1);message(s,5,0x91,11,1);
    check(s.historyCount==2&&s.history[0].timestamp==5&&s.lastTimestamp==10,"History timestamp insertion wrong");
    fresh(s,TargetKind::parameterGate);check(!message(s,0,0x80,11,0).complete&&s.historyCount==0,"Leading note release must clear history");
    message(s,1,0x90,11,127);r=message(s,2,0x90,11,0);check(r.complete&&r.candidate.type==RouteType::noteGate,"NoteOn zero release not gate");
    fresh(s,TargetKind::parameterToggle);message(s,0,0xc0,11);r=message(s,1,0xc0,12);
    check(!r.complete,"Two PC keys must reject toggle target");
    fresh(s,TargetKind::parameter);message(s,0,0xc0,11);r=message(s,1,0xc0,12);
    check(r.complete&&r.candidate.type==RouteType::pcDecInc&&r.candidate.data2==12,"Two PC keys did not learn pair");
    fresh(s,TargetKind::preset);s.target.target=0;message(s,0,0xc0,11);check(!message(s,1,0xc0,11).complete,"PC preset key zero should reject");
    fresh(s,TargetKind::preset);s.target.target=0;message(s,0,0xb0,11,1);check(message(s,1,0xb0,11,0).complete,"CC preset key zero differs from PC");
    fresh(s,TargetKind::action);message(s,0,0xb0,11,1);r=message(s,1,0xb0,11,0);
    check(r.complete&&r.candidate.data2==0&&r.candidate.value==1.f,"Action native sentinel wrong");
    fresh(s,TargetKind::presetIncrement);s.target.increment=-3;message(s,0,0xb0,11,1);r=message(s,1,0xb0,11,0);
    check(r.complete&&r.candidate.target==0&&r.candidate.increment==-3&&r.removals[1].increment==-3,"Preset increment/removal filter wrong");
    fresh(s,TargetKind::parameterValue);s.target.target=0x123456789abcdef0ull;s.target.value=.375f;message(s,0,0xb0,11,1);r=message(s,1,0xb0,11,0);
    check(r.complete&&r.candidate.target==0x9abcdef0u&&r.candidate.value==.375f,"Value context truncation/copy wrong");
    const auto count=s.historyCount;const std::array<std::uint8_t,3> bytes{{0xb0,11,127}};
    beginMidiLearn(target(TargetKind::parameter),s);check(!processMidiLearn(nullptr,3,2,s).consumed&&s.historyCount==count,"Null packet changed history");
    check(!processMidiLearn(bytes.data(),1,3,s).consumed&&s.historyCount==count,"Short packet changed history");
    auto bad=bytes;bad[0]=0xa0;check(!processMidiLearn(bad.data(),3,4,s).consumed&&s.historyCount==count,"Unsupported status collected");
    Routing row;row.route.type=RouteType::noteDecInc;row.route.data1=11;row.route.data2=12;row.route.target=17;row.route.enabled=0;
    RemovalRule rule;rule.number=12;rule.parameter=17;check(matchesLearnRemoval(row,rule),"Pair second-key removal failed");
    rule.channel=1;check(!matchesLearnRemoval(row,rule),"Removal ignored channel");rule.channel=255;
    row.route.type=RouteType::ccValue;row.route.value=.25f;rule.number=255;rule.value=.5f;check(!matchesLearnRemoval(row,rule),"Value-specific deletion ignored value");
    const std::uint32_t nan=0x7fc12345;std::memcpy(&row.route.value,&nan,4);check(matchesLearnRemoval(row,rule),"Original unordered value deletion branch lost");
    rule.kind=RemovalKind::presetKey;rule.target=0;row.route.type=RouteType::ccPreset;row.route.target=0;check(!matchesLearnRemoval(row,rule),"Zero-key remove guard lost");
    // Existing routes run for incomplete learn; only completion is consumed.
    fresh(s,TargetKind::parameter);row.route.type=RouteType::ccAbsolute;row.route.data1=11;row.route.channel=0;row.route.enabled=1;
    unsigned commands=0;
    for(int i=0;i<4;++i){auto b=bytes;b[2]=std::uint8_t(1+i);r=processMidiLearn(b.data(),3,i,s);DispatchOptions o;o.learnedMessage=r.consumed;
        const auto d=dispatchMidiMessage(&row,1,b.data(),3,o,&collect,&commands);check(d.handled,"Existing/learned message not handled");}
    check(commands==3,"Incomplete learner must not swallow old routes");
    // Both normal classification and bounded-history paths stay allocation-free.
    LearnOptions o;o.stopAfterLearning=false;resetMidiLearn(s,o);beginMidiLearn(target(TargetKind::parameterToggle),s);
    allocated=deallocated=0;measuring=true;unsigned completed=0;
    for(int i=0;i<32768;++i){r=message(s,i,0xb0,11,(i&1)?0:127);completed+=r.complete;matchesLearnRemoval(row,r.removals[0]);}
    measuring=false;check(completed==16384,"Continuous learning classification count wrong");check(allocated==0&&deallocated==0,"Learner allocated/deallocated in process");
    std::cout<<"{\"passed\":true,\"checks\":"<<checks<<",\"golden_sequences\":"<<golden.size()<<",\"rt_events\":32768,\"allocations\":"<<allocated<<",\"deallocations\":"<<deallocated<<"}\n";
}
