#include "RecoveredFilterCoefficients.hpp"
#include "ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>

using namespace reloaded::dsp;
struct Packet {
    RecoveredFilterType type;
    float frequency,q,gain,scale;
    RecoveredFilterState state;
};
static_assert(sizeof(Packet)==80);

int main(int argc,char** argv) {
    try {
        if (argc!=4) throw std::runtime_error("Usage: FilterDesignReference PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if (corpus.empty()||corpus.size()%sizeof(Packet)) throw std::runtime_error("Invalid corpus");
#ifdef FILTER_DESIGN_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x1405857e0,460,true}, // Includes reviewed inline 10-entry jump table.
            {0x142187ba0,118,true},{0x142187c40,229,true},{0x142187d30,130,true},
            {0x142187dc0,370,true},{0x142187fa0,152,true},{0x1421880a0,148,true},{0x142188140,351,true},
            {0x1404b7c40,5,true},{0x142195a70,1651,true},
            {0x1403e9620,5,true},{0x1403e9640,5,true},
            {0x142193090,1279,true},{0x142194b30,1782,true},
            {0x1416429a8,100,true},{0x1416464b0,73,true},
            {0x145cdf750,0x1200,false},{0x145ce34f0,0xec0,false},
            {0x14624559c,4,false,true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        using Function=void (__attribute__((ms_abi)) *)(void*,std::uint32_t,float,float,float,float);
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for (std::size_t i=0;i<corpus.size();i+=sizeof(Packet)) {
            Packet p;std::memcpy(&p,corpus.data()+i,sizeof(p));
            if (!(static_cast<unsigned>(p.type)<=9 && p.state.sampleRate>=32 && p.state.sampleRate<=384000
                && p.frequency>0 && p.frequency<p.state.sampleRate*.5f
                && p.q>=.1f && p.q<=20 && p.gain>=.0001f && p.gain<=16 && std::isfinite(p.scale)))
                throw std::runtime_error("Outside reviewed filter-design domain");
#ifdef FILTER_DESIGN_X86
            reinterpret_cast<Function>(0x1405857e0)(&p.state,static_cast<std::uint32_t>(p.type),p.frequency,p.q,p.gain,p.scale);
#else
            setRecoveredFilter(p.state,p.type,p.frequency,p.q,p.gain,p.scale);
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        if (!output) throw std::runtime_error("Output failed");
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
