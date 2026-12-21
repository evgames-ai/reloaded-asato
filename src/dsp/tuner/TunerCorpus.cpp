#include "TunerCase.hpp"
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace reloaded::dsp::tuner;
namespace {
std::uint32_t rng=1;
std::uint32_t next(){rng=rng*1664525u+1013904223u;return rng;}
float uniform(){return float(next()>>8)*(1.f/16777216.f);}
template<class T>void put(std::ofstream& out,const T& x){out.write(reinterpret_cast<const char*>(&x),sizeof x);}
}
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: TunerCorpus mode holdout output");
    const std::string mode=argv[1];const bool holdout=std::string(argv[2])=="1";
    rng=holdout?0x93ae7211:0x72651aa0;
    const std::uint32_t records=holdout?128:32;
    std::ofstream out(argv[3],std::ios::binary);put(out,tunerCorpusMagic);put(out,records);
    std::uint64_t samples=0,blocks=0;
    constexpr float pitches[]{22.f,27.5f,41.203445f,55.f,73.41619f,82.40689f,110.f,146.83238f,220.f,329.62756f,440.f,659.2551f,880.f,1318.5103f,1760.f,2490.f};
    constexpr float rates[]{6000.f,8000.f,11025.f,12000.f};
    constexpr unsigned counts[]{0,1,2,3,7,8,15,16,31,32};
    constexpr float levels[]{0.f,1.e-8f,.001f,.03f,.25f,1.f,4.f,16.f};
    for(std::uint32_t record=0;record<records;++record){
        TunerCaseHeader packet{};
        const float pitch=pitches[record%16];
        const float level=holdout?levels[(record/16)%8]:1.f;
        const float reference=420.f+float(next()%41);
        const float rate=mode=="processor"?48000.f:rates[record%4];
        TunerControls controls{1.f,0.f,reference};prepareTuner(48000.f,controls,packet.state);
        prepareTunerDetector(rate,reference,packet.state.detector);
        if(mode=="processor")prepareTuner(48000.f,controls,packet.state);
        auto& core=packet.state.detector.core;
        if(mode=="note"){
            core.resetNote=record%2;core.newLongPeriod=(record>>1)%2;core.age=record%6;
            core.medianCount=record%3;core.semitones=-36.f+uniform()*72.f;
            core.previousSemitones=core.semitones+uniform();core.olderSemitones=core.semitones-uniform();
            core.recentFrequency=pitch;core.olderFrequency=pitch*.999f;core.previousFraction=uniform()*.5f;
        }
        if(mode=="interpolate"){
            for(auto& value:packet.state.detector.difference)value=uniform()*20.f;
            if(record%4==0)packet.state.detector.difference.fill(0.f);
            core.interpolate=record%3!=0;
        }
        if(mode=="detector"&&record%3){
            core.filled=record%3==1?624:600;
            for(unsigned i=0;i<core.filled;++i){
                const float value=(float(std::sin(double(i)*6.283185307179586*double(pitch)/rate))*.2f)*level;
                packet.state.detector.window[i]=value;core.energy=value*value+core.energy;
            }
        }
        packet.blocks=mode=="interpolate"||mode=="note"?512:1024;
        if(holdout)packet.blocks+=next()%257;
        put(out,packet);
        std::uint64_t position=core.filled;
        for(unsigned block=0;block<packet.blocks;++block){
            TunerBlock frame{};frame.controls=controls;
            if(mode=="processor"){
                frame.controls.mute=(block/128)%2;frame.controls.enabled=(block/192)%4!=2;
                frame.controls.referenceFrequency=420.f+float((record+block/64)%41);
            }
            frame.count=mode=="processor"?32:counts[(record+block)%10];
            if(mode=="interpolate")frame.count=1+(record*17+block)%559;
            const bool silent=mode!="note"&&((block/80)%5==3);
            const float currentPitch=pitch*(((block/120)%3==1)?1.5f:1.f);
            for(unsigned i=0;i<32;++i){
                const double phase=double(position+i)*6.283185307179586*double(currentPitch)/double(rate);
                const double fundamental=std::sin(phase),harmonic=std::sin(phase*2.);
                float value=float(fundamental*.2+harmonic*double(record%4)*.02);
                value+=(uniform()-.5f)*float(record%5)*.0002f;
                value=value*level;
                if(silent)value=0.f;
                frame.audio[i]=value;
            }
            if(mode=="note")frame.audio[0]=block%37==0?-100.f:currentPitch*(1.f+(uniform()-.5f)*.006f);
            position+=mode=="processor"?32:frame.count;put(out,frame);
            samples+=mode=="processor"?32:(mode=="detector"?frame.count:1);++blocks;
        }
    }
    if(!out)throw std::runtime_error("Corpus write failed");
    std::cout<<"{\"records\":"<<records<<",\"blocks\":"<<blocks<<",\"samples\":"<<samples<<",\"state_bytes\":"<<sizeof(TunerState)<<",\"case_header_bytes\":"<<sizeof(TunerCaseHeader)<<",\"frame_bytes\":"<<sizeof(TunerBlock)<<"}\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
