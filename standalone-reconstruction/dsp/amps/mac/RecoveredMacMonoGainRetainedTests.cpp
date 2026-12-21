#include "RecoveredMacMonoGain.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Retained MonoGain math is qualified for Apple ARM64.
#endif
namespace {
using reloaded::dsp::GainState;
namespace mac=reloaded::dsp::amps::mac;
#include "MacMonoGainRetainedGolden.inc"
struct Raw20 {float sampleRate,milliseconds;GainState gain;};
struct InputBlock {std::uint32_t write,reserved;float target,remaining;std::array<float,32> input;};
struct InputCase {std::uint32_t id,stateOffset,audioOffset,reserved;Raw20 raw;std::array<InputBlock,4> blocks;};
struct CorpusHeader {char magic[8];std::uint32_t version,cases,blocks,frames;};
struct Corpus {CorpusHeader header;std::array<InputCase,64> cases;};
struct OutputHeader {char magic[8];std::uint32_t version,fpcr,cases,blocks,packetBytes,reserved;};
struct Packet {std::uint32_t id,block;Raw20 raw;std::array<float,32> audio;};
struct Output {OutputHeader header;std::array<Packet,256> packets;};
static_assert(sizeof(Raw20)==20&&offsetof(Raw20,gain)==8&&sizeof(GainState)==12);
static_assert(sizeof(InputBlock)==144&&sizeof(InputCase)==612&&sizeof(Corpus)==39192);
static_assert(sizeof(OutputHeader)==32&&sizeof(Packet)==156&&sizeof(Output)==39968);
static_assert(sizeof(retainedMonoGainCorpusWords)==sizeof(Corpus));
static_assert(sizeof(retainedMonoGainReference0Words)==sizeof(Output)
              &&sizeof(retainedMonoGainReference1Words)==sizeof(Output));

std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,packets=0,differentWords=0;
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t incoming=fpcr();~RestoreFp(){setFpcr(incoming);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}
bool shaMatches(const void* bytes,std::size_t count,const char* expected){
    if(count>UINT32_MAX)return false;unsigned char digest[32];CC_SHA256(bytes,static_cast<CC_LONG>(count),digest);
    char actual[65];for(unsigned i=0;i<32;++i)std::snprintf(actual+2*i,3,"%02x",digest[i]);
    return std::strcmp(actual,expected)==0;
}
struct RawBuffer {
    alignas(16) std::array<std::uint8_t,64+4+20+64> storage;
    Raw20* raw;
    RawBuffer(unsigned offset,const Raw20& seed):raw(nullptr){
        storage.fill(0xb7);raw=new(storage.data()+64+offset*4)Raw20(seed);
    }
    bool intact()const{
        const auto start=std::size_t(reinterpret_cast<const std::uint8_t*>(raw)-storage.data());
        for(std::size_t i=0;i<storage.size();++i)if((i<start||i>=start+20)&&storage[i]!=0xb7)return false;
        return true;
    }
};
struct AudioBuffer {
    alignas(16) std::array<std::uint8_t,64+12+128+64> storage;
    float* audio;
    explicit AudioBuffer(unsigned offset):audio(nullptr){
        storage.fill(0x69);audio=reinterpret_cast<float*>(storage.data()+64+offset*4);
        for(unsigned i=0;i<32;++i)new(audio+i)float(0);
    }
    bool intact()const{
        const auto start=std::size_t(reinterpret_cast<const std::uint8_t*>(audio)-storage.data());
        for(std::size_t i=0;i<storage.size();++i)if((i<start||i>=start+128)&&storage[i]!=0x69)return false;
        return true;
    }
};
unsigned countDifferentWords(const void* a,const void* b,std::size_t words){
    const auto* aa=static_cast<const std::uint8_t*>(a);const auto* bb=static_cast<const std::uint8_t*>(b);
    unsigned count=0;for(std::size_t i=0;i<words;++i)if(std::memcmp(aa+i*4,bb+i*4,4)!=0)++count;return count;
}
void runMode(const Corpus& corpus,const std::uint32_t* words,unsigned modeIndex){
    const std::uint32_t mode=modeIndex?0x01000000:0;
    Output reference{};std::memcpy(&reference,words,sizeof(reference));
    expect(shaMatches(words,sizeof(reference),retainedMonoGainReferenceSha[modeIndex]),"retained full reference fingerprint");
    expect(std::memcmp(reference.header.magic,"MMGREF1\0",8)==0&&reference.header.version==1
        &&reference.header.fpcr==mode&&reference.header.cases==64&&reference.header.blocks==4
        &&reference.header.packetBytes==156&&reference.header.reserved==0,"retained reference schema/FP mode");
    setFpcr(mode);expect(fpcr()==mode,"set caller FPCR0/FZ1");
    Output actual{};std::memcpy(actual.header.magic,"MMGREF1\0",8);
    actual.header.version=1;actual.header.fpcr=mode;actual.header.cases=64;
    actual.header.blocks=4;actual.header.packetBytes=156;actual.header.reserved=0;
    countHeap=true;
    for(unsigned caseId=0;caseId<64;++caseId){
        const auto& input=corpus.cases[caseId];
        expect(input.id==caseId&&input.reserved==0&&input.stateOffset<=1&&input.audioOffset<=3,"retained case identity/legal offsets");
        // Clamp no values: each seed and target/countdown replacement comes
        // verbatim from the input DATA frozen before the original calls.
        RawBuffer raw(input.stateOffset,input.raw);AudioBuffer audio(input.audioOffset);
        for(unsigned blockId=0;blockId<4;++blockId){
            const auto& block=input.blocks[blockId];const auto index=caseId*4+blockId;
            expect(block.write<=1&&block.reserved==0,"retained explicit-state replacement tag");
            if(block.write){raw.raw->gain.target=block.target;raw.raw->gain.remainingSamples=block.remaining;}
            std::memcpy(audio.audio,block.input.data(),128);
            const auto before=*raw.raw;
            mac::processMonoGainBlock32(audio.audio,raw.raw->gain);
            auto& packet=actual.packets[index];packet.id=caseId;packet.block=blockId;
            std::memcpy(&packet.raw,raw.raw,20);std::memcpy(packet.audio.data(),audio.audio,128);
            const auto& expected=reference.packets[index];++packets;
            expect(expected.id==caseId&&expected.block==blockId,"all retained packet IDs/order");
            const auto stateDiff=countDifferentWords(&packet.raw,&expected.raw,5);
            const auto audioDiff=countDifferentWords(packet.audio.data(),expected.audio.data(),32);
            differentWords+=stateDiff+audioDiff;
            expect(stateDiff==0&&audioDiff==0,"all retained state20B and audio128B words exact");
            if((stateDiff||audioDiff)&&failures<12)std::fprintf(stderr,"FPCR=%08x case=%u block=%u stateDiff=%u audioDiff=%u\n",mode,caseId,blockId,stateDiff,audioDiff);
            expect(std::memcmp(&before,raw.raw,8)==0&&std::memcmp(&before.gain.target,&raw.raw->gain.target,4)==0,"Fs/ms/target immutable exactly");
            expect(raw.intact()&&audio.intact(),"in-place4-aligned state/audio canaries");
            expect(fpcr()==mode,"kernel preserves caller FPCR");
        }
    }
    countHeap=false;
    expect(std::memcmp(&actual,&reference,sizeof(actual))==0,"all39968 retained bytes including packet headers");
    expect(shaMatches(&actual,sizeof(actual),retainedMonoGainReferenceSha[modeIndex]),"rendered permanent packets match retained full SHA");
}
}
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;Corpus corpus{};std::memcpy(&corpus,retainedMonoGainCorpusWords,sizeof(corpus));
    expect(shaMatches(retainedMonoGainCorpusWords,sizeof(corpus),retainedMonoGainCorpusSha),"retained input corpus fingerprint");
    expect(std::memcmp(corpus.header.magic,"MMGCASE1",8)==0&&corpus.header.version==1
        &&corpus.header.cases==64&&corpus.header.blocks==4&&corpus.header.frames==32,"retained input schema");
    news=0;deletes=0;
    runMode(corpus,retainedMonoGainReference0Words,0);
    runMode(corpus,retainedMonoGainReference1Words,1);
    expect(packets==512,"all512 retained packets exercised");
    expect(news==0&&deletes==0,"zero new/delete in retained block loops");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"retained_packets\":%llu,\"state_words\":2560,\"audio_words\":16384,\"retained_bytes\":79936,\"different_words\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"permanent_replay_against_retained_original_data\",\"new_original_calls\":0}\n",failures?"false":"true",checks,packets,differentWords,failures,news.load(),deletes.load());
    return failures?1:0;
}
