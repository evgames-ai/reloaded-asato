#include "CompMonoCase.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include "CompMonoRawView.hpp"
#include <iostream>
using namespace reloaded::dsp::compressor;
using namespace reloaded::oracle::comp_reference;
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: CompMonoReference PE wet|mono corpus output");
        const bool mono=std::string(argv[2])=="mono";
        if(!mono&&std::string(argv[2])!="wet")throw std::runtime_error("Invalid mode");
        const auto corpus=reloaded::oracle::readFile(argv[3]);
        if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Invalid corpus");
#ifdef COMP_MONO_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "CompMonoReferenceRegions.inc"
            {0x1405f7cb0,252,true},{0x1405f8130,252,true},{0x14163ff74,101,true},{0x14164625c,278,true},
            {0x14530bd88,64,false},{0x145ce0658,8,false},{0x145cdff38,8,false},
            {0x145ce10b0,16,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(Case)){
            Case c;std::memcpy(&c,corpus.data()+offset,sizeof(c));
            if(c.blocks>1024||c.state.currentPath>1||c.state.requestedPath>1||c.state.alignmentPath>1||
                c.state.alignment.writeIndex>127||c.state.blendAlignment.writeIndex>127||c.state.wet.eqAlignment.writeIndex>127)
                throw std::runtime_error("Invalid COMP state bounds");
#ifdef COMP_MONO_X86
            RawView raw(c.state);
            using Process=void(__attribute__((ms_abi))*)(void*,float**);
            using Request=void(__attribute__((ms_abi))*)(void*,float);
            using EqRequest=void(__attribute__((ms_abi))*)(void*,std::uint8_t);
            float* samples=c.samples.data();
#endif
            for(unsigned block=0;block<c.blocks;++block){
                if(block==c.requestAt||block==c.requestAgainAt){
                    const float value=block==c.requestAt?c.requestedBypass:1.f-c.requestedBypass;
#ifdef COMP_MONO_X86
                    reinterpret_cast<Request>(0x1405f7cb0)(raw.object.data(),value);
#else
                    requestCompMonoBypass(value,c.state);
#endif
                }
                if(block==c.eqRequestAt){
#ifdef COMP_MONO_X86
                    reinterpret_cast<EqRequest>(0x1405f8130)(raw.object.data()+RawView::wet+0x148,std::uint8_t(c.eqRequestedBypass));
#else
                    requestCompEqBypass(c.eqRequestedBypass!=0,c.state.wet);
#endif
                }
#ifdef COMP_MONO_X86
                reinterpret_cast<Process>(mono?0x1405f89d0ull:0x1405f9620ull)(raw.object.data()+(mono?RawView::outer:RawView::wet),&samples);
#else
                if(mono)processCompMonoAudioBlock32(c.samples.data(),c.state);else processCompWetBlock32(c.samples.data(),c.state.wet);
#endif
            }
#ifdef COMP_MONO_X86
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c),sizeof(c));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
