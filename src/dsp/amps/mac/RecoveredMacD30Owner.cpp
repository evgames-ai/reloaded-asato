#include "RecoveredMacD30Owner.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
enum class Pass { advanceAll,advancePublic,advanceDownstream,forcePublic,forceMono,forceInner,forceAudio };
bool finiteNode(const StarParameter64& node) noexcept {
    return std::isfinite(node.target)&&std::isfinite(node.current)&&std::isfinite(node.increment);
}
bool finiteGain(const GainState& gain) noexcept {
    return std::isfinite(gain.current)&&std::isfinite(gain.target)&&std::isfinite(gain.remainingSamples);
}
bool prepared(const D30OwnerState& s) noexcept {
    for(unsigned i=0;i<5;++i)
        if(!finiteNode(s.publicD30[i])||s.publicD30[i].mode!=0
           ||s.publicD30[i].steps!=(i==3?256u:0u)
           ||!finiteNode(s.mono[i])||s.mono[i].mode!=0||s.mono[i].steps!=0)return false;
    for(const auto& node:s.inner)
        if(!finiteNode(node)||node.mode!=0||node.steps!=0)return false;
    for(unsigned i=0;i<2;++i)
        if(!finiteNode(s.audio[i])||s.audio[i].mode!=(i==0?0u:2u)||s.audio[i].steps!=0)return false;
    for(float current:s.nativeCurrent)if(!std::isfinite(current))return false;
    return std::isfinite(s.levels.inputLinear)&&std::isfinite(s.levels.compensationLinear)
        &&std::isfinite(s.levels.outputLinear)&&finiteGain(s.outputGain)&&finiteGain(s.polarityGain)
        &&std::isfinite(s.outputTiming.sampleRate)&&std::isfinite(s.outputTiming.smoothingMilliseconds)
        &&std::isfinite(s.polarityTiming.sampleRate)&&std::isfinite(s.polarityTiming.smoothingMilliseconds);
}
bool disjoint(const void* a,std::size_t aBytes,const void* b,std::size_t bBytes) noexcept {
    const auto x=reinterpret_cast<std::uintptr_t>(a),y=reinterpret_cast<std::uintptr_t>(b);
    if(x==0||y==0||x>UINTPTR_MAX-aBytes||y>UINTPTR_MAX-bBytes)return false;
    return x+aBytes<=y||y+bBytes<=x;
}
bool disjointObjects(const D30OwnerState& owner,const D30ModelData& model,
                     const D30State& neural) noexcept {
    return disjoint(&owner,sizeof(owner),&model,sizeof(model))
        &&disjoint(&owner,sizeof(owner),&neural,sizeof(neural))
        &&disjoint(&model,sizeof(model),&neural,sizeof(neural));
}
template<class Callback>
bool emit(StarParameter64& node,bool force,Callback callback) noexcept {
    if(!force&&node.dirty==0)return true;
    float value;
    const bool emitted=force?::reloaded::dsp::amps::mac::forceStarParameter64(node,value)
                            : ::reloaded::dsp::amps::mac::advanceStarParameter64(node,value);
    return emitted&&callback(value);
}
bool publicStage(D30OwnerState& s,bool force) noexcept {
    for(unsigned i=0;i<5;++i)
        if(!emit(s.publicD30[i],force,[&](float value) noexcept {
            return ::reloaded::dsp::amps::mac::setStarParameter64Target(s.mono[i],value);
        }))return false;
    return true;
}
bool monoStage(D30OwnerState& s,bool force) noexcept {
    constexpr unsigned destination[]{0,3,1,2};
    for(unsigned i=0;i<5;++i)
        if(!emit(s.mono[i],force,[&](float value) noexcept {
            auto& target=i==4?s.audio[0]:s.inner[destination[i]];
            return ::reloaded::dsp::amps::mac::setStarParameter64Target(target,value);
        }))return false;
    return true;
}
bool innerStage(D30OwnerState& s,bool force) noexcept {
    for(unsigned i=0;i<4;++i)
        if(!emit(s.inner[i],force,[&](float value) noexcept {
            if(i==2)return ::reloaded::dsp::amps::mac::deliverD30MasterCurrent(value,s.nativeCurrent,s.levels);
            s.nativeCurrent[i]=value;
            return true;
        }))return false;
    return true;
}
bool audioStage(D30OwnerState& s,bool force) noexcept {
    return emit(s.audio[0],force,[&](float value) noexcept {
        return ::reloaded::dsp::amps::mac::setMacGainDecibels(s.outputGain,s.outputTiming,value)
               !=GainControlUpdate::rejected;
    })&&emit(s.audio[1],force,[&](float value) noexcept {
        return ::reloaded::dsp::amps::mac::setMacGainPolarity(s.polarityGain,s.polarityTiming,value)
               !=GainControlUpdate::rejected;
    });
}
bool run(D30OwnerState& owner,Pass pass,const D30ModelData* model=nullptr,
         D30State* neural=nullptr) noexcept {
    const bool condition=pass==Pass::advanceAll||pass==Pass::advanceDownstream||pass==Pass::forceInner;
    if(condition&&(!model||!neural||!disjointObjects(owner,*model,*neural)))return false;
    if(!prepared(owner))return false;
    D30OwnerState staged;
    std::memcpy(&staged,&owner,sizeof(staged));
    switch(pass){
        case Pass::advanceAll:
            if(!publicStage(staged,false)||!monoStage(staged,false)
               ||!innerStage(staged,false)||!audioStage(staged,false))return false;
            break;
        case Pass::advancePublic:if(!publicStage(staged,false))return false;break;
        case Pass::advanceDownstream:
            if(!monoStage(staged,false)||!innerStage(staged,false)||!audioStage(staged,false))return false;
            break;
        case Pass::forcePublic:if(!publicStage(staged,true))return false;break;
        case Pass::forceMono:if(!monoStage(staged,true))return false;break;
        case Pass::forceInner:if(!innerStage(staged,true))return false;break;
        case Pass::forceAudio:if(!audioStage(staged,true))return false;break;
    }
    // Every rejecting scalar/audio path has completed in staging. Conditioner
    // accepts these finite Raw4 values before its first write; its model/state
    // and finite arithmetic are caller preconditions, not repaired here.
    if(condition&&!::reloaded::dsp::amps::mac::updateD30Condition(staged.nativeCurrent,*model,*neural))return false;
    std::memcpy(&owner,&staged,sizeof(owner));
    return true;
}
} // namespace

