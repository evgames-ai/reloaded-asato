#include "RecoveredInputGate.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <cmath>
using namespace reloaded::dsp::gate;
struct Packet {InputGateState state;std::array<float,32> detector;float argument;std::uint32_t mode,blocks;};
static_assert(sizeof(Packet)==272);
#ifdef GATE_REFERENCE_X86
const reloaded::oracle::Region regions[]{
    {0x140615ad0,765,true},{0x1406159c0,260,true},{0x140616b80,378,true},{0x1406169b0,462,true},
    {0x140614090,233,true},{0x14057ed70,136,true},{0x1403e9550,9,true},{0x1403e9630,11,true},
    {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},{0x142193f14,577,true},
    {0x142194160,1014,true},{0x142193990,679,true},
    {0x141642a0c,100,true},{0x1416429a8,100,true},{0x1416464b0,73,true},
    {0x145cdf750,0x1200,false},{0x145ce1270,16,false},{0x145ce13a0,16,false},{0x145ce18e0,32,false},
    {0x145ce1330,16,false},{0x145ce1350,16,false},{0x145ce1360,16,false},
    {0x14530bdc8,32,false},{0x14530bde8,16,false},
    {0x145ce3710,0x260,false},{0x14530f5c0,129*4,false},
    {0x145ce43c0,129*4,false},{0x145ce45d0,129*4,false},{0x145310c10,512,false},
    {0x14624559c,4,false,true},
};
#endif
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid InputGate corpus");
#ifdef GATE_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));
        if(p.mode>3||p.blocks<1||p.blocks>4096)throw std::runtime_error("Gate mode/block count outside bounds");
#ifdef GATE_REFERENCE_X86
        alignas(64)std::array<std::uint8_t,208> model{};std::memcpy(model.data()+72,&p.state,sizeof(p.state));
        if(p.mode==0){model.fill(0);using Fn=void*(__attribute__((ms_abi)) *)(void*);reinterpret_cast<Fn>(0x1406169b0)(model.data());}
        if(p.mode==1){using Fn=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<Fn>(0x1406159c0)(model.data()+72,p.argument);}
        if(p.mode==2){using Fn=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<Fn>(0x140616b80)(model.data(),p.argument);}
#else
        if(p.mode==0)initializeInputGate(p.state);
        if(p.mode==1&&!prepareInputGate(p.state,p.argument))throw std::runtime_error("Native prepare rejected corpus");
        if(p.mode==2&&!setInputGateThresholdNormalized(p.state,p.argument))throw std::runtime_error("Native threshold rejected corpus");
#endif
        const auto detector=p.detector;
        for(unsigned block=0;block<p.blocks;++block){
            if(p.mode==3){p.detector=detector;
#ifdef GATE_REFERENCE_X86
                using Fn=void(__attribute__((ms_abi)) *)(void*,float*);reinterpret_cast<Fn>(0x140615ad0)(model.data()+72,p.detector.data());
#else
                renderInputGateGainBlock32(p.detector.data(),p.state);
#endif
            }
#ifdef GATE_REFERENCE_X86
            std::memcpy(&p.state,model.data()+72,sizeof(p.state));
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
    }
    if(!output)throw std::runtime_error("InputGate output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
