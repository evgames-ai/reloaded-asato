#include "RecoveredParameterMapping.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
using namespace reloaded::dsp::amps;
int main(int argc,char** argv) {
    try {
        if(argc!=5)throw std::runtime_error("Usage: ParameterMappingReference PE log|exp|map corpus output");
        const std::string mode=argv[2];const auto corpus=reloaded::oracle::readFile(argv[3]);
        const unsigned stride=mode=="map"?16:4;
        if(corpus.empty()||corpus.size()%stride)throw std::runtime_error("Malformed parameter corpus");
        std::ofstream output(argv[4],std::ios::binary);
#ifdef PARAMETER_MAPPING_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x142178ae0,175,true},{0x142194160,1014,true},{0x142193990,679,true},
            {0x141642a0c,100,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
            {0x145ce3710,0x260,false},{0x14530f5c0,129*4,false},
            {0x145ce43c0,129*4,false},{0x145ce45d0,129*4,false},
            {0x145310c10,512,false},{0x145cdfba0,4,false},{0x145cdf7e0,4,false},
            {0x14624559c,4,false,true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        for(std::size_t at=0;at<corpus.size();at+=stride) {
            float values[4]{};std::memcpy(values,corpus.data()+at,stride);float result;
            if(mode=="log") {
                if(!(values[0]>0.f)||!std::isfinite(values[0]))throw std::runtime_error("Log outside reviewed domain");
#ifdef PARAMETER_MAPPING_X86
                using Fn=float(__attribute__((ms_abi))*)(float);
                result=reinterpret_cast<Fn>(0x142194160ull)(values[0]);
#else
                result=crtParameterLog(values[0]);
#endif
            }else if(mode=="exp") {
                if(!std::isfinite(values[0])||values[0]< -100.f||values[0]>80.f)throw std::runtime_error("Exp outside reviewed domain");
#ifdef PARAMETER_MAPPING_X86
                using Fn=float(__attribute__((ms_abi))*)(float);
                result=reinterpret_cast<Fn>(0x142193990ull)(values[0]);
#else
                result=crtParameterExp(values[0]);
#endif
            }else if(mode=="map") {
                for(float value:values)if(!std::isfinite(value))throw std::runtime_error("Nonfinite parameter input");
                const float clamped=std::fmax(0.f,std::fmin(1.f,values[0]));
                if(clamped>0.f&&values[3]!=1.f&&std::log(clamped)/std::fmax(values[3],.001f)< -100.f)
                    throw std::runtime_error("Inverse exp outside reviewed domain");
#ifdef PARAMETER_MAPPING_X86
                using Fn=float(__attribute__((ms_abi))*)(float,float,float,float);
                result=reinterpret_cast<Fn>(0x142178ae0ull)(values[0],values[1],values[2],values[3]);
#else
                result=remapNormalizedParameter(values[0],values[1],values[2],values[3]);
#endif
            }else throw std::runtime_error("Unknown parameter mode");
            output.write(reinterpret_cast<const char*>(&result),4);
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
