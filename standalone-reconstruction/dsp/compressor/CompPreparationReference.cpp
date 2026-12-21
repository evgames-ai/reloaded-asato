#include "CompAutomationCase.hpp"
#include "CompMonoRawView.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <iostream>
using namespace reloaded::dsp;
using namespace reloaded::dsp::compressor;
using namespace reloaded::oracle::comp_reference;
int main(int argc,char**argv){
    try{
        if(argc!=4)throw std::runtime_error("Usage: CompPreparationReference PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(AutomationCase))throw std::runtime_error("Invalid corpus");
#ifdef COMP_PREPARATION_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "CompMonoReferenceRegions.inc"
#include "CompControlReferenceRegions.inc"
            {0x1405f8480,581,true},{0x14218af70,252,true},{0x14057a600,53,true},
            {0x1405f9780,567,true},{0x140587330,192,true},{0x1405857e0,460,true},
            {0x1404b7c40,5,true},{0x142195a70,1651,true},{0x145ce1360,16,false},
            {0x141620e00,400,true},{0x146243c84,1,false,true},
            {0x145eca8b0,8,false},
            {0x145cdff38,8,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for(std::size_t at=0;at<corpus.size()*5;at+=sizeof(AutomationCase)){
            AutomationCase c;std::memcpy(&c,corpus.data()+at%corpus.size(),sizeof(c));
            const auto variant=at/corpus.size();
            if(variant==1)c.state.controls.volume=0.f;
            if(variant==2)c.state.controls.volume=1.f;
            if(variant==3)c.state.controls.volume=.5f/.99f;
            if(variant==4)c.state.controls.eq=(at/sizeof(AutomationCase))%2?0.f:1.f;
            const float rate=c.state.fadeTiming.sampleRate;
            prepareCompMono(rate,c.state.controls,c.state);
#ifdef COMP_PREPARATION_X86
            RawView raw(c.state);const unsigned wet=RawView::wet;
            using Construct=void(__attribute__((ms_abi))*)(void*);
            reinterpret_cast<Construct>(0x1405f8480)(raw.object.data()+wet);
            for(unsigned i=0;i<2;++i){const unsigned group=wet+(i?0x440:0x5e8);
                raw.put(group+0x128,0.f);raw.put(group+0x140,rate);raw.put(group+0x144,1000.f);raw.put(group+0x148,.7f);
                raw.put(group+0x14c,amps::pow10ForAudio((i?c.state.lowerGainDb:c.state.upperGainDb)*.05f));raw.put(group+0x150,i?6u:8u);
            }
            raw.put(wet+0x1cc,5500.f);raw.put(wet+0x1d0,.5f);raw.put(wet+0x1d4,1.f);raw.put(wet+0x1d8,0u);
            using Prepare=void(__attribute__((ms_abi))*)(void*,float);
            reinterpret_cast<Prepare>(0x1405f9780)(raw.object.data()+wet,rate);
            reinterpret_cast<Prepare>(0x1405f8d30)(raw.object.data()+wet+0x48,c.state.toneParameter.current);
            // The highpass is prepared by the caller5fb8b0, before wet9780.
            raw.put(wet+0x7d0,rate);
            using Design=void(__attribute__((ms_abi))*)(void*,std::uint32_t,float,float,float,float);
            reinterpret_cast<Design>(0x1405857e0)(raw.object.data()+wet+0x7d0,2u,20.f,.5f,1.f,1.f);
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c.state.wet),sizeof(c.state.wet));
        }
        if(!output)throw std::runtime_error("Output failed");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
