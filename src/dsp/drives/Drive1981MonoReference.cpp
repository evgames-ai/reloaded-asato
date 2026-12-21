// Private mono arithmetic oracle. No PE startup, imports, allocator, TLS or
// protection code is mapped. Every executable range below is explicitly read
// and bounded; all object storage belongs to this harness.
#include "RecoveredDrive1981Mono.hpp"
#include "../ReviewedPeImage.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp;
using namespace reloaded::dsp::drives;

struct Packet {
    Drive1981MonoState state;
    std::array<float,32> samples;
    std::uint32_t command, blocks;
    std::array<float,4> controls; // drive/cut/volume/bypassed
};
static_assert(sizeof(Drive1981MonoState) == 3044 && sizeof(Packet) == 3196);

#ifdef DRIVE_REFERENCE_X86
#if !defined(__x86_64__)
#error Reference mode requires x86-64
#endif
static constexpr reloaded::oracle::Region regions[] {
    {0x140581610,1068,true}, {0x140581b20,1048,true},
    {0x1405808b0,633,true}, {0x1405840f0,845,true}, {0x140584440,1992,true},
    {0x142191940,5,true}, {0x142191950,256,true},
    {0x140581f40,382,true}, {0x1403e9550,9,true},
    {0x1416429a8,100,true}, {0x1416464b0,73,true},
    {0x140580f20,252,true}, {0x140580b50,203,true}, {0x14057a640,75,true},
    {0x1405815d0,51,true}, {0x14057ed70,136,true},
    {0x1403e9630,11,true}, {0x14044f710,5,true},
    {0x142194558,101,true}, {0x1416463d8,213,true}, {0x142193f14,577,true},
    {0x145cdf7a8,4,false}, {0x145ce0338,4,false}, {0x145cdf870,4,false},
    {0x145ce1330,16,false}, {0x145cdf7e0,4,false}, {0x145ce02d4,4,false},
    {0x145cdfba0,4,false}, {0x145ce062c,4,false}, {0x145ce1350,16,false},
    {0x145cdf880,4,false}, {0x145ce0278,4,false}, // dB scale .05, pow base 10
    {0x145ce1be0,32,false}, {0x145ce1ba0,32,false}, {0x145ce1390,16,false},
    {0x145ce1640,32,false}, {0x145ce1660,32,false}, {0x145ce1680,32,false},
    {0x145ce16a0,32,false}, {0x145ce16c0,32,false}, {0x145ce1700,32,false},
    {0x145ce17a0,32,false}, {0x145ce17c0,32,false}, {0x145ce1820,32,false},
    {0x145ce1880,32,false}, {0x145ce1960,32,false}, {0x145ce1bc0,32,false},
    // Narrow positive-base10 CRT branches independently verified by amps.
    {0x141644c60,0x1a6,true}, {0x141645120,0x3b,true},
    {0x141645190,8,true}, {0x141645200,0x1a,true},
    {0x14530b4b4,8,false}, {0x14530b4bc,8,false},
    {0x14530b4c4,8,false}, {0x14530b4cc,8,false},
    {0x14530b4d4,8,false}, {0x14530b4dc,8,false},
    {0x14530b540,16,false}, {0x14530b550,16,false},
    {0x14530b560,16,false}, {0x14530b570,16,false},
    {0x14530b780,8,false}, {0x145311010,8,false},
    {0x145310c10,512,false}, {0x14624559c,4,false,true},
};

