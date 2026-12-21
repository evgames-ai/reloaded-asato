#include "RecoveredCabIR.hpp"
#include "RecoveredCabFIR.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
using namespace reloaded::dsp::cab;
struct IRPacket {
    PositionState state;
    std::array<float,1024> output;
    std::uint32_t cabinet,microphone,pending,padding;
};
struct FIRPacket {
    FIRState state;
    std::array<float,32> input,output;
    std::uint32_t blocks;
};
static_assert(sizeof(IRPacket)==4144&&sizeof(FIRPacket)==12552);
#ifdef CAB_REFERENCE_X86
static constexpr reloaded::oracle::Region regions[]{
    {0x140614180,1040,true},{0x140614590,1040,true},{0x140614a80,1040,true},
    {0x140614e90,1163,true},{0x1403e9630,11,true},
    {0x1416429a8,100,true},{0x1416464b0,73,true},
    {0x141620e00,400,true},{0x146243c84,4,false,true},
    {0x145eca8b0,8,false},{0x145cdfba0,4,false},
    {0x145a48ef0,240,false},{0x145a49810,0x21c000,false},
    {0x145ecc5a0,0x10e0,false},
};
void ir(IRPacket& p) {
    alignas(64) std::array<std::uint8_t,0x2180> object{};
    const auto put=[&](unsigned offset,const auto& value){std::memcpy(object.data()+offset,&value,sizeof(value));};
    put(0x100,p.state.targetPosition);put(0x104,p.state.targetDistance);
    put(0x108,p.state.position);put(0x10c,p.state.distance);
    put(0x110,p.state.positionIncrement);put(0x114,p.state.distanceIncrement);
    put(0x118,p.state.remainingUpdates);put(0x124,std::uint32_t(3));
    put(0x128,std::uint32_t(6));put(0x12c,std::uint32_t(18));put(0x134,p.microphone);
    using Function=bool(__attribute__((ms_abi)) *)(void*);
    constexpr std::uintptr_t functions[]{0x140614a80,0x140614590,0x140614180};
    p.pending=reinterpret_cast<Function>(functions[p.cabinet])(object.data());
    std::memcpy(p.output.data(),object.data()+0x180,sizeof(p.output));
    std::memcpy(&p.state,object.data()+0x100,32);
}
void fir(FIRPacket& p) {
    alignas(32) std::array<std::uint8_t,0x28> object{};
    const auto pointer=[&](unsigned offset,const void* value){std::memcpy(object.data()+offset,&value,8);};
    pointer(0x10,p.state.reversedImpulse.data());pointer(0x18,p.state.history.data());
    std::memcpy(object.data()+0x24,&p.state.index,4);
    using Function=void(__attribute__((ms_abi)) *)(void*,const float*,float*);
    reinterpret_cast<Function>(0x140614e90)(object.data(),p.input.data(),p.output.data());
    std::memcpy(&p.state.index,object.data()+0x24,4);
}
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=5)throw std::runtime_error("Expected PE ir|fir corpus output");
        const bool isIR=std::string(argv[2])=="ir";
        if(!isIR&&std::string(argv[2])!="fir")throw std::runtime_error("Unknown mode");
        const auto input=reloaded::oracle::readFile(argv[3]);
        const auto stride=isIR?sizeof(IRPacket):sizeof(FIRPacket);
        if(input.empty()||input.size()%stride)throw std::runtime_error("Invalid cabinet corpus");
#ifdef CAB_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[4],std::ios::binary);
        if(!output)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<input.size();offset+=stride) {
            if(isIR) {
                IRPacket p;std::memcpy(&p,input.data()+offset,sizeof(p));
                if(p.cabinet>=3||p.microphone>=10)throw std::runtime_error("Invalid cabinet/microphone");
#ifdef CAB_REFERENCE_X86
                ir(p);
#else
                p.pending=renderStockImpulse(Cabinet(p.cabinet),p.microphone,p.state,p.output);
#endif
                output.write(reinterpret_cast<const char*>(&p),sizeof(p));
            }else {
                FIRPacket p;std::memcpy(&p,input.data()+offset,sizeof(p));
                if(p.state.index>=2048||p.state.index%32||p.blocks==0||p.blocks>4096)
                    throw std::runtime_error("Invalid FIR state");
                for(unsigned block=0;block<p.blocks;++block) {
#ifdef CAB_REFERENCE_X86
                    fir(p);
#else
                    processFIRBlock32(p.input.data(),p.output.data(),p.state);
#endif
                    output.write(reinterpret_cast<const char*>(&p),sizeof(p));
                }
            }
        }
        if(!output)throw std::runtime_error("Cannot finalize output");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
