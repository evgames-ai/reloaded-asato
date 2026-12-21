#include "RecoveredModDelay.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp::mod;
struct Packet {ModDelayState state;std::array<float,4096>ring;std::array<float,32>audio,controls;std::uint32_t blocks;};
int main(int argc,char**argv){
    try{
        if(argc!=4)throw std::runtime_error("Usage: ModDelayReference PE corpus output");
        const auto input=reloaded::oracle::readFile(argv[2]);if(input.empty()||input.size()%sizeof(Packet))throw std::runtime_error("Bad corpus");
#ifdef MOD_DELAY_X86
        static constexpr reloaded::oracle::Region regions[]{{0x14062b0c0,911,true},{0x145cdfba0,4,false}};
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(Packet)){
            Packet p;std::memcpy(&p,input.data()+at,sizeof(p));const auto capacity=p.state.capacities[0];
            if(!capacity||capacity>4096||(capacity&(capacity-1))||p.state.cursors[0]>=capacity||p.blocks>128)throw std::runtime_error("Bad bounds");
#ifdef MOD_DELAY_X86
            alignas(32)std::array<std::uint8_t,0x110> object{};
            const auto put=[&](unsigned offset,const auto&value){std::memcpy(object.data()+offset,&value,sizeof(value));};
            put(0x70,p.state.feedback);put(0x78,p.state.coefficients.data());put(0x80,p.state.history);put(0xd0,p.ring.data());
            put(0xf0,p.state.capacities);put(0x100,p.state.cursors);
            using Process=void(__attribute__((ms_abi))*)(void*,float*,float*);
            for(unsigned block=0;block<p.blocks;++block)reinterpret_cast<Process>(0x14062b0c0)(object.data(),p.audio.data(),p.controls.data());
            std::memcpy(p.state.history.data(),object.data()+0x80,32);std::memcpy(p.state.cursors.data(),object.data()+0x100,16);
#else
            for(unsigned block=0;block<p.blocks;++block)processModDelayBlock32(p.audio.data(),p.controls.data(),p.ring.data(),p.state);
#endif
            output.write(reinterpret_cast<const char*>(&p),sizeof(p));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
