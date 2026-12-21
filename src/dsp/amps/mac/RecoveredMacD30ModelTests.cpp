#include "RecoveredMacD30Model.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This retained static Mac model qualification requires Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using Model=reloaded::dsp::amps::D30ModelData;
using Network=reloaded::dsp::amps::NetworkWeights;
static_assert(std::is_standard_layout_v<Model>&&std::is_trivially_copyable_v<Model>);
// OWN canonical semantic layout, not an assertion about Source object ABI.
static_assert(sizeof(float)==4&&sizeof(Network)==16772&&sizeof(Model)==58628);
static_assert(offsetof(Network,input)==0&&offsetof(Network,recurrentFirst)==192
    &&offsetof(Network,inputUpper)==3264&&offsetof(Network,recurrentUpper)==9408
    &&offsetof(Network,output)==15552&&offsetof(Network,biases)==15616
    &&offsetof(Network,outputBias)==16768);
static_assert(offsetof(Model,network)==0&&offsetof(Model,scaleMatrix)==16772
    &&offsetof(Model,offsetMatrix)==35204&&offsetof(Model,scaleBias)==53636
    &&offsetof(Model,offsetBias)==54788&&offsetof(Model,hyperWeights)==55940
    &&offsetof(Model,hyperBias)==58244&&offsetof(Model,initialHidden)==58436);

std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,calls=0,fieldMatches=0,wordsRead=0;
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void fpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",message);}}
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
std::array<char,65> digest(const void* data,std::size_t bytes){
    std::array<unsigned char,32> value{};CC_SHA256(data,static_cast<CC_LONG>(bytes),value.data());
    std::array<char,65> result{};for(unsigned i=0;i<32;++i)std::snprintf(result.data()+2*i,3,"%02x",value[i]);return result;
}
struct Field {const char* name;const float* values;std::size_t words;const char* expected;};
// Frozen expected digests come from the INDEPENDENT static Source data
// reconstruction, not this accessor, its initializer or the test's own output.
// Input48 was retained first; the remaining fields were admitted together.
std::array<Field,14> fields(const Model& m){return {{{"network.input",m.network.input.data(),48,"660db414e269199d00401b04e223524db24492a3212bbe352ca710a6414c0d56"},
    {"network.recurrentFirst",m.network.recurrentFirst.data(),768,"e8aea01a0046f2da12037d69890c3678ea01fca78f2898efa7e32d2c5cf8597c"},
    {"network.inputUpper",m.network.inputUpper.data(),1536,"a7a672e800ff57992ff879a5de18a57e26b8385f4cfde2248ff93274be79e8c8"},
    {"network.recurrentUpper",m.network.recurrentUpper.data(),1536,"e288abc659c3ca085e364eb3ed47fa4e44a1db2203cf36b20e319552a4da4d60"},
    {"network.output",m.network.output.data(),16,"6c645bc5d678c4f32c49a174e609b239100f4b63e60f82139285c00dc4d75da7"},
    {"network.biases",m.network.biases.data(),288,"2e7ffb9f653b66c317622b4570a05a0b75d53f9c658cd3420ca5ad81513e1000"},
    {"network.outputBias",&m.network.outputBias,1,"df3f619804a92fdb4057192dc43dd748ea778adc52bc498ce80524c014b81119"},
    {"scaleMatrix",m.scaleMatrix.data(),4608,"afc53156c78d0a4941ec09bf9f9de3ba36aebc38b9f29a4f28f753e5428a968b"},
    {"offsetMatrix",m.offsetMatrix.data(),4608,"05776f9a23b1aec9968f4682bcb35120adf692981734fc1b88203e3480756522"},
    {"scaleBias",m.scaleBias.data(),288,"9cdeea4eada54f43b7224b47e172700c700434b036937aeafb797e2b095328f9"},
    {"offsetBias",m.offsetBias.data(),288,"57594b9e9c02e2edda909e9b0d82c31e3caaa92fba57e09101aa1e23a27a0121"},
    {"hyperWeights",m.hyperWeights.data(),576,"a3291c85000f3985a8f8822ddccaa51319a1d701dbdccfc03665fd85496b1f12"},
    {"hyperBias",m.hyperBias.data(),48,"61242b006efb3c74e1e1061f2f7b9b95704d1b41ead96965e26003556b6847c0"},
    {"initialHidden",m.initialHidden.data(),48,"5d89f056865052bcb89c910d2d62872e029fb273c3db03f8968a52a41593c1b5"}}};}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;const Model* persistent=nullptr;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        fpcr(mode);expect(fpcr()==mode,"caller configures FPCR0/FZ1");
        countHeap=true;const auto& model=mac::macD30ModelData();++calls;
        bool stable=true;if(!persistent)persistent=&model;
        for(unsigned i=0;i<1024;++i){stable &= &mac::macD30ModelData()==persistent;++calls;}
        countHeap=false;
        expect(stable,"same immutable reference throughout this binary lifetime");
        std::size_t totalWords=0;bool allFinite=true;
        for(const auto& field:fields(model)){
            const auto actual=digest(field.values,field.words*4);const bool equal=std::strcmp(actual.data(),field.expected)==0;
            expect(equal,field.name);fieldMatches+=equal;totalWords+=field.words;
            for(std::size_t i=0;i<field.words;++i){allFinite&=std::isfinite(field.values[i]);++wordsRead;}
        }
        expect(totalWords==14657&&totalWords-48==14609,"14609 coefficient words plus48 semantic hiddenzero convenience words");
        expect(allFinite,"all explicitly identified numerical data are finite");
        expect(std::strcmp(digest(&model,sizeof(model)).data(),"16d02aa8bb5363902c6d134b2fe384f5fd9a1e49b637bf8b0dae8b97b1a3e25b")==0,
               "all58628 canonical semantic bytes match frozen Source projection SHA");
        bool hiddenZero=true;for(float value:model.initialHidden)hiddenZero&=bits(value)==0;
        expect(hiddenZero&&bits(model.network.outputBias)==0,"hidden convenience and outputBias retain positivezero bits");
        expect(fpcr()==mode,"accessor and data identity checks preserve FPCR");
    }
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during direct accessor calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"accessor_entries\":%llu,\"named_field_digest_matches\":%llu,\"words_read\":%llu,\"coefficient_words\":14609,\"semantic_hidden_zero_words\":48,\"semantic_model_bytes\":58628,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"static_mac_d30_model_identity_not_loader_or_runtime\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,calls,fieldMatches,wordsRead,news.load(),deletes.load());
    return failures?1:0;
}
