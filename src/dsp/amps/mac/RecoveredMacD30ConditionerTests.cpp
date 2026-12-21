// Candidate-only regression against the fixed single-capture conditioner oracle.
// No Original code/symbol/carrier, file input, .work path or Native selection.
#include "MacD30ConditionerCorpus.hpp"
#include "standalone-reconstruction/dsp/amps/mac/RecoveredMacD30Conditioner.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Retained D30 conditioner math requires Apple ARM64.
#endif
namespace {
namespace corpus=reloaded::tests::macD30Corpus;
namespace mac=reloaded::dsp::amps::mac;
using corpus::Model;using corpus::State;using corpus::Controls;using corpus::Digest;
namespace golden {
#if __has_include("MacD30ConditionerGolden.inc")
#include "MacD30ConditionerGolden.inc"
#else
#error Golden unavailable: require the future single-capture Root numerical qualification and data-only conversion.
#endif
}
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,matched=0,validCalls=0,guardCalls=0;
void expect(bool condition,const char* message){
    ++checks;if(!condition){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",message);}
}
Digest digest(const void* data,std::size_t bytes){
    Digest value{};CC_SHA256(data,static_cast<CC_LONG>(bytes),value.data());return value;
}
std::array<char,65> hex(const Digest& value){
    std::array<char,65> text{};
    for(unsigned i=0;i<32;++i)std::snprintf(text.data()+2*i,3,"%02x",value[i]);
    return text;
}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t incoming=fpcr();~RestoreFp(){setFpcr(incoming);}};
template<class T>struct alignas(16) Guarded {
    std::array<std::uint8_t,64> before{};alignas(16) T value{};
    std::array<std::uint8_t,64> after{};
    Guarded(){before.fill(0xb3);after.fill(0x6d);}
    bool intact()const{
        for(auto byte:before)if(byte!=0xb3)return false;
        for(auto byte:after)if(byte!=0x6d)return false;return true;
    }
};
using Models=std::array<Guarded<Model>,3>;
Digest reconstructedCorpus(const Models& models,const std::array<Controls,32>& raw){
    CC_SHA256_CTX hash;CC_SHA256_Init(&hash);
    const auto header=corpus::makeCorpusHeader();CC_SHA256_Update(&hash,&header,sizeof(header));
    for(const auto& model:models)CC_SHA256_Update(&hash,&model.value,sizeof(Model));
    for(unsigned id=0;id<192;++id){
        const auto c=corpus::makeCase(id,raw);CC_SHA256_Update(&hash,&c,sizeof(c));
    }
    Digest output{};CC_SHA256_Final(output.data(),&hash);return output;
}
bool finiteState(const State& value){
    const auto* data=reinterpret_cast<const std::uint8_t*>(&value);
    for(std::size_t offset=0;offset<sizeof(value);offset+=4){
        float word;std::memcpy(&word,data+offset,4);if(!std::isfinite(word))return false;
    }
    return true;
}
bool recurrentAndCurrentPreserved(const State& actual,const State& initial){
    return std::memcmp(actual.condition.currentScale.data(),initial.condition.currentScale.data(),1152)==0
        &&std::memcmp(actual.condition.currentOffset.data(),initial.condition.currentOffset.data(),1152)==0
        &&std::memcmp(&actual.recurrent,&initial.recurrent,sizeof(actual.recurrent))==0;
}
void guardTests(const Model& model,const Digest& modelHash,std::uint32_t mode){
    constexpr std::uint32_t invalid[]{0x7fc12345,0xffc12345,0x7f800000,0xff800000};
    const auto initial=corpus::makeInitialState(1);
    for(unsigned slot=0;slot<4;++slot)for(auto bits:invalid){
        Guarded<State> state;std::memcpy(&state.value,&initial,sizeof(initial));
        Guarded<Controls> raw;raw.value={{.5f,.25f,.75f,.125f}};
        raw.value[slot]=corpus::fromBits(bits);const auto rawBefore=raw.value;
        expect(!mac::updateD30Condition(raw.value,model,state.value),"candidate-only nonfinite Raw4 rejected");
        ++guardCalls;
        expect(std::memcmp(&state.value,&initial,sizeof(State))==0,"nonfinite guard preserves all5504 state bytes");
        expect(std::memcmp(raw.value.data(),rawBefore.data(),16)==0,"nonfinite controls unchanged including payload bits");
        expect(state.intact()&&raw.intact(),"nonfinite guard state/control canaries");
        expect(digest(&model,sizeof(model))==modelHash,"nonfinite guard model unchanged");
        expect(fpcr()==mode,"nonfinite guard preserves caller FPCR");
    }
}
} // namespace

// Same bounded-observation C++ allocation pattern used by StarCore tests.
// This counts C++ new/delete, not a claim of global malloc/import interposition.
void* operator new(std::size_t size){
    if(countHeap.load(std::memory_order_relaxed))++news;
    if(void* pointer=std::malloc(size?size:1))return pointer;throw std::bad_alloc();
}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void* pointer)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(pointer);}
void operator delete[](void* pointer)noexcept{::operator delete(pointer);}
void operator delete(void* pointer,std::size_t)noexcept{::operator delete(pointer);}
void operator delete[](void* pointer,std::size_t)noexcept{::operator delete(pointer);}

