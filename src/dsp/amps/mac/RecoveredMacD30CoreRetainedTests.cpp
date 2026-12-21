// Permanent regression:384 retained Original core records, two OWN routes.
// No file I/O, VM/carrier, Original code, PE/Star TU or Native selection.
#include "MacD30CoreCorpus.hpp"
#include "standalone-reconstruction/dsp/amps/mac/RecoveredMacD30Core.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Retained Mac D30 core math requires Apple ARM64.
#endif
namespace {
namespace corpus=reloaded::tests::macD30CoreCorpus;
namespace legacy=corpus::legacy;
namespace mac=reloaded::dsp::amps::mac;
using corpus::Model;using corpus::State;using corpus::Controls;using corpus::Audio;using corpus::Digest;
namespace oldGolden {
#include "standalone-reconstruction/dsp/amps/mac/MacD30ConditionerGolden.inc"
}
namespace newGolden {
#if __has_include("MacD30CoreGolden.inc")
#include "MacD30CoreGolden.inc"
#else
#error Missing retained core golden: no fallback or successful skip is allowed.
#endif
}
static_assert(oldGolden::recordSha256.size()==384&&newGolden::recordSha256.size()==384);
static_assert(newGolden::referenceHeader.size()==128&&oldGolden::referenceHeader.size()==64);
static_assert(newGolden::retainedStateBytes==5504&&newGolden::retainedAudioBytes==128&&newGolden::retainedRecordBytes==5648);
static_assert(newGolden::retainedOriginalCalls==384&&newGolden::retainedProcesses==1);

std::atomic<bool> observeHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,seedCalls=0,coreCalls=0,composedCalls=0,guardCalls=0;
unsigned long long coreMatches=0,composedMatches=0;
bool check(bool condition,const char* message){
    ++checks;if(!condition){++failures;if(failures<20)std::fprintf(stderr,"FAIL %s\n",message);}return condition;
}
Digest digest(const void* bytes,std::size_t count){
    Digest result{};CC_SHA256(bytes,static_cast<CC_LONG>(count),result.data());return result;
}
std::array<char,65> hex(const Digest& bytes){
    std::array<char,65> result{};
    for(unsigned i=0;i<32;++i)std::snprintf(result.data()+i*2,3,"%02x",bytes[i]);return result;
}
struct StreamHash {
    CC_SHA256_CTX context;std::size_t bytes=0;
    StreamHash(){CC_SHA256_Init(&context);}
    void put(const void* data,std::size_t count){CC_SHA256_Update(&context,data,static_cast<CC_LONG>(count));bytes+=count;}
    template<class T>void put(const T& value){put(&value,sizeof(value));}
    Digest finish(){Digest result{};CC_SHA256_Final(result.data(),&context);return result;}
};
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
struct RestoreFp {std::uint64_t incoming=fpcr();~RestoreFp(){setFpcr(incoming);}};
struct ObserveDirectCall {
    bool previous=observeHeap.exchange(true,std::memory_order_relaxed);
    ~ObserveDirectCall(){observeHeap.store(previous,std::memory_order_relaxed);}
};
template<class T>struct alignas(64) Guarded {
    std::array<std::uint8_t,64> before{};alignas(64) T value{};
    std::array<std::uint8_t,64> after{};
    Guarded(){before.fill(0xe3);after.fill(0x79);}
    bool intact()const{
        for(auto byte:before)if(byte!=0xe3)return false;
        for(auto byte:after)if(byte!=0x79)return false;return true;
    }
};
using Models=std::array<Guarded<Model>,3>;
using Seeds=std::array<Guarded<State>,24>;
using ModelHashes=std::array<Digest,3>;
using SeedHashes=std::array<Digest,24>;
bool finiteState(const State& state){
    const auto* bytes=reinterpret_cast<const std::uint8_t*>(&state);
    for(unsigned offset=0;offset<5504;offset+=4){float value;std::memcpy(&value,bytes+offset,4);if(!std::isfinite(value))return false;}
    return true;
}
bool currentAndRecurrentEqual(const State& a,const State& b){
    return !std::memcmp(a.condition.currentScale.data(),b.condition.currentScale.data(),1152)
        &&!std::memcmp(a.condition.currentOffset.data(),b.condition.currentOffset.data(),1152)
        &&!std::memcmp(&a.recurrent,&b.recurrent,sizeof(a.recurrent));
}
bool conditionedFieldsEqual(const State& a,const State& b){
    return !std::memcmp(a.condition.targetScale.data(),b.condition.targetScale.data(),1152)
        &&!std::memcmp(a.condition.targetOffset.data(),b.condition.targetOffset.data(),1152)
        &&!std::memcmp(a.features.data(),b.features.data(),64)
        &&!std::memcmp(a.hyperScratch.data(),b.hyperScratch.data(),128);
}
Digest oldCorpusHash(const Models& models,const std::array<Controls,32>& rawCases){
    StreamHash hash;hash.put(legacy::makeCorpusHeader());
    for(const auto& model:models)hash.put(model.value);
    for(unsigned id=0;id<192;++id)hash.put(legacy::makeCase(id,rawCases));
    check(hash.bytes==1238828,"entire old corpus length");return hash.finish();
}

// All24 seeds and BOTH corpus gates run BEFORE ANY CORE call. No output or
// expected core value is generated from an unchecked conditioner result.
bool prepareValidatedInputs(Models& models,Seeds& seeds,ModelHashes& modelHashes,SeedHashes& seedHashes,
                            const std::array<Controls,32>& rawCases,Digest& newCorpus){
    if(!check(corpus::representationAdmitted(),"IEEEfloat32/little-endian wire representation"))return false;
    for(unsigned i=0;i<3;++i){
        legacy::makeModel(i,models[i].value);modelHashes[i]=digest(&models[i].value,sizeof(Model));
        if(!check(models[i].intact()&&std::strcmp(hex(modelHashes[i]).data(),corpus::modelSha256[i])==0,
                  "model bytes equal retained per-model SHA"))return false;
    }
    const auto oldHash=oldCorpusHash(models,rawCases);
    if(!check(std::strcmp(hex(oldHash).data(),legacy::corpusSha256)==0&&oldHash==oldGolden::corpusDigest,
              "entire procedural old corpus equals4aa before any core"))return false;
    if(!check(std::strcmp(hex(oldGolden::referenceDigest).data(),corpus::sourceConditionerSha256)==0
        &&oldGolden::referenceDigest==newGolden::sourceConditionerDigest,"old conditioner result provenancec38"))return false;
    const auto oldHeader=legacy::makeResultHeader(oldHash);
    if(!check(!std::memcmp(&oldHeader,oldGolden::referenceHeader.data(),64),"entire old retained result header"))return false;
    if(!check(std::strcmp(oldGolden::qualificationSha256,"f4c2830f9b6ea05f28b6b13539519031e945825bef3aad54d7c1afeafc5fcdfd")==0
        &&std::strcmp(newGolden::qualificationSha256,"c50309d49b8b8e8e39d41024260692870450389e4c8d320131ab6bfa3d5584d5")==0,
        "separate original conditioner/core qualification pins"))return false;
    std::array<unsigned,3> selectedModels{};
    for(auto id:corpus::selectedIds)++selectedModels[id/64];
    if(!check(selectedModels==std::array<unsigned,3>{{10,1,1}},"twelve total selections:10trained+one per synthetic"))return false;
    for(unsigned modeIndex=0;modeIndex<2;++modeIndex){
        const auto mode=legacy::modes[modeIndex];setFpcr(mode);
        if(!check(fpcr()==mode,"seed preparation explicit FPCR"))return false;
        for(unsigned selected=0;selected<12;++selected){
            const auto id=corpus::selectedIds[selected];const auto old=legacy::makeCase(id,rawCases);
            const auto model=id/64;auto& seed=seeds[modeIndex*12+selected];
            std::memcpy(&seed.value,&old.initial,5504);Guarded<Controls> raw;
            std::memcpy(raw.value.data(),old.raw.data(),16);
            const bool accepted=mac::updateD30Condition(raw.value,models[model].value,seed.value);++seedCalls;
            if(!check(accepted&&fpcr()==mode,"explicit OWN seed conditioner accepted without changing FPCR"))return false;
            legacy::Result record{};record.mode=mode;record.id=id;record.model=model;
            std::memcpy(&record.state,&seed.value,5504);
            const auto expectedIndex=modeIndex*192+id;
            const auto actual=digest(&record,sizeof(record));
            if(!check(actual==oldGolden::recordSha256[expectedIndex],"seed ALL5520bytes match old original conditioner record")){
                std::fprintf(stderr,"seed mode=%08x selected=%u sourceID=%u originalIndex=%u actual=%s expected=%s\n",
                    mode,selected,id,expectedIndex,hex(actual).data(),hex(oldGolden::recordSha256[expectedIndex]).data());return false;
            }
            if(!check(currentAndRecurrentEqual(seed.value,old.initial)&&finiteState(seed.value),"seed conditioner preserves3008B current/recurrent and finite state"))return false;
            if(!check(raw.intact()&&seed.intact()&&models[model].intact()
                &&!std::memcmp(raw.value.data(),old.raw.data(),16)
                &&digest(&models[model].value,sizeof(Model))==modelHashes[model],"seed input/model/state guards"))return false;
            seedHashes[modeIndex*12+selected]=digest(&seed.value,5504);
        }
    }
    StreamHash hash;hash.put(corpus::makeCorpusHeader(oldHash,oldGolden::referenceDigest));
    for(const auto& model:models)hash.put(model.value);
    for(unsigned modeIndex=0;modeIndex<2;++modeIndex)for(unsigned selected=0;selected<12;++selected)
        hash.put(corpus::makeCase(modeIndex,selected,rawCases,seeds[modeIndex*12+selected].value));
    newCorpus=hash.finish();
    if(!check(hash.bytes==490124&&std::strcmp(hex(newCorpus).data(),corpus::corpusSha256)==0
        &&newCorpus==newGolden::corpusDigest,"entire streaming new corpus299a before any core"))return false;
    const auto header=corpus::makeResultHeader(newCorpus,oldGolden::referenceDigest);
    if(!check(!std::memcmp(&header,newGolden::referenceHeader.data(),128),"entire retained core result header exact"))return false;
    if(!check(std::strcmp(hex(newGolden::referenceDigest).data(),corpus::referenceSha256)==0,"core complete reference SHA57bec6"))return false;
    return check(seedCalls==24&&coreCalls==0&&composedCalls==0&&failures==0,"all seed gates complete before core");
}

void compareRecord(const corpus::Result& record,unsigned index,bool composed,StreamHash& stream){
    const auto actual=digest(&record,sizeof(record));const bool same=actual==newGolden::recordSha256[index];
    check(same,"complete metadata16+state5504+audio128 matches retained core record SHA");
    if(same){if(composed)++composedMatches;else ++coreMatches;}
    else if(failures<20)std::fprintf(stderr,"route=%s mode=%08x selected=%u sourceID=%u block=%u index=%u actual=%s expected=%s\n",
        composed?"composed":"core-only",record.mode,record.selectedIndex,record.sourceCaseID,record.blockIndex,index,
        hex(actual).data(),hex(newGolden::recordSha256[index]).data());
    stream.put(record);
}
bool replay(const Models& models,const Seeds& seeds,const ModelHashes& modelHashes,const SeedHashes& seedHashes,
            const std::array<Controls,32>& rawCases,const Digest& inputHash){
    StreamHash coreFile,composedFile;const auto header=corpus::makeResultHeader(inputHash,oldGolden::referenceDigest);
    coreFile.put(header);composedFile.put(header);
    for(unsigned modeIndex=0;modeIndex<2;++modeIndex){
        const auto mode=legacy::modes[modeIndex];setFpcr(mode);
        if(!check(fpcr()==mode,"replay explicit FPCR0/FZ1"))return false;
        for(unsigned selected=0;selected<12;++selected){
            const auto id=corpus::selectedIds[selected];const auto model=id/64;
            const auto old=legacy::makeCase(id,rawCases);const auto& seed=seeds[modeIndex*12+selected].value;
            Guarded<State> coreState,composedState;Guarded<Controls> raw;
            std::memcpy(&coreState.value,&seed,5504);std::memcpy(&composedState.value,&old.initial,5504);
            std::memcpy(raw.value.data(),old.raw.data(),16);
            for(unsigned block=0;block<16;++block){
                const auto input=corpus::inputFor(selected,block);const bool inplace=selected%2==0;
                Guarded<Audio> coreInput,coreOutput,composedInput,composedOutput;
                std::memcpy(coreInput.value.data(),input.data(),128);std::memcpy(composedInput.value.data(),input.data(),128);
                coreOutput.value.fill(-.375f);composedOutput.value.fill(.375f);
                float* coreResult=inplace?coreInput.value.data():coreOutput.value.data();
                float* composedResult=inplace?composedInput.value.data():composedOutput.value.data();
                {ObserveDirectCall observe;mac::processD30CoreBlock32(coreInput.value.data(),coreResult,models[model].value,coreState.value);}
                ++coreCalls;
                if(!check(fpcr()==mode,"core-only wrapper preserves caller FPCR"))return false;
                bool accepted=false;
                {ObserveDirectCall observe;accepted=mac::processD30ConditionedCoreBlock32(raw.value,models[model].value,composedState.value,composedInput.value.data(),composedResult);}
                ++composedCalls;
                if(!check(accepted,"finite composed wrapper accepted"))return false;
                if(!check(fpcr()==mode,"composed wrapper preserves caller FPCR"))return false;
                const unsigned index=(modeIndex*12+selected)*16+block;
                corpus::Result coreRecord{},composedRecord{};
                for(auto* record:{&coreRecord,&composedRecord}){record->mode=mode;record->selectedIndex=selected;record->sourceCaseID=id;record->blockIndex=block;}
                std::memcpy(&coreRecord.state,&coreState.value,5504);std::memcpy(coreRecord.audio.data(),coreResult,128);
                std::memcpy(&composedRecord.state,&composedState.value,5504);std::memcpy(composedRecord.audio.data(),composedResult,128);
                compareRecord(coreRecord,index,false,coreFile);compareRecord(composedRecord,index,true,composedFile);
                // Post-wrapper invariants only. No intermediate internal
                // conditioner state is claimed to have been observed.
                check(conditionedFieldsEqual(coreState.value,seed)&&conditionedFieldsEqual(composedState.value,seed),"postcore constant target/features/hyper equal validated seed");
                check(coreState.intact()&&composedState.intact()&&raw.intact()&&coreInput.intact()&&coreOutput.intact()
                    &&composedInput.intact()&&composedOutput.intact(),"independent state/control/audio canaries");
                check(!std::memcmp(raw.value.data(),old.raw.data(),16),"Raw4 remains unchanged");
                if(!inplace)check(!std::memcmp(coreInput.value.data(),input.data(),128)
                    &&!std::memcmp(composedInput.value.data(),input.data(),128),"both disjoint inputs unchanged");
                check(models[model].intact()&&digest(&models[model].value,sizeof(Model))==modelHashes[model],"whole model unchanged perblock");
                check(seeds[modeIndex*12+selected].intact()&&digest(&seed,5504)==seedHashes[modeIndex*12+selected],"validated canonical seed unchanged");
                check(finiteState(coreState.value)&&finiteState(composedState.value),"finite admitted states after both routes");
            }
        }
    }
    const auto coreHash=coreFile.finish(),composedHash=composedFile.finish();
    check(coreFile.bytes==2168960&&composedFile.bytes==2168960,"both full file lengths2168960");
    check(coreHash==newGolden::referenceDigest&&composedHash==newGolden::referenceDigest,"both complete streaming file SHAs57bec6");
    return check(coreCalls==384&&composedCalls==384&&coreMatches==384&&composedMatches==384,"one retained384record set,768 OWN matches");
}
void guardTests(const Model& model){
    constexpr std::uint32_t invalid[]{0x7fc12345,0xffc12345,0x7f800000,0xff800000};
    const auto initial=legacy::makeInitialState(1);const auto modelHash=digest(&model,sizeof(model));
    for(const auto mode:legacy::modes){setFpcr(mode);
        if(!check(fpcr()==mode,"OWN guards explicit FPCR"))return;
        for(unsigned slot=0;slot<4;++slot)for(unsigned bad=0;bad<4;++bad){
            Guarded<State> state;std::memcpy(&state.value,&initial,5504);
            Guarded<Controls> raw;raw.value={{.125f,.25f,.5f,.75f}};raw.value[slot]=legacy::fromBits(invalid[bad]);
            Controls rawBefore{};std::memcpy(rawBefore.data(),raw.value.data(),16);
            const auto input=corpus::inputFor(0,3);Guarded<Audio> source,output;
            std::memcpy(source.value.data(),input.data(),128);output.value.fill(.375f);const auto outputBefore=output.value;
            const bool inplace=(slot+bad)%2==0;bool accepted=false;
            {ObserveDirectCall observe;accepted=mac::processD30ConditionedCoreBlock32(raw.value,model,state.value,source.value.data(),inplace?source.value.data():output.value.data());}
            ++guardCalls;
            check(!accepted&&!std::memcmp(&state.value,&initial,5504)
                &&!std::memcmp(source.value.data(),input.data(),128)&&!std::memcmp(output.value.data(),outputBefore.data(),128),"OWN invalid Raw4 false before fullstate/audio change");
            check(!std::memcmp(raw.value.data(),rawBefore.data(),16)&&digest(&model,sizeof(model))==modelHash,"OWN guard control/model immutable");
            check(state.intact()&&raw.intact()&&source.intact()&&output.intact()&&fpcr()==mode,"OWN guard canaries/FPCR");
        }
    }
}
} // namespace

