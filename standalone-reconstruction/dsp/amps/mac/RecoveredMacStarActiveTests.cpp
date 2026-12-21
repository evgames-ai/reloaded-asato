#include "RecoveredMacStarActive.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Mac active wiring tests require Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::GainState;
using reloaded::dsp::amps::StarModelData;
using mac::StarCoreState;using mac::StarNativeControls;
#include "../StarModelData.inc"
static_assert(sizeof(StarCoreState)==1424*4);
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,activeBlocks=0,referenceBlocks=0;
float f32(std::uint32_t bits){float value;std::memcpy(&value,&bits,4);return value;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){setFpcr(value);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
std::uint64_t fingerprint(const void* pointer,std::size_t count){
    auto* bytes=static_cast<const std::uint8_t*>(pointer);std::uint64_t hash=1469598103934665603ull;
    for(std::size_t i=0;i<count;++i){hash^=bytes[i];hash*=1099511628211ull;}return hash;
}
template<class T>struct Guarded {
    std::array<std::uint8_t,64> prefix;
    T value{};
    std::array<std::uint8_t,64> suffix;
    Guarded(){prefix.fill(0xb3);suffix.fill(0x5e);}
    bool intact()const{
        for(auto byte:prefix)if(byte!=0xb3)return false;
        for(auto byte:suffix)if(byte!=0x5e)return false;
        return true;
    }
};
struct GainEnvelope {float sampleRate,milliseconds;GainState gain;};
static_assert(sizeof(GainEnvelope)==20&&offsetof(GainEnvelope,gain)==8);
struct Audio {
    alignas(16) std::array<std::uint8_t,64+12+128+64> storage;
    float* samples;
    explicit Audio(unsigned offset):samples(nullptr){
        storage.fill(0x79);samples=reinterpret_cast<float*>(storage.data()+64+4*offset);
        for(unsigned i=0;i<32;++i)new(samples+i)float(0);
    }
    void load(const std::array<float,32>& values){std::memcpy(samples,values.data(),128);}
    bool intact()const{
        const auto start=std::size_t(reinterpret_cast<const std::uint8_t*>(samples)-storage.data());
        for(std::size_t i=0;i<storage.size();++i)if((i<start||i>=start+128)&&storage[i]!=0x79)return false;
        return true;
    }
};
struct Fixture {
    Guarded<StarCoreState> neural;
    Guarded<GainEnvelope> output,polarity;
};
StarNativeControls controls(unsigned id,unsigned block){
    const float modeValues[]{0,1,2,1.25f};
    const float gains[]{.1f,.55f,1.f};
    const float masters[]{.3f,.8f,f32(0xb01e0000),f32(0x3f800004)};
    return {{gains[(id+block)%3],.2f,.6f,.8f,.35f,masters[(id+block)%4],modeValues[(id+block)%4]}};
}
std::array<float,32> input(unsigned id,unsigned block){
    std::array<float,32> values{};std::uint32_t random=0x5a719c31u+id*7919u+block*104729u;
    for(unsigned i=0;i<32;++i){random=1664525u*random+1013904223u;
        switch((id+block)%4){
            case 0:values[i]=0;break;
            case 1:values[i]=i==0?.5f:0.f;break;
            case 2:values[i]=i&1?.125f:-.125f;break;
            default:values[i]=(float(random>>8)*0x1p-24f-.5f)*.5f;break;
        }
    }return values;
}
// OWN explicit source-order composition of the already-qualified leaves.
// No new original wrapper, independent network model or amplitude fitting.
void explicitComposition(const std::array<float,32>& in,std::array<float,32>& out,
    const StarNativeControls& current,float compensation,Fixture& state){
    for(unsigned i=0;i<32;++i)out[i]=in[i]*f32(0x3eb5aa19);
    expect(mac::updateStarCondition(current,modelData,state.neural.value),"reference finite native currents");
    mac::processStarCoreBlock32(out.data(),out.data(),modelData,state.neural.value);
    for(unsigned i=0;i<32;++i)out[i]=out[i]*compensation;
    for(unsigned i=0;i<32;++i)out[i]=out[i]*f32(0x3fb4ce08);
    mac::processMonoGainBlock32(out.data(),state.output.value.gain);
    mac::processMonoGainBlock32(out.data(),state.polarity.value.gain);++referenceBlocks;
}
Fixture seed(unsigned id){
    Fixture state;const auto current=controls(id,0);
    state.neural.value.recurrent.hidden=modelData.initialHidden;
    expect(mac::updateStarCondition(current,modelData,state.neural.value),"caller prepares cold neural targets");
    state.output.value={48000,20,{.25f,.9f,960}};
    state.polarity.value={44100,100,{1.f,-1.f,4800}};
    if(id%3==1){
        std::uint32_t random=0x1835ab09u+id*191u;
        auto next=[&](){random=1664525u*random+1013904223u;return float(random>>8)*0x1p-23f-1.f;};
        auto& n=state.neural.value;
        for(auto& x:n.condition.currentScale)x=1.f+next()*.125f;
        for(auto& x:n.condition.currentOffset)x=next()*.125f;
        for(auto& x:n.recurrent.hidden)x=next()*.25f;
        for(auto& x:n.recurrent.scratch)x=next()*.125f;
        for(auto& x:n.features)x=next()*.25f;
        for(auto& x:n.hyperScratch)x=next()*.125f;
        state.output.value.gain={.7f,.3f,33};state.polarity.value.gain={-.5f,-1,32.5f};
    } else if(id%3==2){
        for(unsigned block=0;block<3;++block){std::array<float,32> out{};explicitComposition(input(id,block),out,current,.75f,state);}
        state.output.value.gain={.6f,.6f,127};state.polarity.value.gain={-1,-1,0};
    }
    return state;
}
void acceptedCases(std::uint64_t mode){
    const std::uint64_t modelBefore=fingerprint(&modelData,sizeof(modelData));
    constexpr float compensations[]{0,.125f,.75f,1.25f};
    for(unsigned id=0;id<12;++id){
        Fixture prepared=seed(id),inPlace=prepared,disjoint=prepared,reference=prepared;
        const auto timeOut=prepared.output.value,timePolarity=prepared.polarity.value;
        for(unsigned block=0;block<6;++block){
            const auto samples=input(id,block);Guarded<StarNativeControls> current;current.value=controls(id,block);
            const auto savedControls=current.value;const float compensation=compensations[id%4];
            Audio in(id%4),separate((id+1)%4),combined((id+2)%4);in.load(samples);combined.load(samples);
            std::array<float,32> expected{};
            countHeap=true;
            explicitComposition(samples,expected,current.value,compensation,reference);
            const bool acceptedInPlace=mac::processStarActiveBlock32(combined.samples,combined.samples,current.value,compensation,modelData,
                inPlace.neural.value,inPlace.output.value.gain,inPlace.polarity.value.gain);
            const bool acceptedDisjoint=mac::processStarActiveBlock32(in.samples,separate.samples,current.value,compensation,modelData,
                disjoint.neural.value,disjoint.output.value.gain,disjoint.polarity.value.gain);
            activeBlocks+=2;
            countHeap=false;
            expect(acceptedInPlace&&acceptedDisjoint,"in-place and disjoint active calls accepted");
            expect(std::memcmp(combined.samples,expected.data(),128)==0&&std::memcmp(separate.samples,expected.data(),128)==0,"audio matches explicit seven-stage source order exactly");
            expect(std::memcmp(&inPlace.neural.value,&reference.neural.value,sizeof(StarCoreState))==0
                &&std::memcmp(&disjoint.neural.value,&reference.neural.value,sizeof(StarCoreState))==0,"all1424 neural words match explicit composition");
            expect(std::memcmp(&inPlace.output.value,&reference.output.value,20)==0
                &&std::memcmp(&disjoint.output.value,&reference.output.value,20)==0
                &&std::memcmp(&inPlace.polarity.value,&reference.polarity.value,20)==0
                &&std::memcmp(&disjoint.polarity.value,&reference.polarity.value,20)==0,"both gain states and surrounding timings match reference");
            expect(std::memcmp(in.samples,samples.data(),128)==0&&std::memcmp(current.value.data(),savedControls.data(),28)==0,"disjoint input and raw native currents unchanged");
            expect(std::memcmp(&inPlace.output.value,&timeOut,8)==0&&std::memcmp(&inPlace.polarity.value,&timePolarity,8)==0,"caller timing fields never read/reset/rewritten");
            expect(in.intact()&&separate.intact()&&combined.intact()&&current.intact()
                &&inPlace.neural.intact()&&disjoint.neural.intact()&&reference.neural.intact()
                &&inPlace.output.intact()&&disjoint.output.intact()&&inPlace.polarity.intact()&&disjoint.polarity.intact(),"all state/control/audio redzones");
            expect(fpcr()==mode,"active helper inherits/preserves caller FPCR");
        }
        expect(std::memcmp(&prepared.neural.value,&inPlace.neural.value,sizeof(StarCoreState))!=0,"caller prepared state advances,including compensation0");
    }
    expect(fingerprint(&modelData,sizeof(modelData))==modelBefore,"all model words immutable");
}
void guardCases(std::uint64_t mode){
    Fixture state=seed(1);const Fixture before=state;auto current=controls(0,0);
    Audio in(1),out(2);const auto samples=input(1,1);in.load(samples);out.load(samples);
    const auto originalOutput=out.storage,originalInput=in.storage;
    auto call=[&](const float* inputPointer,float* outputPointer,const StarNativeControls& controls,float compensation,GainState& output,GainState& polarity){
        return mac::processStarActiveBlock32(inputPointer,outputPointer,controls,compensation,modelData,state.neural.value,output,polarity);
    };
    auto unchanged=[&](){return std::memcmp(&state.neural.value,&before.neural.value,sizeof(StarCoreState))==0
        &&std::memcmp(&state.output.value,&before.output.value,20)==0&&std::memcmp(&state.polarity.value,&before.polarity.value,20)==0
        &&in.storage==originalInput&&out.storage==originalOutput;};
    expect(!call(nullptr,out.samples,current,1,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"null input rejected atomically");
    expect(!call(in.samples,nullptr,current,1,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"null output rejected atomically");
    alignas(16)std::array<float,33> overlap{};const auto oldOverlap=overlap;
    expect(!call(overlap.data(),overlap.data()+1,current,1,state.output.value.gain,state.polarity.value.gain)
        &&overlap==oldOverlap&&unchanged(),"partial audio overlap rejected before mutation");
    expect(!call(in.samples,out.samples,current,1,state.output.value.gain,state.output.value.gain)&&unchanged(),"same output/polarity GainState rejected before either advance");
    expect(!call(state.neural.value.condition.currentScale.data(),out.samples,current,1,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"input/state alias rejected");
    expect(!call(modelData.network.input.data(),out.samples,current,1,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"audio/model alias rejected");
    const auto saved=current;
    expect(!call(in.samples,current.data(),current,1,state.output.value.gain,state.polarity.value.gain)
        &&std::memcmp(current.data(),saved.data(),28)==0&&unchanged(),"audio/control alias rejected without out-of-bounds access");
    for(float invalid:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){
        expect(!call(in.samples,out.samples,current,invalid,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"nonfinite explicit compensation rejected atomically");
        for(unsigned i=0;i<7;++i){auto bad=current;bad[i]=invalid;
            expect(!call(in.samples,out.samples,bad,1,state.output.value.gain,state.polarity.value.gain)&&unchanged(),"every nonfinite native current rejected atomically");
        }
        auto badOutput=state.output.value.gain;badOutput.remainingSamples=invalid;
        expect(!call(in.samples,out.samples,current,1,badOutput,state.polarity.value.gain)&&unchanged(),"nonfinite gain input rejected before neural/audio mutation");
        in.samples[9]=invalid;const auto badInput=in.storage;
        expect(!call(in.samples,out.samples,current,1,state.output.value.gain,state.polarity.value.gain)
            &&in.storage==badInput&&out.storage==originalOutput
            &&std::memcmp(&state.neural.value,&before.neural.value,sizeof(StarCoreState))==0,"nonfinite audio rejects before output/state mutation");
        in.load(samples);
    }
    expect(fpcr()==mode&&state.neural.intact()&&in.intact()&&out.intact(),"rejections preserve caller FPCR and canaries");
}
}
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;news=0;deletes=0;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x1000000)}){
        setFpcr(mode);expect(fpcr()==mode,"set caller FPCR0/FZ1");acceptedCases(mode);guardCases(mode);
    }
    expect(news==0&&deletes==0,"zero new/delete during accepted processing and explicit reference");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"active_blocks\":%llu,\"explicit_reference_blocks_including_preparation\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_explicit_leaf_composition_wiring\",\"new_original_calls\":0}\n",failures?"false":"true",checks,activeBlocks,referenceBlocks,failures,news.load(),deletes.load());
    return failures?1:0;
}
