#include "RecoveredTapeModulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#if defined(TAPE_REFERENCE_X86)
#include "../../ReviewedPeImage.hpp"
#include <xmmintrin.h>
#endif

using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T> void read(std::istream& in,T& value) {
    in.read(reinterpret_cast<char*>(&value),sizeof(value));
    if (!in) throw std::runtime_error("Truncated input");
}
template<class T> void write(std::ostream& out,const T& value) {
    out.write(reinterpret_cast<const char*>(&value),sizeof(value));
    if (!out) throw std::runtime_error("Write failed");
}
void validate(const TapeWowFlutterState& state) {
    const auto& m=state.model;
    if (state.ringSize==0 || state.ringSize>768 || state.writeIndex>=state.ringSize
        || m.wowTableIndex<0 || m.wowTableIndex>=9805 || m.flutterTableIndex>=9805
        || m.wowTableSize!=9805 || m.flutterTableSize!=9805 || m.wowPointIndex>=4
        || !(m.wowPhase>=0 && m.wowPhase<=144 && m.flutterPhase>=0 && m.flutterPhase<=144
             && m.phaseIncrement>=0 && m.phaseIncrement<=144)
        || !std::isfinite(m.wowLevel) || !std::isfinite(m.flutterDepth) || !std::isfinite(m.wowGain))
        throw std::runtime_error("State outside reviewed domain");
    for (float x:m.wowPoints) if (!std::isfinite(x)) throw std::runtime_error("Point nonfinite");
    for (float x:state.ringStorage) if (!std::isfinite(x)) throw std::runtime_error("Ring nonfinite");
    for (const auto& f:m.filters) {
        for (float x:f.coefficients) if (!std::isfinite(x)) throw std::runtime_error("Coefficient nonfinite");
        for (float x:f.history) if (!std::isfinite(x)) throw std::runtime_error("History nonfinite");
    }
}
void normalize(TapeWowFlutterState& state) {
    state.model.wowTable=nullptr; state.model.flutterTable=nullptr; state.ring=nullptr;
}
struct GuardedState {
    std::array<unsigned char,64> before;
    TapeWowFlutterState state;
    std::array<unsigned char,64> after;
    GuardedState() {before.fill(0xa5);after.fill(0x5a);}
    void check() const {
        if (!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})
            || !std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))
            throw std::runtime_error("State guard changed");
    }
};
struct GuardedAudio {
    std::array<unsigned char,64> before;
    std::array<float,32> samples;
    std::array<unsigned char,64> after;
    GuardedAudio() {before.fill(0xc3);after.fill(0x3c);}
    void check() const {
        if (!std::all_of(before.begin(),before.end(),[](auto x){return x==0xc3;})
            || !std::all_of(after.begin(),after.end(),[](auto x){return x==0x3c;}))
            throw std::runtime_error("Audio guard changed");
    }
};
}

