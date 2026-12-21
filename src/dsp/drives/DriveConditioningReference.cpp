#include "RecoveredDrive1981.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::drives;
struct Packet {
    std::array<float,2> parameters;
    Conditioner1981Weights weights;
    std::array<float,16> output;
    std::array<float,144> targetScale, targetBias;
};
static_assert(sizeof(Conditioner1981Weights)==21952 && sizeof(Packet)==23176);

#ifdef DRIVE_REFERENCE_X86
#if !defined(__x86_64__)
#error Reference requires x86-64
#endif
constexpr reloaded::oracle::Region regions[] {
    {0x1405808b0,633,true}, {0x1405840f0,845,true},
    {0x142191940,5,true}, {0x142191950,256,true},
};

// The source SIMD table is in PE _RDATA, beyond ReviewedPeImage's near-code
// reservation. This distinct page is read-only and contains only reviewed data.
class FarTable {
    void* memory = MAP_FAILED;
public:
    explicit FarTable(const char* path) {
        const auto pe=reloaded::oracle::readFile(path);
        const auto u16=[&](unsigned p){std::uint16_t v;std::memcpy(&v,pe.data()+p,2);return v;};
        const auto u32=[&](unsigned p){std::uint32_t v;std::memcpy(&v,pe.data()+p,4);return v;};
        const auto header=u32(60),first=header+24+u16(header+20);
        std::size_t source=0;
        for(unsigned i=0;i<u16(header+6);++i){
            const auto p=first+40*i;const std::uint64_t rva=0xafea100;
            if(u32(p+12)<=rva&&rva+0x4a0<=std::uint64_t(u32(p+12))+u32(p+16))
                source=u32(p+20)+rva-u32(p+12);
        }
        if(source==0||source+0x4a0>pe.size())throw std::runtime_error("SIMD table not file backed");
        memory=mmap(reinterpret_cast<void*>(0x14afea000),4096,PROT_READ|PROT_WRITE,MAP_ANON|MAP_PRIVATE,-1,0);
        if(memory!=reinterpret_cast<void*>(0x14afea000)){
            if(memory!=MAP_FAILED)munmap(memory,4096);memory=MAP_FAILED;
            throw std::runtime_error("SIMD table address occupied; no MAP_FIXED used");
        }
        std::memcpy(static_cast<char*>(memory)+0x100,pe.data()+source,0x4a0);
        if(mprotect(memory,4096,PROT_READ))throw std::runtime_error("Cannot finalize SIMD table R");
    }
    ~FarTable(){if(memory!=MAP_FAILED)munmap(memory,4096);}
};

static void reference(Packet& packet) {
    alignas(64) std::array<std::uint8_t,0x180> object {};
    alignas(16) std::array<float,32> scratch {};
    const auto pointer=[&](unsigned offset,void* p){std::memcpy(object.data()+offset,&p,sizeof(p));};
    pointer(0xd0,packet.weights.projectionScale.data());pointer(0xd8,packet.weights.baseScale.data());
    pointer(0xe0,packet.weights.projectionBias.data());pointer(0xe8,packet.weights.baseBias.data());
    pointer(0xf0,packet.targetScale.data());pointer(0xf8,packet.targetBias.data());
    pointer(0x120,packet.weights.dense.data());pointer(0x128,packet.weights.denseBias.data());
    pointer(0x130,scratch.data());std::memcpy(object.data()+0x138,packet.parameters.data(),8);
    using Function=void(__attribute__((ms_abi)) *)(void*);
    reinterpret_cast<Function>(0x1405808b0)(object.data());
    std::memcpy(packet.output.data(),object.data()+0x140,64);
}
using Vector4=float __attribute__((vector_size(16)));
static void referenceTanh(float* values){
    // This call-free leaf receives/returns xmm0; it uses only shared volatile
    // GPRs and saves xmm6/xmm7. The SysV vector signature supplies that contract.
    Vector4 input;std::memcpy(&input,values,16);
    const auto output=reinterpret_cast<Vector4(*)(Vector4)>(0x142191940)(input);
    std::memcpy(values,&output,16);
}
#endif

int main(int argc,char**argv){
    try{
        if(argc!=4&&argc!=5)throw std::runtime_error("Expected PE corpus output [tanh]");
        const bool tanh=argc==5&&std::string(argv[4])=="tanh";
        const auto bytes=reloaded::oracle::readFile(argv[2]);
        const auto stride=tanh?16:sizeof(Packet);
        if(bytes.empty()||bytes.size()%stride)throw std::runtime_error("Invalid conditioning corpus");
#ifdef DRIVE_REFERENCE_X86
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        FarTable table(argv[1]);
#endif
        std::ofstream output(argv[3],std::ios::binary);
        if(!output)throw std::runtime_error("Cannot create output");
        for(std::size_t offset=0;offset<bytes.size();offset+=stride){
            if(tanh){
                std::array<float,4> values;std::memcpy(values.data(),bytes.data()+offset,16);
#ifdef DRIVE_REFERENCE_X86
                referenceTanh(values.data());
#else
                for(auto& value:values)value=driveConditionerTanh(value);
#endif
                output.write(reinterpret_cast<const char*>(values.data()),16);
            }else{
                Packet packet;std::memcpy(&packet,bytes.data()+offset,sizeof(packet));
#ifdef DRIVE_REFERENCE_X86
                reference(packet);
#else
                evaluateDrive1981Conditioner(packet.parameters.data(),packet.weights,packet.output.data());
                RecurrentState state;
                updateDrive1981Targets(packet.output.data(),packet.weights,state);
                packet.targetScale=state.targetScale;packet.targetBias=state.targetBias;
#endif
                output.write(reinterpret_cast<const char*>(&packet),sizeof(packet));
            }
        }
        if(!output)throw std::runtime_error("Cannot finalize output");
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
