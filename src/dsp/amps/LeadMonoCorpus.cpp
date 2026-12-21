#include "RecoveredLeadMono.hpp"
#include <fstream>
#include <random>
#include <cstring>
#include <iostream>
using namespace reloaded::dsp::amps;
struct Case {LeadMonoState state;std::array<float,32> samples;std::uint32_t blocks,requestAt,requestPath;};
int main(int argc,char** argv) {
    if(argc!=4)return 2;
    if(std::string(argv[2])=="golden") {
        std::ofstream output(argv[1],std::ios::binary);
        for(unsigned path=0;path<2;++path) {
            Case item{};prepareLeadMono(48000.f,LeadControls{},0.f,path,item.state);
            item.samples[0]=1.f;item.blocks=1;item.requestAt=0xffffffffu;
            output.write(reinterpret_cast<const char*>(&item),sizeof(item));
        }
        return output?0:1;
    }
    std::mt19937 rng(static_cast<unsigned>(std::stoul(argv[2])));
    std::uniform_real_distribution<float> normalized(0.f,1.f),audio(-.1f,.1f),hidden(-.15f,.15f);
    std::ofstream output(argv[1],std::ios::binary);
    const unsigned rates[]{8000,16000,44100,48000,88200,96000,192000};
    const unsigned counts[]{0,1,4,16,80,160};
    for(unsigned i=0;i<std::stoul(argv[3]);++i) {
        Case item{};LeadControls c;
        const std::array<float*,11> fields{{&c.master,&c.presence,&c.bright,&c.shift,&c.gain,
            &c.bass,&c.middle,&c.treble,&c.volume,&c.internalContinuous,&c.internalBoolean}};
        for(float* field:fields)*field=normalized(rng);
        c.bright=float((i>>1)&1);c.shift=float((i>>2)&1);c.internalBoolean=float((i>>3)&1);
        if(i<32) {c.master=float(i&1);c.volume=float((i>>4)&1);c.gain=(i%3)*.5f;}
        const float sampleRate=float(rates[i%7]);
        prepareLeadMono(sampleRate,c,-60.f+72.f*normalized(rng),i&1,item.state);
        if(i%3==0) {
            for(float& value:item.state.front.recurrent.hidden)value=hidden(rng);
            for(float& value:item.state.back.recurrent.hidden)value=hidden(rng);
            for(float& value:item.state.alternateFront.recurrent.hidden)value=hidden(rng);
            for(float& value:item.state.alternateBack.recurrent.hidden)value=hidden(rng);
            for(unsigned block=0;block<4;++block) {
                for(float& value:item.samples)value=audio(rng);
                processLeadMonoBlock32(item.samples.data(),item.state);
            }
        }
        if(i%5==0) {
            c.volume=normalized(rng);c.master=normalized(rng);c.shift=1.f-c.shift;
            setLeadMonoControls(c,item.state);
            setLeadMonoOutputDecibels(-60.f+72.f*normalized(rng),item.state);
        }
        item.state.alignment.delaySamples=i%128;item.state.alignmentPath=(i>>4)&1;
        if(i%7==0)requestLeadMonoPath(1-item.state.currentPath,item.state);
        item.blocks=counts[i%6];item.requestAt=i%2==0?0:3;item.requestPath=(i>>3)&1;
        if(i%4==0)item.samples.fill(0.f);
        else if(i%4==1){item.samples.fill(0.f);item.samples[0]=.125f;}
        else for(float& value:item.samples)value=audio(rng);
        output.write(reinterpret_cast<const char*>(&item),sizeof(item));
    }
    std::cout<<"{\"case_bytes\":"<<sizeof(Case)<<",\"state_bytes\":"<<sizeof(LeadMonoState)<<"}\n";
    return output?0:1;
}
