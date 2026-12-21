// Isolated OWN C++ versus independently authored OWN A64 arithmetic.
// Static coefficient identity is separate. No Original-runtime comparison.
#include "RecoveredMacLeadPath1Conditioner.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Isolated Mac Lead path1 conditioner test requires Apple ARM64.
#endif
extern "C" void ownedMacLeadPath1FrontMathReference(const float*,const void* const*) noexcept;
namespace {
namespace amps=reloaded::dsp::amps;
namespace mac=amps::mac;
using Model=amps::LeadAlternateFrontModelData;
using amps::LeadAlternateFrontModelData;
using State=amps::LeadAlternateState;
using Inputs=mac::LeadPath1FrontInputs;
#include "../LeadAlternateFrontModelData.inc"
#include "MacLeadPath1ConditionerModelPins.inc"
using Digest=std::array<unsigned char,32>;
std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> allocations{0},deallocations{0};
unsigned long long checks=0,failures=0,calls=0,guardCalls=0,matched=0;
unsigned long long separatelyRoundedWitnessWords=0,nonfiniteSlotMask=0;
void expect(bool ok,const char* message){
    ++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}
}
Digest digest(const void* data,std::size_t bytes){Digest d{};CC_SHA256(data,static_cast<CC_LONG>(bytes),d.data());return d;}
std::array<char,65> hex(const Digest& value){
    std::array<char,65> result{};
    for(unsigned i=0;i<32;++i)std::snprintf(result.data()+2*i,3,"%02x",value[i]);
    return result;
}
std::uint64_t fpcr(){std::uint64_t r;asm volatile("mrs %0,fpcr":"=r"(r));return r;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t value=fpcr();~RestoreFp(){fpcr(value);}};
template<class T>struct alignas(16) Guarded {
    std::array<unsigned char,64> before{};alignas(16) T value{};
    std::array<unsigned char,64> after{};
    Guarded(){before.fill(0xb3);after.fill(0x6d);}
    bool intact()const{for(auto b:before)if(b!=0xb3)return false;for(auto b:after)if(b!=0x6d)return false;return true;}
};
float finiteWord(unsigned i,unsigned seed){
    const auto word=std::uint32_t(1664525u*(i+101u*seed)+1013904223u);
    return static_cast<float>(static_cast<int>((word>>9)&4095u)-2048)*0x1p-13f;
}
Inputs rawCase(unsigned id,const Model& model){
    Inputs in{};
    if(id<8){
        for(unsigned i=0;i<5;++i)in[i]=static_cast<float>((id+i*3)%9)*0.125f;
        for(unsigned i=0;i<16;++i)in[i+5]=model.embeddings[id*16+i];
    }else if(id<29){in[id-8]=1.0f;}
    else if(id==29){for(unsigned i=0;i<21;++i)in[i]=std::bit_cast<float>(std::uint32_t(1+i*113)|((i&1u)<<31));}
    else if(id==30){for(unsigned i=0;i<21;++i)in[i]=std::bit_cast<float>(std::uint32_t((i&1u)<<31));}
    else if(id==31){in.fill(-2.0f);}
    else if(id==32){in.fill(2.0f);}
    else for(unsigned i=0;i<21;++i)in[i]=finiteWord(i,id)*4.0f;
    return in;
}
State initialState(unsigned id){
    static_assert(sizeof(State)==2784);
    State s{};
    for(unsigned i=0;i<144;++i){
        s.recurrent.targetScale[i]=finiteWord(i,id);
        s.recurrent.targetBias[i]=finiteWord(i+144,id);
        // These fields are never read by the conditioner. Preserve payloads,
        // including inactive NaNs and signed zeros, as raw bytes.
        s.recurrent.scale[i]=std::bit_cast<float>(std::uint32_t(0x7fc10000u+i));
        s.recurrent.bias[i]=std::bit_cast<float>(std::uint32_t((i&1u)<<31));
    }
    for(unsigned i=0;i<24;++i)s.recurrent.hidden[i]=finiteWord(i+288,id);
    for(unsigned i=0;i<32;++i)s.features[i]=finiteWord(i+320,id);
    for(unsigned i=0;i<64;++i)s.hyperScratch[i]=finiteWord(i+352,id);
    return s;
}
void reference(const Inputs& in,const Model& m,State& s){
    const void* table[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),
        m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        s.recurrent.targetScale.data(),s.recurrent.targetBias.data()};
    ownedMacLeadPath1FrontMathReference(in.data(),table);
}
bool preserved(const State& a,const State& before){
    return std::memcmp(a.recurrent.scale.data(),before.recurrent.scale.data(),576)==0
        &&std::memcmp(a.recurrent.bias.data(),before.recurrent.bias.data(),576)==0
        &&std::memcmp(a.recurrent.hidden.data(),before.recurrent.hidden.data(),96)==0;
}
bool finiteWritten(const State& s){
    for(float v:s.hyperScratch)if(!std::isfinite(v))return false;
    for(float v:s.features)if(!std::isfinite(v))return false;
    for(float v:s.recurrent.targetScale)if(!std::isfinite(v))return false;
    for(float v:s.recurrent.targetBias)if(!std::isfinite(v))return false;
    return true;
}
void separatelyRoundedFirstLayer(const Inputs& in,const Model& model,const State& fused){
    // A non-degenerate sensitivity witness: the intended Mac FMA chain must
    // differ from independently rounded multiply/add on this actual model.
    // Compare complete final states after all layers with this alternative.
    State other=initialState(19);
    for(unsigned layer=0;layer<3;++layer){
        unsigned n=layer?32:21;
        for(unsigned o=0;o<32;++o){
            float acc=model.hyperBias[layer*32+o];
            for(unsigned i=0;i<n;++i){
                volatile float product=(layer?other.hyperScratch[i]:in[i])*
                    model.hyperWeights[(layer?672+(layer-1)*1024:0)+o*n+i];
                acc=acc+product;
            }
            other.hyperScratch[32+o]=acc;
        }
        for(unsigned o=0;o<32;++o)other.hyperScratch[o]=::tanhf(other.hyperScratch[32+o]);
    }
    for(unsigned i=0;i<64;++i)
        separatelyRoundedWitnessWords+=std::bit_cast<std::uint32_t>(other.hyperScratch[i])
                                    !=std::bit_cast<std::uint32_t>(fused.hyperScratch[i]);
}
void modelIdentity(){
    const void* data[]{frontData.hyperWeights.data(),frontData.hyperBias.data(),frontData.scaleMatrix.data(),
        frontData.offsetMatrix.data(),frontData.scaleBias.data(),frontData.offsetBias.data(),frontData.embeddings.data()};
    constexpr std::size_t sizes[]{10880,384,18432,18432,576,576,512};
    for(unsigned i=0;i<7;++i)
        expect(std::strcmp(hex(digest(data[i],sizes[i])).data(),modelFieldSha256[i])==0,"static qualified conditioner field identity");
}
} // namespace
void* operator new(std::size_t size){
    if(observeHeap.load(std::memory_order_relaxed))++allocations;
    if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;
    modelIdentity();
    auto models=std::make_unique<std::array<Guarded<Model>,3>>();
    for(auto& m:*models)m.value=frontData;
    (*models)[1].value.hyperWeights.fill(0.0f);
    (*models)[1].value.hyperBias.fill(-0.0f);
    (*models)[1].value.scaleMatrix.fill(0.0f);
    (*models)[1].value.offsetMatrix.fill(-0.0f);
    (*models)[1].value.scaleBias.fill(0.125f);
    (*models)[1].value.offsetBias.fill(-0.25f);
    auto& synthetic=(*models)[2].value;
    for(unsigned i=0;i<2720;++i)synthetic.hyperWeights[i]=finiteWord(i,71);
    for(unsigned i=0;i<96;++i)synthetic.hyperBias[i]=finiteWord(i,79);
    for(unsigned i=0;i<4608;++i){synthetic.scaleMatrix[i]=finiteWord(i,83);synthetic.offsetMatrix[i]=finiteWord(i,89);}
    for(unsigned i=0;i<144;++i){synthetic.scaleBias[i]=finiteWord(i,97);synthetic.offsetBias[i]=finiteWord(i,101);}
    std::array<Digest,3> modelHashes{};
    for(unsigned m=0;m<3;++m)modelHashes[m]=digest(&(*models)[m].value,sizeof(Model));
    auto warm=initialState(0);auto raw=rawCase(0,frontData);
    expect(mac::updateLeadPath1FrontCondition(raw,frontData,warm),"own tanhf warmup");
    reference(raw,frontData,warm);
    (void)digest(&warm,sizeof(warm));
    if(failures)return 1;
    observeHeap=true;
    for(const auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(mode);expect(fpcr()==mode,"exact requested FPCR");
        for(unsigned m=0;m<3;++m)for(unsigned id=0;id<128;++id){
            const auto& model=(*models)[m].value;
            Guarded<Inputs> inputs;inputs.value=rawCase(id,model);const auto inputsBefore=inputs.value;
            Guarded<State> actual,expected;
            const auto initial=initialState(id+m*128);
            std::memcpy(&actual.value,&initial,sizeof(State));std::memcpy(&expected.value,&initial,sizeof(State));
            reference(inputs.value,model,expected.value);
            expect(mac::updateLeadPath1FrontCondition(inputs.value,model,actual.value),"finite Raw21 accepted");++calls;
            bool equal=std::memcmp(&actual.value,&expected.value,sizeof(State))==0;
            expect(equal,"all2784 state bytes equal independent OWN A64 math");if(equal)++matched;
            expect(preserved(actual.value,initial),"current coefficients and hidden payload bytes preserved");
            expect(finiteWritten(actual.value),"all admitted written floats finite");
            expect(std::memcmp(&inputs.value,&inputsBefore,sizeof(Inputs))==0,"Raw21 input bytes unchanged");
            expect(actual.intact()&&expected.intact()&&inputs.intact()&&(*models)[m].intact(),"state input model canaries intact");
            expect(fpcr()==mode,"numeric calls preserve caller FPCR");
            if(m==0&&id>=33&&id<41)separatelyRoundedFirstLayer(inputs.value,model,actual.value);
        }
        constexpr std::uint32_t invalid[]{0x7fc12345u,0xffc12345u,0x7f800000u,0xff800000u};
        for(unsigned slot=0;slot<21;++slot)for(auto bits:invalid){
            Guarded<State> state;state.value=initialState(slot);
            Guarded<Inputs> inputs;inputs.value=rawCase(4,frontData);inputs.value[slot]=std::bit_cast<float>(bits);
            const auto stateBefore=state.value;const auto inputsBefore=inputs.value;
            expect(!mac::updateLeadPath1FrontCondition(inputs.value,frontData,state.value),"every nonfinite Raw21 slot rejected");++guardCalls;
            nonfiniteSlotMask|=1ull<<slot;
            expect(std::memcmp(&state.value,&stateBefore,sizeof(State))==0,"nonfinite rejection preserves entire state");
            expect(std::memcmp(&inputs.value,&inputsBefore,sizeof(Inputs))==0,"nonfinite payload input unchanged");
            expect(state.intact()&&inputs.intact(),"nonfinite canaries intact");
            expect(fpcr()==mode,"nonfinite guard preserves FPCR");
        }
    }
    observeHeap=false;
    expect(calls==768&&matched==768&&guardCalls==168&&nonfiniteSlotMask==0x1fffff,"fixed complete corpus and guard coverage");
    expect(separatelyRoundedWitnessWords>0,"actual trained conditioner distinguishes FMA from rounded multiply/add");
    expect(allocations==0&&deallocations==0,"zero observed C++ new/delete after preparation");
    for(unsigned m=0;m<3;++m)expect((*models)[m].intact()&&digest(&(*models)[m].value,sizeof(Model))==modelHashes[m],"entire model unchanged");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"candidate_calls\":%llu,\"matched_OWN_A64_states\":%llu,\"guard_calls\":%llu,\"state_bytes_each\":%zu,\"compared_state_bytes\":%llu,\"fpcr_modes\":[0,16777216],\"separately_rounded_witness_words\":%llu,\"new\":%llu,\"delete\":%llu,\"static_model_words_compared\":12448,\"original_calls\":0,\"Original_runtime_qualified\":false,\"app_selected\":false}\n",
        failures?"false":"true",checks,failures,calls,matched,guardCalls,sizeof(State),calls*sizeof(State),
        separatelyRoundedWitnessWords,allocations.load(),deallocations.load());
    return failures?1:0;
}
