#include "NativeSignalPath.hpp"
#include "mod/RecoveredModChorusLifecycle.hpp"
#include "amps/mac/RecoveredMacMonoGain.hpp"
#include "amps/mac/RecoveredMacGainControls.hpp"
#include "mod/RecoveredModInitialSelection.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

using namespace reloaded::dsp;
namespace reloaded::dsp {
// Inspect the composition boundary without exposing DSP internals to the app.
struct NativeModulationContextTestAccess {
    static const mod::ModChorusState& chorus(const NativeSignalPath& p,unsigned channel){return p.modulation[channel].chorus;}
    static const mod::ModClockState& clock(const NativeSignalPath& p,unsigned channel){return p.modulationClocks[channel];}
    static const mod::ModMonoState& state(const NativeSignalPath& p,unsigned channel){return p.modulation[channel];}
    static mod::ModMonoState& state(NativeSignalPath& p,unsigned channel){return p.modulation[channel];}
    static const mod::mac::MacModChorusRuntimeState& mac(const NativeSignalPath& p,unsigned channel){return p.modulationMac[channel];}
    static mod::mac::MacModChorusRuntimeState& mac(NativeSignalPath& p,unsigned channel){return p.modulationMac[channel];}
    static bool modulationValid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
bool tracking=false;
std::size_t allocations=0,deallocations=0;
unsigned checks=0;
void* allocate(std::size_t bytes,std::size_t alignment=0){
    if(tracking)++allocations;void* result=nullptr;
    if(alignment){if(posix_memalign(&result,alignment,bytes?bytes:1))result=nullptr;}
    else result=std::malloc(bytes?bytes:1);
    if(!result)throw std::bad_alloc();return result;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
void require(bool ok,const char* reason){++checks;if(!ok)throw std::runtime_error(reason);}
using Block=std::array<float,32>;
Block signal(unsigned block){
    Block result{};
    for(unsigned i=0;i<32;++i){const float t=float(block*32+i);result[i]=.012f*std::sin(t*.031f)+.007f*std::cos(t*.017f);}
    return result;
}
bool same(const Block& a,const Block& b){return std::memcmp(a.data(),b.data(),sizeof(a))==0;}
bool finite(const Block& a){return std::all_of(a.begin(),a.end(),[](float x){return std::isfinite(x);});}
NativeSignalParameters parameters(){
    NativeSignalParameters p;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;
    p.monoInput=false;p.modulation={.37f,.72f,2.f,-3.f,0.f};
    p.equalizer.bypassed=true;p.tapeDelay.mix=0;p.reverb.mix=0;
    p.metronome.active=false;p.metronomeTransportPlaying=false;
    return p;
}

#if defined(__APPLE__) && defined(__aarch64__)
namespace mac=mod::mac;
template<class T> std::unique_ptr<T> snapshot(const T& source){
    auto result=std::make_unique<T>();std::memcpy(result.get(),&source,sizeof(T));return result;
}
template<class T> bool sameBytes(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
bool silent(const Block& block){return std::all_of(block.begin(),block.end(),[](float x){return x==0.f;});}

float fromWord(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t word(float value){std::uint32_t result;std::memcpy(&result,&value,4);return result;}
std::array<GainState*,6> renderedGains(mod::ModMonoState& state){
    return {{&state.output,&state.polarity,&state.modelFade[0],&state.modelFade[1],
             &state.processedFade,&state.bypassFade}};
}
void prepareUnitMod(mod::ModMonoState& state,mac::MacModChorusRuntimeState& runtime){
    mod::prepareModMono(48000.f,{0.f,0.f,0.f,0.f,0.f},state);
    // Explicit OWN constant-carrier fixture, not a Source default. Model0's
    // output is1 before the six gain consumers, independent of oscillator phase.
    state.tremolo.voice.output=state.tremolo.voice.baseline=1.f;
    state.tremolo.voice.level=state.tremolo.voice.levelTarget=0.f;
    state.tremolo.voice.increment=0.f;
    state.tremolo.depth={0.f,0.f,0.f};state.tremolo.level={1.f,1.f,0.f};
    state.modelAlignment.samples.fill(1.f);state.bypassAlignment.samples.fill(1.f);
    state.modelAlignment.delaySamples=state.bypassAlignment.delaySamples=0;
    require(mac::prepareMacModChorusSourceSelected(48000.f,0.f,0.f,0.f,0u,runtime),
        "six-gain fixture could not prepare its dormant Mac C owner");
}
void macSixGainConsumerCases(){
    auto state=std::make_unique<mod::ModMonoState>();
    auto runtime=std::make_unique<mac::MacModChorusRuntimeState>();
    Block unit;unit.fill(1.f);
    prepareUnitMod(*state,*runtime);auto baseline=unit;
    require(mod::processModMonoMacClockedBlock32(baseline.data(),*state,*runtime,nullptr)
        &&same(baseline,unit),"constant-carrier fixture did not reach the gain chain as unit PCM");

    // Independent frozen RN witness: each Mac FMA coefficient update rounds
    // upward by3 ULP at.5; the endpoint is a separate FADD advancing by80ULP.
    // The stored endpoint is deliberately different from the last emitted gain.
    for(unsigned slot=0;slot<6;++slot){
        prepareUnitMod(*state,*runtime);
        state->modelFade={{{0.f,0.f,0.f},{0.f,0.f,0.f}}};
        state->processedFade={0.f,0.f,0.f};state->bypassFade={0.f,0.f,0.f};
        if(slot<4)state->processedFade={1.f,1.f,0.f};
        if(slot!=3)state->modelFade[0]={1.f,1.f,0.f};
        auto gains=renderedGains(*state);
        *gains[slot]={.5f,fromWord(0x3f0000f1u),96.f};
        auto expectedGain=*gains[slot];
        const auto legacyState=snapshot(*state);
        auto expected=unit,actual=unit,legacy=unit;
        amps::mac::processMonoGainBlock32(expected.data(),expectedGain);
        require(mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr),
            "six-site Mac wrapper rejected a valid finite witness");
        mod::processModMonoBlock32(legacy.data(),*legacyState);
        for(unsigned i=0;i<32;++i)
            require(word(actual[i])==0x3f000000u+3u*i,"full Mac wrapper lost the frozen32-word coefficient recurrence");
        require(word(actual[1])==0x3f000003u&&word(legacy[1])==0x3f000002u,
            "full wrapper did not distinguish Mac and PE sample1");
        require(same(actual,expected)&&sameBytes(*gains[slot],expectedGain),
            "selected gain consumer differs from qualified helper audio/endpoint");
        require(word(gains[slot]->current)==0x3f000050u
            &&word(gains[slot]->target)==0x3f0000f1u&&gains[slot]->remainingSamples==64.f,
            "wrapper committed running sample31 instead of the separate gain endpoint");
    }

    // Output and polarity are finite gains, not normalized fades. Rejecting
    // their usual negative polarity or an output>1 would narrow the route.
    for(unsigned slot=0;slot<2;++slot)for(float value:{-1.f,2.f}){
        prepareUnitMod(*state,*runtime);*renderedGains(*state)[slot]={value,value,0.f};
        auto actual=unit;
        require(mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr),
            "output/polarity was incorrectly restricted to normalized fade values");
        for(float sample:actual)require(word(sample)==word(value),"finite output/polarity level did not reach wrapper PCM");
    }

    // Composition order: the dry bypass branch is added AFTER processed model
    // gain and processed fade. Applying model gain to the combined wet/dry
    // signal would produce.375 rather than.5 at sample0.
    prepareUnitMod(*state,*runtime);
    state->modelFade[0]={.5f,fromWord(0x3f0000f1u),96.f};
    state->processedFade={.5f,.5f,0.f};state->bypassFade={.25f,.25f,0.f};
    auto modelGain=state->modelFade[0];auto expected=unit,actual=unit;
    amps::mac::processMonoGainBlock32(expected.data(),modelGain);
    for(float& sample:expected){const float processed=sample*.5f;sample=.25f+processed;}
    require(mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr)
        &&same(actual,expected),"model/processed/bypass composition order changed");
    require(word(actual[0])==0x3f000000u&&word(actual[1])==0x3f000002u,
        "outer gain-order analytical anchors differ");

    // Same C profile on both sides: only the outer model gain is active.
    // This checks a real C branch while keeping C's numerical implementation
    // outside the outer-gain oracle and preserving its complete runtime state.
    const mod::ModMonoControls chorusControls{0.f,.5f,1.f,0.f,0.f};
    mod::prepareModMono(48000.f,chorusControls,*state);
    require(mac::prepareMacModChorusSourceSelected(48000.f,0.f,.5f,0.f,0u,*runtime),
        "C-only gain fixture preparation rejected");
    state->modelFade[1]={.5f,fromWord(0x3f0000f1u),96.f};
    const float poison=std::numeric_limits<float>::quiet_NaN();
    state->output={poison,poison,poison};state->polarity={poison,poison,poison};
    const auto dormantOutput=state->output,dormantPolarity=state->polarity;
    auto expectedRuntime=snapshot(*runtime);auto expectedModel=state->modelFade[1];
    mod::ModSourceClock frame;frame.resync=1;frame.seconds=.25;
    expected=unit;actual=unit;
    require(mac::processMacModChorusRuntimeBlock32(expected.data(),*expectedRuntime,&frame),
        "isolated same-profile C core rejected");
    amps::mac::processMonoGainBlock32(expected.data(),expectedModel);
    for(float& sample:expected){sample=0.f+sample;sample=0.f+sample;}
    require(mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,&frame)
        &&same(actual,expected)&&sameBytes(*runtime,*expectedRuntime)
        &&sameBytes(state->modelFade[1],expectedModel),"outer gain route changed the C profile or duplicated its context step");
    require(sameBytes(state->output,dormantOutput)&&sameBytes(state->polarity,dormantPolarity),
        "C-only route inspected or changed dormant output/polarity gains");

