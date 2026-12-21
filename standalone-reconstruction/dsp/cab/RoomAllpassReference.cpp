#include "RecoveredRoomPrimitives.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::cab;
struct Packet {RoomAllpassState state;std::array<float,32> input,output;std::uint32_t blocks,alias;};
static_assert(sizeof(Packet)==1300);
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);
    if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid allpass corpus");
#ifdef CAB_REFERENCE_X86
    const reloaded::oracle::Region regions[]{{0x14062c2e0,810,true}};
    reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
    std::ofstream output(argv[3],std::ios::binary);
    for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Packet)){
        Packet p;std::memcpy(&p,corpus.data()+offset,sizeof(p));
        if(p.blocks<1||p.blocks>512||p.state.readIndex>255||p.state.writeIndex>255||p.alias>1)
            throw std::runtime_error("Allpass packet out of bounds");
        for(unsigned b=0;b<p.blocks;++b){
            const float* in=p.input.data();if(p.alias){p.output=p.input;in=p.output.data();}
#ifdef CAB_REFERENCE_X86
            using Function=void(__attribute__((ms_abi)) *)(void*,float*,const float*);
            reinterpret_cast<Function>(0x14062c2e0)(&p.state,p.output.data(),in);
#else
            processRoomAllpassBlock32(in,p.output.data(),p.state);
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));p.input=p.output;
        }
    }
    if(!output)throw std::runtime_error("Allpass output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
