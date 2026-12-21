// Static model identity + independent OWN reference, not Original execution.
#include "RecoveredMacLeadPath1Network.hpp"
#include "RecoveredMacLeadPath1Conditioner.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Mac Lead path1 network test requires Apple ARM64.
#endif
extern "C" void ownedMacLeadPath1NetworkReference(const float*,float*,const void* const*,float) noexcept;
extern "C" void ownedMacLeadPath1FrontMathReference(const float*,const void* const*) noexcept;
namespace {
namespace amps=reloaded::dsp::amps;
namespace drives=reloaded::dsp::drives;
namespace mac=amps::mac;
using amps::LeadAlternateFrontModelData;
using Model=LeadAlternateFrontModelData;
#include "../LeadAlternateFrontModelData.inc"
#include "MacLeadPath1NetworkModelPins.inc"
using Digest=std::array<unsigned char,32>;
using Audio=std::array<float,32>;
struct Snapshot {drives::RecurrentState recurrent{};mac::LeadPath1NetworkScratch scratch{};};
static_assert(sizeof(Snapshot)==2656&&sizeof(drives::RecurrentState)==2400);
std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,isolatedBlocks=0,streamBlocks=0,matched=0;
unsigned long long conditionerSnapshots=0,legacyWitnessWords=0;
void expect(bool ok,const char* msg){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",msg);}}
Digest digest(const void* data,std::size_t size){Digest d{};CC_SHA256(data,static_cast<CC_LONG>(size),d.data());return d;}
std::array<char,65> hex(const Digest& d){std::array<char,65> s{};for(unsigned i=0;i<32;++i)std::snprintf(s.data()+2*i,3,"%02x",d[i]);return s;}
std::uint64_t fpcr(){std::uint64_t n;asm volatile("mrs %0,fpcr":"=r"(n));return n;}
void fpcr(std::uint64_t n){asm volatile("msr fpcr,%0"::"r"(n):"memory");}
struct RestoreFp{std::uint64_t previous=fpcr();~RestoreFp(){fpcr(previous);}};
template<class T>struct alignas(16) Guarded{
    std::array<unsigned char,64> before{};alignas(16) T value{};std::array<unsigned char,64> after{};
    Guarded(){before.fill(0x3b);after.fill(0xd6);}
    bool intact()const{for(auto c:before)if(c!=0x3b)return false;for(auto c:after)if(c!=0xd6)return false;return true;}
};
float finiteWord(unsigned i,unsigned seed){
    const auto word=std::uint32_t(1664525u*(i+101u*seed)+1013904223u);
    return static_cast<float>(static_cast<int>((word>>9)&4095u)-2048)*0x1p-13f;
}
Audio signal(unsigned id,unsigned block=0){
    Audio s{};
    for(unsigned i=0;i<32;++i){
        if(id==0)s[i]=0.f;
        else if(id==1)s[i]=-0.f;
        else if(id==2)s[i]=std::bit_cast<float>(std::uint32_t(1+i*37)|((i&1u)<<31));
        else if(id==3)s[i]=(i==0?1.f:(i==31?-1.f:0.f));
        else if(id==4)s[i]=(i&1u)?-12.f:12.f;
        else s[i]=finiteWord(i+block*32,id)*4.f;
    }
    return s;
}
Snapshot initial(unsigned id){
    Snapshot s{};
    if(id==0)return s;
    for(unsigned i=0;i<144;++i){
        s.recurrent.targetScale[i]=1.f+finiteWord(i,id)*2.f;
        s.recurrent.targetBias[i]=finiteWord(i+144,id);
        s.recurrent.scale[i]=.5f+finiteWord(i+288,id);
        s.recurrent.bias[i]=finiteWord(i+432,id);
    }
    for(unsigned i=0;i<24;++i)s.recurrent.hidden[i]=finiteWord(i+576,id);
    for(unsigned i=0;i<64;++i)s.scratch[i]=finiteWord(i+600,id);
    return s;
}
void reference(const float* in,float* out,const drives::RecurrentWeights& w,Snapshot& s,float step){
    const void* p[]{w.input.data(),w.recurrentFirst.data(),w.inputHigher.data(),w.recurrentHigher.data(),
        w.output.data(),w.biases.data(),&w.outputBias,s.recurrent.targetScale.data(),s.recurrent.targetBias.data(),
        s.recurrent.scale.data(),s.recurrent.bias.data(),s.recurrent.hidden.data(),s.scratch.data()};
    ownedMacLeadPath1NetworkReference(in,out,p,step);
}
void referenceCondition(const mac::LeadPath1FrontInputs& in,const Model& m,amps::LeadAlternateState& s){
    const void* p[]{m.hyperWeights.data(),m.hyperBias.data(),s.hyperScratch.data(),s.features.data(),
        m.scaleMatrix.data(),m.offsetMatrix.data(),m.scaleBias.data(),m.offsetBias.data(),
        s.recurrent.targetScale.data(),s.recurrent.targetBias.data()};
    ownedMacLeadPath1FrontMathReference(in.data(),p);
}
bool finite(const Snapshot& s){
    for(std::size_t i=0;i<sizeof(s);i+=4){float word;std::memcpy(&word,reinterpret_cast<const unsigned char*>(&s)+i,4);if(!std::isfinite(word))return false;}
    return true;
}
bool finite(const Audio& a){for(float f:a)if(!std::isfinite(f))return false;return true;}
void modelIdentity(){
    const auto& n=frontData.network;
    const void* p[]{n.input.data(),n.recurrentFirst.data(),n.inputHigher.data(),n.recurrentHigher.data(),
        n.output.data(),n.biases.data(),&n.outputBias};
    constexpr unsigned sizes[]{96,768,1536,1536,32,576,4};
    for(unsigned i=0;i<7;++i)expect(std::strcmp(hex(digest(p[i],sizes[i])).data(),networkFieldSha256[i])==0,"static Source-bound GRU field bits");
}
void verifyBlock(const Model& m,Guarded<Snapshot>& actual,Guarded<Snapshot>& expected,
    const Audio& input,bool inplace,float rate,std::uint64_t mode,unsigned id){
    const auto targetScale=actual.value.recurrent.targetScale;
    const auto targetBias=actual.value.recurrent.targetBias;
    Guarded<Audio> aIn,bIn,aOut,bOut;aIn.value=input;bIn.value=input;
    aOut.value.fill(-99.f);bOut.value.fill(99.f);
    auto& ao=inplace?aIn:aOut;auto& bo=inplace?bIn:bOut;
    reference(bIn.value.data(),bo.value.data(),m.network,expected.value,rate);
    mac::processLeadPath1NetworkBlock32(aIn.value.data(),ao.value.data(),m.network,
        actual.value.recurrent,actual.value.scratch,rate);
    const bool eq=std::memcmp(&actual.value,&expected.value,sizeof(Snapshot))==0
        &&std::memcmp(&ao.value,&bo.value,sizeof(Audio))==0;
    expect(eq,"entire2656B state and128B audio exact independent OWN A64");if(eq)++matched;
    if(!eq&&failures<12){
        unsigned sd=0,ad=0;
        for(std::size_t i=0;i<sizeof(Snapshot);i+=4)sd+=std::memcmp(reinterpret_cast<const unsigned char*>(&actual.value)+i,reinterpret_cast<const unsigned char*>(&expected.value)+i,4)!=0;
        for(unsigned i=0;i<32;++i)ad+=std::bit_cast<std::uint32_t>(ao.value[i])!=std::bit_cast<std::uint32_t>(bo.value[i]);
        std::fprintf(stderr,"case=%u FPCR=%llx rate=%a inplace=%d state_diff=%u audio_diff=%u\n",id,static_cast<unsigned long long>(mode),rate,inplace,sd,ad);
    }
    expect(std::memcmp(actual.value.recurrent.targetScale.data(),targetScale.data(),576)==0
        &&std::memcmp(actual.value.recurrent.targetBias.data(),targetBias.data(),576)==0,"all288 target words read-only");
    expect(inplace||(std::memcmp(&aIn.value,&input,sizeof(Audio))==0&&std::memcmp(&bIn.value,&input,sizeof(Audio))==0),"disjoint input audio unchanged");
    expect(actual.intact()&&expected.intact()&&aIn.intact()&&bIn.intact()&&aOut.intact()&&bOut.intact(),"all state/audio canaries intact");
    expect(finite(actual.value)&&finite(ao.value),"admitted complete state/audio finite");
    expect(fpcr()==mode,"processing preserves caller FPCR");
}
void legacyWitness(const Model& model,std::uint64_t mode){
    auto s=initial(13);auto old=s.recurrent;auto input=signal(9);Audio actual{};
    mac::processLeadPath1NetworkBlock32(input.data(),actual.data(),model.network,s.recurrent,s.scratch,.001f);
    auto legacy=input;drives::processRecurrentBlock32(legacy.data(),model.network,old);
    for(unsigned i=0;i<32;++i)legacyWitnessWords+=std::bit_cast<std::uint32_t>(actual[i])!=std::bit_cast<std::uint32_t>(legacy[i]);
    for(unsigned i=0;i<24;++i)legacyWitnessWords+=std::bit_cast<std::uint32_t>(s.recurrent.hidden[i])!=std::bit_cast<std::uint32_t>(old.hidden[i]);
    expect(fpcr()==mode,"legacy sensitivity witness preserves FPCR");
}
} // namespace
void* operator new(std::size_t size){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;modelIdentity();
    auto models=std::make_unique<std::array<Guarded<Model>,3>>();
    for(auto& m:*models)m.value=frontData;
    (*models)[1].value.network=drives::RecurrentWeights{};(*models)[1].value.network.outputBias=.125f;
    auto& w=(*models)[2].value.network;
    for(unsigned i=0;i<24;++i)w.input[i]=finiteWord(i,5);
    for(unsigned i=0;i<192;++i)w.recurrentFirst[i]=finiteWord(i,7);
    for(unsigned i=0;i<384;++i){w.inputHigher[i]=finiteWord(i,11);w.recurrentHigher[i]=finiteWord(i,13);}
    for(unsigned i=0;i<8;++i)w.output[i]=finiteWord(i,17);
    for(unsigned i=0;i<144;++i)w.biases[i]=finiteWord(i,19);w.outputBias=-.0625f;
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=digest(&(*models)[i].value,sizeof(Model));
    auto warm=initial(1);auto audio=signal(9);Audio output{};
    mac::processLeadPath1NetworkBlock32(audio.data(),output.data(),frontData.network,warm.recurrent,warm.scratch,.001f);
    reference(audio.data(),output.data(),frontData.network,warm,.001f);
    amps::LeadAlternateState wc{};mac::LeadPath1FrontInputs wi{};
    expect(mac::updateLeadPath1FrontCondition(wi,frontData,wc),"existing OWN conditioner warmup");referenceCondition(wi,frontData,wc);
    (void)digest(&warm,sizeof(warm));if(failures)return 1;
    observeHeap=true;
    constexpr float rates[]{0.f,.001f,.25f,1.f};
    for(const auto mode:{std::uint64_t(0),std::uint64_t(1)<<24}){
        fpcr(mode);expect(fpcr()==mode,"requested FPCR0/FZ1");
        for(unsigned mi=0;mi<3;++mi)for(float rate:rates)for(unsigned id=0;id<16;++id)for(bool alias:{false,true}){
            Guarded<Snapshot> actual,expected;actual.value=initial(id);expected.value=actual.value;
            verifyBlock((*models)[mi].value,actual,expected,signal(id),alias,rate,mode,id);++isolatedBlocks;
        }
        for(unsigned mi=0;mi<3;++mi)for(unsigned stream=0;stream<2;++stream)for(bool alias:{false,true}){
            Guarded<Snapshot> actual,expected;actual.value=initial(19+stream);expected.value=actual.value;
            for(unsigned block=0;block<64;++block){
                if(block%8==0){
                    amps::LeadAlternateState a{},b{};a.recurrent=actual.value.recurrent;b.recurrent=expected.value.recurrent;
                    mac::LeadPath1FrontInputs in{};
                    for(unsigned i=0;i<5;++i)in[i]=static_cast<float>((block/8+i+stream)%9)*.125f;
                    const auto category=(block/8+stream)%8;
                    for(unsigned i=0;i<16;++i)in[i+5]=(*models)[mi].value.embeddings[category*16+i];
                    expect(mac::updateLeadPath1FrontCondition(in,(*models)[mi].value,a),"Raw21 condition update in own stream");
                    referenceCondition(in,(*models)[mi].value,b);
                    expect(std::memcmp(&a,&b,sizeof(a))==0,"conditioner complete state equal independent OWN reference before network");
                    actual.value.recurrent=a.recurrent;expected.value.recurrent=b.recurrent;++conditionerSnapshots;
                }
                verifyBlock((*models)[mi].value,actual,expected,signal(5+stream,block),alias,
                    stream?.001f:.25f,mode,1000+block);++streamBlocks;
            }
        }
        legacyWitness((*models)[0].value,mode);
    }
    observeHeap=false;
    expect(isolatedBlocks==768&&streamBlocks==1536&&matched==2304,"fixed full corpus all2304blocks/audio/states exact");
    expect(conditionerSnapshots==192,"all192conditioner snapshots traversed");
    expect(legacyWitnessWords>0,"actual trained numeric model distinguishes legacy PE arithmetic");
    expect(news==0&&deletes==0,"zero observed C++ new/delete after preparation");
    for(unsigned mi=0;mi<3;++mi)expect((*models)[mi].intact()&&digest(&(*models)[mi].value,sizeof(Model))==hashes[mi],"entire immutable model and canaries unchanged");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"isolated_blocks\":%llu,\"stream_blocks\":%llu,\"matched_OWN_A64_blocks\":%llu,\"conditioner_snapshots\":%llu,\"frames_compared\":%llu,\"state_bytes_each\":%zu,\"audio_bytes_each\":128,\"total_compared_bytes\":%llu,\"fpcr_modes\":[0,16777216],\"condition_steps\":[0,0.001,0.25,1],\"legacy_witness_words\":%llu,\"new\":%llu,\"delete\":%llu,\"static_model_words\":1137,\"Original_calls\":0,\"Original_runtime_qualified\":false,\"app_selected\":false}\n",
        failures?"false":"true",checks,failures,isolatedBlocks,streamBlocks,matched,conditionerSnapshots,
        (isolatedBlocks+streamBlocks)*32,sizeof(Snapshot),(isolatedBlocks+streamBlocks)*(sizeof(Snapshot)+sizeof(Audio)),legacyWitnessWords,news.load(),deletes.load());
    return failures?1:0;
}
