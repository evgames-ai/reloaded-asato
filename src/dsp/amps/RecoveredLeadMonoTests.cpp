#include "RecoveredLeadMono.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
}
int main() {
    try {
        // Raw597380 plus the enclosing two gain32 calls. These are independent
        // original outputs; full corpus/state/hash are in lead-mono-reference/golden.
#include "LeadMonoGolden.inc"
        LeadMonoState state;
        for(unsigned path=0;path<2;++path) {
            prepareLeadMono(48000.f,LeadControls{},0.f,path,state);
            float impulse[32]{1.f};processLeadMonoBlock32(impulse,state);
            for(unsigned i=0;i<32;++i)require(bits(impulse[i])==golden[path][i],"Original complete mono golden changed");
        }
        prepareLeadMono(8000.f,LeadControls{},0.f,0,state);
        const auto frozenFront=state.alternateFront,frozenBack=state.alternateBack;
        requestLeadMonoPath(1,state);
        require(state.currentPath==0&&state.pathTransition==1,"Path request switched before fade-out");
        require(state.pathFade[0].remainingSamples==416.f,"50ms transition rounding changed");
        float samples[32]{};
        for(unsigned block=0;block<12;++block)processLeadMonoBlock32(samples,state);
        require(state.currentPath==0,"Path switched before its final fading block");
        require(std::memcmp(&state.alternateFront,&frozenFront,sizeof(frozenFront))==0&&
            std::memcmp(&state.alternateBack,&frozenBack,sizeof(frozenBack))==0,"Inactive trained branch advanced");
        processLeadMonoBlock32(samples,state);
        require(state.currentPath==1&&state.pathTransition==0&&state.pathFade[1].target==1.f,"Completed path fade did not activate new branch");
        require(state.pathFade[1].current==0.f&&state.pathFade[1].remainingSamples==416.f,"New branch fade-in started too early");
        processLeadMonoBlock32(samples,state);
        require(state.pathFade[1].current>0.f,"New branch fade-in did not advance");
        prepareLeadMono(48000.f,LeadControls{},0.f,0,state);
        requestLeadMonoPath(1,state);requestLeadMonoPath(0,state);
        require(state.currentPath==1&&state.requestedPath==0&&state.pathTransition==1,"Interrupted request semantics changed");
        const auto original=state.front.features;
        auto controls=state.controls;controls.bright=1.f-controls.bright;setLeadMonoControls(controls,state);
        state.currentPath=0;processLeadMonoBlock32(samples,state);
        require(state.front.features!=original,"Public Bright control did not select its learned embedding");
        setLeadMonoOutputDecibels(-20.f,state);
        require(state.outputGain[0].target==state.outputGain[1].target&&state.outputGain[0].target<1.f,"Level control did not reach both branches");
        for(unsigned block=0;block<128;++block) {
            if(block%16==0)requestLeadMonoPath((block/16)&1,state);
            for(unsigned i=0;i<32;++i)samples[i]=.02f*std::sin(float(block*32+i)*.03f);
            processLeadMonoBlock32(samples,state);
            for(float sample:samples)require(std::isfinite(sample),"Trained mono signal became nonfinite");
        }
        std::cout<<checks<<" lead mono checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
