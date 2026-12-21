#include "CompAutomationCase.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <iostream>
#ifdef COMP_AUTOMATION_X86
#include "CompControlRawView.hpp"
#endif
using namespace reloaded::dsp::compressor;
using namespace reloaded::oracle::comp_reference;
int main(int argc,char**argv){
    try{
        if(argc!=5)throw std::runtime_error("Usage: CompAutomationReference PE controls|chain corpus output");
        const bool chain=std::string(argv[2])=="chain";
        if(!chain&&std::string(argv[2])!="controls")throw std::runtime_error("Invalid mode");
        const auto corpus=reloaded::oracle::readFile(argv[3]);
        if(corpus.empty()||corpus.size()%sizeof(AutomationCase))throw std::runtime_error("Invalid corpus");
#ifdef COMP_AUTOMATION_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "CompMonoReferenceRegions.inc"
#include "CompControlReferenceRegions.inc"
            {0x1405f7cb0,252,true},{0x1405f8130,252,true},{0x14163ff74,101,true},{0x14164625c,278,true},
            {0x14530bd88,64,false},{0x145ce0658,8,false},{0x145cdff38,8,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
#endif
        std::ofstream output(argv[4],std::ios::binary);
        for(std::size_t offset=0;offset<corpus.size();offset+=sizeof(AutomationCase)){
            AutomationCase c;std::memcpy(&c,corpus.data()+offset,sizeof(c));
            if(c.blocks>1024||c.eventCount>16)throw std::runtime_error("Invalid automation bounds");
#ifdef COMP_AUTOMATION_X86
            ControlRawView raw(c.state);
#endif
            for(unsigned block=0;block<c.blocks;++block){
                for(unsigned i=0;i<c.eventCount;++i){const auto&e=c.events[i];if(e.block==block){
                    if(e.id>=5||!std::isfinite(e.value)||e.value<0.f||e.value>1.f)throw std::runtime_error("Invalid event");
#ifdef COMP_AUTOMATION_X86
                    raw.event(e.id,e.value);
#else
                    setCompMonoParameter(static_cast<CompMonoParameter>(e.id),e.value,c.state);
#endif
                }}
#ifdef COMP_AUTOMATION_X86
                raw.tick();if(chain)raw.process(c.samples.data());
#else
                advanceCompMonoParameters(c.state);if(chain)processCompMonoAudioBlock32(c.samples.data(),c.state);
#endif
            }
#ifdef COMP_AUTOMATION_X86
            raw.read(c.state);
#endif
            output.write(reinterpret_cast<const char*>(&c),sizeof(c));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
