#include "RecoveredModMapping.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
int main(int argc,char**argv){
    try{
        if(argc!=4)throw std::runtime_error("Usage: ModMappingReference PE corpus output");
        const auto input=reloaded::oracle::readFile(argv[2]);if(input.empty()||input.size()%4)throw std::runtime_error("Bad corpus");
#ifdef MOD_MAPPING_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x141862d00,39,true},{0x14045f660,165,true},{0x14045f870,288,true},
            {0x145cdfba0,4,false},{0x145cdfa54,4,false}
            ,{0x142130f50,252,true},{0x142130ed0,108,true},
            {0x140485860,16,true},{0x1403fd610,16,true},
            {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},{0x14530bdc8,48,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        alignas(16)std::array<std::uint8_t,0xe0>object{};
        const std::array<float,4> range{{.69f,7.19f,0.f,1.f}};
        std::memcpy(object.data()+8,range.data(),16);
        alignas(16)std::array<std::uint8_t,0x98>descriptor{};std::array<std::uint8_t,16>parameter{};
        const std::uint32_t type=1;const float minimum=0.f,maximum=1.f,step=.01f,skew=1.f;
        std::memcpy(descriptor.data(),&type,4);std::memcpy(descriptor.data()+0x4c,&minimum,4);
        std::memcpy(descriptor.data()+0x50,&maximum,4);std::memcpy(descriptor.data()+0x54,&step,4);std::memcpy(descriptor.data()+0x58,&skew,4);
        const auto pointer=descriptor.data();std::memcpy(parameter.data()+8,&pointer,8);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=4){
            float v;std::memcpy(&v,input.data()+at,4);
#ifdef MOD_MAPPING_X86
            using Fn=float(__attribute__((ms_abi))*)(void*,float*);const float normalized=reinterpret_cast<Fn>(0x141862d00)(object.data(),&v);
            using Target=float(__attribute__((ms_abi))*)(void*,float);const float result=reinterpret_cast<Target>(0x142130f50)(parameter.data(),normalized);
#else
            const float normalized=reloaded::dsp::mod::normalizeModSpeedProperty(v);
            const float result=reloaded::dsp::mod::modSpeedPropertyToNativeRate(v);
#endif
            out.write(reinterpret_cast<const char*>(&normalized),4);
            out.write(reinterpret_cast<const char*>(&result),4);
        }
        if(!out)throw std::runtime_error("Output failed");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
