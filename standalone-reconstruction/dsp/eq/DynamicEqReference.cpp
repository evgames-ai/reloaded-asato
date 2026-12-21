#include "RecoveredDynamicEq.hpp"
#include "../ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>
using namespace reloaded::dsp;
struct Packet{eq::DynamicEqState state;float audio[2][32];};
static_assert(sizeof(Packet)==1576);

#ifdef DYNAMIC_EQ_X86
static constexpr reloaded::oracle::Region regions[]{
    {0x14057ad70,1280,true},{0x14057c5d0,734,true},
    {0x1403e9550,9,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
    {0x1404b7c40,5,true},{0x142195a70,1651,true},
    {0x1403e9620,5,true},{0x1403e9640,5,true},{0x142193090,1279,true},{0x142194b30,1782,true},
    {0x142187c40,229,true},{0x142187dc0,370,true},{0x142188140,351,true},
    {0x145cdf750,0x1200,false},{0x145ce0c10,16,false},{0x145ce1330,16,false},
    {0x145ce34f0,0xec0,false},{0x14624559c,4,false,true},
};
void original(Packet& p) {
    alignas(64) std::array<std::uint8_t,0x970> raw{};
    std::array<std::array<float,22>,2> histories{};
    std::memcpy(raw.data()+0x2c0,p.state.bands.data(),11*36);
    auto* coefficients=p.state.cascade.coefficients.data();
    std::memcpy(raw.data()+0x958,&coefficients,8);
    for(unsigned c=0;c<2;++c) {
        auto* history=histories[c].data();std::memcpy(raw.data()+0x960+c*8,&history,8);
        for(unsigned b=0;b<11;++b) {
            const auto& s=p.state.cascade.channels[c][b];
            histories[c][b*2]=s.z1;histories[c][b*2+1]=s.z2;
            std::memcpy(raw.data()+0x464+(c*11+b)*20,&s.wet,12);
            std::memcpy(raw.data()+0x61c+(c*11+b)*20,&s.dry,12);
        }
    }
    using Function=void (__attribute__((ms_abi)) *)(void*,float**);
    float* channels[]{p.audio[0],p.audio[1]};
    reinterpret_cast<Function>(0x14057ad70)(raw.data(),channels);
    std::memcpy(p.state.bands.data(),raw.data()+0x2c0,11*36);
    for(unsigned c=0;c<2;++c)for(unsigned b=0;b<11;++b) {
        auto& s=p.state.cascade.channels[c][b];s.z1=histories[c][b*2];s.z2=histories[c][b*2+1];
        std::memcpy(&s.wet,raw.data()+0x464+(c*11+b)*20,12);
        std::memcpy(&s.dry,raw.data()+0x61c+(c*11+b)*20,12);
    }
}
#endif
int main(int argc,char** argv){try {
    if(argc!=4)throw std::runtime_error("Usage: DynamicEqReference PE corpus output");
    const auto input=reloaded::oracle::readFile(argv[2]);
    if(input.empty()||input.size()%sizeof(Packet))throw std::runtime_error("Invalid dynamic EQ corpus");
#ifdef DYNAMIC_EQ_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t i=0;i<input.size();i+=sizeof(Packet)) {
        Packet p;std::memcpy(&p,input.data()+i,sizeof(p));
        for(const auto& b:p.state.bands)if(!(static_cast<unsigned>(b.type)<10&&b.frequency>=2&&b.frequency<=20000
            &&b.currentFrequency>=2&&b.currentFrequency<=20000&&b.q>=.1f&&b.q<=20&&b.currentQ>=.1f&&b.currentQ<=20
            &&b.linearGain>=.0001f&&b.linearGain<=16&&b.currentGain>=.0001f&&b.currentGain<=16&&b.smoothing>=0&&b.smoothing<=1))
            throw std::runtime_error("Outside reviewed dynamic EQ domain");
#ifdef DYNAMIC_EQ_X86
        original(p);
#else
        eq::processDynamicEqBlock32(p.audio[0],p.audio[1],p.state);
#endif
        out.write(reinterpret_cast<const char*>(&p),sizeof(p));
    }
    if(!out)throw std::runtime_error("Output failed");
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