    // A pending old selection can commit during public Mode delivery. The
    // entry-C branch must admit dormant gains, then validate them when that
    // delivery makes model0 current before the gain consumer executes.
    state->currentModel=1;state->requestedModel=0;state->modelPending=1;
    mod::setModMonoParameter(mod::ModMonoParameter::mode,2.f,*state);
    actual=unit;
    require(!mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr)
        &&state->currentModel==0&&sameBytes(state->output,dormantOutput)
        &&sameBytes(state->polarity,dormantPolarity),"post-parameter model0 entry failed to guard its newly consumed gains");

    // Every entry gain is guarded before queued parameters or audio mutate.
    // Four fades are normalized; output/polarity permit any finite C/T. A
    // positive remaining count below32 is outside the existing kernel domain.
    for(unsigned slot=0;slot<6;++slot)for(unsigned bad=0;bad<(slot<2?4u:6u);++bad){
        prepareUnitMod(*state,*runtime);
        auto* gain=renderedGains(*state)[slot];
        if(bad==0)gain->current=std::numeric_limits<float>::quiet_NaN();
        if(bad==1)gain->target=std::numeric_limits<float>::infinity();
        if(bad==2)gain->remainingSamples=std::numeric_limits<float>::quiet_NaN();
        if(bad==3)gain->remainingSamples=16.f;
        if(bad==4)gain->current=-.01f;
        if(bad==5)gain->target=1.01f;
        mod::setModMonoParameter(mod::ModMonoParameter::rate,.75f,*state);
        const auto oldState=snapshot(*state);const auto oldRuntime=snapshot(*runtime);
        actual=unit;
        require(!mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr)
            &&same(actual,unit)&&sameBytes(*state,*oldState)&&sameBytes(*runtime,*oldRuntime),
            "invalid gain reached parameter delivery/audio before readiness rejection");
    }
    prepareUnitMod(*state,*runtime);mod::setModMonoParameter(mod::ModMonoParameter::rate,.75f,*state);
    const auto oldState=snapshot(*state);const auto oldRuntime=snapshot(*runtime);
    actual=unit;actual[7]=std::numeric_limits<float>::quiet_NaN();const auto oldAudio=actual;
    require(!mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr)
        &&same(actual,oldAudio)&&sameBytes(*state,*oldState)&&sameBytes(*runtime,*oldRuntime),
        "nonfinite input bypassed pre-parameter Mac wrapper guard");
    prepareUnitMod(*state,*runtime);
    state->modelFade[1]={1.f,1.f,0.f};
    state->modelAlignment.samples.fill(std::numeric_limits<float>::max());
    actual.fill(std::numeric_limits<float>::max());
    require(!mod::processModMonoMacClockedBlock32(actual.data(),*state,*runtime,nullptr),
        "nonfinite model-sum result escaped the Mac wrapper");
}



