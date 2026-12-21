#include "RecoveredRoomNetwork.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#ifdef CAB_REFERENCE_X86
#include "CabMemcpyReference.hpp"
#endif

using namespace reloaded::dsp::cab;
struct Packet {RoomNetworkState state;std::array<float,32> inputL,inputR,left,right;std::uint32_t blocks;};
static_assert(sizeof(Packet)==0x152310);
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid Room FDN corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{
        {0x14062b860,2302,true},{0x14062c160,373,true},{0x14062c2e0,810,true},
        {0x1406251b0,2251,true},{0x140624820,1089,true},{0x140581f40,382,true},{0x14057ed70,136,true},
        {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
        {0x14530bdc8,32,false},{0x14530bde8,16,false},
        {0x145ce1330,16,false},{0x145ce1350,16,false},{0x145ce02d4,4,false},{0x145ce062c,4,false},
        {0x14062ce20,4693,true},{0x14062ebc0,614,true},{0x141620750,0x587,true},
        {0x141620e00,400,true},{0x142193f14,577,true},{0x1403e9630,11,true},
        {0x1403e9640,5,true},{0x142194b30,1782,true},{0x1403e9550,9,true},
        {0x1416429a8,100,true},{0x1416464b0,73,true},
        {0x145cdf7a8,4,false},{0x145ce0338,4,false},{0x145cdf870,4,false},
        {0x145cdf7e0,4,false},{0x145cdfba0,4,false},{0x145ce0208,4,false},
        {0x145ce10f0,16,false},{0x145cdfa54,4,false},{0x145cdfc98,4,false},
        {0x145ce1330,16,false},{0x145ce1350,16,false},
        {0x145ce34f0,0xec0,false},{0x145eca8b0,8,false},
        {0x14624559c,4,false,true},{0x146243c84,4,false,true},
    };
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));MemcpyTables tables(argv[1]);
#endif
    std::ofstream output(argv[3],std::ios::binary);auto p=std::make_unique<Packet>();
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        std::memcpy(p.get(),corpus.data()+offset,sizeof(Packet));
        if(p->blocks<1||p->blocks>256)throw std::runtime_error("FDN block count out of bounds");
        for(auto index:p->state.fdn.read)if(index>262144)throw std::runtime_error("FDN read index out of bounds");
        for(auto index:p->state.fdn.write)if(index>262144)throw std::runtime_error("FDN write index out of bounds");
        for(const auto& d:p->state.fdn.modulated)if(d.writeIndex>16384||d.delayMilliseconds<2.f||d.delayMilliseconds>100.f)
            throw std::runtime_error("FDN modulated index/time out of bounds");
        for(unsigned b=0;b<p->blocks;++b){
#ifdef CAB_REFERENCE_X86
            using Function=void(__attribute__((ms_abi)) *)(void*,float*,float*,const float*,const float*);
            reinterpret_cast<Function>(0x14062b860)(&p->state,p->left.data(),p->right.data(),p->inputL.data(),p->inputR.data());
#else
            processRoomNetworkBlock32(p->inputL.data(),p->inputR.data(),p->left.data(),p->right.data(),p->state);
#endif
            output.write(reinterpret_cast<const char*>(p.get()),sizeof(Packet));
        }
    }
    if(!output)throw std::runtime_error("Room FDN output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
