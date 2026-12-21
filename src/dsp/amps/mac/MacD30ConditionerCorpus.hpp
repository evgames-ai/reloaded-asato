#pragma once
// OWN deterministic input DATA reconstruction. No Source code or file access.
// This reproduces the corpus frozen BEFORE the single retained capture.
#include "standalone-reconstruction/dsp/amps/RecoveredD30.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace reloaded::tests::macD30Corpus {
using Model = dsp::amps::D30ModelData;
using State = dsp::amps::D30State;
using Controls = std::array<float,4>;
using Digest = std::array<std::uint8_t,32>;
constexpr unsigned modelCount=3,rawCount=32,caseCount=192,modeCount=2,recordCount=384;
constexpr std::array<std::uint32_t,2> modes{{0,0x01000000}};
inline constexpr char corpusSha256[]="4aa90900c21822132355a301428e9f74afeea50a6da4451a929be2957ec5640e";
constexpr std::size_t corpusBytes=1238828,resultBytes=2119744;

namespace trainedFixture {
using D30ModelData = Model;
#include "standalone-reconstruction/dsp/amps/D30ModelData.inc"
}

inline float fromBits(std::uint32_t word) noexcept {
    float value;std::memcpy(&value,&word,4);return value;
}

// id must be0..2. Model0 is the explicit existing OWN data fixture; this
// helper makes no assertion about the Mac loader or public control binding.
inline void makeModel(unsigned id,Model& model) noexcept {
    if(id==0){std::memcpy(&model,&trainedFixture::modelData,sizeof(model));return;}
    model=Model{};
    for(unsigned i=0;i<4608;++i){
        model.scaleMatrix[i]=float(int(i%7)-3)*0x1p-8f;
        model.offsetMatrix[i]=float(int(i%5)-2)*0x1p-9f;
    }
    for(unsigned i=0;i<288;++i){
        model.scaleBias[i]=float(int(i%9)-4)*0x1p-6f;
        model.offsetBias[i]=float(int(i%3)-1)*0x1p-7f;
    }
    if(id==1){
        for(unsigned i=0;i<576;++i)model.hyperWeights[i]=float(int(i%11)-5)*0x1p-6f;
        for(unsigned i=0;i<48;++i)model.hyperBias[i]=float(int(i%5)-2)*0x1p-5f;
    } else {
        // Algebraic FMA witness, prescribed before any numerical observation.
        model.hyperWeights[0]=fromBits(0x3f800001);
        model.hyperBias[0]=fromBits(0xbf800002);
        for(unsigned output=1;output<16;++output)
            model.hyperWeights[output*4+(output%4)]=.5f;
        for(unsigned layer=0;layer<2;++layer)for(unsigned output=0;output<16;++output)
            model.hyperWeights[64+layer*256+output*16+output]=1.f;
    }
}

// These names describe OWN explicit fixtures, not recovered cold/reset policy.
inline State makeInitialState(unsigned warm) noexcept {
    State state{};
    if(warm){
        constexpr std::uint32_t pattern[]{0,0x80000000,1,0x80000001,
            0x00800001,0x80800001,0x3e000000,0xbe800000};
        for(std::size_t offset=0;offset<sizeof(state);offset+=4){
            const auto word=pattern[(offset/4)%8];
            std::memcpy(reinterpret_cast<std::uint8_t*>(&state)+offset,&word,4);
        }
    }
    return state;
}

inline std::array<Controls,rawCount> makeRawCases() noexcept {
    std::array<Controls,rawCount> raw{};
    for(unsigned corner=0;corner<16;++corner)for(unsigned slot=0;slot<4;++slot)
        raw[corner][slot]=float((corner>>slot)&1);
    raw[16]={{.5f,.5f,.5f,.5f}};
    raw[17]={{fromBits(0),fromBits(0x80000000),fromBits(1),fromBits(0x80000001)}};
    raw[18]={{-1.5f,2.f,.25f,-.125f}};
    raw[19]={{fromBits(0x3f800001),.25f,.5f,.75f}};
    std::uint32_t seed=0xd30c0de1;
    for(unsigned i=20;i<32;++i)for(unsigned slot=0;slot<4;++slot){
        seed=seed*1664525u+1013904223u;
        raw[i][slot]=float(seed>>16)*0x1p-16f;
    }
    return raw;
}

struct CorpusHeader {
    char magic[8];std::uint32_t version,models,cases,modelBytes,stateBytes,caseBytes;
};
struct Case {
    std::uint32_t id,model,warm,rawIndex;Controls raw;State initial;
};
struct ResultHeader {
    char magic[8];std::uint32_t version,cases,modes,stateBytes,recordBytes,callLimit;
    Digest corpus;
};
struct Result {
    std::uint32_t mode,id,model,reserved;State state;
};
static_assert(sizeof(Model)==58628&&sizeof(State)==5504&&sizeof(Controls)==16);
static_assert(sizeof(CorpusHeader)==32&&sizeof(Case)==5536);
static_assert(sizeof(ResultHeader)==64&&sizeof(Result)==5520);
static_assert(offsetof(Case,raw)==16&&offsetof(Case,initial)==32);
static_assert(offsetof(Result,state)==16&&offsetof(ResultHeader,corpus)==32);
static_assert(std::is_trivially_copyable<Model>::value&&std::is_trivially_copyable<State>::value);
static_assert(corpusBytes==sizeof(CorpusHeader)+modelCount*sizeof(Model)+caseCount*sizeof(Case));
static_assert(resultBytes==sizeof(ResultHeader)+recordCount*sizeof(Result));

inline CorpusHeader makeCorpusHeader() noexcept {
    return {{'D','3','0','C','O','R','P','1'},1,modelCount,caseCount,
        sizeof(Model),sizeof(State),sizeof(Case)};
}
inline Case makeCase(unsigned id,const std::array<Controls,rawCount>& raw) noexcept {
    Case value{};value.id=id;value.model=id/64;value.warm=id%2;value.rawIndex=(id%64)/2;
    std::memcpy(value.raw.data(),raw[value.rawIndex].data(),sizeof(value.raw));
    const auto initial=makeInitialState(value.warm);
    std::memcpy(&value.initial,&initial,sizeof(initial));return value;
}
inline ResultHeader makeResultHeader(const Digest& corpus) noexcept {
    return {{'D','3','0','O','U','T','0','1'},1,caseCount,modeCount,sizeof(State),
        sizeof(Result),recordCount,corpus};
}
} // namespace reloaded::tests::macD30Corpus
