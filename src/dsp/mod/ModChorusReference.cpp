#include "ModChorusCase.hpp"
#include "ModChorusRawView.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::reference;
int main(int argc,char**argv){
    try{
        if(argc!=4)throw std::runtime_error("Usage: ModChorusReference PE corpus output");
        const auto input=reloaded::oracle::readFile(argv[2]);if(input.empty()||input.size()%sizeof(Case))throw std::runtime_error("Bad corpus");
#ifdef MOD_CHORUS_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x1406071c0,1662,true},{0x1406063c0,101,true},{0x140606350,101,true},{0x1405f1fc0,177,true},
            {0x1404a2ed0,97,true},
            {0x14058def0,129,true},{0x14058ceb0,129,true},{0x14062b4c0,196,true},
            {0x140608790,1919,true},{0x1406084f0,664,true},{0x140608fa0,109,true},
            {0x14062b0c0,911,true},{0x142188300,544,true},{0x142191940,0x110,true},
            {0x1421960e4,652,true},{0x14164f194,31,true},{0x141653810,26,true},{0x141653d98,15,true},
            {0x1403e9630,11,true},{0x1403e9550,9,true},
            {0x1416429a8,100,true},{0x141642a0c,100,true},{0x1416464b0,73,true},
            {0x145cdf750,0x1200,false},{0x145ce0df0,16,false},{0x145ce10f0,0x2c0,false},
            {0x145ce3e10,308,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference far(argv[1]);
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(Case)){
            Case c;std::memcpy(&c,input.data()+at,sizeof(c));
            if(c.blocks>128||c.state.algorithm>1||c.state.clockSamples>0x00ffffffu)throw std::runtime_error("Bounds");
            for(unsigned i=0;i<4;++i)if(c.state.delay.capacities[i]!=4096||c.state.delay.cursors[i]>=4096)throw std::runtime_error("Ring bounds");
#ifdef MOD_CHORUS_X86
            RawView raw(c.state);float* samples=c.samples.data();
#endif
            for(unsigned block=0;block<c.blocks;++block){
#ifdef MOD_CHORUS_X86
                using Fn=void(__attribute__((ms_abi))*)(void*,float**);reinterpret_cast<Fn>(0x1406071c0)(raw.object.data(),&samples);
#else
                processModChorusBlock32(c.samples.data(),c.state);
#endif
            }
#ifdef MOD_CHORUS_X86
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c),sizeof(c));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
