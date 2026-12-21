#include "ModAutomationCase.hpp"
#include "ModAutomationRawView.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::reference;
namespace {
void desired(const ModEvent&e,ModMonoState&s){switch(e.id){
    case 0:s.controls.bypass=e.value;break;case 1:s.controls.rate=e.value;break;case 4:s.controls.intensity=e.value;break;
    case 5:s.controls.mode=e.value;break;case 6:s.controls.outputDb=e.value;break;
}}
}
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: ModAutomationReference PE controls|chain corpus output");
        const bool chain=std::string(argv[2])=="chain";if(!chain&&std::string(argv[2])!="controls")throw std::runtime_error("Bad mode");
        const auto input=reloaded::oracle::readFile(argv[3]);if(input.empty()||input.size()%sizeof(AutomationCase))throw std::runtime_error("Bad corpus");
#ifdef MOD_AUTOMATION_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "ModMonoReferenceRegions.inc"
            {0x14216e9f0,1067,true},{0x14060bc70,797,true},{0x145ecc578,4,false},
            {0x140607ad0,75,true},{0x140607bb0,69,true},{0x140607d30,120,true},
            {0x140609e00,168,true},{0x140609d00,20,true},{0x1405815d0,51,true},
            {0x140606500,9,true},{0x1406065a0,9,true},
            {0x140606610,51,true},{0x140606650,51,true},{0x140606690,51,true},
            {0x141644c60,0x1a6,true},{0x141645120,0x3b,true},{0x141645190,8,true},{0x141645200,0x1a,true},
            {0x14530b4b4,48,false},{0x14530b540,64,false},{0x14530b780,8,false},{0x145311010,8,false},{0x145310c10,512,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference far(argv[1]);
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t at=0;at<input.size();at+=sizeof(AutomationCase)){
            AutomationCase c;std::memcpy(&c,input.data()+at,sizeof(c));
            if(c.blocks>1024||c.eventCount>32)throw std::runtime_error("Bounds");
            const auto finiteInput=c.samples;
#ifdef MOD_AUTOMATION_X86
            AutomationRawView raw(c.state);
            struct Buffer {float**samples;std::uint32_t channels,padding;};Buffer empty{};
            float* audio=c.samples.data();
#endif
            for(unsigned block=0;block<c.blocks;++block){
                std::memcpy(c.samples.data(),finiteInput.data(),128);
                for(unsigned i=0;i<c.eventCount;++i)if(c.events[i].block==block){
                    const auto&e=c.events[i];if(e.id!=0&&e.id!=1&&e.id!=4&&e.id!=5&&e.id!=6)throw std::runtime_error("Unsupported sync event");
                    desired(e,c.state);
#ifdef MOD_AUTOMATION_X86
                    using Set=void(__attribute__((ms_abi))*)(void*,float);
                    reinterpret_cast<Set>(0x14057a640)(raw.object.data()+AutomationRawView::publicBase+e.id*64,e.value);
#else
                    setModMonoParameter(static_cast<ModMonoParameter>(e.id),e.value,c.state);
#endif
                }
#ifdef MOD_AUTOMATION_X86
                using Process=void(__attribute__((ms_abi))*)(void*,void*);
                reinterpret_cast<Process>(0x14216e9f0)(raw.module.data(),&empty);
                if(chain)reinterpret_cast<Process>(0x140609050)(raw.object.data()+AutomationRawView::publicBase+MonoRawView::outer,&audio);
#else
                advanceModMonoParameters(c.state);if(chain)processModMonoAudioBlock32(c.samples.data(),c.state);
#endif
            }
#ifdef MOD_AUTOMATION_X86
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c),sizeof(c));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
