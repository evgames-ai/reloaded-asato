#include "RecoveredTranspose.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#include <memory>
#ifdef TRANSPOSE_REFERENCE_X86
#include "../cab/CabMemcpyReference.hpp"
#include "TransposeModuleRegions.inc"
#endif
using namespace reloaded::dsp;using namespace reloaded::dsp::transpose;
int main(int argc,char** argv){try{
    if(argc!=3)throw std::runtime_error("Expected PE output");
#ifdef TRANSPOSE_REFERENCE_X86
    std::vector<reloaded::oracle::Region> regions(std::begin(transposeModuleRegions),std::end(transposeModuleRegions));regions.push_back({0x1421320a0,22,true});
    reloaded::oracle::ReviewedPeImage image(argv[1],regions.data(),regions.size());MemcpyTables tables(argv[1]);
    // Read-only Module getter, with a caller-owned mock Module/Impl boundary.
    alignas(8)std::array<std::uint8_t,72> module{},impl{};*reinterpret_cast<void**>(module.data()+64)=impl.data();
    using Getter=std::uint32_t(__attribute__((ms_abi)) *)(void*);
    for(std::uint32_t value:std::array<std::uint32_t,3>{0,127,128}){std::memcpy(impl.data()+44,&value,4);if(reinterpret_cast<Getter>(0x1421320a0)(module.data())!=value)throw std::runtime_error("Original metadata getter did not read Impl+2c");}
#endif
    std::ofstream out(argv[2],std::ios::binary);
    for(unsigned test=0;test<4;++test){const int semitones=test<2?0:test==2?-12:12;const bool kernelOnly=test==1;
        auto s=std::make_unique<TransposeState>();prepareTranspose48k(*s,semitones);
#ifdef TRANSPOSE_REFERENCE_X86
        alignas(64)std::array<std::uint8_t,0x8e50> raw{};std::memcpy(raw.data()+0x140,&s->kernel,sizeof(s->kernel));auto& kernel=*reinterpret_cast<TransposeKernelState*>(raw.data()+0x140);kernel.reader.ring=kernel.ring.data();
        raw[0x8c10]=s->currentDry;raw[0x8c11]=s->requestedDry;
        std::memcpy(raw.data()+0x8c14,&s->transitionTiming,8);std::memcpy(raw.data()+0x8c28,&s->transitionTiming,8);
        std::memcpy(raw.data()+0x8c1c,&s->processedFade,12);std::memcpy(raw.data()+0x8c30,&s->dryFade,12);
#endif
        for(unsigned block=0;block<160;++block){std::array<float,32> audio{};if(!block)audio[0]=.5f;
#ifdef TRANSPOSE_REFERENCE_X86
            if(kernelOnly){using F=void(__attribute__((ms_abi)) *)(void*,float*);reinterpret_cast<F>(0x14218a5d0)(&kernel,audio.data());}
            else{using F=void(__attribute__((ms_abi)) *)(void*,float**);float* p=audio.data();reinterpret_cast<F>(0x1405fe7b0)(raw.data()+0x40,&p);}
#else
            if(kernelOnly)processTransposeKernel32(audio.data(),s->kernel);else processTransposeAudioBlock32(audio.data(),*s);
#endif
            out.write(reinterpret_cast<const char*>(audio.data()),128);
        }
    }
    if(!out)throw std::runtime_error("Latency probe output");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
