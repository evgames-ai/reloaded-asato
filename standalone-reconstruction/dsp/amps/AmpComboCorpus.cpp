#include "RecoveredAmpCombo.hpp"
#include <fstream>
#include <random>
#include <iostream>
using namespace reloaded::dsp::amps;
struct Case {AmpComboState state;std::array<float,32> samples;std::uint32_t blocks,requestAt;float selector;};
int main(int argc,char** argv) {
    if(argc!=4)return 2;
    std::ofstream output(argv[1],std::ios::binary);
    if(std::string(argv[2])=="golden") {
        for(unsigned model=0;model<3;++model)for(unsigned path=0;path<2;++path) {
            Case item{};prepareAmpCombo(48000.f,D30Controls{},StarControls{},LeadControls{},{{0.f,0.f,0.f}},model,path,item.state);
            item.samples[0]=1.f;item.blocks=1;item.requestAt=0xffffffffu;
            output.write(reinterpret_cast<const char*>(&item),sizeof(item));
        }
        return output?0:1;
    }
    std::mt19937 rng(static_cast<unsigned>(std::stoul(argv[2])));
    std::uniform_real_distribution<float> norm(0.f,1.f),audio(-.05f,.05f);
    const float rates[]{8000.f,16000.f,44100.f,48000.f,88200.f,96000.f,192000.f};
    const unsigned blocks[]{0,1,4,16,80,160};
    for(unsigned i=0;i<std::stoul(argv[3]);++i) {
        Case item{};
        const D30Controls clean{norm(rng),norm(rng),norm(rng),norm(rng)};
        const StarControls crunch{norm(rng),norm(rng),norm(rng),norm(rng),norm(rng),norm(rng),float(i%3)};
        const LeadControls lead{norm(rng),norm(rng),float((i>>1)&1),float((i>>2)&1),norm(rng),norm(rng),norm(rng),norm(rng),norm(rng),.25f,1.f};
        prepareAmpCombo(rates[i%7],clean,crunch,lead,{{-60.f+72.f*norm(rng),-60.f+72.f*norm(rng),-60.f+72.f*norm(rng)}},i%3,(i>>3)&1,item.state);
        for(unsigned j=0;j<3;++j) {
            item.state.alignment[j].delaySamples=(i*7+j*17)%128;
            item.state.alignment[j].writeIndex=(i*13+j*31)%128;
            for(float& value:item.state.alignment[j].samples)value=audio(rng);
        }
        if(i%3==0) {
            for(unsigned b=0;b<4;++b) {
                for(float& value:item.samples)value=audio(rng);
                processAmpComboBlock32(item.samples.data(),item.state);
            }
        }
        if(i%5==0)requestAmpComboModel(float((i+1)%3),item.state);
        if(i%7==0)requestLeadMonoPath(1-item.state.lead.currentPath,item.state.lead);
        item.blocks=blocks[i%6];item.requestAt=i%2==0?0:3;
        item.selector=i%4==0?-1.f:i%4==1?4.f:float((i>>2)%3)+.9f;
        if(i%4==0)item.samples.fill(0.f);
        else if(i%4==1){item.samples.fill(0.f);item.samples[0]=.125f;}
        else for(float& value:item.samples)value=audio(rng);
        output.write(reinterpret_cast<const char*>(&item),sizeof(item));
    }
    std::cout<<"{\"case_bytes\":"<<sizeof(Case)<<",\"state_bytes\":"<<sizeof(AmpComboState)<<"}\n";
    return output?0:1;
}
