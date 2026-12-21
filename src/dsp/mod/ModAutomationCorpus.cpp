#include "ModAutomationCase.hpp"
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::reference;
int main(int argc,char**argv){
    if(argc!=4)return 1;std::ofstream out(argv[1],std::ios::binary);
    const unsigned count=unsigned(std::stoul(argv[2]));std::uint32_t seed=std::uint32_t(std::stoul(argv[3]));
    const auto rnd=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed>>8)*0x1p-24f;};
    static constexpr unsigned ids[]{0,1,4,5,6},lengths[]{1,2,8,32,128,256};
    static constexpr float rates[]{32000,44100,48000,88200,96000,176400,192000};
    for(unsigned n=0;n<count;++n){
        AutomationCase c{};auto&s=c.state;
        ModMonoControls controls{rnd(),rnd(),float(n%3),rnd()*48.f-24.f,float((n/3)%2)};
        prepareModMono(rates[n%7],controls,s);c.blocks=lengths[n%6];
        c.eventCount=n%4==0?32:16;
        for(unsigned i=0;i<c.eventCount;++i){
            auto&e=c.events[i];e.id=ids[i%5];e.block=i<5?0u:i<10?1u:unsigned(rnd()*32.f);
            e.value=e.id==0?float(i%2):e.id==5?float((i+n)%3):e.id==6?rnd()*48.f-24.f:rnd();
            if(n%8==0&&i>=16)e=c.events[i-16]; // duplicate writes before delivery.
        }
        for(unsigned i=0;i<32;++i)c.samples[i]=n%4==0?0.f:n%4==1?(i==0?.3f:0.f):(rnd()-.5f)*.3f;
        out.write(reinterpret_cast<const char*>(&c),sizeof(c));
    }
    std::cout<<"{\"packet_bytes\":"<<sizeof(AutomationCase)<<",\"state_bytes\":"<<sizeof(ModMonoState)<<"}\n";
}
