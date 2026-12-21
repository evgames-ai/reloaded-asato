#include "RecoveredParameterMapping.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
int main(int argc,char**argv){
    try{
        if(argc!=4)throw std::runtime_error("Usage: AmpOutputTargetReference PE corpus output");
        const auto input=reloaded::oracle::readFile(argv[2]);if(input.empty()||input.size()%4)throw std::runtime_error("Bad input");
#ifdef AMP_OUTPUT_TARGET_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x142130f50,252,true},{0x142130ed0,108,true},{0x140485860,16,true},{0x1403fd610,16,true},
            {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},{0x14530bdc8,48,false},
            {0x14164dd40,1323,true},{0x142193590,1013,true},{0x14624559c,4,false,true},
            {0x14530dcf0,0x250,false},{0x14530f7e0,257*8,false},{0x14530fff0,257*8,false},{0x145310e10,257*8,false},
            {0x145310800,64*8,false},{0x145310a00,64*8,false},{0x145310c10,64*8,false},{0x145ce3600,0x110,false},
            {0x145cdfba0,4,false},{0x145cdfa54,4,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        alignas(16)std::array<std::uint8_t,0x98>descriptor{};std::array<std::uint8_t,16>parameter{};
        const std::uint32_t type=1,skewWord=0x407350b1;const float minimum=-60.f,maximum=12.f,step=.1f;
        std::memcpy(descriptor.data(),&type,4);std::memcpy(descriptor.data()+0x4c,&minimum,4);
        std::memcpy(descriptor.data()+0x50,&maximum,4);std::memcpy(descriptor.data()+0x54,&step,4);std::memcpy(descriptor.data()+0x58,&skewWord,4);
        const auto pointer=descriptor.data();std::memcpy(parameter.data()+8,&pointer,8);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=4){float v;std::memcpy(&v,input.data()+at,4);if(!std::isfinite(v))throw std::runtime_error("Finite input required");
#ifdef AMP_OUTPUT_TARGET_X86
            using Fn=float(__attribute__((ms_abi))*)(void*,float);const float result=reinterpret_cast<Fn>(0x142130f50)(parameter.data(),v);
#else
            const float result=reloaded::dsp::amps::ampOutputDecibelsFromNormalized(v);
#endif
            out.write(reinterpret_cast<const char*>(&result),4);
        }
        if(!out)throw std::runtime_error("Output failed");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
