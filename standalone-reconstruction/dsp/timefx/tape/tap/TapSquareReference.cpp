#include "RecoveredTapSquare.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef TAP_SQUARE_REFERENCE_X86
#include "../../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::tape::tap;
int main(int argc,char** argv){try{
    if(argc!=3)throw std::runtime_error("Usage: PE output");
#ifdef TAP_SQUARE_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
        {0x141644c60,2048,true},{0x14530b4a0,4096,false},{0x145310c10,4096,false},
        {0x14624559c,4,false,true}};
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
    using Power=float(__attribute__((ms_abi))*)(float,float);
#endif
    std::ofstream output(argv[2],std::ios::binary);unsigned count=0;
    auto emit=[&](float x){
#ifdef TAP_SQUARE_REFERENCE_X86
        const float y=reinterpret_cast<Power>(0x141644c60)(x,2.f);
#else
        const float y=tapSquare(x);
#endif
        output.write(reinterpret_cast<const char*>(&x),4);output.write(reinterpret_cast<const char*>(&y),4);++count;
    };
    for(unsigned i=0;i<32769;++i)emit((float(i)-16384.f)*.1220703125f);
    for(float center:{-2000.f,-1990.f,-1.0625f,-1.f,-.9375f,-0x1p-20f,0.f,0x1p-20f,.9375f,1.f,1.0625f,1990.f,2000.f}){
        for(int j=-128;j<=128;++j){float x=center;for(int k=0;k<std::abs(j);++k)x=std::nextafter(x,j<0?-INFINITY:INFINITY);
            if(x==0.f||(std::fabs(x)>=0x1p-20f&&std::fabs(x)<=2000.f))emit(x);}
    }
    std::uint32_t random=0x7c89d153u;
    for(unsigned i=0;i<750000;++i){random^=random<<13;random^=random>>17;random^=random<<5;
        const auto word=0x35800000u+(random%(0x44fa0000u-0x35800000u+1u));float x;std::memcpy(&x,&word,4);
        emit((random&1u)?x:-x);}
    if(!output)throw std::runtime_error("Cannot write result");std::cout<<count<<" values\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
