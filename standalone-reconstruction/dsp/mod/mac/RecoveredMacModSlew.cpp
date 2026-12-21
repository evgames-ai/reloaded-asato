#include "RecoveredMacModSlew.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::mod::mac {
bool advanceMacModSlew(ModSlewState& s) noexcept {
    const auto mode=s.mode;
    if(mode>4u)return true;
    if(mode==0u){
        std::memcpy(&s.intermediate,&s.target,sizeof(float));
        std::memcpy(&s.current,&s.target,sizeof(float));return true;
    }
    const float target=s.target;
    float intermediate=s.intermediate,current=s.current;
    if(!std::isfinite(target)||!std::isfinite(intermediate)||!std::isfinite(current))return false;
    if(intermediate<target){
        const float step=mode==3u?1.f:s.attackStep;
        if(!std::isfinite(step))return false;
        intermediate=step+intermediate;
        if(intermediate>target)intermediate=target;
    }else if(intermediate>target){
        if(mode==2u)intermediate=intermediate+(-1.f);
        else{
            const float step=mode==4u?s.attackStep:s.releaseStep;
            if(!std::isfinite(step))return false;
            intermediate=intermediate-step;
        }
        if(intermediate<target)intermediate=target;
    }
    if(!std::isfinite(intermediate))return false;
    if(mode==4u){
        if(!std::isfinite(s.upCurve)||!std::isfinite(s.minimumStep))return false;
        const float delta=std::fabs(current-intermediate);
        const float step=::fmaf(delta,s.upCurve,s.minimumStep);
        if(current<intermediate){
            current=step+current;
            if(current>intermediate)current=intermediate;
        }else if(current>intermediate){
            current=current-step;
            if(current<intermediate)current=intermediate;
        }
    }else if(current<intermediate){
        if(mode==3u)current=current+1.f;
        else{
            if(!std::isfinite(s.upCurve)||!std::isfinite(s.minimumStep))return false;
            const float delta=std::fabs(current-intermediate);
            const float initial=s.minimumStep+current;
            current=::fmaf(s.upCurve,delta,initial);
        }
        if(current>intermediate)current=intermediate;
    }else if(current>intermediate){
        if(mode==2u)current=current+(-1.f);
        else{
            if(!std::isfinite(s.downCurve)||!std::isfinite(s.minimumStep))return false;
            const float delta=std::fabs(current-intermediate);
            const float step=::fmaf(delta,s.downCurve,s.minimumStep);
            current=current-step;
        }
        if(current<intermediate)current=intermediate;
    }
    if(!std::isfinite(current))return false;
    s.intermediate=intermediate;s.current=current;return true;
}
}
