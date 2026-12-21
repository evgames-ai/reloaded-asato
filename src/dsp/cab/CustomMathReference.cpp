#include "RecoveredCustomIRMath.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
struct MathPacket {double a,b;std::uint32_t mode,padding;};
#ifdef CAB_REFERENCE_X86
#include "CustomMathRegions.inc"
#endif
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);
    if(input.empty()||input.size()%sizeof(MathPacket))throw std::runtime_error("Invalid IR math corpus");
#ifdef CAB_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],customMathRegions,std::size(customMathRegions));
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t i=0;i<input.size();i+=sizeof(MathPacket)){
        MathPacket p;std::memcpy(&p,input.data()+i,sizeof(p));double result;
        if(!std::isfinite(p.a)||!std::isfinite(p.b)||p.mode>4)throw std::runtime_error("Invalid math mode");
        if(p.mode==0&&(p.a<1.e-12||p.a>1.e10))throw std::runtime_error("Log outside reviewed domain");
        if(p.mode==1&&(p.a< -100.||p.a>100.))throw std::runtime_error("Exp outside reviewed domain");
        if((p.mode==2||p.mode==3)&&std::fabs(p.a)>=500000.)throw std::runtime_error("Trig outside reviewed domain");
        if(p.mode==4&&(std::fabs(p.a)>1.e100||std::fabs(p.b)>1.e100))throw std::runtime_error("Hypot outside reviewed domain");
#ifdef CAB_REFERENCE_X86
        using Unary=double(__attribute__((ms_abi)) *)(double);using Binary=double(__attribute__((ms_abi)) *)(double,double);
        constexpr std::uintptr_t functions[]{0x14164dd40,0x142193590,0x1421945c0,0x142192b10};
        result=p.mode<4?reinterpret_cast<Unary>(functions[p.mode])(p.a):reinterpret_cast<Binary>(0x141641988)(p.a,p.b);
#else
        using namespace reloaded::dsp::cab::math;
        switch(p.mode){case 0:result=irLog(p.a);break;case 1:result=irExp(p.a);break;
            case 2:result=irSin(p.a);break;case 3:result=irCos(p.a);break;default:result=irHypot(p.a,p.b);}
#endif
        out.write(reinterpret_cast<const char*>(&result),8);
    }
    if(!out)throw std::runtime_error("IR math write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
