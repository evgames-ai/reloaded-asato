#include "CompMonoCase.hpp"
#include <fstream>
#include <iostream>
#include <cmath>
using namespace reloaded::dsp;
using namespace reloaded::dsp::compressor;
using namespace reloaded::oracle::comp_reference;
static std::uint32_t randomWord=0xc05f9620;
static float random(float low,float high){randomWord^=randomWord<<13;randomWord^=randomWord>>17;randomWord^=randomWord<<5;return low+(high-low)*float(randomWord>>8)*0x1p-24f;}
int main(int argc,char**argv){
    if(argc!=4)return 1;
    const unsigned count=unsigned(std::stoul(argv[2]));randomWord=std::uint32_t(std::stoul(argv[3]));
    std::ofstream output(argv[1],std::ios::binary);
    for(unsigned n=0;n<count;++n){
        Case c{};const float rate=std::array<float,7>{{32000.f,44100.f,48000.f,88200.f,96000.f,176400.f,192000.f}}[n%7];
        CompMonoControls controls{random(0.f,1.f),random(0.f,1.f),random(0.f,1.f),random(0.f,1.f),float(n%2)};
        if(n<8)controls={float(n&1),float((n>>1)&1),float((n>>2)&1),.5f,0.f};
        prepareCompMono(rate,controls,c.state);
        c.blocks=std::array<unsigned,8>{{0,1,2,4,16,64,128,257}}[n%8];
        if(n%3){
            c.requestAt=c.blocks/3;c.requestedBypass=float((n+1)%2);
            if(n%3==2)c.requestAgainAt=c.requestAt+2;
        }
        if(n%5){c.eqRequestAt=c.blocks/4;c.eqRequestedBypass=n%2;}
        c.state.alignment.delaySamples=n%128;c.state.alignment.writeIndex=(n*23)%128;c.state.alignmentPath=n%2;
        c.state.blendAlignment.delaySamples=(n*7)%128;c.state.blendAlignment.writeIndex=(n*31)%128;
        c.state.wet.eqAlignment.delaySamples=(n*11)%128;c.state.wet.eqAlignment.writeIndex=(n*47)%128;
        if(n>=8){
            auto& w=c.state.wet;
            for(auto* ring:{&c.state.alignment,&c.state.blendAlignment,&w.eqAlignment})for(auto& x:ring->samples)x=random(-.1f,.1f);
            for(auto& x:w.neural.recurrent.hidden)x=random(-.2f,.2f);
            for(auto& x:w.neural.recurrent.scratch)x=random(-.1f,.1f);
            for(auto& x:w.neural.condition.currentScale)x=random(-.2f,.2f);
            for(auto& x:w.neural.condition.currentOffset)x=random(-.2f,.2f);
            for(auto* filter:{&w.highpass,&w.upperShelf,&w.lowerShelf,&w.lowpass}){filter->z1=random(-.01f,.01f);filter->z2=random(-.01f,.01f);}
            w.highpassScale=random(.8f,1.2f);w.highpassAfterScale=random(.8f,1.2f);
            w.upperScale=random(.8f,1.2f);w.lowerScale=random(.8f,1.2f);w.lowpassScale=random(.8f,1.2f);w.lowpassAfterScale=random(.8f,1.2f);
            w.fixedLevel=random(.1f,2.2f);c.state.wetInputLevel=random(.5f,1.2f);
            w.tone.previousInput=random(-.1f,.1f);w.tone.previousOutput=random(-.1f,.1f);
            if(n%4==0){w.tone.mode=1;w.tone.dirty=1;}
            for(auto* gain:{&c.state.bypassMagnitude,&c.state.bypassPolarity,&c.state.blendDry,&c.state.blendWet,&w.upperLevel,&w.lowerLevel}){
                gain->current=random(.1f,1.f);gain->target=random(.1f,1.f);gain->remainingSamples=float(32*(1+n%16));
            }
            if(n%11==0){requestCompMonoBypass(1.f-controls.bypass,c.state);requestCompEqBypass(true,w);}
        }
        for(unsigned i=0;i<32;++i)c.samples[i]=n%4==0?0.f:n%4==1?(i==0?1.f:0.f):n%4==2?(i%2?-.02f:.02f):random(-.25f,.25f);
        output.write(reinterpret_cast<const char*>(&c),sizeof(c));
    }
    std::cout<<"{\"case_bytes\":"<<sizeof(Case)<<",\"state_bytes\":"<<sizeof(CompMonoState)<<",\"cases\":"<<count<<"}\n";
    return output?0:1;
}