class MonoReference {
    alignas(64) std::array<std::uint8_t,0x7a4> storage {};
    alignas(32) std::array<float,64> recurrentScratch {};
    alignas(16) std::array<float,32> conditionerScratch {};
    std::uint8_t* core = storage.data()+0x100;
    void pointer(unsigned offset,const void* value) {
        std::memcpy(core+offset,&value,sizeof(value));
    }
    template<typename T> void put(unsigned offset,const T& value) {
        std::memcpy(core+offset,&value,sizeof(value));
    }
    template<typename T> void get(unsigned offset,T& value) const {
        std::memcpy(&value,core+offset,sizeof(value));
    }
    void putGain(unsigned offset,const GainState& gain,const GainTiming& timing) {
        put(offset,timing); put(offset+8,gain);
    }
    void getGain(unsigned offset,GainState& gain) const { get(offset+8,gain); }
public:
    void import(Drive1981MonoState& state) {
        const auto& weights=recoveredDrive1981Weights();
        constexpr unsigned nn=0x298;
        pointer(nn+0x98,weights.recurrent.input.data());
        pointer(nn+0xa0,weights.recurrent.recurrentFirst.data());
        pointer(nn+0xa8,weights.recurrent.inputHigher.data());
        pointer(nn+0xb0,weights.recurrent.recurrentHigher.data());
        pointer(nn+0xb8,weights.recurrent.output.data());
        pointer(nn+0xc0,weights.recurrent.biases.data());
        put(nn+0xc8,weights.recurrent.outputBias);
        pointer(nn+0xd0,weights.conditioning.projectionScale.data());
        pointer(nn+0xd8,weights.conditioning.baseScale.data());
        pointer(nn+0xe0,weights.conditioning.projectionBias.data());
        pointer(nn+0xe8,weights.conditioning.baseBias.data());
        pointer(nn+0xf0,state.recurrent.targetScale.data());
        pointer(nn+0xf8,state.recurrent.targetBias.data());
        pointer(nn+0x100,state.recurrent.scale.data());
        pointer(nn+0x108,state.recurrent.bias.data());
        pointer(nn+0x110,state.recurrent.hidden.data());
        pointer(nn+0x118,recurrentScratch.data());
        pointer(nn+0x120,weights.conditioning.dense.data());
        pointer(nn+0x128,weights.conditioning.denseBias.data());
        pointer(nn+0x130,conditionerScratch.data());
        put(nn+0x138,state.drive); put(nn+0x13c,state.cut);
        putGain(0xc0,state.dryMagnitude,state.magnitudeTiming);
        putGain(0xd4,state.dryPolarity,state.polarityTiming);
        putGain(0x270,state.wetMagnitude,state.magnitudeTiming);
        putGain(0x284,state.wetPolarity,state.polarityTiming);
        putGain(0x460,state.dryMix,state.mixTiming);
        putGain(0x474,state.wetMix,state.mixTiming);
        put(0x458,state.inputGain); put(0x1e8,state.outputGain);
        put(0x488,state.desiredActive); put(0x48c,state.currentActive);
        put(0x490,state.transitioning);
        put(0x498,state.dryDelay.delaySamples); put(0x49c,std::uint32_t(0));
        put(0x4a0,state.dryDelay.writeIndex); put(0x4a4,state.dryDelay.samples);
    }
    void exportState(Drive1981MonoState& state) const {
        getGain(0xc0,state.dryMagnitude); getGain(0xd4,state.dryPolarity);
        getGain(0x270,state.wetMagnitude); getGain(0x284,state.wetPolarity);
        getGain(0x460,state.dryMix); getGain(0x474,state.wetMix);
        get(0x488,state.desiredActive); get(0x48c,state.currentActive);
        get(0x490,state.transitioning);
        get(0x4a0,state.dryDelay.writeIndex); get(0x4a4,state.dryDelay.samples);
        get(0x3d0,state.drive); get(0x3d4,state.cut);
    }
    void bypass(bool value) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x140580f20)(storage.data(),value?1.f:0.f);
    }
    float volumeCurve(float value) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        // Original callback's bound this is core+0xe8. Generic parameter at
        // bound+0x108 = core+0x1f0, its target at core+0x218.
        reinterpret_cast<Function>(0x140580b50)(core+0xe8,value);
        float result; get(0x218,result); return result;
    }
    void setParameters(const std::array<float,4>& controls) {
        put(0x3d0,controls[0]); put(0x3d4,controls[1]);
        const auto db=volumeCurve(controls[2]);
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x1405815d0)(core+0x1f0,db);
        std::uint32_t desired; get(0x488,desired);
        if(desired!=(controls[3]!=0.f?0u:1u))bypass(controls[3]!=0.f);
    }
    void process(float* samples) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        float* audio[]{samples};
        reinterpret_cast<Function>(0x140581610)(core,audio);
    }
};
#endif

int main(int argc,char** argv) {
    try {
        if(argc!=4&&argc!=5)throw std::runtime_error("Expected PE corpus output [curve]");
        const bool curve=argc==5&&std::string(argv[4])=="curve";
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        const auto stride=curve?sizeof(float):sizeof(Packet);
        if(corpus.empty()||corpus.size()%stride)throw std::runtime_error("Invalid mono corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference farLiterals(argv[1]);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        if(!out)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<corpus.size();offset+=stride) {
            if(curve) {
                float value;std::memcpy(&value,corpus.data()+offset,4);
#ifdef DRIVE_REFERENCE_X86
                MonoReference reference; value=reference.volumeCurve(value);
#else
                value=drive1981VolumeDecibels(value);
#endif
                out.write(reinterpret_cast<const char*>(&value),4);
                continue;
            }
            Packet packet; std::memcpy(&packet,corpus.data()+offset,sizeof(packet));
            if(packet.blocks>4096||packet.command>2||packet.state.dryDelay.writeIndex>=128
               ||packet.state.desiredActive>1||packet.state.currentActive>1)
                throw std::runtime_error("Mono packet bounds rejected");
#ifdef DRIVE_REFERENCE_X86
            MonoReference reference; reference.import(packet.state);
            if(packet.command==1)reference.bypass(packet.controls[3]!=0.f);
            if(packet.command==2)reference.setParameters(packet.controls);
#else
            if(packet.command==1)setDrive1981Bypassed(packet.state,packet.controls[3]!=0.f);
            if(packet.command==2)setDrive1981Parameters(packet.state,{packet.controls[0],
                packet.controls[1],packet.controls[2],packet.controls[3]!=0.f});
#endif
            // Emit every block's state, including intermediate fades. blocks=0
            // tests setters without processing a block.
            for(unsigned block=0;block<(packet.blocks?packet.blocks:1);++block) {
                if(packet.blocks!=0) {
#ifdef DRIVE_REFERENCE_X86
                    reference.process(packet.samples.data());
#else
                    processDrive1981MonoBlock32(packet.samples.data(),packet.state);
#endif
                }
#ifdef DRIVE_REFERENCE_X86
                reference.exportState(packet.state);
#endif
                out.write(reinterpret_cast<const char*>(&packet),sizeof(packet));
            }
        }
        if(!out)throw std::runtime_error("Output write failed");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
