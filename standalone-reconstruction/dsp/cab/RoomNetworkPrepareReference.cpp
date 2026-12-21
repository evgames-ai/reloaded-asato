#include "RecoveredRoomNetwork.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#ifdef CAB_REFERENCE_X86
#include "CabMemcpyReference.hpp"
#endif

using namespace reloaded::dsp::cab;
struct Packet {RoomNetworkState state;RoomNetworkParameters parameters;};
static_assert(sizeof(Packet)==0x152138);
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Room FDN corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
        {0x14060d9a0,629,true},{0x14062b7b0,162,true},{0x14062cd00,287,true},{0x140625ae0,143,true},{0x140624c70,1338,true},
        {0x14062c7f0,1288,true},{0x14062ee50,152,true},{0x14062e080,744,true},
        {0x14062e370,1045,true},{0x14062e790,1061,true},
        {0x14057ed70,136,true},{0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
        {0x1404b7c40,5,true},{0x142195a70,1651,true},
        {0x141644c60,0x1a6,true},{0x141644e10,0xe4,true},{0x141645120,0x3b,true},
        {0x141645190,8,true},{0x141645200,0x1a,true},
        {0x14530b4b4,0xcc,false},{0x14530b780,8,false},{0x145310c10,512,false},{0x145311010,8,false},{0x141620750,0x587,true},
        {0x14530bdc8,32,false},{0x14530bde8,16,false},
        {0x141620e00,400,true},{0x142193f14,577,true},{0x1403e9630,11,true},
        {0x1403e9640,5,true},{0x142194b30,1782,true},{0x1403e9550,9,true},
        {0x1416429a8,100,true},{0x1416464b0,73,true},
        {0x145cdf750,0x1200,false},
        {0x145cdf7e0,4,false},{0x145cdfba0,4,false},{0x145ce0208,4,false},
        {0x145ce10f0,16,false},{0x145cdfa54,4,false},
        {0x145ce1330,16,false},{0x145ce1350,16,false},
        {0x145ce0f70,16,false},
        {0x145ce34f0,0xec0,false},{0x145eca8b0,8,false},
        {0x14624559c,4,false,true},{0x146243c84,4,false,true},
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream output(argv[3],std::ios::binary);auto p=std::make_unique<Packet>();
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        std::memcpy(p.get(),corpus.data()+offset,sizeof(Packet));
        const auto& v=p->parameters;
#ifdef CAB_REFERENCE_X86
        auto raw=std::make_unique<std::uint8_t[]>(0x1523cc);
        std::memset(raw.get(),0,0x1523cc);std::memcpy(raw.get()+0x2c0,&p->state,sizeof(p->state));
        const auto put=[&](unsigned offset,float value){std::memcpy(raw.get()+offset,&value,4);};
        put(0x28,v.predelayMilliseconds);put(0x68,v.diffusion);put(0xa8,v.earlyFeedback);
        put(0xe8,v.fdn.decaySeconds);put(0x128,v.fdn.lowFrequency);put(0x168,v.fdn.lowDecayDecibels);
        put(0x1a8,v.fdn.highFrequency);put(0x1e8,v.fdn.highDecayDecibels);
        put(0x228,v.fdn.modulationRate);put(0x268,v.fdn.modulationDepth);
        using Function=void(__attribute__((ms_abi)) *)(void*,float);
        reinterpret_cast<Function>(0x14060d9a0)(raw.get(),v.fdn.sampleRate);
        std::memcpy(&p->state,raw.get()+0x2c0,sizeof(p->state));
#else
        if(!prepareRoomNetwork(p->state,v))throw std::runtime_error("Room network prepare rejected controls");
#endif
        output.write(reinterpret_cast<const char*>(p.get()),sizeof(Packet));
    }
    if(!output)throw std::runtime_error("Room FDN output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
