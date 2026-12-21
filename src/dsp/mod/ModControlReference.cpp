#include "RecoveredModControl.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp::mod;
struct Packet {ModBlockRamp ramp;ModSlewState slew;ModCosineWaveState wave;std::array<float,32>phases,output;std::uint32_t blocks;};
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: ModControlReference PE ramp|slew|wave corpus output");
        const std::string mode=argv[2];const auto input=reloaded::oracle::readFile(argv[3]);if(input.empty()||input.size()%sizeof(Packet))throw std::runtime_error("Invalid corpus");
#ifdef MOD_CONTROL_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x1406084f0,664,true},{0x14218fdf0,515,true},{0x14218f7c0,812,true},{0x14218f640,175,true},
            {0x1403e9630,11,true},{0x1403e9640,5,true},{0x1403e9550,9,true},
            {0x142194b30,1782,true},{0x145cdf750,0x1200,false},{0x145ce1330,16,false},
            {0x145ce34f0,0xec0,false},{0x14624559c,4,false,true},
            {0x145ce0df0,16,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(Packet)){
            Packet p;std::memcpy(&p,input.data()+at,sizeof(p));if(p.blocks>128||p.slew.mode>4)throw std::runtime_error("Bounds");
#ifdef MOD_CONTROL_X86
            alignas(16)std::array<std::uint8_t,60>wave{};
            const auto put=[&](unsigned offset,const auto&value){std::memcpy(wave.data()+offset,&value,sizeof(value));};
            put(0,p.wave.phase);put(4,p.wave.previousPhase);put(8,p.wave.phaseOffset);put(0x10,p.wave.invert);
            put(0x1c,p.wave.split);put(0x24,p.wave.warp);put(0x38,p.wave.wrap);
#endif
            for(unsigned block=0;block<p.blocks;++block){
                if(mode=="ramp"){
#ifdef MOD_CONTROL_X86
                    using Fn=void(__attribute__((ms_abi))*)(void*,float*);reinterpret_cast<Fn>(0x1406084f0)(&p.ramp,p.output.data());
#else
                    renderModBlockRamp32(p.output.data(),p.ramp);
#endif
                }else if(mode=="slew"){
                    for(unsigned i=0;i<32;++i){p.slew.target=p.phases[i];
#ifdef MOD_CONTROL_X86
                        using Fn=void(__attribute__((ms_abi))*)(void*);reinterpret_cast<Fn>(0x14218fdf0)(&p.slew);
#else
                        advanceModSlew(p.slew);
#endif
                        p.output[i]=p.slew.current;
                    }
                }else if(mode=="wave"){
                    for(unsigned i=0;i<32;++i){
#ifdef MOD_CONTROL_X86
                        using Fn=float(__attribute__((ms_abi))*)(void*,float,float);p.output[i]=reinterpret_cast<Fn>(0x14218f7c0)(wave.data(),p.phases[i],.001f);
#else
                        p.output[i]=modCosineWaveSample(p.phases[i],p.wave);
#endif
                    }
                }else throw std::runtime_error("Invalid mode");
            }
#ifdef MOD_CONTROL_X86
            if(mode=="wave"){
                std::memcpy(&p.wave.phase,wave.data(),4);std::memcpy(&p.wave.previousPhase,wave.data()+4,4);std::memcpy(&p.wave.wrap,wave.data()+0x38,4);
            }
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