float targetFromWord(std::uint32_t bits){float result;std::memcpy(&result,&bits,4);return result;}
std::uint32_t targetWord(float value){std::uint32_t result;std::memcpy(&result,&value,4);return result;}
template<class T> std::unique_ptr<T> targetCopy(const T& source){
    auto result=std::make_unique<T>();std::memcpy(result.get(),&source,sizeof(T));return result;
}
template<class T> bool targetSame(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
mod::ModMonoControls targetControls(float mode=0.f,float db=0.f,float bypass=0.f){
    return {0.f,0.f,mode,db,bypass};
}
void targetCold(mod::ModMonoState& state,float mode=0.f,float db=0.f,float bypass=0.f){
    require(mod::prepareModMonoMac(48000.f,targetControls(mode,db,bypass),state),"Mac target cold preparation rejected");
}
void targetRuntime(mod::mac::MacModChorusRuntimeState& runtime,float mode=0.f,float db=0.f){
    require(mod::mac::prepareMacModChorusSourceSelected(48000.f,0.f,0.f,db,mode==2.f?1u:0u,runtime),
        "target-delivery fixture C preparation rejected");
}
void macGainTargetControlCases(){
    constexpr std::uint32_t dbBits=0xc1bf3959u,macLinearBits=0x3d82abd2u,peLinearBits=0x3d82abd3u;
    constexpr std::uint32_t timingBits=0x3fd55554u,macCountBits=0x42c00000u,peCountBits=0x42800000u;
    const float db=targetFromWord(dbBits),customMilliseconds=targetFromWord(timingBits);
    auto state=std::make_unique<mod::ModMonoState>();
    auto runtime=std::make_unique<mod::mac::MacModChorusRuntimeState>();
    Block unit;unit.fill(1.f);

    // Fixed OWN diagnostic words, independent of a posthoc helper comparison.
    // A Mac update on a PE-snapped target is an epsilon duplicate and CANNOT
    // repair its low bit; the new cold path must select Mac from a zero seed.
    mod::prepareModMono(48000.f,targetControls(0.f,db),*state);
    require(targetWord(state->output.current)==peLinearBits&&targetWord(state->output.target)==peLinearBits,
        "frozen PE cold dB discriminator changed");
    auto contaminated=state->output;
    require(amps::mac::setMacGainDecibels(contaminated,state->outputTiming,db)==amps::mac::GainControlUpdate::unchanged
        &&targetWord(contaminated.target)==peLinearBits,"posthoc Mac setter unexpectedly repaired an epsilon-close PE target");
    for(float mode:{0.f,1.f,2.f}){
        targetCold(*state,mode,db);
        require(targetWord(state->output.current)==macLinearBits&&targetWord(state->output.target)==macLinearBits
            &&state->output.remainingSamples==0.f,"Mac cold dB target was inherited from PE preparation");
        require(state->polarity.current==1.f&&state->polarity.target==1.f&&state->polarity.remainingSamples==0.f,
            "Mac cold polarity callback/snap differs");
        require(targetWord(state->gainParameters[0].target)==dbBits&&targetWord(state->gainParameters[0].current)==dbBits
            &&state->gainParameters[0].dirty==0,"cold selected dB was left waiting for a repair callback");
        require(state->outputTiming.sampleRate==48000.f&&state->outputTiming.smoothingMilliseconds==20.f
            &&state->polarityTiming.smoothingMilliseconds==100.f
            &&state->modelFadeTiming.smoothingMilliseconds==50.f&&state->bypassFadeTiming.smoothingMilliseconds==50.f,
            "Mac cold target timing tuple changed");
    }
    require(mod::prepareModMonoMac(48000.f,state->controls,*state)
        &&targetWord(state->output.current)==macLinearBits,"Mac cold prepare lost aliased controls");
    const auto selectedControls=state->controls;
    require(!mod::prepareModMonoMac(44100.f,selectedControls,*state),"Mac full-graph preparation admitted an unsupported sample rate");
    require(!mod::prepareModMonoMac(48000.f,targetControls(.5f,db),*state),"Mac cold preparation admitted a fractional public mode");

    // Actual public output/private polarity delivery while C owns audio:
    // the gain countdown is observable before any output/polarity render.
    for(bool custom:{false,true}){
        targetCold(*state,1.f);targetRuntime(*runtime,1.f);
        if(custom)state->outputTiming.smoothingMilliseconds=state->polarityTiming.smoothingMilliseconds=customMilliseconds;
        auto expectedOutput=state->output,expectedPolarity=state->polarity;
        require(amps::mac::setMacGainDecibels(expectedOutput,state->outputTiming,db)==amps::mac::GainControlUpdate::updated
            &&amps::mac::setMacGainPolarity(expectedPolarity,state->polarityTiming,.5f)==amps::mac::GainControlUpdate::updated,
            "qualified callback fixture failed to change its targets");
        mod::setModMonoParameter(mod::ModMonoParameter::outputDb,db,*state);
        amps::setAmpParameterTarget(state->gainParameters[1],.5f);
        auto audio=unit;
        require(mod::processModMonoMacClockedBlock32(audio.data(),*state,*runtime,nullptr),"Mac private gain callback delivery rejected");
        require(targetWord(state->gainParameters[0].current)==dbBits&&state->gainParameters[1].current==.5f,
            "private gain test did not emit the requested physical values");
        require(targetSame(state->output,expectedOutput)&&targetSame(state->polarity,expectedPolarity),
            "actual private dB/polarity callback used a different target/count graph");
        require(targetWord(state->output.target)==macLinearBits&&state->polarity.target==-1.f
            &&targetWord(state->output.remainingSamples)==(custom?macCountBits:0x44700000u)
            &&targetWord(state->polarity.remainingSamples)==(custom?macCountBits:0x45960000u),
            "private callbacks lost fixed dB, FRINTA or timing words");

        // Both callbacks now receive epsilon duplicates with deliberately bad
        // timing. Their old target BITS and independent counters must survive.
        state->output={.75f,targetFromWord(peLinearBits),77.f};
        state->polarity={-.5f,targetFromWord(0x3f7fffffu),91.f};
        state->outputTiming.smoothingMilliseconds=state->polarityTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
        const auto duplicateOutput=state->output,duplicatePolarity=state->polarity;
        amps::setAmpParameterTarget(state->gainParameters[0],db);
        amps::setAmpParameterTarget(state->gainParameters[1],0.f);
        audio=unit;
        require(mod::processModMonoMacClockedBlock32(audio.data(),*state,*runtime,nullptr)
            &&targetSame(state->output,duplicateOutput)&&targetSame(state->polarity,duplicatePolarity),
            "accepted epsilon duplicate read invalid timing or rewrote target/count bits");
    }

    // Request helpers contain no C owner. Each first request, repeated pending
    // request and reversal must preserve the original directional event order.
    for(unsigned start=0;start<2;++start){
        const unsigned next=1u-start;
        targetCold(*state,float(start));state->modelFadeTiming.smoothingMilliseconds=customMilliseconds;
        auto legacy=targetCopy(*state);
        require(mod::requestModModeMac(float(next),*state),"Mac initial model request rejected");
        mod::requestModMode(float(next),*legacy);
        require(state->currentModel==start&&state->requestedModel==next&&state->modelPending==1
            &&state->modelFade[start].target==0.f&&targetWord(state->modelFade[start].remainingSamples)==macCountBits
            &&targetWord(legacy->modelFade[start].remainingSamples)==peCountBits,
            "model request did not expose fixed Mac96/PE64 timing distinction");
        require(mod::requestModModeMac(float(next),*state)&&state->currentModel==next&&state->modelPending==0
            &&state->modelFade[next].target==1.f&&targetWord(state->modelFade[next].remainingSamples)==macCountBits,
            "repeated model request skipped the previous pending commit");
        targetCold(*state,float(start));state->modelFadeTiming.smoothingMilliseconds=customMilliseconds;
        require(mod::requestModModeMac(float(next),*state)&&mod::requestModModeMac(float(start),*state),
            "Mac pending model reversal rejected");
        require(state->currentModel==next&&state->requestedModel==start&&state->modelPending==1
            &&state->modelFade[next].current==0.f&&state->modelFade[next].target==0.f
            &&targetWord(state->modelFade[next].remainingSamples)==macCountBits,
            "model reversal skipped its up-then-down target sequence");

        targetCold(*state,0.f,0.f,float(start));state->bypassFadeTiming.smoothingMilliseconds=customMilliseconds;
        legacy=targetCopy(*state);
        require(mod::requestModBypassMac(float(next),*state),"Mac initial bypass request rejected");
        mod::requestModBypass(float(next),*legacy);
        auto& outgoing=start?state->bypassFade:state->processedFade;
        const auto& peOutgoing=start?legacy->bypassFade:legacy->processedFade;
        require(state->currentBypass==start&&state->requestedBypass==next&&state->bypassPending==1
            &&outgoing.target==0.f&&targetWord(outgoing.remainingSamples)==macCountBits
            &&targetWord(peOutgoing.remainingSamples)==peCountBits,"bypass request did not use fixed Mac96/PE64 count");
        require(mod::requestModBypassMac(float(next),*state),"Mac repeated bypass request rejected");
        const auto& incoming=next?state->bypassFade:state->processedFade;
        require(state->currentBypass==next&&state->bypassPending==0&&incoming.target==1.f
            &&targetWord(incoming.remainingSamples)==macCountBits,"repeated bypass request skipped pending commit");
        targetCold(*state,0.f,0.f,float(start));state->bypassFadeTiming.smoothingMilliseconds=customMilliseconds;
        require(mod::requestModBypassMac(float(next),*state)&&mod::requestModBypassMac(float(start),*state),
            "Mac pending bypass reversal rejected");
        const auto& reversed=next?state->bypassFade:state->processedFade;
        require(state->currentBypass==next&&state->requestedBypass==start&&state->bypassPending==1
            &&reversed.current==0.f&&reversed.target==0.f&&targetWord(reversed.remainingSamples)==macCountBits,
            "bypass reversal skipped its up-then-down target sequence");
    }

    // A second frozen half-block boundary prevents a fixed96-count substitute
    // from satisfying the first custom-timing witness accidentally.
    targetCold(*state);state->modelFadeTiming.smoothingMilliseconds=targetFromWord(0x403fffffu);
    auto secondLegacy=targetCopy(*state);
    require(mod::requestModModeMac(1.f,*state),"second Mac timing boundary rejected");
    mod::requestModMode(1.f,*secondLegacy);
    require(targetWord(state->modelFade[0].remainingSamples)==0x43200000u
        &&targetWord(secondLegacy->modelFade[0].remainingSamples)==0x43000000u,
        "second timing boundary lost Mac160/PE128 distinction");

    // An unchanged target is accepted even though committing the old request
    // changes selector flags. No invalid timing read is needed in this branch.
    targetCold(*state);state->currentModel=0;state->requestedModel=1;state->modelPending=1;
    state->modelFade[1]={0.f,targetFromWord(0x3f7fffffu),77.f};
    state->modelFadeTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto oldModelGain=state->modelFade[1];
    require(mod::requestModModeMac(1.f,*state)&&state->currentModel==1&&state->modelPending==0
        &&targetSame(state->modelFade[1],oldModelGain),"unchanged model target was treated as rejected or restarted");
    targetCold(*state);state->currentBypass=0;state->requestedBypass=1;state->bypassPending=1;
    state->bypassFade={0.f,targetFromWord(0x3f7fffffu),77.f};
    state->bypassFadeTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto oldBypassGain=state->bypassFade;
    require(mod::requestModBypassMac(1.f,*state)&&state->currentBypass==1&&state->bypassPending==0
        &&targetSame(state->bypassFade,oldBypassGain),"unchanged bypass target was treated as rejected or restarted");

    // All four post-render completion edges must schedule Mac96 AFTER the
    // outgoing render. Consuming the new gain in this block would leave64.
    for(unsigned start=0;start<2;++start){
        const unsigned next=1u-start;
        targetCold(*state,float(start));targetRuntime(*runtime,float(start));
        state->modelFadeTiming.smoothingMilliseconds=customMilliseconds;
        state->currentModel=start;state->requestedModel=next;state->modelPending=1;
        state->modelFade={{{0.f,0.f,0.f},{0.f,0.f,0.f}}};
        auto audio=unit;
        require(mod::processModMonoMacClockedBlock32(audio.data(),*state,*runtime,nullptr)
            &&state->currentModel==next&&state->modelPending==0
            &&state->modelFade[next].target==1.f&&targetWord(state->modelFade[next].remainingSamples)==macCountBits,
            "post-model completion skipped or prematurely rendered Mac target scheduling");
        targetCold(*state,0.f,0.f,float(start));targetRuntime(*runtime);
        state->bypassFadeTiming.smoothingMilliseconds=customMilliseconds;
        state->currentBypass=start;state->requestedBypass=next;state->bypassPending=1;
        state->processedFade=state->bypassFade={0.f,0.f,0.f};
        audio=unit;
        require(mod::processModMonoMacClockedBlock32(audio.data(),*state,*runtime,nullptr),"bypass completion fixture rejected");
        const auto& incoming=next?state->bypassFade:state->processedFade;
        require(state->currentBypass==next&&state->bypassPending==0&&incoming.target==1.f
            &&targetWord(incoming.remainingSamples)==macCountBits,"post-bypass completion used PE timing or consumed the new fade early");
    }

    for(float mode:{0.f,1.f,2.f}){
        auto controls=targetControls(mode,db);mod::ModClockState clock;
        require(mod::prepareModMonoSourceInitialMac48k(controls,*state,clock),"Mac source-initial cold preparation rejected");
        require(targetWord(state->output.current)==macLinearBits&&targetWord(state->output.target)==macLinearBits
            &&state->output.remainingSamples==0.f,"source-initial Mac preparation retained PE cold dB bits");
        const auto& parameter=state->publicParameters[5];
        require(state->currentModel==0&&state->requestedModel==(mode==0.f?0u:1u)
            &&state->modelPending==(mode==0.f?0u:1u)&&state->modelFade[0].current==1.f
            &&state->modelFade[0].target==(mode==0.f?1.f:0.f)
            &&state->modelFade[0].remainingSamples==(mode==0.f?0.f:2400.f),
            "source-initial force did not select Mac targets from the original one-hot seed");
        require(parameter.current==mode&&parameter.target==mode&&parameter.increment==mode
            &&parameter.remaining==0&&parameter.dirty==0,"Mac initial force replaced the parameter increment/step semantics");
    }

    // Rejected is distinct from unchanged. Assert only the failing gain's
    // rollback; selector/earlier parameter state need not be transactional.
    targetCold(*state);state->modelFadeTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto rejectedModel=state->modelFade[0];
    require(!mod::requestModModeMac(1.f,*state)&&targetSame(state->modelFade[0],rejectedModel),
        "changed model target concealed a rejected timing operation");
    targetCold(*state);state->bypassFadeTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto rejectedBypass=state->processedFade;
    require(!mod::requestModBypassMac(1.f,*state)&&targetSame(state->processedFade,rejectedBypass),
        "changed bypass target concealed a rejected timing operation");

    // Native preparation must publish correct selected-preset bits immediately.
    // Then fail a changed output callback only in channel1: channel0 may commit,
    // while both outputs must be silenced and the graph epoch remains latched.
    auto path=std::make_unique<NativeSignalPath>();auto p=parameters();
    p.modulationProfile=NativeModulationProfile::macArm64;p.modulation.outputDb=db;p.modulation.mode=1.f;
    for(bool initial:{false,true}){
        p.sourceInitialModulation=initial;path->prepare(48000.f,p);
        for(unsigned channel=0;channel<2;++channel){
            const auto& outer=NativeModulationContextTestAccess::state(*path,channel);
            require(targetWord(outer.output.current)==macLinearBits&&targetWord(outer.output.target)==macLinearBits
                &&outer.output.remainingSamples==0.f,"Native preset preparation depended on a later Mac output callback");
        }
    }
    p.sourceInitialModulation=false;path->prepare(48000.f,p);
    auto& right=NativeModulationContextTestAccess::state(*path,1);
    right.outputTiming.smoothingMilliseconds=std::numeric_limits<float>::quiet_NaN();
    const auto rejectedOutput=right.output;
    p.modulation.outputDb=0.f;path->setParameters(p);
    auto l=unit,r=unit;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r)
        &&!NativeModulationContextTestAccess::modulationValid(*path),"Mac target callback rejection did not silence/latch Native graph");
    require(targetSame(right.output,rejectedOutput),"rejected right output callback changed its gain");
    require(NativeModulationContextTestAccess::mac(*path,0).voice.timeline.offsetFrames==32
        &&NativeModulationContextTestAccess::mac(*path,1).voice.timeline.offsetFrames==0,
        "callback rejection fixture did not follow a successful left-channel commit");
    right.outputTiming.smoothingMilliseconds=20.f;l=unit;r=unit;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),
        "repairing target timing bypassed the Native rejection latch");
    path->prepare(48000.f,p);l=unit;r=unit;
    require(NativeModulationContextTestAccess::modulationValid(*path)
        &&path->processStereoBlock32(l.data(),r.data()),"fresh Native prepare did not recover target callback rejection");
}