int main(){
    RestoreFp restore;
    static_assert(golden::recordSha256.size()==384&&golden::referenceHeader.size()==64);
    static_assert(golden::retainedStateBytes==5504&&golden::retainedRecordBytes==5520);
    static_assert(golden::retainedOriginalCalls==384&&golden::retainedProcesses==1);
    auto models=std::make_unique<Models>();
    for(unsigned i=0;i<3;++i)corpus::makeModel(i,(*models)[i].value);
    const auto rawCases=corpus::makeRawCases();
    const auto rawCasesHash=digest(rawCases.data(),sizeof(rawCases));
    std::array<Digest,3> modelHashes{};
    for(unsigned i=0;i<3;++i)modelHashes[i]=digest(&(*models)[i].value,sizeof(Model));
    const auto inputHash=reconstructedCorpus(*models,rawCases);
    expect(std::strcmp(hex(inputHash).data(),corpus::corpusSha256)==0,"reconstructed complete corpus equals fixed pre-capture SHA");
    expect(inputHash==golden::corpusDigest,"golden binds same complete input corpus");
    const auto resultHeader=corpus::makeResultHeader(inputHash);
    expect(std::memcmp(&resultHeader,golden::referenceHeader.data(),64)==0,"retained complete result header exact");
    // No Original or reference file is available to this test. Warm ordinary
    // tanhf and hashing before observing heap; every case below is re-seeded.
    State warm=corpus::makeInitialState(1);
    expect(mac::updateD30Condition(rawCases[16],(*models)[0].value,warm),"own pre-observation tanhf warmup");
    (void)digest(&warm,sizeof(warm));
    if(failures)return 1; // Do not replay a different corpus or mismatched header.

    CC_SHA256_CTX wholeResult;CC_SHA256_Init(&wholeResult);
    CC_SHA256_Update(&wholeResult,&resultHeader,sizeof(resultHeader));
    news=0;deletes=0;countHeap=true;
    for(const auto mode:corpus::modes){
        setFpcr(mode);expect(fpcr()==mode,"explicit FPCR0/FZ1");
        for(unsigned id=0;id<192;++id){
            const auto c=corpus::makeCase(id,rawCases);
            Guarded<State> state;std::memcpy(&state.value,&c.initial,sizeof(State));
            Guarded<Controls> controls;std::memcpy(controls.value.data(),c.raw.data(),16);
            const auto controlsBefore=controls.value;
            const auto& model=(*models)[c.model].value;
            const bool accepted=mac::updateD30Condition(controls.value,model,state.value);
            ++validCalls;expect(accepted,"finite explicit Raw4 accepted");
            corpus::Result record{};record.mode=mode;record.id=id;record.model=c.model;
            std::memcpy(&record.state,&state.value,sizeof(State));
            const auto actual=digest(&record,sizeof(record));const auto index=validCalls-1;
            const bool equal=actual==golden::recordSha256[index];
            expect(equal,"all5520 record bytes match single-capture golden SHA");
            if(equal)++matched;
            else if(failures<16)std::fprintf(stderr,"FPCR=%08x case=%u model=%u warm=%u raw=%u actual=%s expected=%s\n",
                mode,id,c.model,c.warm,c.rawIndex,hex(actual).data(),hex(golden::recordSha256[index]).data());
            CC_SHA256_Update(&wholeResult,&record,sizeof(record));
            expect(recurrentAndCurrentPreserved(state.value,c.initial),"currentScale/currentOffset and entire recurrent bytes preserved");
            expect(std::memcmp(controls.value.data(),controlsBefore.data(),16)==0,"finite Raw4 input bits unchanged");
            expect(state.intact()&&controls.intact()&&(*models)[c.model].intact(),"finite state/control/model canaries");
            expect(digest(&model,sizeof(model))==modelHashes[c.model],"entire model bits unchanged");
            expect(finiteState(state.value),"complete admitted state remains finite");
            expect(fpcr()==mode,"candidate preserves caller FPCR");
        }
        guardTests((*models)[0].value,modelHashes[0],mode);
    }
    countHeap=false;
    Digest outputHash{};CC_SHA256_Final(outputHash.data(),&wholeResult);
    expect(outputHash==golden::referenceDigest,"complete reconstructed result file SHA including header/order exact");
    expect(validCalls==384&&matched==384&&guardCalls==32,"all384 states and32 candidate-only guards exercised");
    expect(news==0&&deletes==0,"zero C++ new/delete after preparation");
    expect(digest(rawCases.data(),sizeof(rawCases))==rawCasesHash,"all32 source Raw4 vectors unchanged");
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Model))==modelHashes[i],"final model bits and canaries unchanged");
    expect(reconstructedCorpus(*models,rawCases)==inputHash,"complete corpus still exact after replay");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"matched_original_snapshots\":%llu,\"candidate_calls\":%llu,\"guard_calls\":%llu,\"state_bytes_each\":5504,\"record_bytes_each\":5520,\"compared_state_bytes\":2113536,\"fpcr_modes\":[0,16777216],\"new\":%llu,\"delete\":%llu,\"original_calls\":0,\"source_qualification_sha256\":\"%s\"}\n",
        failures?"false":"true",checks,failures,matched,validCalls,guardCalls,news.load(),deletes.load(),golden::qualificationSha256);
    return failures?1:0;
}
