#pragma once
// OWN procedural DATA fixture for the retained Mac D30 numerical corpus.
#include "standalone-reconstruction/dsp/amps/mac/MacD30ConditionerCorpus.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace reloaded::tests::macD30CoreCorpus {
namespace legacy=reloaded::tests::macD30Corpus;
using Model=legacy::Model;using State=legacy::State;using Controls=legacy::Controls;
using Digest=legacy::Digest;using Audio=std::array<float,32>;
constexpr unsigned models=3,selected=12,modesCount=2,cases=24,blocks=16,frames=32,records=384;
inline constexpr std::array<std::uint32_t,12> selectedIds{{0,1,30,31,32,33,38,39,62,63,96,159}};
inline constexpr char corpusSha256[]="299a573f0871521b31730e3d6a0f9b99ea423945c8e2de1a31e00bc57035a80c";
inline constexpr char sourceConditionerSha256[]="c38ee696a0d54c846668872f73cfa73003a2a203431820de60b6c561f6763598";
inline constexpr char referenceSha256[]="57bec6baa76e5dd184640d921d625894e4d9ab9a48151be9a9aec5b1989c4ea2";
inline constexpr const char* modelSha256[]{
    "16d02aa8bb5363902c6d134b2fe384f5fd9a1e49b637bf8b0dae8b97b1a3e25b",
    "21ffe21ee000796abf4c8e4adcd1e2ccec794594623005944c65cec1b0bd8478",
    "e3bc2e1534c5e0766871cfc0bfaadb4e850da817e86f2aa7f080c37200781f73"};

struct CorpusHeader {
    char magic[8];std::uint32_t version,cases,selected,modes,blocks,frames,models,modelBytes,stateBytes,caseBytes;
    Digest sourceCorpus,sourceConditioner;std::array<std::uint32_t,4> reserved;
};
struct CoreCase {
    std::uint32_t mode,selectedIndex,sourceCaseID,inplace;
    Controls raw;State initial,conditioned;std::array<Audio,16> input;
};
struct ResultHeader {
    char magic[8];std::uint32_t version,cases,blocks,frames,stateBytes,recordBytes,records,reserved0,reserved1,reserved2;
    Digest corpus,sourceConditioner;std::array<std::uint32_t,4> reserved;
};
struct Result {
    std::uint32_t mode,selectedIndex,sourceCaseID,blockIndex;State state;Audio audio;
};
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559
    &&std::numeric_limits<float>::digits==24&&std::numeric_limits<float>::max_exponent==128);
static_assert(sizeof(std::uint32_t)==4&&std::numeric_limits<std::uint32_t>::digits==32);
static_assert(sizeof(Model)==58628&&sizeof(State)==5504&&sizeof(Audio)==128);
static_assert(sizeof(CorpusHeader)==128&&offsetof(CorpusHeader,sourceCorpus)==48);
static_assert(sizeof(CoreCase)==13088&&offsetof(CoreCase,raw)==16&&offsetof(CoreCase,initial)==32);
static_assert(offsetof(CoreCase,conditioned)==5536&&offsetof(CoreCase,input)==11040);
static_assert(sizeof(ResultHeader)==128&&offsetof(ResultHeader,corpus)==48);
static_assert(sizeof(Result)==5648&&offsetof(Result,state)==16&&offsetof(Result,audio)==5520);
static_assert(std::is_standard_layout<CoreCase>::value&&std::is_trivially_copyable<CoreCase>::value);
constexpr std::size_t corpusBytes=sizeof(CorpusHeader)+3*sizeof(Model)+24*sizeof(CoreCase);
constexpr std::size_t resultBytes=sizeof(ResultHeader)+384*sizeof(Result);
static_assert(corpusBytes==490124&&resultBytes==2168960);

inline bool representationAdmitted() noexcept {
    const std::uint32_t word=0x01020304;std::array<std::uint8_t,4> bytes{};
    std::memcpy(bytes.data(),&word,4);float one=1.f;std::uint32_t oneBits=0;
    std::memcpy(&oneBits,&one,4);return bytes[0]==4&&bytes[1]==3&&bytes[2]==2&&bytes[3]==1&&oneBits==0x3f800000;
}
// Exact inputFor from the fixed generator. This RNG is distinct from the
// old Raw4 seed0xd30c0de1; arithmetic intentionally wraps uint32.
inline Audio inputFor(unsigned selectedIndex,unsigned block) noexcept {
    Audio input{};
    if(block==1)input[0]=.5f;
    else if(block==2)input[31]=-.5f;
    else if(block==3)for(unsigned f=0;f<32;++f)input[f]=(f%2)?-.25f:.25f;
    else if(block==4)for(unsigned f=0;f<32;++f)input[f]=float(int(f)-16)*0x1p-6f;
    else if(block==5||block==6)for(auto& value:input)value=legacy::fromBits(block==5?0x3dcccccd:0xbdcccccd);
    else if(block>=7&&block<=9){
        constexpr std::uint32_t patterns[][4]{{0,0x80000000,1,0x80000001},
            {0x00800000,0x80800000,0x007fffff,0x807fffff},
            {0x3effffff,0x3f000000,0xbeffffff,0xbf000000}};
        for(unsigned f=0;f<32;++f)input[f]=legacy::fromBits(patterns[block-7][f%4]);
    } else if(block>=10){
        std::uint32_t seed=0xd30c0ae1u^(selectedIndex*0x9e3779b9u)^(block*0x85ebca6bu);
        for(auto& value:input){seed=seed*1664525u+1013904223u;value=float(int(seed>>16)-32768)*0x1p-16f;}
    }
    return input;
}
inline CorpusHeader makeCorpusHeader(const Digest& oldCorpus,const Digest& conditioner) noexcept {
    return {{'D','3','0','N','C','R','P','1'},1,24,12,2,16,32,3,58628,5504,13088,oldCorpus,conditioner,{}};
}
// Caller supplies the already HASH-VALIDATED conditioned seed for this mode.
// modeIndex0..1 and selectedIndex0..11 are explicit fixture preconditions.
inline CoreCase makeCase(unsigned modeIndex,unsigned selectedIndex,
                         const std::array<Controls,32>& rawCases,const State& seed) noexcept {
    const auto id=selectedIds[selectedIndex];const auto old=legacy::makeCase(id,rawCases);
    CoreCase value{};value.mode=legacy::modes[modeIndex];value.selectedIndex=selectedIndex;
    value.sourceCaseID=id;value.inplace=unsigned(selectedIndex%2==0);
    std::memcpy(value.raw.data(),old.raw.data(),16);std::memcpy(&value.initial,&old.initial,5504);
    std::memcpy(&value.conditioned,&seed,5504);
    for(unsigned block=0;block<16;++block)value.input[block]=inputFor(selectedIndex,block);
    return value;
}
inline ResultHeader makeResultHeader(const Digest& corpus,const Digest& conditioner) noexcept {
    return {{'D','3','0','N','O','U','T','1'},1,24,16,32,5504,5648,384,0,0,0,corpus,conditioner,{}};
}
} // namespace reloaded::tests::macD30CoreCorpus