void macProfileCompositionCases(){
    // These are OWN composition checks. The isolated control API is the
    // integration oracle; independent integer fixtures cover its arithmetic.
    auto path=std::make_unique<NativeSignalPath>();
    auto p=parameters();p.modulationProfile=NativeModulationProfile::macArm64;
    p.modulation.mode=1.f;p.sourceInitialModulation=false;
    path->prepare(48000.f,p);
    require(NativeModulationContextTestAccess::modulationValid(*path),"Mac selected preparation rejected valid controls");
    require(&NativeModulationContextTestAccess::mac(*path,0)!=&NativeModulationContextTestAccess::mac(*path,1),"Mac channels share one mutable owner");
    mod::ModSourceClock frame;frame.playing=1;frame.resync=1;
    frame.bpm=91.;frame.seconds=.375;frame.quarterTicks=-9600;
    const auto originalFrame=frame;
    std::array<std::unique_ptr<mac::MacModChorusRuntimeState>,2> expected;
    std::array<std::unique_ptr<mod::ModClockState>,2> legacyClocks;
    for(unsigned channel=0;channel<2;++channel){
        auto& actual=NativeModulationContextTestAccess::mac(*path,channel);
        actual.voice.clock.phaseOffset=channel?.625f:.125f;
        expected[channel]=snapshot(actual);
        legacyClocks[channel]=snapshot(NativeModulationContextTestAccess::clock(*path,channel));
        Block oscillator;
        require(mac::processMacModChorusControl32(oscillator.data(),expected[channel]->voice.clock,
            expected[channel]->voice.timeline,&frame,expected[channel]->rate,expected[channel]->voice.shape),
            "isolated Mac control rejected composition fixture");
    }
    const auto producerBefore=path->modulationTransportContext();
    auto l=signal(200),r=l;
    require(path->processStereoBlock32(l.data(),r.data(),frame),"Mac stereo composition rejected valid frame");
    require(sameBytes(frame,originalFrame),"Mac stereo composition mutated caller frame");
    for(unsigned channel=0;channel<2;++channel){
        const auto& actual=NativeModulationContextTestAccess::mac(*path,channel);
        require(sameBytes(actual.voice.clock,expected[channel]->voice.clock)
            &&sameBytes(actual.voice.timeline,expected[channel]->voice.timeline),"Mac channel context/rate/LFO was skipped, shared, reordered or stepped twice");
        require(actual.voice.timeline.offsetFrames==32,"Mac channel timeline did not advance exactly once");
        require(sameBytes(NativeModulationContextTestAccess::clock(*path,channel),*legacyClocks[channel]),"Mac route advanced the dormant legacy clock");
    }
    require(NativeModulationContextTestAccess::mac(*path,0).voice.clock.phase
        !=NativeModulationContextTestAccess::mac(*path,1).voice.clock.phase,"distinct channel phase owners collapsed");
    require(path->modulationTransportContext().seconds==producerBefore.seconds+32.*(1./48000.),
        "Mac stereo route advanced standalone context more than once");

    // Mono visits only the left owner. Parameter publication still owns two
    // states, but does not consume the right channel's context/audio history.
    p.monoInput=true;path->prepare(48000.f,p);
    const auto dormantRight=snapshot(NativeModulationContextTestAccess::mac(*path,1));
    for(unsigned block=0;block<3;++block){
        l=signal(210+block);r=l;
        require(path->processStereoBlock32(l.data(),r.data()),"Mac mono composition rejected valid block");
        require(sameBytes(NativeModulationContextTestAccess::mac(*path,1),*dormantRight),"mono advanced the dormant right Mac owner");
    }
    require(NativeModulationContextTestAccess::mac(*path,0).voice.timeline.offsetFrames==96,"mono Mac owner did not consume three blocks");

    // Preparing a Mac sidecar does not select Chorus while Tremolo is current.
    p.monoInput=false;p.modulation.mode=0.f;path->prepare(48000.f,p);
    std::array<std::unique_ptr<mac::MacModChorusRuntimeState>,2> dormant;
    for(unsigned channel=0;channel<2;++channel)dormant[channel]=snapshot(NativeModulationContextTestAccess::mac(*path,channel));
    for(unsigned block=0;block<4;++block){
        l=signal(220+block);r=l;
        require(path->processStereoBlock32(l.data(),r.data()),"Tremolo with prepared Mac sidecar rejected");
        for(unsigned channel=0;channel<2;++channel)
            require(sameBytes(NativeModulationContextTestAccess::mac(*path,channel),*dormant[channel]),"unselected Mac Chorus consumed a block");
    }

    // Explicit OWN completed-fade boundary: process CURRENT model first, then
    // commit selection. This is not a native capture or a fitted fade duration.
    p.sourceInitialModulation=true;p.modulation.mode=2.f;path->prepare(48000.f,p);
    for(unsigned channel=0;channel<2;++channel){
        auto& outer=NativeModulationContextTestAccess::state(*path,channel);
        require(outer.currentModel==0&&outer.requestedModel==1,"Mac profile changed source-initial outer selection");
        outer.modelFade[0]={0.f,0.f,0.f};
        dormant[channel]=snapshot(NativeModulationContextTestAccess::mac(*path,channel));
    }
    l=signal(230);r=l;require(path->processStereoBlock32(l.data(),r.data()),"Mac selection boundary rejected");
    for(unsigned channel=0;channel<2;++channel){
        require(NativeModulationContextTestAccess::state(*path,channel).currentModel==1,"completed model0 fade did not commit Chorus");
        require(sameBytes(NativeModulationContextTestAccess::mac(*path,channel),*dormant[channel]),"requested Chorus ran before current-model commit");
    }
    l=signal(231);r=l;require(path->processStereoBlock32(l.data(),r.data()),"newly selected Mac Chorus rejected");
    for(unsigned channel=0;channel<2;++channel)
        require(NativeModulationContextTestAccess::mac(*path,channel).voice.timeline.offsetFrames==32,"newly current Chorus did not start on next block");
    p.modulation.mode=0.f;path->setParameters(p);
    for(unsigned channel=0;channel<2;++channel)NativeModulationContextTestAccess::state(*path,channel).modelFade[1]={0.f,0.f,0.f};
    l=signal(232);r=l;require(path->processStereoBlock32(l.data(),r.data()),"Mac reverse selection boundary rejected");
    for(unsigned channel=0;channel<2;++channel){
        require(NativeModulationContextTestAccess::state(*path,channel).currentModel==0
            &&NativeModulationContextTestAccess::mac(*path,channel).voice.timeline.offsetFrames==64,"current Chorus stopped before reverse transition committed");
        dormant[channel]=snapshot(NativeModulationContextTestAccess::mac(*path,channel));
    }
    l=signal(233);r=l;require(path->processStereoBlock32(l.data(),r.data()),"post-transition Tremolo rejected");
    for(unsigned channel=0;channel<2;++channel)
        require(sameBytes(NativeModulationContextTestAccess::mac(*path,channel),*dormant[channel]),"Chorus kept advancing after current-model exit");

    // Public snapshots traverse the existing scheduler. Compare its delivered
    // private values to isolated Mac setters while model0 still owns audio;
    // no audio/gain advancement can hide a dropped or reordered delivery.
    p=parameters();p.modulationProfile=NativeModulationProfile::macArm64;
    p.modulation.mode=0.f;path->prepare(48000.f,p);
    const float initialRate=NativeModulationContextTestAccess::mac(*path,0).rate;
    const float initialIntensity=NativeModulationContextTestAccess::mac(*path,0).intensity;
    p.modulation.rate=.83f;p.modulation.intensity=.21f;p.modulation.mode=2.f;p.modulation.outputDb=-6.f;
    path->setParameters(p);
    for(unsigned channel=0;channel<2;++channel)
        amps::setAmpParameterTarget(NativeModulationContextTestAccess::state(*path,channel).chorusParameters[4],1.f);
    bool deliveredRate=false,deliveredIntensity=false;
    for(unsigned block=0;block<4;++block){
        for(unsigned channel=0;channel<2;++channel)expected[channel]=snapshot(NativeModulationContextTestAccess::mac(*path,channel));
        l=signal(240+block);r=l;require(path->processStereoBlock32(l.data(),r.data()),"Mac private delivery graph rejected");
        for(unsigned channel=0;channel<2;++channel){
            const auto& outer=NativeModulationContextTestAccess::state(*path,channel);
            const auto& actual=NativeModulationContextTestAccess::mac(*path,channel);
            require(outer.currentModel==0&&outer.requestedModel==1,"private-delivery fixture unexpectedly selected Chorus");
            for(unsigned id:{0u,3u,4u,5u,6u,7u,8u})
                require(mac::setMacModChorusScalarParameter(*expected[channel],id,outer.chorusParameters[id].current),
                    "isolated Mac private callback rejected scheduler value");
            require(sameBytes(actual,*expected[channel]),"scheduler lost/reordered Mac rate, intensity, algorithm, mix or level delivery");
            require(actual.rate==outer.chorusParameters[0].current&&actual.intensity==outer.chorusParameters[3].current,
                "Mac scalar values did not come from delivered private nodes");
            require(actual.mix.mode==1&&actual.algorithm==1,"public mix mode was conflated with private algorithm");
            deliveredRate=deliveredRate||actual.rate!=initialRate;
            deliveredIntensity=deliveredIntensity||actual.intensity!=initialIntensity;
        }
    }
    require(deliveredRate&&deliveredIntensity,"public changes never reached Mac private scalar owner");

    // Warm system-math dispatch and the entire selected Mac graph before
    // measuring only C++ ordinary/aligned new/delete in the steady state.
    p=parameters();p.modulationProfile=NativeModulationProfile::macArm64;p.modulation.mode=1.f;
    path->prepare(48000.f,p);
    for(unsigned block=0;block<8;++block){
        l=signal(260+block);r=l;
        require(path->processStereoBlock32(l.data(),r.data()),"Mac graph warmup rejected");
    }
    const auto allocationsBefore=allocations,deallocationsBefore=deallocations;
    const auto framesBefore=NativeModulationContextTestAccess::mac(*path,0).voice.timeline.offsetFrames;
    bool macRealtimeValid=true;
    tracking=true;
    for(unsigned block=0;block<32;++block){
        l=signal(280+block);r=l;
        macRealtimeValid=path->processStereoBlock32(l.data(),r.data())&&macRealtimeValid;
        macRealtimeValid=finite(l)&&finite(r)&&macRealtimeValid;
        path->setParameters(p);
    }
    tracking=false;
    require(macRealtimeValid&&allocations==allocationsBefore&&deallocations==deallocationsBefore,
        "warmed Mac graph/control snapshots performed C++ allocation or rejected");
    require(NativeModulationContextTestAccess::mac(*path,0).voice.timeline.offsetFrames==framesBefore+32*32,
        "Mac allocation fixture did not execute the selected audio core");

    // A right-channel rejection can follow a successful left commit. Require
    // stereo silence and an epoch latch, not an invented whole-graph rollback.
    p=parameters();p.modulationProfile=NativeModulationProfile::macArm64;p.modulation.mode=1.f;
    path->prepare(48000.f,p);
    NativeModulationContextTestAccess::mac(*path,1).voice.audio.delay.capacities[0]=3;
    const auto rejectedProducer=path->modulationTransportContext();
    l=signal(250);r=l;
    require(!path->processStereoBlock32(l.data(),r.data()),"invalid right Mac delay capacity was accepted");
    require(silent(l)&&silent(r)&&!NativeModulationContextTestAccess::modulationValid(*path),"Mac failure did not silence both channels and latch invalid");
    require(sameBytes(path->modulationTransportContext(),rejectedProducer),"failed Mac graph published next context");
    require(NativeModulationContextTestAccess::mac(*path,0).voice.timeline.offsetFrames==32
        &&NativeModulationContextTestAccess::mac(*path,1).voice.timeline.offsetFrames==0,"fixture did not exercise rejection after the left commit");
    NativeModulationContextTestAccess::mac(*path,1).voice.audio.delay.capacities[0]=4096;
    for(unsigned channel=0;channel<2;++channel)dormant[channel]=snapshot(NativeModulationContextTestAccess::mac(*path,channel));
    l.fill(.1f);r.fill(-.1f);
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),"repairing a field bypassed the Mac rejection latch");
    for(unsigned channel=0;channel<2;++channel)
        require(sameBytes(NativeModulationContextTestAccess::mac(*path,channel),*dormant[channel]),"latched graph continued to advance Mac state");
    path->prepare(48000.f,p);l=signal(251);r=l;
    require(NativeModulationContextTestAccess::modulationValid(*path)
        &&path->processStereoBlock32(l.data(),r.data()),"fresh preparation did not recover Mac validity");

    // An unknown requested arithmetic profile must not silently choose PE.
    p.modulationProfile=static_cast<NativeModulationProfile>(0xff);
    path->setParameters(p);
    const auto unsupportedProducer=path->modulationTransportContext();
    l.fill(.1f);r.fill(-.1f);
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),
        "unknown requested Mod profile did not fail closed");
    require(sameBytes(path->modulationTransportContext(),unsupportedProducer),
        "unsupported Mod profile published a context step");
}
#endif

}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void*p)noexcept{release(p);}void operator delete[](void*p)noexcept{release(p);}
void operator delete(void*p,std::size_t)noexcept{release(p);}void operator delete[](void*p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void*p,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::align_val_t)noexcept{release(p);}
void operator delete(void*p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::size_t,std::align_val_t)noexcept{release(p);}

