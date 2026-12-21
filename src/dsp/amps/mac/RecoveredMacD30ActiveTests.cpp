// Prepared active-body wiring; retained Original DATA, never Original code.
#include "RecoveredMacD30Active.hpp"
#include "MacD30CoreCorpus.hpp"
#include "MacMonoGainOwnedA64.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error D30 active-body qualification requires Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
namespace corpus=reloaded::tests::macD30CoreCorpus;
namespace old=corpus::legacy;
using corpus::Model;using corpus::State;using corpus::Controls;using corpus::Audio;using corpus::Digest;
using reloaded::dsp::GainState;
namespace conditionerGolden {
#include "MacD30ConditionerGolden.inc"
}
namespace coreGolden {
#include "MacD30CoreGolden.inc"
}
static_assert(sizeof(State)==5504&&sizeof(Model)==58628&&sizeof(GainState)==12);
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,retainedMatches=0,activeBlocks=0,wiringBlocks=0,rejections=0;
unsigned long long inputOrderWitnesses=0,mergeWitnesses=0,gainOrderWitnesses=0;
void expect(bool ok,const char* what){++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",what);}}
Digest sha(const void* p,std::size_t size){Digest d{};CC_SHA256(p,static_cast<CC_LONG>(size),d.data());return d;}
bool hexEqual(const Digest& digest,const char* text){
    char actual[65]{};for(unsigned i=0;i<32;++i)std::snprintf(actual+2*i,3,"%02x",digest[i]);return !std::strcmp(actual,text);
}
struct Hash {
    CC_SHA256_CTX ctx;std::size_t bytes=0;
    Hash(){CC_SHA256_Init(&ctx);}
    void put(const void* p,std::size_t n){CC_SHA256_Update(&ctx,p,static_cast<CC_LONG>(n));bytes+=n;}
    template<class T>void put(const T& value){put(&value,sizeof(value));}
    Digest finish(){Digest d{};CC_SHA256_Final(d.data(),&ctx);return d;}
};
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void setFpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){setFpcr(saved);}};
struct Observe{Observe(){countHeap=true;}~Observe(){countHeap=false;}};
template<class T>struct Guarded {
    std::array<std::uint8_t,64> before;T value{};std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0xa7);after.fill(0x5c);}
    bool intact()const{for(auto c:before)if(c!=0xa7)return false;for(auto c:after)if(c!=0x5c)return false;return true;}
};
struct AudioBuffer {
    alignas(16) std::array<float,40> values;unsigned offset;
    explicit AudioBuffer(unsigned alignment):offset(4+alignment){values.fill(.375f);}
    float* data(){return values.data()+offset;}
    void load(const Audio& a){std::memcpy(data(),a.data(),128);}
    bool intact()const{for(unsigned i=0;i<40;++i)if((i<offset||i>=offset+32)&&values[i]!=.375f)return false;return true;}
};
using Models=std::array<Guarded<Model>,3>;
using Seeds=std::array<Guarded<State>,24>;

// Reproduce the frozen INPUT corpora and authenticate each seed before using
// any retained core record. These are data gates, not a new Original capture.
bool validateInputs(Models& models,Seeds& seeds,const std::array<Controls,32>& rawCases){
    expect(corpus::representationAdmitted(),"float32/little-endian representation");
    Hash oldCorpus;oldCorpus.put(old::makeCorpusHeader());
    for(unsigned i=0;i<3;++i){old::makeModel(i,models[i].value);
        expect(hexEqual(sha(&models[i].value,sizeof(Model)),corpus::modelSha256[i]),"entire retained model SHA");oldCorpus.put(models[i].value);}
    for(unsigned i=0;i<192;++i)oldCorpus.put(old::makeCase(i,rawCases));
    const auto oldHash=oldCorpus.finish();
    expect(oldCorpus.bytes==old::corpusBytes&&oldHash==conditionerGolden::corpusDigest
        &&hexEqual(oldHash,old::corpusSha256),"entire old corpus before any active call");
    expect(conditionerGolden::referenceDigest==coreGolden::sourceConditionerDigest
        &&hexEqual(conditionerGolden::referenceDigest,corpus::sourceConditionerSha256),"conditioner result lineage");
    expect(hexEqual(coreGolden::referenceDigest,corpus::referenceSha256),"retained core result lineage");
    for(unsigned m=0;m<2;++m){setFpcr(old::modes[m]);
        for(unsigned s=0;s<12;++s){const auto id=corpus::selectedIds[s];const auto c=old::makeCase(id,rawCases);
            auto& seed=seeds[m*12+s].value;seed=c.initial;
            expect(mac::updateD30Condition(c.raw,models[id/64].value,seed),"seed conditioner accepts Raw4");
            old::Result record{};record.mode=old::modes[m];record.id=id;record.model=id/64;record.state=seed;
            expect(sha(&record,sizeof(record))==conditionerGolden::recordSha256[m*192+id],"entire seed equals retained Original conditioner record");
            expect(fpcr()==old::modes[m],"seed preserves explicit FPCR");
        }
    }
    Hash newCorpus;newCorpus.put(corpus::makeCorpusHeader(oldHash,conditionerGolden::referenceDigest));
    for(const auto& model:models)newCorpus.put(model.value);
    for(unsigned m=0;m<2;++m)for(unsigned s=0;s<12;++s)newCorpus.put(corpus::makeCase(m,s,rawCases,seeds[m*12+s].value));
    const auto newHash=newCorpus.finish();
    expect(newCorpus.bytes==corpus::corpusBytes&&newHash==coreGolden::corpusDigest
        &&hexEqual(newHash,corpus::corpusSha256),"entire retained core input corpus before any active call");
    const auto header=corpus::makeResultHeader(newHash,conditionerGolden::referenceDigest);
    expect(!std::memcmp(&header,coreGolden::referenceHeader.data(),sizeof(header)),"complete retained result header");
    return failures==0;
}

