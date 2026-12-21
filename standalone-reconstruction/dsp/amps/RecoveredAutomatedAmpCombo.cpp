#include "RecoveredAutomatedAmpCombo.hpp"

namespace reloaded::dsp::amps {
namespace {
void deliver(unsigned id,float v,AutomatedAmpComboState& s) noexcept {
    switch(id) {
        case 0:s.cleanControls.volume=v;break;
        case 1:s.cleanControls.bass=v;break;
        case 2:s.cleanControls.cut=v;break;
        case 3:s.cleanControls.master=v;break;
        case 4:s.outputDecibels[0]=v;setD30MonoOutputDecibels(v,s.processor.clean);break;
        case 5:s.crunchControls.gain=v;break;
        case 6:setAmpParameterTarget(s.crunchMaster,v);break;
        case 7:s.crunchControls.treble=v;break;
        case 8:s.crunchControls.middle=v;break;
        case 9:s.crunchControls.bass=v;break;
        case 10:s.crunchControls.presence=v;break;
        case 11:s.crunchControls.mode=v;break;
        case 12:s.outputDecibels[1]=v;setStarMonoOutputDecibels(v,s.processor.crunch);break;
        case 13:setAmpParameterTarget(s.leadMaster,v);break;
        case 14:s.leadControls.presence=v;break;
        case 15:s.leadControls.bright=v;break;
        case 16:s.leadControls.shift=v;break;
        case 17:s.leadControls.gain=v;break;
        case 18:s.leadControls.bass=v;break;
        case 19:s.leadControls.middle=v;break;
        case 20:s.leadControls.treble=v;break;
        case 21:s.leadControls.volume=v;break;
        case 22:s.outputDecibels[2]=v;setLeadMonoOutputDecibels(v,s.processor.lead);break;
        case 23:requestAmpComboModel(v,s.processor);break;
    }
}
}
void prepareAutomatedAmpCombo(float sampleRate,const D30Controls& clean,const StarControls& crunch,
    const LeadControls& lead,const std::array<float,3>& outputs,unsigned model,unsigned leadPath,
    AutomatedAmpComboState& s) noexcept {
    s=AutomatedAmpComboState{};
    prepareAmpCombo(sampleRate,clean,crunch,lead,outputs,model,leadPath,s.processor);
    s.cleanControls=clean;s.crunchControls=crunch;s.leadControls=lead;s.outputDecibels=outputs;
    const std::array<float,24> values{{clean.volume,clean.bass,clean.cut,clean.master,outputs[0],
        crunch.gain,crunch.master,crunch.treble,crunch.middle,crunch.bass,crunch.presence,crunch.mode,outputs[1],
        lead.master,lead.presence,lead.bright,lead.shift,lead.gain,lead.bass,lead.middle,lead.treble,lead.volume,outputs[2],float(model<3?model:2)}};
    for(unsigned i=0;i<24;++i) {
        auto& p=s.parameters[i];p.target=p.current=values[i];p.dirty=0;
        p.mode=i==11||i==23?1u:i==15||i==16?2u:0u;
    }
    s.parameters[3].steps=256;
    s.crunchMaster.target=s.crunchMaster.current=crunch.master;s.crunchMaster.steps=96;s.crunchMaster.dirty=0;
    s.leadMaster.target=s.leadMaster.current=lead.master;s.leadMaster.steps=96;s.leadMaster.dirty=0;
}
void setAutomatedAmpParameter(AmpParameterId id,float value,AutomatedAmpComboState& s) noexcept {
    const auto index=static_cast<unsigned>(id);
    if(index<24)setAmpParameterTarget(s.parameters[index],value);
}
void processAutomatedAmpComboBlock32(float* samples,AutomatedAmpComboState& s) noexcept {
    for(unsigned id=0;id<24;++id) {
        float value;
        if(advanceAmpParameterBlock(s.parameters[id],value))deliver(id,value,s);
    }
    float value;
    if(advanceAmpParameterBlock(s.crunchMaster,value))s.crunchControls.master=value;
    if(advanceAmpParameterBlock(s.leadMaster,value))s.leadControls.master=value;
    setD30MonoControls(s.cleanControls,s.processor.clean);
    setStarMonoControls(s.crunchControls,s.processor.crunch);
    setLeadMonoControls(s.leadControls,s.processor.lead);
    // The module updates every conditioned target before its audio callback,
    // including inactive models. Only the active recurrent state is advanced.
    updateD30Condition(s.processor.clean.controls,d30ModelData(),s.processor.clean.neural);
    updateStarCondition(s.processor.crunch.controls,starModelData(),s.processor.crunch.neural);
    const auto& leadState=s.processor.lead;
    const std::array<bool,3> categories{{bool(leadState.categories[0]),bool(leadState.categories[1]),bool(leadState.categories[2])}};
    updateLeadFrontCondition(leadState.frontControls,categories,s.processor.lead.front);
    updateLeadBackCondition(leadState.backControls,s.processor.lead.back);
    updateLeadAlternateFrontCondition(leadState.frontControls,categories,s.processor.lead.alternateFront);
    updateLeadAlternateBackCondition(leadState.backControls,s.processor.lead.alternateBack);
    processAmpComboBlock32(samples,s.processor);
}
}
