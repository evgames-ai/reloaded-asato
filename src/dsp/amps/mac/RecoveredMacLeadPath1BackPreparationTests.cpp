// Explicit numeric prep/back and two-stage OWN composition; no Source runtime.
#include "RecoveredMacLeadPath1BackConditioner.hpp"
#include "RecoveredMacLeadPath1Conditioner.hpp"
#include "RecoveredMacLeadPath1ProjectionReset.hpp"
#include "RecoveredMacLeadPath1Network.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

extern "C" void ownedMacLeadPath1BackMathReference(const float*,const void* const*)noexcept;
extern "C" void ownedMacLeadPath1FrontMathReference(const float*,const void* const*)noexcept;
extern "C" void ownedMacLeadPath1ProjectionResetReference(const void* const*)noexcept;
extern "C" void ownedMacLeadPath1NetworkReference(const float*,float*,const void* const*,float)noexcept;
namespace {
namespace amps=reloaded::dsp::amps;
namespace drives=reloaded::dsp::drives;
namespace mac=amps::mac;
using amps::LeadAlternateFrontModelData;
using amps::LeadAlternateBackModelData;
using Back=LeadAlternateBackModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "../LeadAlternateBackModelData.inc"
#include "MacLeadPath1BackModelPins.inc"
using Audio=std::array<float,32>;
using Digest=std::array<unsigned char,32>;
struct Stage{amps::LeadAlternateState state{};mac::LeadPath1NetworkScratch scratch{};};
struct Pair{Stage front{},back{};};
static_assert(sizeof(Stage)==3040&&sizeof(Pair)==6080);
std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,resets=0,conditions=0,guards=0,pairs=0,snapshots=0,matched=0;
unsigned long long nonzeroTargetWitness=0,prepScratchWitness=0;
void expect(bool ok,const char* msg){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",msg);}}
Digest digest(const void* p,std::size_t n){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(n),d.data());return d;}
std::array<char,65> hex(const Digest& d){std::array<char,65>s{};for(unsigned i=0;i<32;++i)std::snprintf(s.data()+i*2,3,"%02x",d[i]);return s;}
std::uint64_t fpcr(){std::uint64_t r;asm volatile("mrs %0,fpcr":"=r"(r));return r;}
void fpcr(std::uint64_t n){asm volatile("msr fpcr,%0"::"r"(n):"memory");}
struct RestoreFp{std::uint64_t before=fpcr();~RestoreFp(){fpcr(before);}};
template<class T>struct alignas(16)Guarded{
    std::array<unsigned char,64> before{};alignas(16)T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x3b);after.fill(0xd6);}
    bool intact()const{for(auto c:before)if(c!=0x3b)return false;for(auto c:after)if(c!=0xd6)return false;return true;}
};
float word(unsigned i,unsigned seed){
    const auto n=std::uint32_t(1664525u*(i+101u*seed)+1013904223u);
    return static_cast<float>(static_cast<int>((n>>9)&4095u)-2048)*0x1p-13f;
}
Stage initial(unsigned id,bool poison=false){
    Stage s{};
    for(unsigned i=0;i<144;++i){
        s.state.recurrent.targetScale[i]=word(i,id);s.state.recurrent.targetBias[i]=word(i+144,id);
        s.state.recurrent.scale[i]=poison?std::bit_cast<float>(0x7fc12000u+i):word(i+288,id);
        s.state.recurrent.bias[i]=poison?std::bit_cast<float>(0xffc12000u+i):word(i+432,id);
    }
    for(unsigned i=0;i<24;++i)s.state.recurrent.hidden[i]=poison?std::bit_cast<float>(0x7fc22000u+i):word(i+576,id);
    for(unsigned i=0;i<32;++i)s.state.features[i]=poison?std::bit_cast<float>(0xffc22000u+i):word(i+600,id);
    for(unsigned i=0;i<64;++i){s.state.hyperScratch[i]=word(i+632,id);s.scratch[i]=poison?std::bit_cast<float>(0x7fc32000u+i):word(i+696,id);}
    return s;
}
mac::LeadPath1BackInputs rawCase(unsigned id){
    mac::LeadPath1BackInputs r{};
    for(unsigned i=0;i<4;++i){
        if(id==0)r[i]=0.f;
        else if(id==1)r[i]=-0.f;
        else if(id==2)r[i]=std::bit_cast<float>(std::uint32_t(1+i*37)|((i&1u)<<31));
        else if(id<7)r[i]=i==id-3?1.f:0.f;
        else r[i]=word(i,id)*4.f;
    }
    return r;
}
bool currentsZero(const drives::RecurrentState& s){
    for(unsigned i=0;i<144;++i)if(std::bit_cast<std::uint32_t>(s.scale[i])||std::bit_cast<std::uint32_t>(s.bias[i]))return false;
    return true;
}
bool inactivePreserved(const Stage& a,const Stage& b){
    return std::memcmp(a.state.recurrent.hidden.data(),b.state.recurrent.hidden.data(),96)==0
        &&std::memcmp(a.state.features.data(),b.state.features.data(),128)==0
        &&std::memcmp(a.state.hyperScratch.data(),b.state.hyperScratch.data(),256)==0
        &&std::memcmp(a.scratch.data(),b.scratch.data(),256)==0;
}
void referenceReset(const mac::LeadPath1ProjectionView& m,drives::RecurrentState& s){
    const void* p[]{m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        s.targetScale.data(),s.targetBias.data(),s.scale.data(),s.bias.data()};
    ownedMacLeadPath1ProjectionResetReference(p);
}
template<class Model>
void referenceCondition(const float* in,const Model& m,amps::LeadAlternateState& s,bool back){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),
        m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        s.recurrent.targetScale.data(),s.recurrent.targetBias.data()};
    if(back)ownedMacLeadPath1BackMathReference(in,p);else ownedMacLeadPath1FrontMathReference(in,p);
}
void referenceNetwork(const float* in,float* out,const drives::RecurrentWeights& w,Stage& s){
    auto& r=s.state.recurrent;
    const void* p[]{w.input.data(),w.recurrentFirst.data(),w.inputHigher.data(),w.recurrentHigher.data(),
        w.output.data(),w.biases.data(),&w.outputBias,r.targetScale.data(),r.targetBias.data(),r.scale.data(),r.bias.data(),r.hidden.data(),s.scratch.data()};
    ownedMacLeadPath1NetworkReference(in,out,p,.001f);
}
bool finiteWritten(const Stage& s){
    for(float f:s.state.hyperScratch)if(!std::isfinite(f))return false;
    for(float f:s.state.features)if(!std::isfinite(f))return false;
    for(float f:s.state.recurrent.targetScale)if(!std::isfinite(f))return false;
    for(float f:s.state.recurrent.targetBias)if(!std::isfinite(f))return false;return true;
}
void modelIdentity(){
    const auto& m=backData;const auto& n=m.network;
    const void* p[]{n.input.data(),n.recurrentFirst.data(),n.inputHigher.data(),n.recurrentHigher.data(),n.output.data(),n.biases.data(),&n.outputBias,
        m.scaleBias.data(),m.offsetBias.data(),m.hyperWeights.data(),m.hyperBias.data(),m.scaleMatrix.data(),m.offsetMatrix.data()};
    constexpr unsigned sizes[]{96,768,1536,1536,32,576,4,576,576,8704,384,18432,18432};
    for(unsigned i=0;i<13;++i)expect(std::strcmp(hex(digest(p[i],sizes[i])).data(),backFieldSha256[i])==0,"all13 static back model fields exact");
}
template<class Model>
void resetCases(const Model& model,std::uint64_t mode){
    for(unsigned id=0;id<64;++id){
        Guarded<Stage>a,b;const auto before=initial(id,true);a.value=before;b.value=before;
        mac::resetLeadPath1Projection(mac::leadPath1Projection(model),a.value.state.recurrent);
        referenceReset(mac::leadPath1Projection(model),b.value.state.recurrent);++resets;
        expect(std::memcmp(&a.value,&b.value,sizeof(Stage))==0,"reset complete3040B exact independent OWN target-major reference");
        expect(currentsZero(a.value.state.recurrent),"reset currents all positive-zero bits");
        expect(inactivePreserved(a.value,before),"reset preserves hidden/features/hyper/neural scratch payloads");
        expect(a.intact()&&b.intact(),"reset stage canaries intact");expect(fpcr()==mode,"reset preserves caller FPCR");
        for(float f:a.value.state.recurrent.targetScale)nonzeroTargetWitness+=std::bit_cast<std::uint32_t>(f)!=0;
        prepScratchWitness+=std::memcmp(a.value.scratch.data(),before.scratch.data(),256)==0;
    }
}
void backConditions(const Back& model,std::uint64_t mode){
    for(unsigned id=0;id<128;++id){
        Guarded<Stage>a,b;const auto before=initial(id,true);a.value=before;b.value=before;
        Guarded<mac::LeadPath1BackInputs> raw;raw.value=rawCase(id);const auto rawBefore=raw.value;
        referenceCondition(raw.value.data(),model,b.value.state,true);
        expect(mac::updateLeadPath1BackCondition(raw.value,model,a.value.state),"finite Raw4 back accepted");++conditions;
        expect(std::memcmp(&a.value,&b.value,sizeof(Stage))==0,"back conditioner complete3040B exact independent OWN reference");
        expect(std::memcmp(&raw.value,&rawBefore,sizeof(rawBefore))==0,"raw4 input bits preserved");
        expect(std::memcmp(a.value.state.recurrent.scale.data(),before.state.recurrent.scale.data(),576)==0
            &&std::memcmp(a.value.state.recurrent.bias.data(),before.state.recurrent.bias.data(),576)==0
            &&std::memcmp(a.value.state.recurrent.hidden.data(),before.state.recurrent.hidden.data(),96)==0
            &&std::memcmp(a.value.scratch.data(),before.scratch.data(),256)==0,"back update currents/hidden/neural scratch bytes preserved");
        expect(finiteWritten(a.value),"back admitted written fields finite");expect(a.intact()&&b.intact()&&raw.intact(),"back model/state/input canaries");
        expect(fpcr()==mode,"back update preserves FPCR");
    }
}
void guardCases(std::uint64_t mode){
    constexpr std::uint32_t bad[]{0x7fc12345u,0xffc12345u,0x7f800000u,0xff800000u};
    for(unsigned slot=0;slot<4;++slot)for(auto bits:bad){
        Guarded<Stage>s;s.value=initial(slot,true);const auto before=s.value;
        auto in=rawCase(7);in[slot]=std::bit_cast<float>(bits);const auto inBefore=in;
        expect(!mac::updateLeadPath1BackCondition(in,backData,s.value.state),"each nonfinite raw4 slot rejected");++guards;
        expect(std::memcmp(&s.value,&before,sizeof(Stage))==0,"nonfinite guard preserves all stage bytes");
        expect(std::memcmp(&in,&inBefore,sizeof(in))==0&&s.intact(),"nonfinite raw payload/canaries preserved");expect(fpcr()==mode,"nonfinite guard preserves FPCR");
    }
}
void composed(const Back& model,unsigned variant,bool alias,std::uint64_t mode){
    Guarded<Pair>a,b;a.value.front=initial(31);a.value.back=initial(37);b.value=a.value;
    // Exactly the separately observed normal numeric subsequence, supplied OWN
    // state. This is not a claim of whole owner/constructor/warm semantics.
    a.value.front.state.recurrent.hidden.fill(0.f);a.value.back.state.recurrent.hidden.fill(0.f);
    b.value.front.state.recurrent.hidden.fill(0.f);b.value.back.state.recurrent.hidden.fill(0.f);
    mac::resetLeadPath1Projection(mac::leadPath1Projection(frontData),a.value.front.state.recurrent);
    mac::resetLeadPath1Projection(mac::leadPath1Projection(model),a.value.back.state.recurrent);
    referenceReset(mac::leadPath1Projection(frontData),b.value.front.state.recurrent);
    referenceReset(mac::leadPath1Projection(model),b.value.back.state.recurrent);
    for(unsigned block=0;block<32;++block){
        if(block%4==0){
            mac::LeadPath1FrontInputs f{};for(unsigned i=0;i<5;++i)f[i]=float((block/4+i+variant)%9)*.125f;
            const auto cat=(block/4+variant)%8;for(unsigned i=0;i<16;++i)f[5+i]=frontData.embeddings[cat*16+i];
            const auto raw=rawCase(7+block/4+variant);
            expect(mac::updateLeadPath1FrontCondition(f,frontData,a.value.front.state),"front Raw21 composition update");
            expect(mac::updateLeadPath1BackCondition(raw,model,a.value.back.state),"back Raw4 composition update");
            referenceCondition(f.data(),frontData,b.value.front.state,false);referenceCondition(raw.data(),model,b.value.back.state,true);++snapshots;
            expect(std::memcmp(&a.value,&b.value,sizeof(Pair))==0,"complete paired state after explicit condition updates");
            if(block==0)expect(currentsZero(a.value.front.state.recurrent)&&currentsZero(a.value.back.state.recurrent),"real conditioner does not snap zero currents to its targets");
        }
        Guarded<Audio> input,aMid,bMid,aOut,bOut;for(unsigned i=0;i<32;++i)input.value[i]=word(i+block*32,41+variant)*4.f;
        const auto inputBefore=input.value;
        if(alias){
            aOut.value=input.value;bOut.value=input.value;
            mac::processLeadPath1NetworkBlock32(aOut.value.data(),aOut.value.data(),frontData.network,a.value.front.state.recurrent,a.value.front.scratch,.001f);
            referenceNetwork(bOut.value.data(),bOut.value.data(),frontData.network,b.value.front);
            aMid.value=aOut.value;bMid.value=bOut.value;
            mac::processLeadPath1NetworkBlock32(aOut.value.data(),aOut.value.data(),model.network,a.value.back.state.recurrent,a.value.back.scratch,.001f);
            referenceNetwork(bOut.value.data(),bOut.value.data(),model.network,b.value.back);
        }else{
            mac::processLeadPath1NetworkBlock32(input.value.data(),aMid.value.data(),frontData.network,a.value.front.state.recurrent,a.value.front.scratch,.001f);
            referenceNetwork(input.value.data(),bMid.value.data(),frontData.network,b.value.front);
            mac::processLeadPath1NetworkBlock32(aMid.value.data(),aOut.value.data(),model.network,a.value.back.state.recurrent,a.value.back.scratch,.001f);
            referenceNetwork(bMid.value.data(),bOut.value.data(),model.network,b.value.back);
        }
        const bool eq=std::memcmp(&a.value,&b.value,sizeof(Pair))==0&&std::memcmp(&aMid.value,&bMid.value,128)==0&&std::memcmp(&aOut.value,&bOut.value,128)==0;
        expect(eq,"6080B paired state plus both stage audio exact OWN reference");if(eq)++matched;++pairs;
        expect(a.intact()&&b.intact()&&input.intact()&&aMid.intact()&&bMid.intact()&&aOut.intact()&&bOut.intact(),"paired stream all canaries intact");
        expect(std::memcmp(&input.value,&inputBefore,sizeof(Audio))==0,"stream input bytes unchanged");
        expect(finiteWritten(a.value.front)&&finiteWritten(a.value.back),"stream admitted written fields finite");
        for(float x:aOut.value)expect(std::isfinite(x),"output sample finite");expect(fpcr()==mode,"paired stream preserves FPCR");
    }
}
} // namespace
void* operator new(std::size_t n){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;modelIdentity();auto models=std::make_unique<std::array<Guarded<Back>,3>>();for(auto& m:*models)m.value=backData;
    auto& zero=(*models)[1].value;zero.hyperWeights.fill(0.f);zero.hyperBias.fill(0.f);zero.scaleMatrix.fill(0.f);zero.offsetMatrix.fill(0.f);zero.scaleBias.fill(.125f);zero.offsetBias.fill(-.25f);
    auto& m=(*models)[2].value;
    for(unsigned i=0;i<2176;++i)m.hyperWeights[i]=word(i,71);for(unsigned i=0;i<96;++i)m.hyperBias[i]=word(i,73);
    for(unsigned i=0;i<4608;++i){m.scaleMatrix[i]=word(i,79);m.offsetMatrix[i]=word(i,83);}
    for(unsigned i=0;i<144;++i){m.scaleBias[i]=word(i,89);m.offsetBias[i]=word(i,97);}
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Back));const auto frontHash=digest(&frontData,sizeof(frontData));
    auto warm=initial(1);mac::resetLeadPath1Projection(mac::leadPath1Projection(backData),warm.state.recurrent);referenceReset(mac::leadPath1Projection(backData),warm.state.recurrent);
    auto raw=rawCase(7);expect(mac::updateLeadPath1BackCondition(raw,backData,warm.state),"own back tanhf warmup");referenceCondition(raw.data(),backData,warm.state,true);
    Audio in{},out{};mac::processLeadPath1NetworkBlock32(in.data(),out.data(),backData.network,warm.state.recurrent,warm.scratch,.001f);referenceNetwork(in.data(),out.data(),backData.network,warm);
    if(failures)return 1;observeHeap=true;
    for(const auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(mode);expect(fpcr()==mode,"requested FPCR0/FZ1");resetCases(frontData,mode);
        for(const auto& model:*models){resetCases(model.value,mode);backConditions(model.value,mode);for(unsigned v=0;v<2;++v)for(bool alias:{false,true})composed(model.value,v,alias,mode);}
        guardCases(mode);
    }
    observeHeap=false;
    expect(resets==512&&conditions==768&&guards==32&&pairs==768&&matched==768&&snapshots==192,"fixed whole corpus completed");
    expect(nonzeroTargetWitness>0&&prepScratchWitness==512,"neutral targets are not zero currents; neural scratch preserved");expect(news==0&&deletes==0,"zero observed C++ new/delete after preparation");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Back))==hashes[i],"full back model immutable/canaries intact");expect(digest(&frontData,sizeof(frontData))==frontHash,"front model immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"reset_cases\":%llu,\"back_condition_cases\":%llu,\"nonfinite_guards\":%llu,\"paired_stream_blocks\":%llu,\"matched_OWN_pairs\":%llu,\"paired_condition_snapshots\":%llu,\"network_blocks\":%llu,\"stage_frames\":%llu,\"stage_state_bytes\":%zu,\"paired_state_bytes\":%zu,\"paired_bytes_compared\":%llu,\"static_back_model_words\":12913,\"fpcr_modes\":[0,16777216],\"new\":%llu,\"delete\":%llu,\"Original_calls\":0,\"Source_whole_lifecycle_qualified\":false,\"Native_or_app_selected\":false}\n",
        failures?"false":"true",checks,failures,resets,conditions,guards,pairs,matched,snapshots,pairs*2,pairs*64,sizeof(Stage),sizeof(Pair),pairs*(sizeof(Pair)+256),news.load(),deletes.load());
    return failures?1:0;
}
