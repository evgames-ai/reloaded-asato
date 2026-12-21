#include "RecoveredAmpResampling.hpp"
#include "../ReviewedPeImage.hpp"
#include <algorithm>
#include <iostream>
using namespace reloaded::dsp::amps;
struct Case {
    ResamplingState state;
    std::uint32_t count,chunk;
    std::array<float,1024> input;
    std::array<float,4096> output;
    std::uint32_t written;
};
static_assert(sizeof(Case)==20596&&sizeof(ResamplingModel)==596);
int main(int argc,char** argv) {
    try {
        if(argc!=5)throw std::runtime_error("Usage: AmpResamplingReference PE model|latency|process corpus output");
        const std::string mode=argv[2];const auto corpus=reloaded::oracle::readFile(argv[3]);
        std::ofstream output(argv[4],std::ios::binary);
#ifdef AMP_RESAMPLING_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x140563760,0x229,true},{0x141620750,1653,true},{0x145cdfa54,4,false},
            {0x140561e50,0x139,true},{0x140561f90,0x421,true},
            {0x1405623c0,0x589,true},{0x140562950,0x589,true},
            {0x140565ff0,120,true},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        if(mode=="model") {
            for(unsigned index:{2u,3u,5u,6u}) {
                ResamplingState state{};state.modelIndex=index;
                auto model=ampResamplingModel(state);
#ifdef AMP_RESAMPLING_X86
                alignas(32)std::array<std::uint8_t,600> object{};
                using Constructor=void*(__attribute__((ms_abi))*)(void*);
                const std::uint64_t addresses[]{0x140561e50ull,0x140561f90ull,0x1405623c0ull,0x140562950ull};
                const unsigned ctor=index==2?0:index==3?1:index==5?2:3;
                reinterpret_cast<Constructor>(addresses[ctor])(object.data());
                std::memcpy(&model.taps,object.data(),4);std::memcpy(&model.degree,object.data()+4,4);
                model.coefficients.fill(0.f);std::memcpy(model.coefficients.data(),object.data()+24,model.taps*(model.degree+1)*4);
                std::memcpy(&model.declaredDelay,object.data()+16,4);
#endif
                output.write(reinterpret_cast<const char*>(&model),sizeof(model));
            }
        }else if(mode=="latency") {
            for(std::uint32_t rate:{32000u,44100u,48000u,88200u,96000u,176400u,192000u}) {
                auto delay=ampResamplingFilterDelayHostFrames(rate);
#ifdef AMP_RESAMPLING_X86
                alignas(32)std::array<std::uint8_t,56> object{};
                const double sampleRate=double(rate);std::memcpy(object.data()+32,&sampleRate,8);
                using Get=std::uint32_t(__attribute__((ms_abi))*)(void*);
                delay=reinterpret_cast<Get>(0x140565ff0ull)(object.data());
#endif
                output.write(reinterpret_cast<const char*>(&delay),4);
            }
        }else if(mode=="process") {
            if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed resampling corpus");
            for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)) {
                Case item;std::memcpy(&item,corpus.data()+at,sizeof(item));
                if(item.state.modelIndex>=14||item.count>1024)throw std::runtime_error("Resampling bounds invalid");
                const auto& model=ampResamplingModel(item.state);
                if(item.state.phase>=model.inputRate)throw std::runtime_error("Phase outside reviewed invariant");
                const unsigned chunk=item.chunk?item.chunk:std::max(1u,item.count);
                item.written=0;
#ifdef AMP_RESAMPLING_X86
                alignas(32)std::array<std::uint8_t,24> descriptor{};
                alignas(32)std::array<std::uint8_t,40> object{};
                const auto put=[&](unsigned at,auto value){std::memcpy(object.data()+at,&value,sizeof(value));};
                std::memcpy(descriptor.data(),&model.taps,4);std::memcpy(descriptor.data()+4,&model.degree,4);
                auto* coefficients=model.coefficients.data();std::memcpy(descriptor.data()+8,&coefficients,8);
                std::memcpy(descriptor.data()+16,&model.declaredDelay,4);
                put(0,descriptor.data());put(8,model.inputRate);put(12,model.outputRate);put(16,item.state.history.data());
                put(24,item.state.phase);put(28,1.f/float(model.inputRate));put(32,1.f/float(model.outputRate));put(36,model.declaredDelay);
                using Process=std::uint32_t(__attribute__((ms_abi))*)(void*,const float*,float*,int);
                for(unsigned offset=0;offset<item.count;offset+=chunk) {
                    const unsigned count=std::min(chunk,item.count-offset);
                    item.written+=reinterpret_cast<Process>(0x140563760ull)(object.data(),item.input.data()+offset,item.output.data()+item.written,int(count));
                }
                std::memcpy(&item.state.phase,object.data()+24,4);
#else
                for(unsigned offset=0;offset<item.count;offset+=chunk) {
                    const unsigned count=std::min(chunk,item.count-offset);
                    item.written+=static_cast<unsigned>(processAmpResampling(item.input.data()+offset,count,item.output.data()+item.written,item.state));
                }
#endif
                if(item.written>4096)throw std::runtime_error("Resampling output outside capacity");
                output.write(reinterpret_cast<const char*>(&item),sizeof(item));
            }
        }else throw std::runtime_error("Unknown resampling mode");
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
