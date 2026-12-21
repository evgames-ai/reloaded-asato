#include "ModAutomationCase.hpp"
#include "RecoveredModMapping.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
using namespace reloaded::dsp;
using namespace reloaded::dsp::mod;
using reloaded::dsp::mod::reference::AutomationCase;
#include "ModMonoGolden.inc"
namespace {
bool watchAllocations=false;
std::size_t allocations=0,deallocations=0;
unsigned checks=0;
bool check(bool condition,const char* message){++checks;if(!condition)std::cerr<<"FAIL: "<<message<<'\n';return condition;}
void* allocate(std::size_t bytes,std::size_t alignment=0){
    if(watchAllocations)++allocations;void*p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,bytes?bytes:1))p=nullptr;}
    else p=std::malloc(bytes?bytes:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void*p)noexcept{if(p&&watchAllocations)++deallocations;std::free(p);}
template<std::size_t N>bool frozen(const std::array<std::uint32_t,N>& input,const std::array<std::uint32_t,N>& expected){
    static_assert(N*4==sizeof(AutomationCase));AutomationCase c;std::memcpy(&c,input.data(),sizeof(c));
    ModMonoState prepared;prepareModMono(c.state.outputTiming.sampleRate,c.state.controls,prepared);
    bool pass=check(std::memcmp(&prepared,&c.state,sizeof(prepared))==0,"preparation frozen from original-oracle input");
    const auto finiteInput=c.samples;
    for(unsigned block=0;block<c.blocks;++block){
        c.samples=finiteInput;
        for(unsigned i=0;i<c.eventCount;++i)if(c.events[i].block==block)
            setModMonoParameter(static_cast<ModMonoParameter>(c.events[i].id),c.events[i].value,c.state);
        processModMonoBlock32(c.samples.data(),c.state);
    }
    const auto* bytes=reinterpret_cast<const std::uint8_t*>(&c);
    for(unsigned i=0;i<N;++i)pass&=check(std::memcmp(bytes+i*4,expected.data()+i,4)==0,"original complete final packet");
    return pass;
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void*p)noexcept{release(p);}void operator delete[](void*p)noexcept{release(p);}
void operator delete(void*p,std::size_t)noexcept{release(p);}void operator delete[](void*p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void*p,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::align_val_t)noexcept{release(p);}
void operator delete(void*p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){
    bool pass=frozen(modInput0,modOutput0)&frozen(modInput1,modOutput1)&frozen(modInput2,modOutput2);
    pass&=check(modSpeedPropertyToNativeRate(-100.f)==0.f&&modSpeedPropertyToNativeRate(.69f)==0.f,"Speed property lower clamp");
    pass&=check(modSpeedPropertyToNativeRate(100.f)==1.f&&modSpeedPropertyToNativeRate(7.19f)==1.f,"Speed property upper clamp");
    pass&=check(normalizeModSpeedProperty(3.92f)==0x1.fcd968p-2f&&modSpeedPropertyToNativeRate(3.92f)==.5f,"Speed property normal then native .01 step");
    GainState scalar{0.f,1.f,32.f},block=scalar;std::array<float,32>audio;audio.fill(1.f);
    pass&=check(advanceModScalarGain(scalar)==.03125f,"scalar smoother emits advanced sample");
    processGainBlock32(audio.data(),block);pass&=check(audio[0]==0.f,"block smoother emits previous sample");
    scalar={1.f-0x1p-20f,1.f,32.f};const auto residual=scalar;advanceModScalarGain(scalar);
    pass&=check(std::memcmp(&scalar,&residual,sizeof(scalar))==0,"scalar epsilon preserves residual/countdown");
    ModBlockRamp ramp;ramp.factor=.03125f;ramp.target=1.f;ramp.current=0.f;ramp.active=1;ramp.epsilon=.001f;
    renderModBlockRamp32(audio.data(),ramp);
    pass&=check(audio[0]==0.f&&audio[31]==.96875f&&ramp.current==.96875f&&ramp.active,"delay ramp retains sample31 endpoint");
    ModDelayState delay;delay.capacities.fill(64);std::array<float,64>ring{};std::array<float,32>controls{};
    audio.fill(0.f);audio[0]=1.f;processModDelayBlock32(audio.data(),controls.data(),ring.data(),delay);
    pass&=check(audio[2]==1.f&&audio[0]==0.f&&audio[1]==0.f,"delay's native control0 reads two samples behind");
    pass&=check(delay.cursors[0]==32&&controls[0]==-1.f,"delay updates cursor and signed controls");

    ModMonoState s;prepareModMono(48000.f,{},s);
    setModMonoParameter(ModMonoParameter::intensity,.3f,s);setModMonoParameter(ModMonoParameter::intensity,.7f,s);
    pass&=check(s.tremolo.depth.target==.5f&&s.publicParameters[4].dirty,"public changes wait for block delivery");
    advanceModMonoParameters(s);
    pass&=check(s.tremolo.depth.target==.7f&&s.tremolo.depth.remainingSamples==480.f&&s.chorus.intensity==.7f,"same-block scheduler coalesces intensity and fans out");
    audio.fill(.125f);processModMonoBlock32(audio.data(),s);const float countdown=s.tremolo.depth.remainingSamples;
    setModMonoParameter(ModMonoParameter::intensity,.7f,s);advanceModMonoParameters(s);
    pass&=check(s.tremolo.depth.remainingSamples==countdown,"duplicate normalized target does not restart scalar ramp");
    prepareModMono(48000.f,{},s);setModMonoParameter(ModMonoParameter::mode,2.f,s);
    audio.fill(0.f);processModMonoBlock32(audio.data(),s);
    pass&=check(s.currentModel==0&&s.requestedModel==1&&s.chorus.mixMode==1&&s.chorus.algorithm==0,"Vibrato selects delay mix without changing hidden algorithm");
    setModMonoParameter(ModMonoParameter::mode,2.f,s);processModMonoBlock32(audio.data(),s);
    pass&=check(s.currentModel==0&&s.modelPending==1,"duplicate mode event does not prematurely commit pending fade");
    for(unsigned i=2;i<74;++i)processModMonoBlock32(audio.data(),s);
    pass&=check(s.currentModel==0&&s.modelFade[0].remainingSamples==32.f,"model fade-out lasts75blocks at48k");
    processModMonoBlock32(audio.data(),s);
    pass&=check(s.currentModel==1&&s.modelPending==0&&s.modelFade[1].remainingSamples==2400.f,"mode commits then starts fade-in");

    for(float fs:{32000.f,44100.f,48000.f,88200.f,96000.f,176400.f,192000.f}){
        ModMonoControls c;c.bypass=1.f;prepareModMono(fs,c,s);
        for(unsigned i=0;i<32;++i)audio[i]=float(int(i)-16)*.015625f+.0078125f;
        const auto before=audio;processModMonoBlock32(audio.data(),s);
        pass&=check(std::memcmp(audio.data(),before.data(),128)==0,"fully bypassed pedal preserves finite dry audio");
        pass&=check(s.tremolo.voice.phase>0.f,"algorithm continues advancing behind outer bypass");
        c.bypass=0.f;c.intensity=0.f;prepareModMono(fs,c,s);audio=before;processModMonoBlock32(audio.data(),s);
        pass&=check(std::memcmp(audio.data(),before.data(),128)==0,"zero-depth Tremolo has unity audio");
    }
    const ModMonoControls custom{.23f,.67f,2.f,-8.f,1.f};ModMonoState separate;prepareModMono(44100.f,custom,separate);
    s.controls=custom;prepareModMono(44100.f,s.controls,s);
    pass&=check(std::memcmp(&s,&separate,sizeof(s))==0,"prepare preserves controls aliased into state");
    prepareModMono(48000.f,{},s);bool finite=true;
    watchAllocations=true;
    prepareModMono(48000.f,s.controls,s);
    for(unsigned blockIndex=0;blockIndex<256;++blockIndex){
        const ModMonoControls c{float(blockIndex%17)/16.f,float(blockIndex%9)/8.f,float(blockIndex%3),float(int(blockIndex%49)-24),float(blockIndex%2)};
        setModMonoControls(c,s);audio.fill(.03125f);processModMonoBlock32(audio.data(),s);
        for(float value:audio)finite=finite&&std::isfinite(value);
    }
    watchAllocations=false;
    pass&=check(allocations==0&&deallocations==0,"prepare/control/process allocate and delete zero objects");
    pass&=check(finite,"bounded audio remains finite through all controls/modes");
    std::cout<<"RecoveredModMono: "<<checks<<" checks, RTnew="<<allocations<<", RTdelete="<<deallocations<<' '<<(pass?"PASS":"FAIL")<<'\n';
    return pass?0:1;
}
