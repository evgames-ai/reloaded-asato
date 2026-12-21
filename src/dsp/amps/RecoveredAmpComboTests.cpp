#include "RecoveredAmpCombo.hpp"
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
#include "AmpComboGolden.inc"
}
int main() {
    try {
        AmpComboState state;
        for(unsigned model=0;model<3;++model)for(unsigned path=0;path<2;++path) {
            prepareAmpCombo(48000.f,D30Controls{},StarControls{},LeadControls{},{{0.f,0.f,0.f}},model,path,state);
            float impulse[32]{1.f};processAmpComboBlock32(impulse,state);
            for(unsigned i=0;i<32;++i)require(bits(impulse[i])==comboGolden[model*2+path][i],"Original three-amp mixer golden changed");
        }
        prepareAmpCombo(8000.f,D30Controls{},StarControls{},LeadControls{},{{0.f,0.f,0.f}},0,0,state);
        requestAmpComboModel(.99f,state);
        require(state.requestedModel==0&&!state.modelTransition,"Selector used round instead of floor");
        requestAmpComboModel(1.99f,state);
        require(state.requestedModel==1&&state.currentModel==0&&state.modelTransition,"Selector request switched before fade-out");
        const auto frozenCrunch=state.crunch.neural;
        const auto frozenLeadFront=state.lead.front;
        float samples[32]{};
        for(unsigned block=0;block<12;++block)processAmpComboBlock32(samples,state);
        require(state.currentModel==0,"Model switched before final fade block");
        require(std::memcmp(&state.crunch.neural,&frozenCrunch,sizeof(frozenCrunch))==0&&
            std::memcmp(&state.lead.front,&frozenLeadFront,sizeof(frozenLeadFront))==0,"Inactive model neural state advanced");
        processAmpComboBlock32(samples,state);
        require(state.currentModel==1&&state.modelFade[1].current==0.f&&state.modelFade[1].target==1.f,"Model transition did not start fade-in at block boundary");
        for(const auto& ring:state.alignment)require(ring.writeIndex==32,"Inactive alignment ring did not advance");
        processAmpComboBlock32(samples,state);
        require(state.modelFade[1].current>0.f,"Selected model did not fade in");
        requestAmpComboModel(99.f,state);require(state.requestedModel==2,"Selector upper clamp changed");
        requestAmpComboModel(-1.f,state);
        require(state.currentModel==2&&state.requestedModel==0&&state.modelTransition,"Interrupted selector request semantics changed");
        for(unsigned block=0;block<192;++block) {
            if(block%16==0)requestAmpComboModel(float((block/16)%3),state);
            for(unsigned i=0;i<32;++i)samples[i]=.03f*std::sin(float(block*32+i)*.01f);
            processAmpComboBlock32(samples,state);
            for(float sample:samples)require(std::isfinite(sample),"Three-amp mixer became nonfinite");
        }
        std::cout<<checks<<" amp combo checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