// Unity surrounding levels/gains expose the existing retained neural results
// through the new active API. Their agreement is a finite-corpus wiring anchor,
// not a claim that the vendor's surrounding fields have unity defaults.
void retainedIdentity(const Models& models,const std::array<Controls,32>& rawCases){
    Hash stream;stream.put(coreGolden::referenceHeader);
    for(unsigned m=0;m<2;++m){setFpcr(old::modes[m]);
        for(unsigned s=0;s<12;++s){const auto id=corpus::selectedIds[s];const auto c=old::makeCase(id,rawCases);
            Guarded<State> state;state.value=c.initial;Guarded<Controls> raw;raw.value=c.raw;
            Guarded<GainState> gain,polarity;gain.value=polarity.value={1,1,0};
            for(unsigned block=0;block<16;++block){const auto input=corpus::inputFor(s,block);
                AudioBuffer source(s%4),dest((s+1)%4);source.load(input);const auto oldDest=dest.values;
                const bool inplace=s%2==0;float* output=inplace?source.data():dest.data();bool ok;
                {Observe observe;ok=mac::processD30ActiveBlock32(source.data(),output,raw.value,{1,1,1},models[id/64].value,
                    state.value,gain.value,polarity.value);}++activeBlocks;
                expect(ok,"identity-level active call accepted");
                corpus::Result record{};record.mode=old::modes[m];record.selectedIndex=s;record.sourceCaseID=id;record.blockIndex=block;
                record.state=state.value;std::memcpy(record.audio.data(),output,128);
                const auto index=(m*12+s)*16+block;const bool same=sha(&record,sizeof(record))==coreGolden::recordSha256[index];
                expect(same,"active identity metadata/state/audio match retained Original core record");retainedMatches+=same;stream.put(record);
                expect(fpcr()==old::modes[m],"active identity preserves FPCR");
                expect(!std::memcmp(raw.value.data(),c.raw.data(),sizeof(Controls))&&raw.intact()&&state.intact()&&gain.intact()&&polarity.intact()
                    &&source.intact()&&dest.intact(),"identity canaries and immutable controls");
                expect(!std::memcmp(&gain.value,&polarity.value,sizeof(GainState))&&gain.value.current==1&&gain.value.target==1&&gain.value.remainingSamples==0,"unity gain states preserved");
                if(inplace)expect(dest.values==oldDest,"unused output untouched");
                else expect(!std::memcmp(source.data(),input.data(),128),"disjoint identity input untouched");
            }
        }
    }
    expect(stream.bytes==corpus::resultBytes&&stream.finish()==coreGolden::referenceDigest,"complete active identity result stream equals retained2168960B SHA");
    expect(retainedMatches==384,"all384 unique retained records matched");
}

