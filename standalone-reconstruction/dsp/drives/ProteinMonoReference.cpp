#include "RecoveredProteinMono.hpp"
#include "../RecoveredEqLeaf.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include "../ReviewedPeImage.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp;
using namespace reloaded::dsp::drives;
struct Packet {
    ProteinMonoState state;
    std::array<float,32> audio;
    std::uint32_t command,blocks;
    std::array<float,5> controls; // gain,tone,volume,midBoost,bypassed
};
struct CoefficientCase {
    float sampleRate,midBoost,volume;
    std::array<float,15> coefficients;
    float volumeDb;
};
static_assert(sizeof(ProteinMonoState)==3180&&sizeof(Packet)==3336&&sizeof(CoefficientCase)==76);

#ifdef DRIVE_REFERENCE_X86
#include "ProteinReferenceState.hpp"
static constexpr reloaded::oracle::Region regions[] {
    {0x1405868a0,876,true}, {0x140586d20,1048,true}, {0x140585b40,252,true},
    {0x140587140,308,true}, {0x1405873f0,210,true}, {0x142188300,544,true},
    {0x1405859b0,87,true}, {0x140586310,560,true}, {0x140589d00,1133,true},
    {0x142191940,5,true}, {0x142191950,256,true}, {0x140584440,1992,true},
    {0x140581f40,382,true}, {0x1403e9550,9,true},
    {0x1416429a8,100,true}, {0x1416464b0,73,true},
    {0x140585a30,129,true}, {0x14057a640,75,true}, {0x1405815d0,51,true},
    {0x14057ed70,136,true}, {0x1403e9630,11,true}, {0x14044f710,5,true},
    {0x142194558,101,true}, {0x1416463d8,213,true}, {0x142193f14,577,true},
    {0x145cdf7a8,4,false}, {0x145ce0338,4,false}, {0x145cdf870,4,false},
    {0x145ce1330,16,false}, {0x145cdf7e0,4,false}, {0x145ce02d4,4,false},
    {0x145cdfba0,4,false}, {0x145ce062c,4,false}, {0x145ce1350,16,false},
    {0x145cdf880,4,false}, {0x145ce0278,4,false},
    {0x145ce1640,32,false}, {0x145ce1660,32,false}, {0x145ce1680,32,false},
    {0x145ce16a0,32,false}, {0x145ce16c0,32,false}, {0x145ce1700,32,false},
    {0x145ce17a0,32,false}, {0x145ce17c0,32,false}, {0x145ce1820,32,false},
    {0x145ce1880,32,false}, {0x145ce1960,32,false}, {0x145ce1bc0,32,false},
    // Positive-base10 CRT, scalar dispatch0, finite reviewed branches only.
    {0x141644c60,0x1a6,true}, {0x141645120,0x3b,true},
    {0x141645190,8,true}, {0x141645200,0x1a,true},
    {0x14530b4b4,8,false}, {0x14530b4bc,8,false},
    {0x14530b4c4,8,false}, {0x14530b4cc,8,false},
    {0x14530b4d4,8,false}, {0x14530b4dc,8,false},
    {0x14530b540,16,false}, {0x14530b550,16,false},
    {0x14530b560,16,false}, {0x14530b570,16,false},
    {0x14530b780,8,false}, {0x145311010,8,false},
    {0x145310c10,512,false}, {0x14624559c,4,false,true},
    // Type0/type4 coefficient dispatcher, including its 40-byte embedded
    // switch table at585984 in the same RX text page; other types not invoked.
    {0x1405857e0,460,true}, {0x142187c40,229,true},
    {0x1404b7c40,5,true}, {0x142195a70,1651,true},
    {0x1403e9620,5,true}, {0x1403e9640,5,true},
    {0x142193090,1279,true}, {0x142194b30,1782,true},
    {0x145cdf788,4,false}, {0x145ce0208,4,false}, {0x145cdffc8,4,false},
    {0x145ce0668,4,false}, {0x145ce011c,4,false}, {0x145ce34f0,0xec0,false},
};

