#include "RecoveredAmpResampling.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
#include "AmpResamplingGolden.inc"
}
int main() {
    try {
        const std::uint32_t rates[]{32000,44100,48000,88200,96000,176400,192000};
        constexpr std::uint32_t expectedLatency[]{37,42,36,76,79,147,159};
        for(unsigned i=0;i<7;++i) {
            require(ampResamplingReportedLatency(rates[i])==expectedLatency[i],"Original reported latency table changed");
            require(ampResamplingHostPreload(rates[i])>=32,"Output FIFO startup preload changed");
        }
        for(unsigned model=0;model<14;++model) {
            ResamplingState state;
            require(prepareAmpResampling(rates[model%7],static_cast<ResamplingDirection>(model/7),state),"Known source rate rejected");
            const auto& descriptor=ampResamplingModel(state);
            require(descriptor.taps>=6&&descriptor.taps<=24&&descriptor.degree==5,"Recovered Farrow descriptor changed");
            float impulse[32]{1.f};std::array<float,128> output{};
            require(ampResamplingOutputCount(32,state)==resamplingGoldenCounts[model],"Rational output count changed");
            const auto written=processAmpResampling(impulse,32,output.data(),state);
            require(written==resamplingGoldenCounts[model],"Kernel output count disagreed with prediction");
            for(unsigned i=0;i<128;++i)require(bits(output[i])==resamplingGolden[model][i],"Original Farrow impulse golden changed");
            require(state.phase<descriptor.inputRate,"Phase invariant failed");
            ResamplingState whole,chunked;
            prepareAmpResampling(rates[model%7],static_cast<ResamplingDirection>(model/7),whole);chunked=whole;
            std::array<float,1024> input;
            for(unsigned i=0;i<1024;++i)input[i]=.03f*std::sin(float(i)*.02f);
            std::array<float,4096> a{},b{};
            const auto predicted=ampResamplingOutputCount(input.size(),whole);
            const auto count=processAmpResampling(input.data(),input.size(),a.data(),whole);
            std::size_t offset=0;
            for(unsigned i=0;i<input.size();++i)offset+=processAmpResampling(input.data()+i,1,b.data()+offset,chunked);
            require(count==predicted&&offset==count,"Chunking lost or duplicated output samples");
            require(std::memcmp(a.data(),b.data(),sizeof(a))==0&&std::memcmp(&whole,&chunked,sizeof(whole))==0,"One-sample chunking changed original stream semantics");
            for(std::size_t i=0;i<count;++i)require(std::isfinite(a[i]),"Farrow output became nonfinite");
            const auto before=whole;
            require(!prepareAmpResampling(12345,ResamplingDirection::toInternal48k,whole)&&std::memcmp(&before,&whole,sizeof(whole))==0,
                "Unsupported rate fabricated coefficients or destroyed state");
            require(processAmpResampling(nullptr,0,nullptr,whole)==0&&std::memcmp(&before,&whole,sizeof(whole))==0,"Empty input advanced resampler");
        }
        ResamplingState at48;prepareAmpResampling(48000,ResamplingDirection::toInternal48k,at48);
        require(ampResamplingModel(at48).taps==6,"Native48k filter was replaced by an identity path");
        std::cout<<checks<<" amp resampling checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