// Test-only OWN A64 arithmetic; no target instruction bytes or address calls.
float multiply(float a,float b){float r;asm volatile("fmul %s[r],%s[a],%s[b]" :[r]"=w"(r):[a]"w"(a),[b]"w"(b));return r;}
void independentGain(Audio& audio,GainState& gain){
    std::array<float,3> words{{gain.current,gain.target,gain.remainingSamples}};
    ownedMacMonoGain::process(audio.data(),words.data());gain={words[0],words[1],words[2]};
}
struct Fixture {Guarded<State> neural;Guarded<GainState> output,polarity;};
enum class Alternative {none,inputAfterCore,mergedScales,reversedGains};
void reference(const Audio& input,Audio& output,const Controls& raw,mac::D30ActiveLevels levels,
               const Model& model,Fixture& state,Alternative alternative=Alternative::none){
    for(unsigned i=0;i<32;++i)output[i]=alternative==Alternative::inputAfterCore?input[i]:multiply(input[i],levels.inputLinear);
    expect(mac::updateD30Condition(raw,model,state.neural.value),"reference Raw4 accepts");
    mac::processD30CoreBlock32(output.data(),output.data(),model,state.neural.value);
    if(alternative==Alternative::inputAfterCore)for(auto& v:output)v=multiply(v,levels.inputLinear);
    if(alternative==Alternative::mergedScales){const float combined=multiply(levels.compensationLinear,levels.outputLinear);for(auto& v:output)v=multiply(v,combined);}
    else {for(auto& v:output)v=multiply(v,levels.compensationLinear);for(auto& v:output)v=multiply(v,levels.outputLinear);}
    if(alternative==Alternative::reversedGains){independentGain(output,state.polarity.value);independentGain(output,state.output.value);}
    else {independentGain(output,state.output.value);independentGain(output,state.polarity.value);}
}
void variableLevels(const Model& model){
    const std::array<mac::D30ActiveLevels,8> levels{{{.25f,.375f,1.5f},{1,1,1},{0,.5f,-1},
        {-0.f,.75f,1},{.75f,0,1},{1,.8f,0},{.25f,-.3f,.9f},{old::fromBits(0x3f800001),.33333f,.987f}}};
    for(auto mode:old::modes){setFpcr(mode);
        for(unsigned id=0;id<8;++id){Fixture actual,expected;
            actual.neural.value=old::makeInitialState(id%2);
            const float remaining[]{0,.5f,16,32,32.5f,33,96,960};
            actual.output.value={.7f,.3f,remaining[id]};actual.polarity.value={-.5f,1,remaining[7-id]};expected=actual;
            const auto initial=actual;
            for(unsigned block=0;block<12;++block){Controls raw{{.1f+.05f*float(block),.25f,.8f-.025f*float(block),.75f}};const auto rawBefore=raw;
                auto input=corpus::inputFor(id,block+1);AudioBuffer source(id%4),dest((id+2)%4);source.load(input);
                Audio result{};const auto before=expected;reference(input,result,raw,levels[id],model,expected);
                const bool inplace=block%2==0;float* output=inplace?source.data():dest.data();bool ok;
                {Observe observe;ok=mac::processD30ActiveBlock32(source.data(),output,raw,levels[id],model,actual.neural.value,actual.output.value,actual.polarity.value);}
                ++activeBlocks;++wiringBlocks;expect(ok,"variable levels and prepared ramps accepted");
                expect(!std::memcmp(output,result.data(),128),"audio equals independently expressed A64 surrounding arithmetic");
                expect(!std::memcmp(&actual.neural.value,&expected.neural.value,sizeof(State))
                    &&!std::memcmp(&actual.output.value,&expected.output.value,sizeof(GainState))
                    &&!std::memcmp(&actual.polarity.value,&expected.polarity.value,sizeof(GainState)),"whole D30 and both gain states match");
                expect(raw==rawBefore&&actual.neural.intact()&&actual.output.intact()&&actual.polarity.intact()
                    &&source.intact()&&dest.intact(),"variable-level canaries and immutable Raw4");
                if(!inplace)expect(!std::memcmp(source.data(),input.data(),128),"variable disjoint input unchanged");
                expect(fpcr()==mode,"variable path preserves FPCR");
                for(auto alternative:{Alternative::inputAfterCore,Alternative::mergedScales,Alternative::reversedGains}){
                    auto wrong=before;Audio other{};reference(input,other,raw,levels[id],model,wrong,alternative);
                    const bool different=std::memcmp(other.data(),result.data(),128)!=0;
                    if(alternative==Alternative::inputAfterCore)inputOrderWitnesses+=different;
                    if(alternative==Alternative::mergedScales)mergeWitnesses+=different;
                    if(alternative==Alternative::reversedGains)gainOrderWitnesses+=different;
                }
            }
            expect(std::memcmp(&actual.neural.value,&initial.neural.value,sizeof(State))!=0,"zero scales do not freeze neural progression");
        }
    }
    expect(inputOrderWitnesses>0&&mergeWitnesses>0&&gainOrderWitnesses>0,"witnesses distinguish nonlinear input order,separate scales and gain order");
}

