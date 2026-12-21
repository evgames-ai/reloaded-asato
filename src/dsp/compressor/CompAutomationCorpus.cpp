#include "CompAutomationCase.hpp"
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::compressor;
using namespace reloaded::oracle::comp_reference;
static std::uint32_t rng=1;
static float nextControl(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return float(rng>>8)*0x1p-24f;}
int main(int argc,char**argv){
    if(argc!=4)return 1;const unsigned count=unsigned(std::stoul(argv[2]));rng=std::uint32_t(std::stoul(argv[3]));
    std::ofstream output(argv[1],std::ios::binary);
    for(unsigned n=0;n<count;++n){
        AutomationCase c{};CompMonoControls controls{nextControl(),nextControl(),nextControl(),nextControl(),float(n%2)};
        if(n<7)controls=CompMonoControls{};
        const float rate=std::array<float,7>{{32000.f,44100.f,48000.f,88200.f,96000.f,176400.f,192000.f}}[n%7];
        prepareCompMono(rate,controls,c.state);
        c.blocks=std::array<unsigned,9>{{0,1,2,48,49,72,73,128,257}}[n%9];
        c.eventCount=16;
        for(unsigned i=0;i<16;++i){
            auto&e=c.events[i];e.block=i<5?0u:i<10?1u:i<14?47u:72u;
            e.id=i%5;e.value=e.id==4?float((n+i)%2):i%3==0?0.f:i%3==1?1.f:nextControl();
        }
        if(n%3==0){c.events[5]=c.events[0];c.events[5].block=1;}
        if(n%3==1){c.events[6]=c.events[1];c.events[6].block=48;}
        if(n%7==0){c.state.parameters[0].steps=32;c.state.parameters[0].dirty=1;c.state.parameters[0].remaining=32;}
        for(unsigned i=0;i<32;++i)c.samples[i]=n%4==0?0.f:n%4==1?(i?0.f:1.f):n%4==2?(i%2?-.02f:.02f):(nextControl()-.5f)*.3f;
        output.write(reinterpret_cast<const char*>(&c),sizeof(c));
    }
    std::cout<<"{\"case_bytes\":"<<sizeof(AutomationCase)<<",\"state_bytes\":"<<sizeof(CompMonoState)<<",\"cases\":"<<count<<"}\n";
    return output?0:1;
}