bool setPublicNativePhysicalTarget(D30OwnerState& owner,std::uint32_t id,float value) noexcept {
    if(id>=5||!std::isfinite(value)||!prepared(owner))return false;
    D30OwnerState staged;
    std::memcpy(&staged,&owner,sizeof(staged));
    if(!::reloaded::dsp::amps::mac::setStarParameter64Target(staged.publicD30[id],value))return false;
    std::memcpy(&owner,&staged,sizeof(owner));
    return true;
}
bool advanceOwner32(D30OwnerState& s,const D30ModelData& m,D30State& n) noexcept {
    return run(s,Pass::advanceAll,&m,&n);
}
bool advanceOwnerPublic32(D30OwnerState& s) noexcept {return run(s,Pass::advancePublic);}
bool advanceOwnerDownstream32(D30OwnerState& s,const D30ModelData& m,D30State& n) noexcept {
    return run(s,Pass::advanceDownstream,&m,&n);
}
bool forceOwnerPublic5(D30OwnerState& s) noexcept {return run(s,Pass::forcePublic);}
bool forceOwnerMono5(D30OwnerState& s) noexcept {return run(s,Pass::forceMono);}
bool forceOwnerInner4(D30OwnerState& s,const D30ModelData& m,D30State& n) noexcept {
    return run(s,Pass::forceInner,&m,&n);
}
bool forceOwnerOutputPolarity2(D30OwnerState& s) noexcept {return run(s,Pass::forceAudio);}
} // namespace reloaded::dsp::amps::mac
