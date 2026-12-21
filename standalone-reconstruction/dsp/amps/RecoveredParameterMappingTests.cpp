#include "RecoveredParameterMapping.hpp"
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float value(std::uint32_t word){float result;std::memcpy(&result,&word,4);return result;}
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
}
int main() {
    try {
        // Independent raw CRT outputs, stored with their corpora and SHA-256 in
        // parameter-mapping-reference/. Includes subnormals and table boundaries.
        constexpr std::uint32_t logInputs[]{1,2,0x7fffff,0x800000,0x3f6fffff,0x3f700000,
            0x3f7fffff,0x3f800000,0x3f800001,0x3f880000,0x7f7fffff};
        constexpr std::uint32_t logGolden[]{0xc2ce8ed0,0xc2cd2bec,0xc2aeac50,0xc2aeac50,0xbd842cce,
            0xbd842cc6,0xb3800000,0,0x33ffffff,0x3d785186,0x42b17218};
        for(unsigned i=0;i<11;++i)require(bits(crtParameterLog(value(logInputs[i])))==logGolden[i],"Original CRT log golden changed");
        constexpr float expInputs[]{-100.f,-99.f,-88.f,-80.f,-1.f,-0.f,0.f,.5f,1.f,2.f,80.f};
        constexpr std::uint32_t expGolden[]{0x1b,0x48,0x41edc4,0x5bfecba,0x3ebc5ab2,
            0x3f800000,0x3f800000,0x3fd3094c,0x402df854,0x40ec7326,0x792abbce};
        for(unsigned i=0;i<11;++i)require(bits(crtParameterExp(expInputs[i]))==expGolden[i],"Original CRT exp golden changed");
        constexpr float normalized[]{-100.f,-1.f,-0.f,0.f,.25f,.5f,.75f,1.f,2.f,100.f};
        constexpr std::uint32_t mapGolden[]{0xc2700000,0xc2700000,0xc2700000,0xc2700000,
            0xc11fffb0,0x38400000,0x40d816e0,0x41400000,0x41400000,0x41400000};
        for(unsigned i=0;i<10;++i)require(bits(remapNormalizedParameter(normalized[i],-60.f,12.f,value(0x407350b1)))==mapGolden[i],"Original UI float remap golden changed");
        // Independent original142130f50→142130ed0 outputs with the actual
        // descriptorstep.1f, not the float UI inverse's pre-snap values.
        constexpr std::uint32_t targetGolden[]{0xc2700000,0xc2700000,0xc2700000,0xc2700000,
            0xc1200000,0,0x40d999a0,0x41400000,0x41400000,0x41400000};
        for(unsigned i=0;i<10;++i)require(bits(ampOutputDecibelsFromNormalized(normalized[i]))==targetGolden[i],"Final native output target golden changed");
        require(ampOutputDecibelsFromNormalized(std::numeric_limits<float>::denorm_min())==-60.f,"Tiny normalized output changed");
        float previous=-60.f;
        for(unsigned i=0;i<=10000;++i) {
            const float normalized=float(i)/10000.f;
            const float mapped=ampOutputDecibelsFromNormalized(normalized);
            require(mapped>=previous&&mapped>=-60.f&&mapped<=12.f,"Amp output curve is not monotonic or bounded");
            require(remapNormalizedParameter(normalized,-3.f,7.f,1.f)==10.f*normalized-3.f,"Skew1 linear branch changed");
            previous=mapped;
        }
        std::cout<<checks<<" parameter mapping checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
