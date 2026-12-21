#include "RecoveredMacModClock.hpp"
#include "RecoveredMacModClockVectors.hpp"
#include "NarrowingEdgeVectors.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace clock_model = reloaded::dsp::mod::mac;
using State = clock_model::MacModClockState;
using Position = clock_model::MacModClockPosition;
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool track=false;
void* operator new(std::size_t n){if(track)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* label){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",label);}}
template<class To,class From>static To bits(From x){static_assert(sizeof(To)==sizeof(From));To result;std::memcpy(&result,&x,sizeof(result));return result;}
template<class T>static bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>static T copy(const T& a){T result;std::memcpy(&result,&a,sizeof(T));return result;}
static State seed(){
    State s;std::memset(&s,0xa5,sizeof(s));
    s.sampleRate=44100.f;s.tempo=123.456;s.freeHertz=1.f;s.syncHertz=.75f;
    s.phaseOffset=.25f;s.synced=0;s.periodTicks=48000;s.phase=.625f;s.increment=.125f;
    return s;
}
static void rates(){
    unsigned row=0;
    for(const auto& v:mac_clock_golden::rates){
        // First21 independently frozen rows are the source index order;
        // subsequent four arithmetic discriminators use private index13.
        const unsigned index=row<21?row:13;++row;
        auto s=seed();s.tempo=bits<double>(v.tempo);s.periodTicks=v.period;
        const auto before=copy(s);const Position p{0,0,nullptr};
        check(clock_model::setMacModClockSynced(s,1,p),"sync event accepted");
        check(bits<std::uint32_t>(s.syncHertz)==v.syncHz&&bits<std::uint32_t>(s.increment)==v.syncInc,
              "sync direct division matches independent IEEE bits");
        auto expected=copy(before);expected.synced=1;expected.syncHertz=bits<float>(v.syncHz);
        expected.increment=bits<float>(v.syncInc);expected.phase=.25f;
        check(same(s,expected),"sync writes exactly flag, frequencies and phase");
        auto note=copy(before);note.synced=1;note.periodTicks=2000;note.phase=bits<float>(0x7fc12345u);
        auto noteExpected=copy(note);noteExpected.periodTicks=v.period;noteExpected.syncHertz=bits<float>(v.noteHz);
        noteExpected.increment=bits<float>(v.noteInc);
        check(clock_model::setMacModClockNoteIndex(note,float(index)),"note event accepted");
        check(same(note,noteExpected),"note reciprocal then multiply, phase payload and unrelated bytes preserved");
        auto chorus=copy(before);chorus.synced=1;chorus.periodTicks=2000;chorus.phase=bits<float>(0x7fc12345u);
        auto chorusExpected=copy(chorus);chorusExpected.periodTicks=v.period;chorusExpected.syncHertz=bits<float>(v.syncHz);
        chorusExpected.increment=bits<float>(v.syncInc);
        check(clock_model::setMacModClockChorusNoteIndex(chorus,float(index)),"C-group note event accepted");
        check(same(chorus,chorusExpected),"C note direct division preserves phase and differs from E reciprocal at discriminators");
    }
    for(std::size_t i=21;i<std::size(mac_clock_golden::rates);++i)
        check(mac_clock_golden::rates[i].syncHz!=mac_clock_golden::rates[i].noteHz,
              "golden cases distinguish otherwise algebraically equal frequency formulas");
}
static void phases(){
    for(const auto& v:mac_clock_golden::freePhases){
        auto s=seed();s.synced=1;s.freeHertz=bits<float>(v.hz);s.phaseOffset=bits<float>(v.offset);
        auto expected=copy(s);expected.synced=0;expected.syncHertz=bits<float>(0x4003afb8u);
        expected.increment=s.freeHertz/44100.f;expected.phase=bits<float>(v.fused);
        const double seconds=bits<double>(v.seconds);const Position p{0,0,&seconds};
        check(clock_model::setMacModClockSynced(s,0,p),"free sync-toggle event accepted");
        check(bits<std::uint32_t>(s.phase)==v.fused&&v.fused!=v.split,
              "free phase matches fused golden and differs from split multiply/add");
        check(same(s,expected),"free toggle preserves all unrelated bytes");
    }
    {
        const auto& v=mac_clock_golden::subtractionAnchor;
        auto s=seed();s.synced=1;s.freeHertz=bits<float>(v.hz);s.phaseOffset=bits<float>(v.offset);
        const double seconds=bits<double>(v.seconds);const Position p{0,0,&seconds};
        check(clock_model::setMacModClockSynced(s,0,p),"negative-position subtraction anchor accepted");
        check(bits<std::uint32_t>(s.phase)==v.fused&&v.fused==0x3f600000u,
              "F64 subtraction rounds before F32 narrowing at negative-position tie");
    }
    for(const auto& v:mac_clock_golden::syncedPhases){
        auto s=seed();s.periodTicks=v.period;s.phaseOffset=bits<float>(v.offset);
        const double unusedSeconds=std::numeric_limits<double>::quiet_NaN();
        const Position p{v.ticks,v.origin,&unusedSeconds};
        check(clock_model::setMacModClockSynced(s,1,p),"synced phase accepts explicit signed logical ticks");
        check(bits<std::uint32_t>(s.phase)==v.phase,"signed modulo/seek offset matches independent integer golden");
    }
    auto s=seed();s.synced=1;s.phaseOffset=-.25f;
    const Position nullSeconds{0,0,nullptr};
    check(clock_model::setMacModClockSynced(s,0,nullSeconds)&&s.phase==.75f,"null seconds uses zero then negative floor fraction");
    s=seed();s.synced=1;const double seconds=-1.25;const Position negative{0,0,&seconds};
    check(clock_model::setMacModClockSynced(s,0,negative)&&s.phase==0.f,"free negative position wraps through floor");
}
static void unchangedAndRounding(){
    auto s=seed();s.sampleRate=s.freeHertz=s.phaseOffset=std::numeric_limits<float>::quiet_NaN();
    s.tempo=std::numeric_limits<double>::quiet_NaN();s.periodTicks=0;s.synced=1;
    const auto before=copy(s);const double nan=std::numeric_limits<double>::quiet_NaN();
    const Position position{std::numeric_limits<std::int64_t>::max(),std::numeric_limits<std::int64_t>::min(),&nan};
    check(clock_model::setMacModClockSynced(s,1,position)&&same(s,before),"unchanged flag returns before unrelated validation and preserves every byte");
    struct RoundCase{float input;std::int64_t period;};
    const RoundCase cases[]{{-.49f,2000},{.49f,2000},{.5f,3000},{1.5f,4000},{6.5f,12000},{20.49f,288000}};
    for(const auto& c:cases){s=seed();s.phase=bits<float>(0x80000000u);
        check(clock_model::setMacModClockNoteIndex(s,c.input)&&s.periodTicks==c.period
              &&bits<std::uint32_t>(s.phase)==0x80000000u,"note rounds nearest with ties away and preserves negative zero phase");
        s=seed();s.phase=bits<float>(0x80000000u);
        check(clock_model::setMacModClockChorusNoteIndex(s,c.input)&&s.periodTicks==c.period
              &&bits<std::uint32_t>(s.phase)==0x80000000u,"C note rounds nearest ties away and preserves negative zero phase");}
    s=seed();s.synced=0;s.phaseOffset=std::numeric_limits<float>::quiet_NaN();
    check(clock_model::setMacModClockNoteIndex(s,13.f)&&bits<std::uint32_t>(s.increment)==0x37be37c6u,
          "free note selects free Hz and does not validate unused phase offset");
    s=seed();s.synced=0;s.phaseOffset=std::numeric_limits<float>::quiet_NaN();
    check(clock_model::setMacModClockChorusNoteIndex(s,13.f)&&bits<std::uint32_t>(s.increment)==0x37be37c6u,
          "free C note selects free Hz and ignores unused phase offset");
}
static void rejections(){
    const Position position{0,0,nullptr};
    auto rejectSync=[&](State s,std::uint32_t flag,const Position& p){const auto before=copy(s);
        check(!clock_model::setMacModClockSynced(s,flag,p)&&same(s,before),"invalid sync input rejects atomically");};
    auto rejectNote=[&](State s,float index){const auto before=copy(s);
        check(!clock_model::setMacModClockNoteIndex(s,index)&&same(s,before),"invalid note input rejects atomically");
        s=copy(before);check(!clock_model::setMacModClockChorusNoteIndex(s,index)&&same(s,before),"invalid C note input rejects atomically");};
    auto s=seed();rejectSync(s,2,position);s.synced=2;rejectSync(s,1,position);rejectNote(s,13);
    for(float value:{0.f,-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        s=seed();s.sampleRate=value;rejectSync(s,1,position);rejectNote(s,13);
    }
    for(double value:{0.,-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
        s=seed();s.tempo=value;rejectSync(s,1,position);rejectNote(s,13);
    }
    for(float index:{-.5f,20.5f,21.f,1.e30f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})rejectNote(seed(),index);
    for(std::int64_t period:{std::int64_t(0),std::int64_t(-1)}){s=seed();s.periodTicks=period;rejectSync(s,1,position);}
    s=seed();s.phaseOffset=bits<float>(0x5f000000u);rejectSync(s,1,position); // offset is outside int64.
    s=seed();s.phaseOffset=bits<float>(0xdf000000u);rejectSync(s,1,position);
    s=seed();const Position overflow{std::numeric_limits<std::int64_t>::max(),0,nullptr};rejectSync(s,1,overflow);
    const Position underflow{std::numeric_limits<std::int64_t>::min(),1,nullptr};s.phaseOffset=0;rejectSync(s,1,underflow);
    s=seed();s.periodTicks=1;s.phaseOffset=-1.f;const Position addUnderflow{std::numeric_limits<std::int64_t>::min(),0,nullptr};rejectSync(s,1,addUnderflow);
    s=seed();s.periodTicks=1;s.phaseOffset=0;const Position subtractOverflow{std::numeric_limits<std::int64_t>::max(),-1,nullptr};rejectSync(s,1,subtractOverflow);
    s=seed();s.periodTicks=1;s.phaseOffset=bits<float>(0x5f000000u);rejectSync(s,1,position);
    s=seed();s.periodTicks=1;s.phaseOffset=bits<float>(0xdf000000u);
    check(clock_model::setMacModClockSynced(s,1,position)&&s.phase==0.f,"exact -2^63 offset converts safely and is accepted in explicit OWN period1 state");
    s=seed();s.periodTicks=1;s.phaseOffset=bits<float>(0x5effffffu);
    check(clock_model::setMacModClockSynced(s,1,position)&&s.phase==0.f,"greatest F32 below +2^63 remains representable and accepted");
    s=seed();s.synced=1;const double nan=std::numeric_limits<double>::quiet_NaN();const Position badSeconds{0,0,&nan};rejectSync(s,0,badSeconds);
    s=seed();s.synced=1;s.freeHertz=std::numeric_limits<float>::max();const double huge=std::numeric_limits<double>::max();
    const Position overflowPhase{0,0,&huge};rejectSync(s,0,overflowPhase);
    s=seed();s.tempo=std::numeric_limits<double>::max();rejectSync(s,1,position);rejectNote(s,13);
    s=seed();s.sampleRate=std::numeric_limits<float>::min();s.freeHertz=std::numeric_limits<float>::max();
    rejectNote(s,13);s.synced=1;rejectSync(s,0,position);
}
static void narrowingEdges(){
    const Position position{0,0,nullptr};
    for(const auto& v:mac_clock_edges::edges){
        auto s=seed();s.tempo=bits<double>(v.tempo);const auto before=copy(s);
        const bool accepted=clock_model::setMacModClockSynced(s,1,position);
        check(accepted==v.directAccepted,"sync finite-F32 overflow-midpoint decision matches rational oracle");
        auto expected=copy(before);
        if(v.directAccepted){expected.synced=1;expected.syncHertz=bits<float>(v.directHz);
            expected.increment=bits<float>(v.directInc);expected.phase=.25f;}
        check(same(s,expected),"sync narrowing edge preserves exact outputs or rejects every byte");
        for(unsigned group=0;group<2;++group){
            auto note=copy(before);note.synced=1;note.periodTicks=2000;note.phase=bits<float>(0x7fc12345u);
            auto noteExpected=copy(note);
            const bool wanted=group?v.directAccepted:v.reciprocalAccepted;
            if(wanted){noteExpected.periodTicks=48000;noteExpected.syncHertz=bits<float>(group?v.directHz:v.reciprocalHz);
                noteExpected.increment=bits<float>(group?v.directInc:v.reciprocalInc);}
            const bool actual=group?clock_model::setMacModClockChorusNoteIndex(note,13.f):clock_model::setMacModClockNoteIndex(note,13.f);
            check(actual==wanted,"group-specific note narrowing decision matches rational oracle");
            check(same(note,noteExpected),"note narrowing edge preserves raw phase and commits or rejects atomically");
        }
    }
}
static void realtime(){
    auto s=seed();double seconds=.123;Position position{12345,0,&seconds};
    bool accepted=true;track=true;
    for(unsigned i=0;i<100000;++i){
        accepted=clock_model::setMacModClockNoteIndex(s,float(i%21))&&accepted;
        accepted=clock_model::setMacModClockChorusNoteIndex(s,float(i%21))&&accepted;
        accepted=clock_model::setMacModClockSynced(s,i%2,position)&&accepted;
    }
    track=false;
    check(accepted&&allocations==0&&deallocations==0,"100000 iterations count zero ordinary C++ new/delete calls (not malloc/aligned/first-use)");
}
int main(){
    rates();phases();unchangedAndRounding();rejections();narrowingEdges();realtime();
    std::printf("{\"checks\":%u,\"failures\":%u,\"rate_vectors\":25,\"fma_vectors\":4,\"subtraction_anchors\":1,\"tick_vectors\":5,\"narrowing_edges\":%zu,\"rt_iterations\":100000,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,std::size(mac_clock_edges::edges),allocations,deallocations);
    return failures?1:0;
}