void guards(const Model& model){
    for(auto mode:old::modes){setFpcr(mode);Fixture state;state.neural.value=old::makeInitialState(1);
        state.output.value={.7f,.3f,32.5f};state.polarity.value={1,-1,96};
        Controls raw{{.2f,.3f,.4f,.5f}};mac::D30ActiveLevels levels{.25f,.75f,1.5f};
        AudioBuffer input(1),output(2);const auto signal=corpus::inputFor(1,3);input.load(signal);
        auto reject=[&](const float* in,float* out,const Controls& c,mac::D30ActiveLevels l,GainState& gain,GainState& polarity){
            const auto beforeState=state;const auto beforeInput=input.values,beforeOutput=output.values;
            const auto beforeRaw=raw;const auto beforeGain=gain,beforePolarity=polarity;bool accepted;
            {Observe observe;accepted=mac::processD30ActiveBlock32(in,out,c,l,model,state.neural.value,gain,polarity);}++rejections;
            expect(!accepted,"invalid input rejected");
            expect(!std::memcmp(&state,&beforeState,sizeof(state))&&!std::memcmp(input.values.data(),beforeInput.data(),sizeof(beforeInput))
                &&!std::memcmp(output.values.data(),beforeOutput.data(),sizeof(beforeOutput))
                &&!std::memcmp(raw.data(),beforeRaw.data(),sizeof(raw))&&!std::memcmp(&gain,&beforeGain,sizeof(gain))
                &&!std::memcmp(&polarity,&beforePolarity,sizeof(polarity)),"rejection leaves all storage bit-identical");
        };
        reject(nullptr,output.data(),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),nullptr,raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),input.data()+1,raw,levels,state.output.value,state.polarity.value);
        reject(input.data()+1,input.data(),raw,levels,state.output.value,state.polarity.value);
        reject(reinterpret_cast<const float*>(reinterpret_cast<const char*>(input.data())+1),output.data(),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),reinterpret_cast<float*>(reinterpret_cast<char*>(output.data())+1),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),output.data(),raw,levels,state.output.value,state.output.value);
        reject(state.neural.value.condition.currentScale.data(),output.data(),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),state.neural.value.condition.currentOffset.data(),raw,levels,state.output.value,state.polarity.value);
        reject(model.network.input.data(),output.data(),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),raw.data(),raw,levels,state.output.value,state.polarity.value);
        reject(input.data(),&state.output.value.current,raw,levels,state.output.value,state.polarity.value);
        for(auto word:{0x7fc12345u,0xffc12345u,0x7f800000u,0xff800000u}){const float bad=old::fromBits(word);
            for(unsigned slot=0;slot<4;++slot){auto c=raw;c[slot]=bad;reject(input.data(),output.data(),c,levels,state.output.value,state.polarity.value);}
            for(unsigned slot=0;slot<3;++slot){auto l=levels;if(slot==0)l.inputLinear=bad;if(slot==1)l.compensationLinear=bad;if(slot==2)l.outputLinear=bad;
                reject(input.data(),output.data(),raw,l,state.output.value,state.polarity.value);}
            for(unsigned gain=0;gain<2;++gain)for(unsigned slot=0;slot<3;++slot){auto g=state.output.value;auto p=state.polarity.value;
                auto& selected=gain==0?g:p;if(slot==0)selected.current=bad;if(slot==1)selected.target=bad;if(slot==2)selected.remainingSamples=bad;
                reject(input.data(),output.data(),raw,levels,g,p);}
            for(unsigned sample=0;sample<32;++sample){input.load(signal);input.data()[sample]=bad;
                reject(input.data(),output.data(),raw,levels,state.output.value,state.polarity.value);}
            input.load(signal);
        }
        expect(state.neural.intact()&&state.output.intact()&&state.polarity.intact()&&input.intact()&&output.intact()
            &&fpcr()==mode,"all guard canaries and FPCR");
    }
}
}
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;auto models=std::make_unique<Models>();auto seeds=std::make_unique<Seeds>();
    const auto rawCases=old::makeRawCases();if(!validateInputs(*models,*seeds,rawCases))return 1;
    std::array<Digest,3> hashes{};for(unsigned i=0;i<3;++i)hashes[i]=sha(&(*models)[i].value,sizeof(Model));
    retainedIdentity(*models,rawCases);variableLevels((*models)[0].value);guards((*models)[0].value);
    for(unsigned i=0;i<3;++i)expect((*models)[i].intact()&&sha(&(*models)[i].value,sizeof(Model))==hashes[i],"whole immutable models and canaries");
    expect(news==0&&deletes==0,"zero C++ new/delete during direct active calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"retained_identity_matches\":%llu,\"active_blocks\":%llu,\"variable_level_blocks\":%llu,\"atomic_rejections\":%llu,\"order_witnesses\":{\"input\":%llu,\"merged_scales\":%llu,\"gains\":%llu},\"new\":%llu,\"delete\":%llu,\"new_original_calls\":0,\"native_profile_selected\":false}\n",
        failures?"false":"true",checks,failures,retainedMatches,activeBlocks,wiringBlocks,rejections,inputOrderWitnesses,mergeWitnesses,gainOrderWitnesses,news.load(),deletes.load());
    return failures?1:0;
}
