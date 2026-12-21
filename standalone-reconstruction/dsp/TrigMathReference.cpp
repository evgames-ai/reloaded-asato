#include "RecoveredFilterMath.hpp"
#include "ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc != 4) throw std::runtime_error("Usage: TrigMathReference PE corpus output");
        const auto corpus = reloaded::oracle::readFile(argv[2]);
        if (corpus.empty() || corpus.size()%4) throw std::runtime_error("Invalid trig corpus");
#ifdef TRIG_MATH_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x142193090,1279,true}, {0x142194b30,1782,true},
            {0x145ce34f0,0xec0,false}, {0x14624559c,4,false,true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        using Function = float (__attribute__((ms_abi)) *)(float);
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for (std::size_t i=0;i<corpus.size();i+=4) {
            float value;
            std::memcpy(&value,corpus.data()+i,4);
            if (!(std::isfinite(value) && value>=0.f && value<=0x1.921fb6p+2f))
                throw std::runtime_error("Unreviewed trig argument");
            float result[2];
#ifdef TRIG_MATH_X86
            result[0]=reinterpret_cast<Function>(0x142194b30)(value);
            result[1]=reinterpret_cast<Function>(0x142193090)(value);
#else
            result[0]=reloaded::dsp::crtFilterSin(value);
            result[1]=reloaded::dsp::crtFilterCos(value);
#endif
            output.write(reinterpret_cast<const char*>(result),sizeof(result));
        }
        if (!output) throw std::runtime_error("Output failure");
    } catch (const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
