#include "RecoveredRoomPrepare.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#ifdef CAB_REFERENCE_X86
#include "CabMemcpyReference.hpp"
#endif

using namespace reloaded::dsp::cab;
struct Packet {RoomFDNState state;RoomFDNParameters parameters;};
static_assert(sizeof(Packet)==0x120c24);
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Room FDN corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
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
        using Function=void(__attribute__((ms_abi)) *)(void*,float,float,float,float,float,float,float,float);
        reinterpret_cast<Function>(0x14062c7f0)(&p->state,v.sampleRate,v.decaySeconds,v.lowFrequency,
            v.lowDecayDecibels,v.highFrequency,v.highDecayDecibels,v.modulationRate,v.modulationDepth);
#else
        if(!prepareRoomFDN(p->state,v))throw std::runtime_error("Room prepare rejected controls");
#endif
        output.write(reinterpret_cast<const char*>(p.get()),sizeof(Packet));
    }
    if(!output)throw std::runtime_error("Room FDN output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
