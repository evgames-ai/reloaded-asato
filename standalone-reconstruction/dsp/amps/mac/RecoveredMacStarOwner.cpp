#include "RecoveredMacStarOwner.hpp"
#include "RecoveredMacStarControlMapping.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
enum class Pass { advanceAll,advancePublic,advanceDownstream,forcePublic,forceMono,forceInner,forceAudio };
bool finiteNode(const StarParameter64& n) noexcept {
    return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);
}
bool finiteGain(const GainState& g) noexcept {
    return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);
}
bool prepared(const StarOwnerState& s) noexcept {
    for(unsigned i=0;i<8;++i){
        if(!finiteNode(s.publicStar[i])||!finiteNode(s.mono[i]))return false;
        const auto mode=i==6?1u:0u;
        if(s.publicStar[i].mode!=mode||s.publicStar[i].steps!=0
           ||s.mono[i].mode!=mode||s.mono[i].steps!=(i==1?96u:0u))return false;
    }
    for(const auto& n:s.inner)if(!finiteNode(n)||n.mode!=0||n.steps!=0)return false;
    for(unsigned i=0;i<2;++i)
        if(!finiteNode(s.audio[i])||s.audio[i].mode!=(i==0?0u:2u)||s.audio[i].steps!=0)return false;
    for(float current:s.nativeCurrent)if(!std::isfinite(current))return false;
    return std::isfinite(s.compensationLinear)&&finiteGain(s.outputGain)&&finiteGain(s.polarityGain)
        &&std::isfinite(s.outputTiming.sampleRate)&&std::isfinite(s.outputTiming.smoothingMilliseconds)
        &&std::isfinite(s.polarityTiming.sampleRate)&&std::isfinite(s.polarityTiming.smoothingMilliseconds);
}
bool disjoint(const void* a,std::size_t aBytes,const void* b,std::size_t bBytes) noexcept {
    const auto x=reinterpret_cast<std::uintptr_t>(a),y=reinterpret_cast<std::uintptr_t>(b);
    if(x==0||y==0||x>UINTPTR_MAX-aBytes||y>UINTPTR_MAX-bBytes)return false;
    return x+aBytes<=y||y+bBytes<=x;
}
bool disjointObjects(const StarOwnerState& owner,const StarModelData& model,
                     const StarCoreState& neural) noexcept {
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
bool publicStage(StarOwnerState& s,bool force) noexcept {
    for(unsigned i=0;i<8;++i)
        if(!emit(s.publicStar[i],force,[&](float value) noexcept {
            return ::reloaded::dsp::amps::mac::setStarParameter64Target(s.mono[i],value);
        }))return false;
    return true;
}
bool monoStage(StarOwnerState& s,bool force) noexcept {
    for(unsigned i=0;i<8;++i)
        if(!emit(s.mono[i],force,[&](float value) noexcept {
            if(i==0){
                float target;
                if(!::reloaded::dsp::amps::mac::starGainTargetFromPhysical(value,target))return false;
                return ::reloaded::dsp::amps::mac::setStarParameter64Target(s.inner[0],target);
            }
            if(i==7)return ::reloaded::dsp::amps::mac::setStarParameter64Target(s.audio[0],value);
            // Master is a CURRENT emitted by96 FADDs, not a physical vector
            // mapping input. Preserve slight negative/above1 values verbatim.
            const unsigned target=i==1?5u:(i==6?6u:i-1u);
            return ::reloaded::dsp::amps::mac::setStarParameter64Target(s.inner[target],value);
        }))return false;
    return true;
}
bool innerStage(StarOwnerState& s,bool force) noexcept {
    for(unsigned i=0;i<7;++i)
        if(!emit(s.inner[i],force,[&](float value) noexcept {
            if(i==5){
                StarMasterLinear result;
                if(!::reloaded::dsp::amps::mac::macStarMasterLinearFromCurrent(value,result))return false;
                s.nativeCurrent[i]=result.nativeCurrent;
                s.compensationLinear=result.linearGain;
            }else s.nativeCurrent[i]=value;
            return true;
        }))return false;
    return true;
}
bool audioStage(StarOwnerState& s,bool force) noexcept {
    return emit(s.audio[0],force,[&](float value) noexcept {
        return ::reloaded::dsp::amps::mac::setMacGainDecibels(s.outputGain,s.outputTiming,value)
               !=GainControlUpdate::rejected;
    })&&emit(s.audio[1],force,[&](float value) noexcept {
        return ::reloaded::dsp::amps::mac::setMacGainPolarity(s.polarityGain,s.polarityTiming,value)
               !=GainControlUpdate::rejected;
    });
}
bool run(StarOwnerState& owner,Pass pass,const StarModelData* model=nullptr,
         StarCoreState* neural=nullptr) noexcept {
    const bool condition=pass==Pass::advanceAll||pass==Pass::advanceDownstream||pass==Pass::forceInner;
    if(condition&&(!model||!neural||!disjointObjects(owner,*model,*neural)))return false;
    if(!prepared(owner))return false;
    StarOwnerState staged;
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
    // All own guards/callbacks/scalars are valid before any real-state store.
    // Audio callbacks above are independent validation; source-observable FP
    // sideeffects/errno/observer order are deliberately outside qualification.
    if(condition&&!::reloaded::dsp::amps::mac::updateStarCondition(staged.nativeCurrent,*model,*neural))return false;
    std::memcpy(&owner,&staged,sizeof(owner));
    return true;
}
} // namespace

bool setPublicNativePhysicalTarget(StarOwnerState& owner,std::uint32_t id,float value) noexcept {
    if(id<5||id>12||!std::isfinite(value))return false;
    if(id<=10&&(value<0.f||value>1.f))return false;
    if(id==11&&(value<0.f||value>2.f))return false;
    if(!prepared(owner))return false;
    StarOwnerState staged;
    std::memcpy(&staged,&owner,sizeof(staged));
    if(!::reloaded::dsp::amps::mac::setStarParameter64Target(staged.publicStar[id-5],value))return false;
    std::memcpy(&owner,&staged,sizeof(owner));
    return true;
}
bool advanceOwner32(StarOwnerState& s,const StarModelData& m,StarCoreState& n) noexcept {
    return run(s,Pass::advanceAll,&m,&n);
}
bool advanceOwnerPublic32(StarOwnerState& s) noexcept {return run(s,Pass::advancePublic);}
bool advanceOwnerDownstream32(StarOwnerState& s,const StarModelData& m,StarCoreState& n) noexcept {
    return run(s,Pass::advanceDownstream,&m,&n);
}
bool forceOwnerPublic8(StarOwnerState& s) noexcept {return run(s,Pass::forcePublic);}
bool forceOwnerMono8(StarOwnerState& s) noexcept {return run(s,Pass::forceMono);}
bool forceOwnerInner7(StarOwnerState& s,const StarModelData& m,StarCoreState& n) noexcept {
    return run(s,Pass::forceInner,&m,&n);
}
bool forceOwnerOutputPolarity2(StarOwnerState& s) noexcept {return run(s,Pass::forceAudio);}
} // namespace reloaded::dsp::amps::mac
