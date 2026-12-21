#include "RecoveredProteinActive.hpp"
#include "../ReviewedPeImage.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp;
using namespace reloaded::dsp::drives;
struct Packet { ProteinActiveState state;std::array<float,32> audio;std::uint32_t blocks; };
static_assert(sizeof(ProteinActiveState)==2568&&sizeof(Packet)==2700);

#ifdef DRIVE_REFERENCE_X86
static constexpr reloaded::oracle::Region regions[] {
    {0x140587140,308,true}, {0x1405873f0,210,true}, {0x142188300,544,true},
    {0x1405859b0,87,true}, {0x140586310,560,true}, {0x140589d00,1133,true},
    {0x142191940,5,true}, {0x142191950,256,true}, {0x140584440,1992,true},
    {0x140581f40,382,true}, {0x1403e9550,9,true},
    {0x1416429a8,100,true}, {0x1416464b0,73,true},
    {0x145cdf7a8,4,false}, {0x145ce0338,4,false}, {0x145cdf870,4,false},
    {0x145ce1330,16,false}, {0x145cdf7e0,4,false},
    {0x145ce1640,32,false}, {0x145ce1660,32,false}, {0x145ce1680,32,false},
    {0x145ce16a0,32,false}, {0x145ce16c0,32,false}, {0x145ce1700,32,false},
    {0x145ce17a0,32,false}, {0x145ce17c0,32,false}, {0x145ce1820,32,false},
    {0x145ce1880,32,false}, {0x145ce1960,32,false}, {0x145ce1bc0,32,false},
};

#include "ProteinReferenceState.hpp"
using reloaded::dsp::drives::oracle::ProteinActiveReferenceState;

#endif

int main(int argc,char** argv) {
    try {
        if(argc!=4)throw std::runtime_error("Expected PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid active corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference farLiterals(argv[1]);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        if(!out)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)) {
            Packet packet;std::memcpy(&packet,corpus.data()+offset,sizeof(packet));
            if(packet.blocks==0||packet.blocks>4096)throw std::runtime_error("Invalid active block count");
#ifdef DRIVE_REFERENCE_X86
            ProteinActiveReferenceState reference(packet.state);
#endif
            for(unsigned block=0;block<packet.blocks;++block) {
#ifdef DRIVE_REFERENCE_X86
                reference.process(packet.audio.data());reference.exportState(packet.state);
#else
                processProteinActiveBlock32(packet.audio.data(),packet.state);
#endif
                out.write(reinterpret_cast<const char*>(&packet),sizeof(packet));
            }
        }
        if(!out)throw std::runtime_error("Output write failed");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
