#include "RecoveredCabPower.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
struct Packet {float base,exponent,result;};
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Cab power corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
        {0x141644c60,0x1a6,true},{0x141644e10,0xe4,true},{0x141645120,0x3b,true},
        {0x141645190,8,true},{0x141645200,0x1a,true},
        {0x14530b4b4,0x8c,false},{0x14530b540,0x40,false},{0x145310c10,512,false},
        {0x14624559c,4,false,true},
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));
        if(!(p.base>=.96875f&&p.base<=1.03125f&&std::isfinite(p.exponent)&&std::abs(double(p.exponent)*std::log(double(p.base)))<=80.))
            throw std::runtime_error("Power packet outside reviewed domain");
#ifdef CAB_REFERENCE_X86
        using Function=float(__attribute__((ms_abi)) *)(float,float);
        p.result=reinterpret_cast<Function>(0x141644c60)(p.base,p.exponent);
#else
        p.result=reloaded::dsp::cab::cabPowerNearOne(p.base,p.exponent);
#endif
        output.write(reinterpret_cast<const char*>(&p),sizeof(p));
    }
    if(!output)throw std::runtime_error("Power output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