class MonoReference {
    alignas(64) std::array<std::uint8_t,0xc84> storage {};
    std::uint8_t* core=storage.data()+0x168;
    ProteinMonoState& state;
    reloaded::dsp::drives::oracle::ProteinActiveReferenceState active;
    template<typename T>void put(unsigned offset,const T& value) {
        std::memcpy(core+offset,&value,sizeof(value));
    }
    template<typename T>void get(unsigned offset,T& value)const {
        std::memcpy(&value,core+offset,sizeof(value));
    }
    void gain(unsigned offset,const GainState& value,const GainTiming& timing) {
        put(offset,timing);put(offset+8,value);
    }
    static float power(float exponent) {
        using Function=float(__attribute__((ms_abi)) *)(float,float);
        return reinterpret_cast<Function>(0x141644c60)(10.f,exponent);
    }
    void coefficient(unsigned offset,unsigned type,float rate,float frequency,float q,float amplitude) {
        put(offset+0x140,rate);
        using Function=void(__attribute__((ms_abi)) *)(void*,unsigned,float,float,float,float);
        reinterpret_cast<Function>(0x1405857e0)(core+offset+0x140,type,frequency,q,amplitude,1.f);
    }
public:
    explicit MonoReference(ProteinMonoState& value)
        :state(value),active(value.active,core+0xe8) {
        // Literal 5-point table from constructor585c40; callback585a30 reads it.
        constexpr float volumeTable[]{0.f,-100.f,.2f,-23.3f,.5f,-15.3f,.8f,-1.8f,1.f,0.f};
        std::memcpy(storage.data(),volumeTable,sizeof(volumeTable));
        gain(0xc0,state.dryMagnitude,state.magnitudeTiming);
        gain(0xd4,state.dryPolarity,state.polarityTiming);
        gain(0x8d8,state.dryMix,state.mixTiming);gain(0x8ec,state.wetMix,state.mixTiming);
        // Override the raw-active harness's unused clock placeholders: setters
        // in this full harness must see the actual caller-supplied inner rate.
        put(0x6a8,state.magnitudeTiming);put(0x6bc,state.polarityTiming);
        put(0x8d0,state.inputGain);
        put(0x900,state.desiredActive);put(0x904,state.currentActive);put(0x908,state.transitioning);
        put(0x910,state.dryDelay.delaySamples);put(0x914,std::uint32_t(0));
        put(0x918,state.dryDelay.writeIndex);put(0x91c,state.dryDelay.samples);
    }
    float volumeCurve(float volume) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x140585a30)(storage.data(),volume);
        float result;get(0x650,result);return result;
    }
    void coefficients(CoefficientCase& item) {
        coefficient(0x130,0,item.sampleRate,8300.f,.71f,1.f);
        coefficient(0x2d8,4,item.sampleRate,2277.f,.71f,power(-1.f*.05f));
        coefficient(0x480,4,item.sampleRate,109.f,.38f,power((item.midBoost*6.f)*.05f));
        for(unsigned i=0;i<3;++i)
            std::memcpy(item.coefficients.data()+i*5,core+0x130+i*0x1a8+0x158,20);
        item.volumeDb=volumeCurve(item.volume);
    }
    void bypass(bool value) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x140585b40)(storage.data(),value?1.f:0.f);
    }
    void setParameters(const std::array<float,5>& controls) {
        put(0x808,controls[1]);put(0x80c,controls[0]);
        const auto db=volumeCurve(controls[2]);
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x1405815d0)(core+0x628,db);
        if(state.midBoost!=controls[3]) {
            state.midBoost=controls[3];
            coefficient(0x480,4,state.magnitudeTiming.sampleRate,109.f,.38f,
                        power((controls[3]*6.f)*.05f));
        }
        std::uint32_t desired;get(0x900,desired);
        if(desired!=(controls[4]!=0.f?0u:1u))bypass(controls[4]!=0.f);
    }
    void process(float* samples) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        float* audio[]{samples};reinterpret_cast<Function>(0x1405868a0)(core,audio);
    }
    void exportState()const {
        active.exportState(state.active);
        get(0xc8,state.dryMagnitude);get(0xdc,state.dryPolarity);
        get(0x8e0,state.dryMix);get(0x8f4,state.wetMix);
        get(0x900,state.desiredActive);get(0x904,state.currentActive);get(0x908,state.transitioning);
        get(0x918,state.dryDelay.writeIndex);get(0x91c,state.dryDelay.samples);
    }
};
#endif

