#include "RecoveredAutomatedAmpCombo.hpp"
#include <cstdint>
#include <cstring>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
}
int main() {
    try {
        AmpParameterRamp p;p.steps=2;p.dirty=0;
        setAmpParameterTarget(p,1.f);float value=-9.f;
        require(advanceAmpParameterBlock(p,value)&&value==.5f&&p.remaining==1,"Native first ramp block changed");
        require(advanceAmpParameterBlock(p,value)&&value==1.f&&p.remaining==0&&p.dirty==1,"Native terminal increment changed");
        require(advanceAmpParameterBlock(p,value)&&value==1.f&&p.dirty==0,"Exact-target snap after countdown was omitted");
        value=-9.f;require(!advanceAmpParameterBlock(p,value)&&value==-9.f,"Clean node emitted a callback");
        p= AmpParameterRamp{};p.steps=2;p.dirty=0;setAmpParameterTarget(p,1.f);advanceAmpParameterBlock(p,value);
        setAmpParameterTarget(p,1.f);require(p.remaining==2&&p.increment==.25f,"Duplicate event while dirty did not restart native ramp");
        const auto before=p;value=-9.f;
        require(!advanceAmpParameterBlock(p,value,false)&&std::memcmp(&p,&before,sizeof(p))==0&&value==-9.f,"Missing callback advanced native state");
        p.mode=2;require(advanceAmpParameterBlock(p,value)&&value==1.f&&p.remaining==0,"Discrete node unexpectedly ramped");
        p=AmpParameterRamp{};p.steps=0xffffffffu;p.dirty=0;setAmpParameterTarget(p,1.f);advanceAmpParameterBlock(p,value);
        require(value==0x1p-32f&&p.remaining==0xfffffffeu,"Native unsigned counter/float conversion changed");

        AutomatedAmpComboState state;
        prepareAutomatedAmpCombo(48000.f,D30Controls{},StarControls{},LeadControls{},{{0.f,0.f,0.f}},0,0,state);
        require(state.parameters[3].steps==256&&state.crunchMaster.steps==96&&state.leadMaster.steps==96,"Native Master timing exceptions changed");
        require(state.leadControls.master==.3f&&state.leadControls.bright==1.f,"Native public Vishnu defaults changed");
        const auto inactiveHidden=state.processor.crunch.neural.recurrent.hidden;
        const auto previousFeatures=state.processor.crunch.neural.features;
        setAutomatedAmpParameter(AmpParameterId::cleanMaster,1.f,state);
        setAutomatedAmpParameter(AmpParameterId::crunchMaster,1.f,state);
        setAutomatedAmpParameter(AmpParameterId::leadMaster,1.f,state);
        float samples[32]{};processAutomatedAmpComboBlock32(samples,state);
        require(state.cleanControls.master==.5f+.5f/256.f,"Public cleanMaster did not advance by one processing block");
        require(state.crunchControls.master==.3f+(1.f-.3f)/96.f&&state.leadControls.master==state.crunchControls.master,
            "Internal96-block Master targets were applied immediately or in the wrong order");
        require(state.processor.crunch.neural.recurrent.hidden==inactiveHidden&&state.processor.crunch.neural.features!=previousFeatures,
            "Inactive controller targets did not update independently of recurrent audio state");
        for(unsigned i=1;i<96;++i)processAutomatedAmpComboBlock32(samples,state);
        require(state.crunchMaster.remaining==0&&state.crunchMaster.dirty==1,"Master countdown boundary changed");
        processAutomatedAmpComboBlock32(samples,state);
        require(state.crunchControls.master==1.f&&state.leadControls.master==1.f&&state.crunchMaster.dirty==0,"Master final exact snap changed");
        for(unsigned i=97;i<257;++i)processAutomatedAmpComboBlock32(samples,state);
        require(state.cleanControls.master==1.f&&state.parameters[3].dirty==0,"Public256-block Master snap changed");
        setAutomatedAmpParameter(AmpParameterId::cleanOutput,-6.f,state);
        setAutomatedAmpParameter(AmpParameterId::crunchOutput,-6.f,state);
        setAutomatedAmpParameter(AmpParameterId::leadOutput,-6.f,state);
        processAutomatedAmpComboBlock32(samples,state);
        require(state.processor.clean.outputGain.target==state.processor.crunch.outputGain.target&&
            state.processor.clean.outputGain.target==state.processor.lead.outputGain[0].target,
            "Native dB outputs did not reach all model gain targets");
        setAutomatedAmpParameter(AmpParameterId::ampSelect,2.f,state);
        processAutomatedAmpComboBlock32(samples,state);
        require(state.processor.currentModel==0&&state.processor.requestedModel==2,"Selection event bypassed its native fade-out");
        const auto remaining=state.processor.modelFade[0].remainingSamples;
        processAutomatedAmpComboBlock32(samples,state);
        require(state.processor.currentModel==0&&state.processor.modelFade[0].remainingSamples==remaining-32.f,
            "Unchanged selection was redelivered and interrupted its own fade");
        for(unsigned block=0;block<128;++block) {
            if(block%32==0)setAutomatedAmpParameter(AmpParameterId::leadGain,float(block)/128.f,state);
            for(unsigned i=0;i<32;++i)samples[i]=.01f*std::sin(float(block*32+i)*.02f);
            processAutomatedAmpComboBlock32(samples,state);
            for(float sample:samples)require(std::isfinite(sample),"Automated amp chain became nonfinite");
        }
        std::cout<<checks<<" amp automation checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
