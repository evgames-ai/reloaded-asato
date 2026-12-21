#include "RecoveredLeadMono.hpp"
#include "RecoveredAmpPower.hpp"
#include "AmpFarLiteralReference.hpp"
#include <iostream>
#include <type_traits>

using namespace reloaded::dsp;
using namespace reloaded::dsp::amps;
struct Case {
    LeadMonoState state;
    std::array<float,32> samples;
    std::uint32_t blocks,requestAt,requestPath;
};
#ifdef LEAD_MONO_X86
#include "LeadMonoRawView.hpp"
using Raw=reloaded::oracle::amp_reference::LeadMonoRawView;
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=4)throw std::runtime_error("Usage: LeadMonoReference PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed lead mono corpus");
        std::ofstream output(argv[3],std::ios::binary);
#ifdef LEAD_MONO_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "LeadMonoReferenceRegions.inc"
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
#endif
        for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)) {
            Case item;std::memcpy(&item,corpus.data()+at,sizeof(item));
            if(item.blocks>1024||item.state.currentPath>1||item.state.requestedPath>1||item.state.alignmentPath>1||
                item.state.alignment.writeIndex>127||item.requestPath>1)throw std::runtime_error("Lead mono bounds invalid");
#ifdef LEAD_MONO_X86
            Raw raw(item.state);
            using Process=void(__attribute__((ms_abi))*)(void*,float**);
            using Request=void(__attribute__((ms_abi))*)(void*,int);
            // Top shift gain resides in the enclosing combo, beyond597380.
            alignas(16) std::array<float,5> shift{{item.state.outputTiming.sampleRate,item.state.outputTiming.smoothingMilliseconds,
                item.state.shiftGain.current,item.state.shiftGain.target,item.state.shiftGain.remainingSamples}};
            alignas(16) std::array<float,5> polarity{{item.state.polarityTiming.sampleRate,item.state.polarityTiming.smoothingMilliseconds,
                item.state.shiftPolarity.current,item.state.shiftPolarity.target,item.state.shiftPolarity.remainingSamples}};
            using Gain=void(__attribute__((ms_abi))*)(float*,float*);
            float* samples=item.samples.data();
            for(unsigned block=0;block<item.blocks;++block) {
                if(block==item.requestAt)reinterpret_cast<Request>(0x140595ff0ull)(raw.object.data(),item.requestPath);
                reinterpret_cast<Process>(0x140597380ull)(raw.object.data(),&samples);
                reinterpret_cast<Gain>(0x140581f40ull)(shift.data(),samples);
                reinterpret_cast<Gain>(0x140581f40ull)(polarity.data(),samples);
            }
            raw.read(item.state);
            std::memcpy(&item.state.shiftGain,shift.data()+2,12);std::memcpy(&item.state.shiftPolarity,polarity.data()+2,12);
#else
            setLeadMonoControls(item.state.controls,item.state);
            for(unsigned block=0;block<item.blocks;++block) {
                if(block==item.requestAt)requestLeadMonoPath(item.requestPath,item.state);
                processLeadMonoBlock32(item.samples.data(),item.state);
            }
#endif
            output.write(reinterpret_cast<const char*>(&item),sizeof(item));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
