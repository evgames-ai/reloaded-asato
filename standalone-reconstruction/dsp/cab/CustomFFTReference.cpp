#include "RecoveredCustomIRPreparation.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>
#ifdef CAB_REFERENCE_X86
#include "CustomMathRegions.inc"
static const reloaded::oracle::Region fftRegions[]{
    {0x1405589b0,649,true},{0x140558c40,464,true},{0x141641660,807,true},
    {0x145309810,0x1020,false},{0x145ce0000,8,false},{0x145ce0c50,16,false},
    {0x145ce1350,16,false},{0x145ce0568,8,false},{0x145ce1340,16,false},
    {0x145cdff38,8,false},{0x145cdffd0,8,false},{0x145cdfba8,8,false},{0x145cdfda8,8,false},
};
#endif
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);
#ifdef CAB_REFERENCE_X86
    std::vector<reloaded::oracle::Region> all(std::begin(customMathRegions),std::end(customMathRegions));
    all.insert(all.end(),std::begin(fftRegions),std::end(fftRegions));
    reloaded::oracle::ReviewedPeImage image(argv[1],all.data(),all.size());
#endif
    std::ofstream out(argv[3],std::ios::binary);std::size_t offset=0;
    while(offset<corpus.size()){
        std::uint32_t header[2];if(corpus.size()-offset<8)throw std::runtime_error("FFT header truncated");
        std::memcpy(header,corpus.data()+offset,8);offset+=8;
        const unsigned count=header[0];if(count<2||count>524288||(count&(count-1))||header[1]>1)throw std::runtime_error("FFT domain rejected");
        std::vector<reloaded::dsp::cab::detail::IRComplex> data(count);
        const std::size_t size=count*sizeof(data[0]);if(corpus.size()-offset<size)throw std::runtime_error("FFT data truncated");
        std::memcpy(data.data(),corpus.data()+offset,size);offset+=size;
#ifdef CAB_REFERENCE_X86
        const void* raw[]{data.data(),data.data()+count,data.data()+count};using F=void(__attribute__((ms_abi)) *)(void*);
        reinterpret_cast<F>(header[1]?0x140558c40:0x1405589b0)(raw);
#else
        using namespace reloaded::dsp::cab::detail;
        if(header[1])customIRInverseRadix2(data.data(),count);else customIRRadix2(data.data(),count);
#endif
        out.write(reinterpret_cast<const char*>(data.data()),std::streamsize(size));
    }
    if(!out)throw std::runtime_error("FFT write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
