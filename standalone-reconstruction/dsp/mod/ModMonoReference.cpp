#include "ModMonoCase.hpp"
#include "ModMonoRawView.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::reference;
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: ModMonoReference PE model|mono corpus output");
        const bool mono=std::string(argv[2])=="mono";if(!mono&&std::string(argv[2])!="model")throw std::runtime_error("Bad mode");
        const auto input=reloaded::oracle::readFile(argv[3]);if(input.empty()||input.size()%sizeof(MonoCase))throw std::runtime_error("Bad corpus");
#ifdef MOD_MONO_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x14218ee3c,28,false}, // Same page as code: R finalized before RX.
#include "ModReferenceRegions.inc"
            {0x14060a3c0,1140,true},{0x14060a840,1048,true},{0x140609050,627,true},{0x140609eb0,1048,true},
            {0x14218efd0,542,true},{0x14218fdf0,515,true},{0x14218f7c0,812,true},{0x14218f640,175,true},
            {0x14218c2a0,380,true},{0x142190360,237,true},{0x142190280,203,true},{0x1421900a0,87,true},
            {0x14062aae0,188,true},{0x14218ed30,268,true},{0x14057c9f0,136,true},
            {0x140581f40,382,true},{0x14057ed70,136,true},{0x14057a640,75,true},
            {0x140607c00,298,true},{0x1406079b0,286,true},{0x1406065e0,41,true},{0x140607840,350,true},
            {0x1403e9640,5,true},{0x142194b30,1782,true},{0x145ce34f0,0xec0,false},{0x14624559c,4,false,true},
            {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},{0x14530bdc8,48,false},
            {0x14163ff74,101,true},{0x14164625c,278,true},{0x14530bd88,64,false},
            {0x142193f14,577,true},{0x145ce0658,8,false},{0x145ce10b0,16,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference far(argv[1]);
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(MonoCase)){
            MonoCase c;std::memcpy(&c,input.data()+at,sizeof(c));
            if(c.blocks>1024||c.state.currentModel>1||c.state.requestedModel>1||c.state.alignmentPath>1)throw std::runtime_error("Bounds");
#ifdef MOD_MONO_X86
            MonoRawView raw(c.state);float* samples=c.samples.data();
#endif
            const auto finiteInput=c.samples;
            for(unsigned block=0;block<c.blocks;++block){
                std::memcpy(c.samples.data(),finiteInput.data(),128);
                if(block==c.modeAt||block==c.modeAgainAt){
                    const float value=block==c.modeAt?c.mode:0.f;
#ifdef MOD_MONO_X86
                    using Set=void(__attribute__((ms_abi))*)(void*,float);
                    reinterpret_cast<Set>(0x140607c00)(raw.object.data(),value);
                    // The public callback sets a private zero-step parameter;
                    // deliver its actual callback before audio, as in the node
                    // scheduler. The allocating module scheduler is not run.
                    reinterpret_cast<Set>(0x1406065e0)(raw.object.data()+MonoRawView::chorus,value>=1.5f?1.f:0.f);
#else
                    requestModMode(value,c.state);
#endif
                }
                if(block==c.bypassAt||block==c.bypassAgainAt){
                    const float value=block==c.bypassAt?c.bypass:1.f-c.bypass;
#ifdef MOD_MONO_X86
                    using Set=void(__attribute__((ms_abi))*)(void*,float);reinterpret_cast<Set>(0x1406079b0)(raw.object.data(),value);
#else
                    requestModBypass(value,c.state);
#endif
                }
#ifdef MOD_MONO_X86
                using Fn=void(__attribute__((ms_abi))*)(void*,float**);
                reinterpret_cast<Fn>(mono?0x140609050ull:0x14060a3c0ull)(raw.object.data()+(mono?MonoRawView::outer:MonoRawView::model),&samples);
#else
                if(mono)processModMonoAudioBlock32(c.samples.data(),c.state);else processModModelBlock32(c.samples.data(),c.state);
#endif
            }
#ifdef MOD_MONO_X86
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c),sizeof(c));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
