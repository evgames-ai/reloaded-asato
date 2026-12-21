#include "RecoveredMacModWaveModes.hpp"
#include "RecoveredMacModWave.hpp"
#include "../RecoveredModMono.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <new>
#include <stdexcept>

namespace {
namespace mod=reloaded::dsp::mod;
namespace mc=mod::mac;
using Wave=mod::ModCosineWaveState;
using Parameters=mc::MacModWaveModeParameters;
static_assert(sizeof(Wave)==28&&sizeof(mod::ModSlewState)==64&&sizeof(mod::ModMonoState)==19180
    &&sizeof(mod::ModChorusState)==16960&&sizeof(mod::ModTriangleState)==40);
unsigned checks=0,upperOrderDifferences=0,mode0Comparisons=0,sineRows=0,powerRows=0;
int currentRow=-1;
bool tracking=false;
std::size_t allocations=0,deallocations=0;
void require(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
float f(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint32_t w(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
template<class T>T copy(const T& value){T result;std::memcpy(&result,&value,sizeof(T));return result;}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t size,std::size_t alignment=0){
    if(tracking)++allocations;
    void* pointer=nullptr;
    if(alignment){if(posix_memalign(&pointer,alignment,size?size:1))pointer=nullptr;}
    else pointer=std::malloc(size?size:1);
    if(!pointer)throw std::bad_alloc();
    return pointer;
}
void release(void* pointer)noexcept{if(tracking&&pointer)++deallocations;std::free(pointer);}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct CallerFpcr {
    std::uint64_t old;
    explicit CallerFpcr(std::uint64_t value):old(fpcr()){setFpcr(value);}
    ~CallerFpcr(){setFpcr(old);}
};
struct WaveModeVector {
    std::uint32_t mode,source,phaseOffset,previous,wrap,warp,split,triangleGate,triangleExponent,invert;
    std::uint32_t sineReturn,powerReturn,invertAfterProvider;
    std::uint32_t expectedPhase,expectedWrap,providerKind,providerArgument,providerExponent,expectedOutput;
};
#include "WaveModeVectors.inc"
struct Probe {
    Wave* packet=nullptr;
    Wave prefix;
    float* output=nullptr;
    std::uint32_t untouchedOutput=0,kind=0,argument=0,exponent=0,returned=0,invertAfter=0;
    unsigned calls=0;
    bool okay=true,argumentIsNan=false;
};
float supplied(unsigned kind,float argument,float exponent,void* context)noexcept{
    auto& probe=*static_cast<Probe*>(context);
    ++probe.calls;
    probe.okay=probe.okay&&probe.calls==1&&kind==probe.kind
        &&(probe.argumentIsNan?std::isnan(argument):w(argument)==probe.argument)
        &&w(exponent)==probe.exponent&&same(*probe.packet,probe.prefix)
        &&w(*probe.output)==probe.untouchedOutput;
    probe.packet->invert=probe.invertAfter;
    return f(probe.returned);
}
float sine(float argument,void* context)noexcept{return supplied(1,argument,0.f,context);}
float power(float argument,float exponent,void* context)noexcept{return supplied(2,argument,exponent,context);}
Probe makeProbe(Wave& state,float& output,unsigned kind,std::uint32_t argument,std::uint32_t exponent,
    std::uint32_t returned,std::uint32_t invertAfter,float phase=.25f){
    Probe probe;probe.packet=&state;probe.prefix=copy(state);probe.prefix.phase=phase;
    probe.prefix.previousPhase=phase;probe.output=&output;probe.untouchedOutput=w(output);
    probe.kind=kind;probe.argument=argument;probe.exponent=exponent;probe.returned=returned;
    probe.invertAfter=invertAfter;
    return probe;
}
void frozenMath(){
    require(std::size(kWaveModeVectors)==512,"wave corpus census");
    std::array<unsigned,7> counts{};
    for(const auto& vector:kWaveModeVectors){
        ++currentRow;
        Wave state;state.phase=f(0x7fcabcdeu);state.previousPhase=f(vector.previous);
        state.phaseOffset=f(vector.phaseOffset);state.warp=f(vector.warp);state.split=f(vector.split);
        std::memcpy(&state.wrap,&vector.wrap,4);state.invert=vector.invert;
        auto expected=copy(state);expected.phase=expected.previousPhase=f(vector.expectedPhase);
        std::memcpy(&expected.wrap,&vector.expectedWrap,4);
        float output=-13.25f;
        auto probe=makeProbe(state,output,vector.providerKind,vector.providerArgument,vector.providerExponent,
            vector.providerKind==1?vector.sineReturn:vector.powerReturn,vector.invertAfterProvider,
            f(vector.expectedPhase));
        std::memcpy(&probe.prefix.wrap,&vector.expectedWrap,4);
        if(vector.providerKind)expected.invert=vector.invertAfterProvider;
        const Parameters parameters{vector.mode,f(vector.triangleGate),f(vector.triangleExponent)};
        const mc::MacModWaveModeProviders providers{vector.providerKind==1?sine:nullptr,
            vector.providerKind==2?power:nullptr,&probe};
        require(mc::sampleMacModWaveModeWithProviders(f(vector.source),state,parameters,output,providers),
            "finite wave vector rejected");
        require(probe.okay&&probe.calls==(vector.providerKind?1u:0u),"provider arguments/count/prefix differ");
        require(same(state,expected),"wave history or untouched packet bytes differ");
        require(w(output)==vector.expectedOutput,"wave output word differs");
        require(fpcr()==0,"wave changed caller FPCR");
        ++counts.at(vector.mode);
        sineRows+=vector.providerKind==1;powerRows+=vector.providerKind==2;
        if(vector.mode==3&&f(vector.triangleGate)==0.f&&f(vector.expectedPhase)>=f(vector.split)){
            const float numerator=1.f-f(vector.expectedPhase),denominator=1.f-f(vector.split);
            const float wrong=numerator/denominator;
            const float result=(vector.invert&255u)?1.f-wrong:wrong;
            if(w(result)!=vector.expectedOutput)++upperOrderDifferences;
        }
    }
    currentRow=-1;
    require(counts[0]==64&&counts[3]==256&&counts[4]==64&&counts[5]==64&&counts[6]==64
        &&sineRows==64&&powerRows==128,"mode/provider recipe differs");
    require(upperOrderDifferences>0,"corpus lacks triangle upper operation-order witnesses");
}
void earlyRejection(float source,Wave state,Parameters parameters,bool missingSine=false,bool missingPower=false){
    const auto before=copy(state);float output=-13.25f;const auto old=w(output);
    auto probe=makeProbe(state,output,1,0,0,0,0);
    const mc::MacModWaveModeProviders providers{missingSine?nullptr:sine,missingPower?nullptr:power,&probe};
    require(!mc::sampleMacModWaveModeWithProviders(source,state,parameters,output,providers)
        &&same(state,before)&&w(output)==old&&probe.calls==0,"entry rejection changed state/output/called provider");
}
void guardsAndUnusedFields(){
    const float nan=f(0x7fc12345u),inf=std::numeric_limits<float>::infinity();
    for(unsigned mode:{1u,2u,7u,11u,13u,0xffffffffu})earlyRejection(.25f,Wave{},Parameters{mode,0.f,1.f});
    for(float bad:{nan,inf,-inf}){
        earlyRejection(bad,Wave{},Parameters{});
        Wave state;state.phaseOffset=bad;earlyRejection(.25f,state,Parameters{});
        state=Wave{};state.previousPhase=bad;earlyRejection(.25f,state,Parameters{});
        state=Wave{};state.warp=bad;earlyRejection(.25f,state,Parameters{});
        for(unsigned mode:{0u,3u,6u}){
            state=Wave{};state.split=bad;earlyRejection(.25f,state,Parameters{mode,0.f,1.f});
        }
        earlyRejection(.25f,Wave{},Parameters{3,bad,1.f});
        earlyRejection(.25f,Wave{},Parameters{3,1.f,bad});
    }
    Wave overflow;overflow.phaseOffset=-std::numeric_limits<float>::max();
    earlyRejection(std::numeric_limits<float>::max(),overflow,Parameters{});
    earlyRejection(.25f,Wave{},Parameters{},true);
    earlyRejection(.25f,Wave{},Parameters{3,1.f,1.f},false,true);
    for(unsigned mode:{4u,5u,6u})for(unsigned invert:{0x100u,0xffffff01u}){
        Wave state;state.warp=nan;state.split=mode==6?.5f:nan;state.invert=invert;
        float output=-13.25f;
        require(mc::sampleMacModWaveModeWithProviders(.25f,state,Parameters{mode,nan,nan},output,{}),
            "unused poisoned fields/provider rejected");
        const float raw=mode==4?.25f:mode==5?.75f:1.f;
        require(w(output)==w((invert&255u)?1.f-raw:raw)&&state.invert==invert,"invert high bytes became boolean");
    }
    Wave basic;basic.warp=nan;float output=-13.25f;
    require(mc::sampleMacModWaveModeWithProviders(.25f,basic,Parameters{3,-0.f,nan},output,{})
        &&output==.5f,"negative zero gate read power/exponent/warp");
    Wave cosine;auto probe=makeProbe(cosine,output,1,0,0,0,0xffffff00u);
    require(mc::sampleMacModWaveModeWithProviders(.25f,cosine,Parameters{0,nan,nan},output,{sine,nullptr,&probe})
        &&probe.okay&&probe.calls==1&&output==.5f,"mode0 used triangle fields or power");
    Wave fresh;output=-13.25f;
    auto inversion=makeProbe(fresh,output,1,0,0,w(1.f),0xffffff01u);
    require(mc::sampleMacModWaveModeWithProviders(.25f,fresh,Parameters{},output,{sine,nullptr,&inversion})
        &&inversion.okay&&inversion.calls==1&&w(output)==0u&&fresh.invert==0xffffff01u,
        "provider invert change was cached or high bytes misread");
}
void boundaryAndFailurePrefixes(){
    const auto nan=0x7fc12345u;
    for(auto returned:{nan,0x7f800000u})for(unsigned kind:{1u,2u}){
        Wave state;float output=-13.25f;
        auto probe=makeProbe(state,output,kind,kind==1?0u:w(.5f),kind==1?0u:w(1.f),returned,0xffffff01u);
        auto expected=copy(probe.prefix);expected.invert=probe.invertAfter;
        require(!mc::sampleMacModWaveModeWithProviders(.25f,state,Parameters{kind==1?0u:3u,1.f,1.f},output,
            {kind==1?sine:nullptr,kind==2?power:nullptr,&probe})&&probe.okay&&probe.calls==1
            &&same(state,expected)&&output==-13.25f,"late bad return lost history/callback prefix or changed output");
    }
    Wave pole;pole.warp=-2.f;float output=-13.25f;
    auto probe=makeProbe(pole,output,1,0x7f800000u,0,0,0);
    require(mc::sampleMacModWaveModeWithProviders(.25f,pole,Parameters{},output,{sine,nullptr,&probe})
        &&probe.okay&&probe.calls==1&&output==.5f,"computed infinite sine argument rejected before provider");
    pole=Wave{};pole.warp=-2.f;output=-13.25f;
    const auto expected=makeProbe(pole,output,1,0,0,0,0).prefix;
    require(!mc::sampleMacModWaveMode(.25f,pole,Parameters{},output)&&same(pole,expected)&&output==-13.25f,
        "system sinf invalid return changed output or lost committed phase");
    for(float split:{0.f,1.f}){
        Wave state;state.split=split;output=-13.25f;
        auto endpoint=makeProbe(state,output,1,split==0.f?0x3fc90fdbu:0xbfc90fdbu,0,
            split==0.f?w(1.f):w(-1.f),0,0.f);
        require(mc::sampleMacModWaveModeWithProviders(0.f,state,Parameters{},output,{sine,nullptr,&endpoint})
            &&endpoint.okay&&endpoint.calls==1&&output==(split==0.f?1.f:0.f),"split endpoint sine selection differs");
        state=Wave{};state.split=split;output=-13.25f;
        require(mc::sampleMacModWaveModeWithProviders(split==0.f?0.f:.25f,state,Parameters{3,0.f,1.f},output,{})
            &&output==(split==0.f?1.f:.25f),"basic triangle endpoint differs");
    }
    Wave degenerate;degenerate.split=1.f;output=-13.25f;
    auto undefined=makeProbe(degenerate,output,2,0,0,w(1.f),0,1.f);undefined.argumentIsNan=true;
    undefined.prefix.wrap=-1;
    require(mc::sampleMacModWaveModeWithProviders(-f(1u),degenerate,Parameters{3,1.f,0.f},output,{nullptr,power,&undefined})
        &&undefined.okay&&undefined.calls==1&&w(output)==0u,"computed NaN power argument could not produce finite supplied result");
    // This checks classification only; no NaN payload or system powf identity is asserted.
}
void analyticAnchors(){
    const auto caller=fpcr();
    for(unsigned mode:{0u,3u,4u,5u,6u}){
        Wave state;float output=-13.25f;const Parameters parameters{mode,mode==3?1.f:0.f,1.f};
        const float expected=mode==4?.25f:mode==5?.75f:mode==6?1.f:.5f;
        require(mc::sampleMacModWaveMode(.25f,state,parameters,output)&&w(output)==w(expected),"real sinf/powf analytical anchor differs");
        require(fpcr()==caller,"analytical anchor changed caller FPCR");
    }
    for(float gate:{0.f,1.f}){
        Wave state;float output=-13.25f;
        require(mc::sampleMacModWaveMode(.75f,state,Parameters{3,gate,1.f},output)&&output==.5f,
            "upper triangle analytical anchor differs");
    }
    Wave state;float output=-13.25f;
    require(mc::sampleMacModWaveMode(.5f,state,Parameters{6,0.f,1.f},output)&&w(output)==0u,"step equality must choose zero");
    require(fpcr()==caller,"triangle/step anchor changed caller FPCR");
}
void oldMode0AndWarmLeaf(){
    for(unsigned i=0;i<64;++i){
        Wave old;old.warp=.25f;old.split=.375f;old.invert=i&1u;auto state=copy(old);
        float a=-13.25f,b=-13.25f;
        require(mc::sampleMacModWave(static_cast<float>(i)/64.f,old,a)
            &&mc::sampleMacModWaveMode(static_cast<float>(i)/64.f,state,Parameters{},b)
            &&same(old,state)&&w(a)==w(b),"existing bounded mode0 behavior changed");
        ++mode0Comparisons;
    }
    constexpr std::array<unsigned,5> modes{{0,3,4,5,6}};
    Wave state;float output=0.f;bool okay=true;
    for(unsigned i=0;i<32;++i)okay=mc::sampleMacModWaveMode(static_cast<float>(i)/32.f,state,
        Parameters{modes[i%5],static_cast<float>(i&1u),1.f},output)&&okay;
    const auto beforeA=allocations,beforeD=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned block=0;block<32;++block)for(unsigned i=0;i<32;++i){
        const Parameters parameters{modes[(i+block)%5],static_cast<float>((i+block)&1u),1.f};
        okay=mc::sampleMacModWaveMode(static_cast<float>(i)/32.f,state,parameters,output)
            &&std::isfinite(output)&&fpcr()==caller&&okay;
    }
    tracking=false;
    require(okay&&allocations==beforeA&&deallocations==beforeD,"warm wave leaf rejected/allocated/changed FPCR");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    {CallerFpcr mode(0);frozenMath();guardsAndUnusedFields();boundaryAndFailurePrefixes();analyticAnchors();oldMode0AndWarmLeaf();require(fpcr()==0,"FPCR0 changed");}
    {CallerFpcr mode(1ull<<24);analyticAnchors();require(fpcr()==(1ull<<24),"FZ1 changed");}
    std::printf("{\"passed\":true,\"checks\":%u,\"vectors\":%zu,\"expected_words\":3072,\"mock_sine_rows\":%u,\"mock_power_rows\":%u,\"triangle_upper_order_discriminators\":%u,\"old_mode0_comparisons\":%u,\"rt_leaf_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"fz1_analytic_only\":true,\"new_leaf_app_activation\":false,\"native_admission\":false}\n",checks,std::size(kWaveModeVectors),sineRows,powerRows,upperOrderDifferences,mode0Comparisons,allocations,deallocations);
    return 0;
}catch(const std::exception& error){tracking=false;std::fprintf(stderr,"MacModWaveModes OWN FAIL row %d: %s\n",currentRow,error.what());return 1;}}