// Preparation is outside observation. Count ordinary and C++17 aligned forms
// only during direct candidate calls, not general malloc/import interception.
void* operator new(std::size_t bytes){if(observeHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(bytes?bytes:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t bytes){return ::operator new(bytes);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t bytes,std::align_val_t alignment){
    if(observeHeap.load(std::memory_order_relaxed))++news;void* pointer=nullptr;
    if(posix_memalign(&pointer,static_cast<std::size_t>(alignment),bytes?bytes:1)==0)return pointer;throw std::bad_alloc();
}
void* operator new[](std::size_t bytes,std::align_val_t alignment){return ::operator new(bytes,alignment);}
void operator delete(void* p,std::align_val_t)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p,std::align_val_t alignment)noexcept{::operator delete(p,alignment);}
void operator delete(void* p,std::size_t,std::align_val_t alignment)noexcept{::operator delete(p,alignment);}
void operator delete[](void* p,std::size_t,std::align_val_t alignment)noexcept{::operator delete(p,alignment);}

int main(){
    RestoreFp restore;const auto incoming=restore.incoming;
    auto models=std::make_unique<Models>();auto seeds=std::make_unique<Seeds>();
    const auto rawCases=legacy::makeRawCases();const auto rawHash=digest(rawCases.data(),sizeof(rawCases));
    ModelHashes modelHashes{};SeedHashes seedHashes{};Digest inputHash{};
    // Seed preparation itself warms normal OWN tanhf/hash. No additional
    // unvalidated warm state is substituted into a retained case.
    if(!prepareValidatedInputs(*models,*seeds,modelHashes,seedHashes,rawCases,inputHash)){
        std::printf("{\"passed\":false,\"phase\":\"precore_inputs_or_seed_gate\",\"checks\":%llu,\"failures\":%llu,\"core_calls\":%llu,\"composed_calls\":%llu,\"original_calls\":0}\n",checks,failures,coreCalls,composedCalls);return 1;
    }
    news=0;deletes=0;
    const bool replayed=replay(*models,*seeds,modelHashes,seedHashes,rawCases,inputHash);
    if(replayed)guardTests((*models)[0].value);
    check(replayed&&coreMatches==384&&composedMatches==384&&guardCalls==32,"complete permanent replay and32 OWN guards, no skip");
    check(news==0&&deletes==0,"zero ordinary/aligned C++new/delete during direct calls");
    check(digest(rawCases.data(),sizeof(rawCases))==rawHash,"all old Raw4 fixture bytes unchanged");
    for(unsigned i=0;i<3;++i)check((*models)[i].intact()&&digest(&(*models)[i].value,sizeof(Model))==modelHashes[i],"final all3 models intact");
    for(unsigned i=0;i<24;++i)check((*seeds)[i].intact()&&digest(&(*seeds)[i].value,5504)==seedHashes[i],"final all24 seeds intact");
    setFpcr(incoming);check(fpcr()==incoming,"original caller FPCR restored");
    std::printf("{\"passed\":%s,\"scope\":\"RETAINED_D30_CORE_AND_OWN_COMPOSITION_NOT_LOADER_NATIVE_OR_FULLAMP\",\"checks\":%llu,\"failures\":%llu,\"retained_original_records\":384,\"matches_core_only\":%llu,\"matches_composed\":%llu,\"core_calls\":%llu,\"composed_calls\":%llu,\"seed_conditioner_calls\":%llu,\"guard_calls\":%llu,\"state_bytes_each\":5504,\"audio_bytes_each\":128,\"record_bytes_each\":5648,\"file_bytes_each\":2168960,\"fpcr_modes\":[0,16777216],\"new_direct\":%llu,\"delete_direct\":%llu,\"original_calls\":0,\"runtime_file_inputs\":0,\"core_qualification_sha256\":\"%s\"}\n",
        failures?"false":"true",checks,failures,coreMatches,composedMatches,coreCalls,composedCalls,seedCalls,guardCalls,news.load(),deletes.load(),newGolden::qualificationSha256);
    return failures?1:0;
}