int main(){try{
    auto a=std::make_unique<NativeSignalPath>(),b=std::make_unique<NativeSignalPath>();
    // Check the exact cold state at the Mod boundary. Other graph nodes
    // retain their own startup ramps even when bypassed, so the graph's first
    // output block is not interchangeable with an isolated Chorus block.
    for(float mode:{1.f,2.f}){
        auto isolated=parameters();isolated.modulation.mode=mode;
        isolated.tapeDelay.active=false;isolated.reverb.active=false;
        a->prepare(48000,isolated);
        auto expectedState=std::make_unique<mod::ModChorusState>();
        mod::ModClockState expectedClock;
        mod::prepareModChorusSourceSelected(48000,isolated.modulation.rate,
            isolated.modulation.intensity,isolated.modulation.outputDb,
            mode==2.f?1u:0u,*expectedState,expectedClock);
        for(unsigned channel=0;channel<2;++channel){
            const auto& actual=NativeModulationContextTestAccess::chorus(*a,channel);
            const auto& clock=NativeModulationContextTestAccess::clock(*a,channel);
            require(std::memcmp(&actual,expectedState.get(),sizeof(actual))==0,"graph did not compose the qualified cold Chorus/Vibrato state");
            require(clock.freeHertz==1.f&&clock.phase==0.f&&clock.increment==1.f/48000.f
                &&clock.timer.offsetFrames==0&&clock.periodTicks==48000,"graph replaced source cold clock anchor");
        }
    }
    // Integration of the separately scoped initial-selector policy. Mode2
    // field words at128/256 samples were observed through normal VST3 APIs;
    // Mode1 exercises the same statically derived selector, not a new capture.
    for(float mode:{1.f,2.f}) {
        auto source=parameters();source.sourceInitialModulation=true;source.modulation.mode=mode;
        a->prepare(48000.f,source);
        for(unsigned channel=0;channel<2;++channel) {
            const auto& state=NativeModulationContextTestAccess::state(*a,channel);
            const auto& parameter=state.publicParameters[5];
            require(state.currentModel==0&&state.requestedModel==1&&state.modelPending==1
                &&state.modelFade[0].current==1.f&&state.modelFade[0].target==0.f
                &&state.modelFade[0].remainingSamples==2400.f,"Graph lost source cold model transition");
            require(parameter.current==mode&&parameter.target==mode&&parameter.increment==mode
                &&parameter.dirty==0&&parameter.remaining==0,"Graph erased the forced Mode increment");
        }
        for(unsigned block=0;block<8;++block) {
            auto l=signal(block),r=l;require(a->processStereoBlock32(l.data(),r.data()),"Source-initial Mod graph rejected a valid block");
            if(block==3||block==7)for(unsigned channel=0;channel<2;++channel) {
                const auto& state=NativeModulationContextTestAccess::state(*a,channel);
                std::uint32_t currentBits;std::memcpy(&currentBits,&state.modelFade[0].current,4);
                require(currentBits==(block==3?1064458432u:1063563648u)
                    &&state.modelFade[0].remainingSamples==(block==3?2272.f:2144.f),"Graph model fade differs from retained endpoint words");
                require(state.currentModel==0&&state.requestedModel==1&&state.modelPending==1
                    &&NativeModulationContextTestAccess::clock(*a,channel).phase==0.f,"Unselected Chorus advanced its clock before source activation");
            }
            a->setParameters(source);
        }
    }
    auto p=parameters();a->prepare(48000,p);b->prepare(48000,p);
    auto before=a->modulationTransportContext();
    require(before.resync==1&&before.playing==0&&before.seconds==0&&before.quarterTicks==0,"fresh standalone transport");
    double seconds=0.;
    for(unsigned block=0;block<16;++block){
        auto l=signal(block),r=l;require(a->processStereoBlock32(l.data(),r.data()),"standalone graph rejected transport");
        seconds+=32.*(1./48000.);const auto& next=a->modulationTransportContext();
        require(next.seconds==seconds&&next.quarterTicks==0&&next.resync==0,"producer must advance once per graph block, including stopped audio");
        require(same(l,r),"same input and context must preserve equal channel histories");
        a->setParameters(p);require(a->modulationTransportContext().seconds==seconds&&a->modulationTransportContext().resync==0,"duplicate UI snapshot must not restart clock");
    }
    p.metronomeTransportPlaying=true;p.metronomeBpm=119.123456;
    a->setParameters(p);before=a->modulationTransportContext();
    require(before.resync==1&&before.seconds==0&&before.quarterTicks==0&&before.playing==1,"local transport start publishes one reset");
    require(before.bpm==double(float(p.metronomeBpm)),"standalone published BPM float narrowing");
    seconds=0.;
    for(unsigned block=0;block<64;++block){
        auto l=signal(block),r=l;a->processStereoBlock32(l.data(),r.data());seconds+=32.*(1./48000.);
        const auto& next=a->modulationTransportContext();
        const auto ticks=std::llround(double((block+1)*32)*std::round(p.metronomeBpm*2880000.)/172800000.);
        require(next.quarterTicks==ticks&&next.seconds==seconds&&next.resync==0,"shared producer time and musical position");
        a->setParameters(p);require(a->modulationTransportContext().resync==0,"running duplicate snapshot must not emit reset");
    }
    p.metronomeTransportPlaying=false;a->setParameters(p);before=a->modulationTransportContext();
    auto l=signal(100),r=l;a->processStereoBlock32(l.data(),r.data());
    require(a->modulationTransportContext().quarterTicks==before.quarterTicks&&a->modulationTransportContext().seconds>before.seconds,"stop holds local PPQ while audio time continues");

    // A real pulse must affect the graph, reach BOTH channels, and leave the
    // caller's snapshot intact. Merely incrementing an unused clock fails this.
    p=parameters();a->prepare(48000,p);b->prepare(48000,p);
    bool changedBySeek=false;
    for(unsigned block=0;block<640;++block){
        auto al=signal(block),ar=al,bl=al,br=al;
        mod::ModSourceClock context;context.bpm=block<320?120.:90.;
        context.seconds=block<320?double(block)*32./48000.:.321+double(block-320)*32./48000.;
        context.quarterTicks=block<320?std::int64_t(block)*64:-12000+std::int64_t(block-320)*48;
        context.resync=block==320;context.playing=1;
        const auto copy=context;
        require(a->processStereoBlock32(al.data(),ar.data(),context)&&b->processStereoBlock32(bl.data(),br.data()),"explicit graph snapshot rejected");
        require(std::memcmp(&context,&copy,sizeof(context))==0,"graph mutated caller transport frame");
        if(!same(al,ar)||!same(bl,br)){
            float da=0,db=0;for(unsigned j=0;j<32;++j){da=std::max(da,std::fabs(al[j]-ar[j]));db=std::max(db,std::fabs(bl[j]-br[j]));}
            std::fprintf(stderr,"channel diagnostic block=%u explicit_max_lr=%g default_max_lr=%g resync=%u seconds=%.17g\n",block,da,db,unsigned(context.resync),context.seconds);
        }
        require(same(al,ar)&&same(bl,br),"resync reached only one channel or a shared clock advanced twice");
        require(finite(al)&&finite(ar),"clocked graph produced nonfinite audio");
        if(block<320)require(same(al,bl),"stopped vs playing without resync changed free oscillator");
        else changedBySeek=changedBySeek||!same(al,bl);
    }
    require(changedBySeek,"explicit seek was not delivered to active Chorus/Vibrato audio");

    // Starting our local transport must trigger the same recovered resync
    // path even when the click itself is disabled.
    a->prepare(48000,p);b->prepare(48000,p);bool changedByRestart=false;
    for(unsigned block=0;block<480;++block){
        if(block==240){auto started=p;started.metronomeTransportPlaying=true;a->setParameters(started);}
        auto al=signal(block),ar=al,bl=al,br=al;
        a->processStereoBlock32(al.data(),ar.data());b->processStereoBlock32(bl.data(),br.data());
        if(block<240)require(same(al,bl),"fresh graphs differ before transport event");
        else changedByRestart=changedByRestart||!same(al,bl);
    }
    require(changedByRestart,"local transport restart did not reach active oscillator");

    before=a->modulationTransportContext();mod::ModSourceClock invalid;
    invalid.seconds=std::numeric_limits<double>::quiet_NaN();l.fill(.1f);r=l;
    require(!a->processStereoBlock32(l.data(),r.data(),invalid),"nonfinite host seconds accepted");
    require(std::all_of(l.begin(),l.end(),[](float x){return x==0;})&&same(l,r),"invalid host context did not silence rejected block");
    require(std::memcmp(&before,&a->modulationTransportContext(),sizeof(before))==0,"rejected block advanced transport");

#if defined(__APPLE__) && defined(__aarch64__)
    macProfileCompositionCases();
    macSixGainConsumerCases();
    macGainTargetControlCases();
#endif

    mod::ModSourceClock context;bool valid=true;
    tracking=true;a->prepare(48000,p);
    for(unsigned block=0;block<2048;++block){
        context.resync=std::uint8_t(block%37==0);context.seconds=double(block)*32./48000.;
        context.quarterTicks=std::int64_t(block)*64;context.bpm=block%2?90.:120.;
        auto al=signal(block),ar=al;valid=a->processStereoBlock32(al.data(),ar.data(),context)&&valid;
        valid=finite(al)&&finite(ar)&&valid;a->setParameters(p);
    }
    tracking=false;
    require(valid&&allocations==0&&deallocations==0,"clocked prepare/context/control/process must be finite and allocate zero");
    std::printf("{\"passed\":true,\"checks\":%u,\"rt_blocks\":2048,\"new_calls\":%zu,\"delete_calls\":%zu,\"seek_changed_audio\":true,\"local_restart_changed_audio\":true}\n",checks,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;}}
