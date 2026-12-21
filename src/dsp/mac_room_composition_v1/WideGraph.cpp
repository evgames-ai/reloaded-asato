#include "WideGraph.hpp"
#include <type_traits>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
namespace {
static_assert(std::is_same_v<init::BasePrepareConfig,prep::WidePrepareConfig>);
static_assert(std::is_same_v<prep::PrepareConfig,prep::WidePrepareConfig>);
std::array<const float*,12> inputs(const prep::WidePrepareControls& c) noexcept {
    return {&c.dryScale,&c.dryPan,&c.predelay,&c.diffusion,&c.earlyFeedback,&c.decay,
            &c.firstValue,&c.firstGain,&c.secondValue,&c.secondGain,&c.phaseRate,&c.depth};
}
bool binding(const WideGraphState& s) noexcept {
    if(&s.finish.flagA!=&s.base.mode
       ||s.wide.filtersInCallOrder[0]!=&s.prework.common.f2.pair
       ||s.wide.filtersInCallOrder[1]!=&s.prework.common.f1.pair)return false;
    const auto controls=bindWideControls(s.prework.auxiliary,s.prework.common.final11);
    if(!controls||inputs(*controls)!=inputs(s.wide.controls))return false;
    if(!s.channels[0]||!s.channels[1]
       ||s.channels[0]==s.channels[1]||&s.channels[0]->channel==&s.channels[1]->channel)return false;
    for(unsigned index=0;index<6;++index) {
        const auto* bank=s.prework.banks[index];
        if(!bank||bank->bank!=index%3u)return false;
        for(unsigned prior=0;prior<index;++prior)if(bank==s.prework.banks[prior])return false;
        const auto& channel=*s.channels[index/3];const unsigned b=index%3;
        if(channel.ir[b][0]!=&bank->first||channel.ir[b][1]!=&bank->second)return false;
        // Q=U+bankOffset+40: Q68=P+a8; Q168=P+1a8; Q1a8=P+1e8.
        if(!bank->controls[1]||!bank->controls[5]||!bank->controls[6])return false;
        const auto& c=channel.controls[b];
        if(&c.affineCurrent!=&bank->controls[1]->requested
           ||&c.phaseCurrent!=&bank->controls[5]->requested
           ||&c.stereoCurrent!=&bank->controls[6]->requested)return false;
    }
    return true;
}
struct Run {
    const WideGraphState& state;
    const WideGraphServices& services;
    std::optional<std::uint64_t> returnBits;
    bool finished=false;
};
bool base(void* context,prep::WidePrepareState&,prep::WidePrepareConfig& config) noexcept {
    auto& r=*static_cast<Run*>(context);
    const auto result=init::prepareBase(r.state.base,config,r.services.base);
    if(result==init::BasePrepareResult::unsupported)return false;
    r.returnBits=result==init::BasePrepareResult::sourceTrue?1u:0u;
    return true;
}
bool channel(void* context,unsigned index,float fs,prep::WidePrepareState&) noexcept {
    auto& r=*static_cast<Run*>(context);
    return index<2&&init::prepareChannel(*r.state.channels[index],fs,r.services.channelMath);
}
bool prework(void* context,std::uint32_t force,prep::WidePrepareState&) noexcept {
    auto& r=*static_cast<Run*>(context);
    return boundPrework(r.state.prework,force,r.services.updateDispatch,r.services.updateMath);
}
bool finish(void* context,prep::WidePrepareState&) noexcept {
    auto& r=*static_cast<Run*>(context);
    if(!r.returnBits)return false;
    const auto result=finishPrepare(r.state.finish,*r.returnBits,r.services.finish);
    r.finished=result.status==FinishStatus::complete&&result.returnBits==*r.returnBits;
    return r.finished;
}
} // namespace
WideGraphResult prepareWideGraph(const WideGraphState& state,prep::PrepareConfig& config,
                                 const WideGraphServices& services) noexcept {
    if(!binding(state))return {WideGraphStatus::unsupported,std::nullopt};
    // This local snapshot is never exposed to an external provider context.
    Run run{state,services,std::nullopt,false};
    const prep::WidePrepareHooks hooks{&run,base,channel,prework,finish};
    const bool completed=prep::prepareWide(state.wide,config,hooks,
                                          services.prepareDispatch,services.prepareMath);
    return {completed&&run.finished?WideGraphStatus::complete:WideGraphStatus::unsupported,
            run.returnBits};
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