int main(int argc,char** argv) {
    try {
        if(argc!=4&&argc!=5)throw std::runtime_error("Expected PE corpus output [coefficients]");
        const bool coefficients=argc==5&&std::string(argv[4])=="coefficients";
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        const auto stride=coefficients?sizeof(CoefficientCase):sizeof(Packet);
        if(corpus.empty()||corpus.size()%stride)throw std::runtime_error("Invalid Protein mono corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference farLiterals(argv[1]);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        if(!out)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<corpus.size();offset+=stride) {
            if(coefficients) {
                CoefficientCase item;std::memcpy(&item,corpus.data()+offset,sizeof(item));
                if(!(item.sampleRate>=16600.f&&item.sampleRate<=384000.f&&item.midBoost>=0.f&&item.midBoost<=1.f
                     &&item.volume>=0.f&&item.volume<=1.f))throw std::runtime_error("Unreviewed coefficient domain");
#ifdef DRIVE_REFERENCE_X86
                ProteinMonoState state;MonoReference reference(state);reference.coefficients(item);
#else
                auto lowpass=makeProteinLowpass(item.sampleRate);
                std::memcpy(item.coefficients.data(),&lowpass.biquad,20);
                const auto peak=makeEqType4Coefficients(2277.f,.71f,amps::pow10ForAudio(-1.f*.05f),item.sampleRate);
                std::memcpy(item.coefficients.data()+5,&peak,20);
                ProteinActiveState active;updateProteinMidBoost(active,item.sampleRate,item.midBoost);
                std::memcpy(item.coefficients.data()+10,&active.filters[2].biquad,20);
                item.volumeDb=proteinVolumeDecibels(item.volume);
#endif
                out.write(reinterpret_cast<const char*>(&item),sizeof(item));continue;
            }
            Packet packet;std::memcpy(&packet,corpus.data()+offset,sizeof(packet));
            if(packet.blocks>4096||packet.command>2||packet.state.dryDelay.writeIndex>=128
               ||packet.state.currentActive>1||packet.state.desiredActive>1)
                throw std::runtime_error("Protein mono packet rejected");
#ifdef DRIVE_REFERENCE_X86
            MonoReference reference(packet.state);
            if(packet.command==1)reference.bypass(packet.controls[4]!=0.f);
            if(packet.command==2)reference.setParameters(packet.controls);
#else
            if(packet.command==1)setProteinBypassed(packet.state,packet.controls[4]!=0.f);
            if(packet.command==2)setProteinParameters(packet.state,{packet.controls[0],packet.controls[1],
                packet.controls[2],packet.controls[3],packet.controls[4]!=0.f});
#endif
            for(unsigned block=0;block<(packet.blocks?packet.blocks:1);++block) {
                if(packet.blocks!=0) {
#ifdef DRIVE_REFERENCE_X86
                    reference.process(packet.audio.data());
#else
                    processProteinMonoBlock32(packet.audio.data(),packet.state);
#endif
                }
#ifdef DRIVE_REFERENCE_X86
                reference.exportState();
#endif
                out.write(reinterpret_cast<const char*>(&packet),sizeof(packet));
            }
        }
        if(!out)throw std::runtime_error("Output write failed");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
