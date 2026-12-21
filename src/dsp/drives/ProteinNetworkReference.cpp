#include "RecoveredProtein.hpp"
#include "../ReviewedPeImage.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp::drives;
struct Packet {
    std::array<float,2> parameters; // tone,gain
    RecurrentState state;
    std::array<float,32> audio,conditioning;
    std::uint32_t blocks; // zero tests conditioning without recurrent processing
};
static_assert(sizeof(Packet)==2668);

#ifdef DRIVE_REFERENCE_X86
#if !defined(__x86_64__)
#error Reference mode requires x86-64
#endif
static constexpr reloaded::oracle::Region regions[] {
    {0x1405859b0,87,true}, {0x140586310,560,true}, {0x140589d00,1133,true},
    {0x142191940,5,true}, {0x142191950,256,true}, {0x140584440,1992,true},
    {0x145ce1640,32,false}, {0x145ce1660,32,false}, {0x145ce1680,32,false},
    {0x145ce16a0,32,false}, {0x145ce16c0,32,false}, {0x145ce1700,32,false},
    {0x145ce17a0,32,false}, {0x145ce17c0,32,false}, {0x145ce1820,32,false},
    {0x145ce1880,32,false}, {0x145ce1960,32,false}, {0x145ce1bc0,32,false},
};

class NetworkReference {
    alignas(64) std::array<std::uint8_t,0x1c0> object {};
    alignas(32) std::array<float,64> scratch {},conditionerScratch {};
public:
    explicit NetworkReference(Packet& packet) {
        const auto& weights=recoveredProteinWeights();
        const auto pointer=[&](unsigned offset,const void* value) {
            std::memcpy(object.data()+offset,&value,sizeof(value));
        };
        pointer(0x98,weights.recurrent.input.data());
        pointer(0xa0,weights.recurrent.recurrentFirst.data());
        pointer(0xa8,weights.recurrent.inputHigher.data());
        pointer(0xb0,weights.recurrent.recurrentHigher.data());
        pointer(0xb8,weights.recurrent.output.data());
        pointer(0xc0,weights.recurrent.biases.data());
        std::memcpy(object.data()+0xc8,&weights.recurrent.outputBias,4);
        pointer(0xd0,weights.conditioning.projectionScale.data());
        pointer(0xd8,weights.conditioning.baseScale.data());
        pointer(0xe0,weights.conditioning.projectionBias.data());
        pointer(0xe8,weights.conditioning.baseBias.data());
        pointer(0xf0,packet.state.targetScale.data());
        pointer(0xf8,packet.state.targetBias.data());
        pointer(0x100,packet.state.scale.data());
        pointer(0x108,packet.state.bias.data());
        pointer(0x110,packet.state.hidden.data()); pointer(0x118,scratch.data());
        pointer(0x120,weights.conditioning.dense.data());
        pointer(0x128,weights.conditioning.denseBias.data());
        pointer(0x130,conditionerScratch.data());
        std::memcpy(object.data()+0x138,packet.parameters.data(),8);
    }
    void process(Packet& packet) {
        using Conditioner=void(__attribute__((ms_abi)) *)(void*);
        reinterpret_cast<Conditioner>(0x1405859b0)(object.data());
        std::memcpy(packet.conditioning.data(),object.data()+0x140,128);
        if(packet.blocks!=0) {
            using Recurrent=void(__attribute__((ms_abi)) *)(float**,float**,void*,void*,void*,void*);
            float* audio[]{packet.audio.data()};
            reinterpret_cast<Recurrent>(0x140584440)(audio,audio,object.data()+0x98,
                object.data()+0xc0,object.data()+0xf0,object.data()+0x110);
        }
    }
};
#endif

int main(int argc,char** argv) {
    try {
        if(argc!=4)throw std::runtime_error("Expected PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Protein corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference farLiterals(argv[1]);
#endif
        std::ofstream out(argv[3],std::ios::binary);
        if(!out)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)) {
            Packet packet;std::memcpy(&packet,corpus.data()+offset,sizeof(packet));
            if(packet.blocks>4096)throw std::runtime_error("Protein block bound rejected");
#ifdef DRIVE_REFERENCE_X86
            NetworkReference reference(packet);
#endif
            for(unsigned block=0;block<(packet.blocks?packet.blocks:1);++block) {
#ifdef DRIVE_REFERENCE_X86
                reference.process(packet);
#else
                const auto& weights=recoveredProteinWeights();
                evaluateProteinConditioner(packet.parameters.data(),weights.conditioning,
                                            packet.conditioning.data());
                updateProteinTargets(packet.conditioning.data(),weights.conditioning,packet.state);
                if(packet.blocks!=0)processRecurrentBlock32(packet.audio.data(),weights.recurrent,packet.state);
#endif
                out.write(reinterpret_cast<const char*>(&packet),sizeof(packet));
            }
        }
        if(!out)throw std::runtime_error("Output write failed");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
