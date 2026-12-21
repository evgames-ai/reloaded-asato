#include "RecoveredDoubler.hpp"
#include <algorithm>
#include <cmath>

namespace reloaded::dsp::doubler {
struct RecoveredDoubler::Owned {DoublerSourceState source{};DoublerStorage storage{};};
namespace {
bool valid(const DoublerSettings& s) noexcept {return validDoublerArithmeticProfile(s.profile)&&std::isfinite(s.spreadMilliseconds)&&s.spreadMilliseconds>=3&&s.spreadMilliseconds<=20&&std::isfinite(s.dryDecibels)&&s.dryDecibels>=-40&&s.dryDecibels<=12&&std::isfinite(s.fxDecibels)&&s.fxDecibels>=-40&&s.fxDecibels<=12;}
std::array<float,4> values(const DoublerSettings& s) noexcept {return {static_cast<float>(s.enabled),s.spreadMilliseconds,s.dryDecibels,s.fxDecibels};}
}
RecoveredDoubler::RecoveredDoubler():owned(std::make_unique<Owned>()){initialiseDoublerSource(owned->source,owned->storage);}
RecoveredDoubler::~RecoveredDoubler()=default;
const DoublerSourceState& RecoveredDoubler::state()const noexcept{return owned->source;}
bool RecoveredDoubler::prepare(float rate,const DoublerSettings& settings) noexcept {
    if(rate!=48000.0f||!valid(settings))return false;
    const auto targets=values(settings);
    for(unsigned i=0;i<4;++i){auto& p=owned->source.parameters[i];if(p.target!=targets[i])setDoublerControlTarget(p,targets[i]);}
    prepareDoublerSource(owned->source,rate);selected=settings;ready=true;return true;
}
bool RecoveredDoubler::resetForSettings(const DoublerSettings& s) noexcept{return prepare(48000,s);}
bool RecoveredDoubler::reinitializeForSettings(const DoublerSettings& s) noexcept {
    if(!valid(s))return false;
    owned->source={};owned->storage={};
    initialiseDoublerSource(owned->source,owned->storage);
    return prepare(48000,s);
}
void RecoveredDoubler::reset() noexcept {if(ready)prepare(48000,selected);}
bool RecoveredDoubler::setSettings(const DoublerSettings& s) noexcept {
    // Arithmetic changes require an explicit prepare, never a silent event.
    if(!valid(s)||s.profile!=selected.profile)return false;const auto targets=values(s);
    for(unsigned i=0;i<4;++i){auto& p=owned->source.parameters[i];if(p.target!=targets[i])setDoublerControlTarget(p,targets[i]);}
    selected=s;return true;
}
void RecoveredDoubler::advanceControls() noexcept {
    if(!ready)return;
    auto& s=owned->source;
    for(unsigned i=0;i<4;++i)if(advanceDoublerControl(s.parameters[i]))applyDoublerSourceCallback(s,i,s.parameters[i].current);
}
void RecoveredDoubler::processBlock32(float* left,float* right,const float* sidechain) noexcept {
    if(!ready||!left||!right||!sidechain)return;
    advanceControls();auto& s=owned->source;
    if(right!=sidechain)std::copy_n(sidechain,32,right);
    processDoublerSourceBlock32(left,right,s,selected.profile);
}
} // namespace reloaded::dsp::doubler