int main(int argc,char** argv) {
    try {
        if (argc!=4) throw std::runtime_error("Usage: tape-reference PE input.bin output.bin");
#if defined(TAPE_REFERENCE_X86)
        const reloaded::oracle::Region regions[] {
            {0x14061ae30,812,true},{0x142184260,724,true},{0x142183dd0,1158,true},
            {0x1403fd610,16,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
            {0x1403e9610,11,true},{0x14061ab40,76,true},{0x140485860,16,true},
            {0x145c65810,39220,false},{0x145c6f150,39220,false},
            {0x145cdf818,4,false},{0x145cdf93c,4,false},{0x145cdfa54,4,false},
            {0x145cdfba0,4,false},{0x145cdffc8,4,false},{0x145ce00e8,4,false},
            {0x145ce03b8,4,false},{0x145ce1a00,32,false},{0x145ce1aa0,32,false},
            {0x145cdf8c4,4,false}
            ,{0x142184830,322,true},{0x142184560,705,true},{0x14058ceb0,129,true}
            ,{0x1405857e0,460,true} // Includes its original RVA dispatch table.
            ,{0x142187dc0,370,true},{0x142188140,351,true},{0x142187c40,229,true}
            ,{0x1403e9620,5,true},{0x1403e9640,5,true}
            ,{0x142193090,1279,true},{0x142194b30,1782,true},{0x145ce34f0,0xec0,false}
            ,{0x1404b7c40,5,true},{0x142195a70,1651,true},{0x145ce3d20,0xf0,false}
            ,{0x141644c60,0x1a6,true},{0x141645120,0x3b,true}
            ,{0x141645190,8,true},{0x141645200,0x1a,true}
            ,{0x14530b4b4,8,false},{0x14530b4bc,8,false},{0x14530b4c4,8,false}
            ,{0x14530b4cc,8,false},{0x14530b4d4,8,false},{0x14530b4dc,8,false}
            ,{0x14530b540,16,false},{0x14530b550,16,false},{0x14530b560,16,false}
            ,{0x14530b570,16,false},{0x14530b780,8,false},{0x145311010,8,false}
            ,{0x145310c10,512,false},{0x14624559c,4,false,true}
            ,{0x145cdf788,4,false},{0x145ce0208,4,false},{0x145ce0668,4,false}
            ,{0x145cdf880,4,false},{0x145cdf9a8,4,false},{0x145cdf9e0,4,false}
            ,{0x145cdfaa0,4,false},{0x145cdfae8,4,false},{0x145cdfbb0,4,false}
            ,{0x145ce0278,4,false},{0x145ce011c,4,false},{0x145ce062c,4,false}
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        using Entry=void (__attribute__((ms_abi)) *)(TapeWowFlutterState*,float**);
        using Generator=void (__attribute__((ms_abi)) *)(TapeModulationModel*,float*);
        using Update=void (__attribute__((ms_abi)) *)(TapeWowFlutterState*,float);
        const auto process=reinterpret_cast<Entry>(0x14061ae30ull);
        const auto wow=reinterpret_cast<Generator>(0x142184260ull);
        const auto flutter=reinterpret_cast<Generator>(0x142183dd0ull);
        const auto update=reinterpret_cast<Update>(0x14061ab40ull);
        using ModelControl=void (__attribute__((ms_abi)) *)(TapeModulationModel*,float);
        const auto prepareModel=reinterpret_cast<ModelControl>(0x142184830ull);
        const auto shapeModel=reinterpret_cast<ModelControl>(0x142184560ull);
        std::cerr<<"original-x86_64-ms_abi mxcsr="<<_mm_getcsr()<<'\n';
#else
#if defined(__aarch64__)
        std::uint64_t fpcr;asm volatile("mrs %0, fpcr":"=r"(fpcr));
        std::cerr<<"portable-arm64 fpcr="<<fpcr<<'\n';
#endif
#endif
        std::ifstream in(argv[2],std::ios::binary);
        std::ofstream out(argv[3],std::ios::binary);
        if (!in || !out) throw std::runtime_error("Cannot open input/output");
        std::array<char,8> magic; read(in,magic);
        if (magic!=std::array<char,8>{'N','D','S','P','T','P','0','1'}) throw std::runtime_error("Wrong magic");
        std::uint32_t cases;read(in,cases);
        if (cases==0 || cases>1024) throw std::runtime_error("Case count refused");
        write(out,magic);write(out,cases);
        std::uint64_t blocksTotal=0;
        for (unsigned n=0;n<cases;++n) {
            std::uint32_t blocks,kind;read(in,blocks);read(in,kind);
            if (blocks==0 || blocks>32768 || kind>9) throw std::runtime_error("Invalid kind/count");
            GuardedState guarded;
            auto& state=guarded.state;read(in,state);validate(state);
#if defined(TAPE_REFERENCE_X86)
            state.model.wowTable=reinterpret_cast<const float*>(0x145c65810ull);
            state.model.flutterTable=reinterpret_cast<const float*>(0x145c6f150ull);
            state.ring=state.ringStorage.data();
#else
            bindTapeWowFlutterStorage(state);
#endif
            if (kind>=6) {
                const float rate=state.model.sampleRate,shape=state.model.shape;
                if (!(rate>=8000 && rate<=96000 && shape>=0 && shape<=1))
                    throw std::runtime_error("Prepare/shape domain refused");
                for (const auto& f:state.model.filters)
                    if (!(f.type==0 || f.type==4 || f.type==6 || f.type==8))
                        throw std::runtime_error("Initial filter type outside reviewed prepare domain");
#if defined(TAPE_REFERENCE_X86)
                if (kind==7) shapeModel(&state.model,shape);
                else prepareModel(&state.model,rate);
#else
                bool ok;
                if (kind==7) ok=setTapeModulationShape(state.model,shape);
                else if (kind==9) ok=resetRecoveredTapeWowFlutter(state,rate,state.model.wowLevel,shape);
                else ok=prepareTapeModulationModel(state.model,rate);
                if (!ok) throw std::runtime_error("Native prepare/shape refused");
#endif
                guarded.check();validate(state);
            }
            if (kind==1 || kind==2) {
                const float level=state.model.wowLevel;
                if (!(level>=0 && level<=1)) throw std::runtime_error("Level refused");
#if defined(TAPE_REFERENCE_X86)
                update(&state,level);
#else
                if (!setTapeModulationLevel(state,level)) throw std::runtime_error("Native update refused");
#endif
            }
            std::vector<std::array<float,32>> outputs(blocks);
            for (unsigned b=0;b<blocks;++b) {
                GuardedAudio audio;read(in,audio.samples);
                for (float x:audio.samples) if (!std::isfinite(x)) throw std::runtime_error("Audio nonfinite");
                if ((kind==3 || kind==8) && b%127==0) {
                    constexpr float values[]{0,.25f,.5f,.75f,1};
                    const float level=values[(b/127)%5];
#if defined(TAPE_REFERENCE_X86)
                    update(&state,level);
#else
                    if (!setTapeModulationLevel(state,level)) throw std::runtime_error("Native stream update refused");
#endif
                }
                if (kind==8 && b%211==0) {
                    constexpr float shapes[]{0,.25f,.5f,.7f,1};
                    const float shape=shapes[(b/211)%5];
#if defined(TAPE_REFERENCE_X86)
                    shapeModel(&state.model,shape);
#else
                    if (!setTapeModulationShape(state.model,shape)) throw std::runtime_error("Shape update refused");
#endif
                }
#if defined(TAPE_REFERENCE_X86)
                float* channel=audio.samples.data();
                if (kind==4) wow(&state.model,channel);
                else if (kind==5) flutter(&state.model,channel);
                else if (kind!=2 && kind!=6 && kind!=7) process(&state,&channel);
#else
                if (kind==4) renderTapeWowBlock32(audio.samples.data(),state.model);
                else if (kind==5) renderTapeFlutterBlock32(audio.samples.data(),state.model);
                else if (kind!=2 && kind!=6 && kind!=7) processTapeWowFlutterBlock32(audio.samples.data(),state);
#endif
                guarded.check();audio.check();validate(state);
                outputs[b]=audio.samples;
            }
            normalize(state);
            write(out,blocks);write(out,kind);write(out,state);
            for (const auto& audio:outputs) write(out,audio);
            blocksTotal+=blocks;
        }
        if (in.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Trailing input");
        std::cerr<<"cases="<<cases<<" record_blocks="<<blocksTotal<<" canaries=unchanged\n";
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
