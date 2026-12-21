#include "RecoveredTapeDelay.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>

using namespace reloaded::dsp::timefx::tape;
namespace {
bool tracking=false;std::size_t allocations=0,deallocations=0;unsigned checks=0;
void* allocate(std::size_t n,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
template<class T>bool bytesEqual(const T&a,const T&b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>T get(const TapeDelayObject& o,std::size_t offset){T v;std::memcpy(&v,reinterpret_cast<const unsigned char*>(&o)+offset,sizeof(T));return v;}
template<class T>bool zeros(const T& a){return std::all_of(a.begin(),a.end(),[](auto v){return v==0;});}
bool emptyAudio(const TapeDelayObject&o){
    const auto& c=o.dsp.core;
    if(!zeros(c.feedback)||!zeros(c.modulation.ringStorage))return false;
    if(!std::all_of(c.ring.samples,c.ring.samples+c.ring.size,[](float x){return x==0;}))return false;
    for(const auto& r:o.dsp.latencyRings)if(!zeros(r))return false;
    return true;
}
using Readers=std::array<TapeFractionalReader,4>;
Readers readers(const TapeCoreState& c){Readers r{};for(unsigned j=0;j<4;++j)r[j]=*c.readers[j];return r;}
void feed(RecoveredTapeDelay& fx,unsigned first,unsigned count){
    for(unsigned b=first;b<first+count;++b){std::array<float,32>l{},r{};
        for(unsigned j=0;j<32;++j){const float t=float(b*32+j);l[j]=.03f*std::sin(t*.019f)+.01f*std::cos(t*.031f);r[j]=l[j]*.75f;}
        fx.processBlock32(l.data(),r.data());
        require(std::all_of(l.begin(),l.end(),[](float x){return std::isfinite(x);})&&std::all_of(r.begin(),r.end(),[](float x){return std::isfinite(x);}),"nonfinite public Tape lifecycle audio");
    }
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void*p)noexcept{release(p);}void operator delete[](void*p)noexcept{release(p);}
void operator delete(void*p,std::size_t)noexcept{release(p);}void operator delete[](void*p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void*p,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::align_val_t)noexcept{release(p);}
void operator delete(void*p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::size_t,std::align_val_t)noexcept{release(p);}

int main(){try{
    RecoveredTapeDelay fx;TapeDelaySettings s;s.active=true;s.syncMode=0;s.timeMilliseconds=32;
    s.mode=2;s.mix=.6f;s.feedback=.32f;s.tapeModulation=.73f;s.tapeDrive=.48f;s.treble=.62f;s.bass=.3f;s.width=.75f;
    tracking=true;require(fx.prepare(48000,s),"initial prepare");require(fx.setHostTempo(108.125f),"host tempo setup");
    feed(fx,0,513);
    auto before=fx.state();const auto arenaBefore=fx.saturationArena();const auto readersBefore=readers(before.dsp.core);
    const auto wowIndex=before.dsp.core.modulation.model.wowTableIndex;
    const auto flutterIndex=before.dsp.core.modulation.model.flutterTableIndex;
    require(wowIndex>0&&flutterIndex>0&&before.dsp.core.ring.writeIndex>0&&before.dsp.latencyIndex!=0,"warm fixture did not exercise retained indices");
    require(fx.prepare(48000,fx.settings()),"aliased same-rate prepare");
    const auto& prepared=fx.state();const auto& model=prepared.dsp.core.modulation.model;
    require(model.wowTableIndex==wowIndex&&model.flutterTableIndex==flutterIndex,"same-rate prepare restarted modulation tables");
    require(model.wowPhase==0&&model.flutterPhase==0&&model.wowPointIndex==0&&zeros(model.wowPoints),"prepare did not reset model interpolation");
    for(const auto& f:model.filters)require(zeros(f.history),"prepare retained model filter histories");
    require(bytesEqual(arenaBefore,fx.saturationArena())&&bytesEqual(before.dsp.core.saturation.dcFilter,prepared.dsp.core.saturation.dcFilter),"prepare erased recurrent arena or saturation DC memory");
    require(prepared.dsp.core.ring.writeIndex==before.dsp.core.ring.writeIndex&&prepared.dsp.latencyIndex==before.dsp.latencyIndex,"prepare restarted a preserved cursor");
    require(bytesEqual(readersBefore,readers(prepared.dsp.core)),"same-rate prepare reset reader time histories");
    require(prepared.dsp.core.saturation.startupBlocks==0&&(prepared.dsp.core.saturation.dirty&255u)==1,"prepare saturation startup policy");
    for(unsigned j=0;j<4;++j){require(prepared.dsp.core.heads[j].left.current==before.dsp.core.heads[j].left.current&&prepared.dsp.core.heads[j].right.current==before.dsp.core.heads[j].right.current,"prepare snapped head currents");}
    require(emptyAudio(prepared),"prepare did not clear audio storage");
    require(get<float>(prepared,0x39c)==108.125f,"prepare overwrote separately supplied host tempo");

    // Existing gains are prepared BEFORE new public targets are forced.
    // The new mix must therefore create a ramp, not be snapped immediately.
    const float oldWetTarget=prepared.dsp.wet.target;s.mix=.75f;s.feedback=.8f;
    require(fx.prepare(48000,s),"prepare with new controls");
    require(fx.state().dsp.wet.current==oldWetTarget&&fx.state().dsp.wet.current!=fx.state().dsp.wet.target&&fx.state().dsp.wet.remaining>0,"new public mix was applied before preparation or snapped afterward");
    feed(fx,513,37);auto pending=s;pending.feedback=.11f;require(fx.setSettings(pending),"pending control queue");
    before=fx.state();const auto resetReaders=readers(before.dsp.core);const auto resetArena=fx.saturationArena();
    require(before.dsp.core.modulation.model.wowPhase!=0||before.dsp.core.modulation.model.flutterPhase!=0,"reset fixture lacks nontrivial model phase");
    fx.reset();const auto& reset=fx.state();
    require(bytesEqual(before.controller,reset.controller)&&bytesEqual(before.profileAndTap,reset.profileAndTap),"reset changed controller queues, profiles or tap history");
    require(bytesEqual(before.dsp.core.modulation.model,reset.dsp.core.modulation.model),"reset must preserve the entire wow/flutter model");
    require(bytesEqual(resetArena,fx.saturationArena())&&bytesEqual(before.dsp.core.saturation.dcFilter,reset.dsp.core.saturation.dcFilter),"reset changed nonlinear/DC history");
    require(bytesEqual(resetReaders,readers(reset.dsp.core))&&reset.dsp.core.ring.writeIndex==before.dsp.core.ring.writeIndex&&reset.dsp.latencyIndex==before.dsp.latencyIndex,"reset changed readers or retained cursors");
    require(bytesEqual(before.dsp.core.feedbackGain,reset.dsp.core.feedbackGain),"reset changed feedback gain smoothing");
    require(reset.dsp.core.gate.fastPower==0&&reset.dsp.core.gate.slowPower==0&&reset.dsp.core.gate.envelope==0&&emptyAudio(reset),"reset did not clear detector/audio buffers");
    for(const auto& h:reset.dsp.core.heads)require(h.left.current==h.left.target&&h.right.current==h.right.target&&h.left.remaining==0&&h.right.remaining==0,"reset must snap head gains");
    for(const auto& b:reset.dsp.core.filters.bands)require(zeros(b.filter.history)&&b.gain.current==b.gain.target&&b.gain.remaining==0,"reset band history/gain policy");
    feed(fx,550,64);

    before=fx.state();auto invalid=fx.settings();invalid.timeMilliseconds=15;
    require(!fx.prepare(48000,invalid)&&bytesEqual(before,fx.state()),"invalid prepare mutated live state");
    require(fx.reinitializeForSettings(fx.settings()),"fresh recovery with aliased controls");
    require(fx.state().dsp.core.modulation.model.wowTableIndex==0&&fx.state().dsp.core.modulation.model.flutterTableIndex==0&&fx.state().dsp.core.ring.writeIndex==0&&fx.state().dsp.latencyIndex==0,"explicit fresh recovery did not restart numeric ownership");
    require(zeros(fx.saturationArena().values),"fresh recovery retained recurrent arena");
    feed(fx,614,64);
    for(float fs:{22050.f,44100.f,48000.f,96000.f}){
        require(fx.prepare(fs,s),"rate change fresh storage policy");feed(fx,678,32);
        require(fx.resetForSettings(s),"same-rate settings reset");fx.reset();feed(fx,710,32);
    }
    tracking=false;
    require(allocations==0&&deallocations==0,"public prepare/reset/recovery allocated after construction");
    std::printf("{\"passed\":true,\"checks\":%u,\"new_calls\":%zu,\"delete_calls\":%zu,\"warm_prepare_preserves_tables\":true,\"reset_preserves_model\":true,\"fresh_recovery_distinct\":true}\n",checks,allocations,deallocations);
    return 0;
}catch(const std::exception&e){tracking=false;std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}}
