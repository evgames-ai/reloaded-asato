#include "RecoveredModTremolo.hpp"
#include <array>
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::mod;
struct Packet {ModTremoloCoreState state;std::array<float,32>audio;std::uint32_t blocks;};
static std::uint32_t rng=1;
static float next(float low,float high){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return low+(high-low)*float(rng>>8)*0x1p-24f;}
int main(int argc,char**argv){
    if(argc!=4)return 1;const unsigned count=unsigned(std::stoul(argv[2]));rng=std::uint32_t(std::stoul(argv[3]));std::ofstream output(argv[1],std::ios::binary);
    for(unsigned n=0;n<count;++n){
        Packet p{};prepareModTremoloCore(48000.f,next(0.f,1.f),next(0.f,1.f),p.state);
        p.blocks=std::array<unsigned,6>{{0,1,2,8,32,128}}[n%6];
        auto&v=p.state.voice;
        v.output=next(0.f,1.f);v.level=next(0.f,1.f);v.baseline=next(0.f,1.f);v.phase=next(0.f,1.f);
        v.phaseOffset=next(-.5f,.5f);v.levelTarget=next(0.f,1.f);v.levelRise=next(.0001f,.01f);v.levelFall=next(.0001f,.01f);
        v.wave.previousPhase=next(0.f,1.f);v.wave.phaseOffset=next(-.5f,.5f);v.wave.split=next(.05f,.95f);v.wave.warp=next(-.5f,.5f);v.wave.invert=n%2;
        v.slew.mode=n%5;v.slew.target=next(0.f,1.f);v.slew.intermediate=next(0.f,1.f);v.slew.current=next(0.f,1.f);
        v.slew.attackStep=next(.001f,.1f);v.slew.releaseStep=next(.001f,.1f);v.slew.upCurve=next(.001f,.1f);v.slew.downCurve=next(.001f,.1f);
        p.state.depth.current=next(0.f,1.f);p.state.depth.remainingSamples=float(32*(1+n%16));
        p.state.level.current=next(.4f,1.f);p.state.level.target=next(.4f,1.f);p.state.level.remainingSamples=float(32*(1+n%16));
        for(unsigned i=0;i<32;++i)p.audio[i]=n%3==0?0.f:n%3==1?(i==0?1.f:0.f):next(-.4f,.4f);
        output.write(reinterpret_cast<const char*>(&p),sizeof(p));
    }
    std::cout<<"{\"packet_bytes\":"<<sizeof(Packet)<<",\"state_bytes\":"<<sizeof(ModTremoloCoreState)<<"}\n";
    return output?0:1;
}
