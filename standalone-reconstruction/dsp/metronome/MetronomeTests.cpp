#include "RecoveredMetronome.hpp"
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>
using namespace reloaded::dsp::metronome;
static bool watch=false;static unsigned allocations=0,deallocations=0;
void* operator new(std::size_t n){if(watch)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(watch&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
double energy(const std::array<float,32>& a){double e=0;for(auto v:a){require(std::isfinite(v),"Nonfinite output");e+=double(v)*v;}return e;}
void run(MetronomeState& state,MetronomeSourceClock& source,std::array<float,32>& l,std::array<float,32>& r){l.fill(0);r.fill(0);require(processMetronomeBlock32(l.data(),r.data(),state,source),"Core rejected valid source");source.resync=0;}
unsigned timing(unsigned subdivision){
    MetronomeState s;MetronomeControls c;c.active=true;c.steps.fill(0);c.noteLength=subdivision;prepareMetronome48k(s,c);MetronomeSourceClock source;source.playing=1;std::array<float,32> l{},r{};
    unsigned tick=0;const unsigned period=24000/(subdivision+1);
    for(unsigned frame=0;tick<8;frame+=32){const auto before=s.currentTick;run(s,source,l,r);if(s.currentTick!=before){const auto age=unsigned(std::uint64_t(s.voices[1].position)>>32);const auto trigger=frame+32-age;require(trigger==tick*period,"Quarter/subdivision physical timing");++tick;}}
    return tick;
}
}
int main(){try{
    unsigned frames=0;for(unsigned n=0;n<4;++n)require(timing(n)==8,"Timing coverage");
    MetronomeState aliased;aliased.controls.soundSet=5;aliased.controls.noteLength=3;aliased.controls.active=true;
    require(prepareMetronome48k(aliased,aliased.controls)&&aliased.controls.soundSet==5&&aliased.controls.noteLength==3&&aliased.controls.active,"Prepare lost aliased selected controls");
    MetronomeState s;MetronomeControls c;c.active=true;c.steps.fill(0);require(prepareMetronome48k(s,c),"Prepare");MetronomeSourceClock source;source.playing=1;std::array<float,32> l{},r{};
    // Seeking to half a quarter schedules the next note after half a quarter;
    // this independently catches floor-versus-ceil in source602fb0.
    source.quarterTicks=24000;source.resync=1;double prefix=0;for(unsigned frame=0;frame<12000;frame+=32){run(s,source,l,r);if(frame+32<=12000)prefix+=energy(l);}
    require(prefix==0.,"Seek produced an early clamped click");run(s,source,l,r);require(s.currentTick==2&&(s.voices[1].position>>32)==32,"Seek next quarter timing");
    // Tempo changes preserve phase:120BPM halfway to beat1 becomes60BPM,
    // so the second click lands at frame36000 instead of restarting a bar.
    prepareMetronome48k(s,c);source={};source.playing=1;unsigned ticks=0;std::uint64_t secondFrame=0;
    for(unsigned frame=0;frame<37000;frame+=32){if(frame==12000)source.bpm=60.;const auto before=s.currentTick;run(s,source,l,r);if(s.currentTick!=before){++ticks;if(ticks==2){const auto age=std::uint64_t(s.voices[1].position)>>32;secondFrame=frame+32-age;break;}}}
    require(ticks==2&&secondFrame==36000,"Tempo update reset musical phase");
    // Trigger mute/transport stop preserve a PCM tail; sound-set changes end
    // existing voices as the original bank callback does.
    prepareMetronome48k(s,c);source={};source.playing=1;for(unsigned i=0;i<8;++i)run(s,source,l,r);
    c.active=false;setMetronomeControls(s,c);source.playing=0;double tail=0;for(unsigned i=0;i<8;++i){run(s,source,l,r);tail+=energy(l);}require(tail>0.,"Stop incorrectly cut active PCM tail");
    c.soundSet=4;setMetronomeControls(s,c);run(s,source,l,r);require(energy(l)+energy(r)==0.,"Bank callback retained previous PCM cursor");
    // Hard pan must silence the opposite channel; triggering gain uses the
    // original cos/sin endpoints, not a second host pan law.
    c.active=true;c.pan=-1.f;prepareMetronome48k(s,c);source={};source.playing=1;double hardLeft=0,hardRight=0;
    for(unsigned i=0;i<40;++i){run(s,source,l,r);hardLeft+=energy(l);hardRight+=energy(r);}require(hardLeft>0.&&hardRight==0.,"Hard-left pan");
    const auto before=s;auto invalid=c;invalid.steps[12]=4;require(!setMetronomeControls(s,invalid),"Invalid step accepted");invalid=c;invalid.pan=std::numeric_limits<float>::quiet_NaN();require(!prepareMetronome48k(s,invalid),"NaN pan accepted");require(std::memcmp(&before,&s,sizeof(s))==0,"Rejected control mutated state");
    source.bpm=std::numeric_limits<double>::infinity();const auto audioBefore=l;require(!processMetronomeBlock32(l.data(),r.data(),s,source),"Nonfinite BPM accepted");require(std::memcmp(&before,&s,sizeof(s))==0&&l==audioBefore,"Rejected source mutated state/audio");
    // Real-time control/event path, including ring-less static PCM storage.
    source={};source.playing=1;c.pan=0;c.soundSet=0;prepareMetronome48k(s,c);watch=true;
    for(unsigned block=0;block<8192;++block){if(block%17==0){c.active=block%51!=0;c.soundSet=(block/17)%6;c.noteLength=(block/17)%4;c.timeSignature=(block/17)%21;c.steps[block%13]=std::uint8_t(block%4);setMetronomeControls(s,c);}source.bpm=40.+double(block%201);source.resync=std::uint8_t(block%109==0);source.quarterTicks=std::int64_t(block%997)*12345;run(s,source,l,r);energy(l);energy(r);frames+=32;}
    watch=false;require(allocations==0&&deallocations==0,"RT allocation/free");
    std::cout<<"{\"PASS\":true,\"timing_events\":32,\"tempo_preserved_second_frame\":"<<secondFrame<<",\"half_quarter_seek_prefix_energy\":"<<prefix<<",\"tail_energy_after_stop\":"<<tail<<",\"hard_left_right_energy\":"<<hardRight<<",\"allocation_watch_frames\":"<<frames<<",\"audio_new\":"<<allocations<<",\"audio_delete\":"<<deallocations<<",\"state_bytes\":"<<sizeof(MetronomeState)<<"}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
