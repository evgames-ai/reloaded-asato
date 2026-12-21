#include "RecoveredReverb.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../../mac_room_prepare_v1/Filter.hpp"
#endif
#include "RecoveredLatePreparation.hpp"
#include "../RecoveredEarlyReflections.hpp"
#include "../tape/RecoveredTapeControls.hpp"
#include "../../RecoveredFilterCoefficients.hpp"
#include "../../RecoveredGain.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::late {
namespace {
using tape::TapeControlParameter;
// The recovered ARM64 Early reflection weights for the 48 kHz profile.
constexpr std::array<float,16> macEarlyShapedLeft{{
    -0x1.991b2p-3f, -0x1.d393fcp-2f, 0x1.4d079p-2f, 0x1.392916p-2f,
    -0x1.693c18p-1f, -0x1.d73f1p-2f, -0x1.657a9cp-2f, 0x1.504014p-2f,
    -0x1.04c06ep-1f, 0x1.eb8206p-2f, 0x1.3a8014p-2f, -0x1.788446p-1f,
    0x1.28e5ap-1f, 0x1.80bb34p-2f, 0x1.216a5ap-1f, -0x1.09ec2ap+0f,
}};
constexpr std::array<float,16> macEarlyShapedRight{{
    -0x1.827e42p-3f, -0x1.ccc87cp-2f, 0x1.3d07ccp-2f, 0x1.29d9ap-2f,
    -0x1.5ad22p-1f, -0x1.f791a2p-2f, -0x1.4de9b6p-2f, 0x1.60a2cp-2f,
    -0x1.0d5ad8p-1f, 0x1.102f6p-1f, 0x1.27decep-2f, -0x1.684858p-1f,
    0x1.0b879p-1f, 0x1.5aa5f4p-2f, 0x1.205b06p-1f, -0x1.09e1e8p+0f,
}};
constexpr float legacyHallFeedback = 0x1.ef9db2p-2f;
constexpr float macHallFeedback = 0x1.ef9db4p-2f;
template<class T>T& at(std::uint8_t* p,unsigned o) noexcept {return *reinterpret_cast<T*>(p+o);}
enum class CurveOrder { slopeFirst, positionFirst, multiplyFirst };

float curve(const float* points, unsigned count, float x, CurveOrder order=CurveOrder::slopeFirst) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (unsigned j=1; j<count; ++j) {
        const float endX=points[2*j];
        if (x>endX) continue;
        const float startX=points[2*j-2], startY=points[2*j-1];
        const float position=x-startX, width=endX-startX, rise=points[2*j+1]-startY;
        switch (order) {
        case CurveOrder::slopeFirst: return (rise/width)*position+startY;
        case CurveOrder::positionFirst: return (position/width)*rise+startY;
        case CurveOrder::multiplyFirst: return (position*rise)/width+startY;
        }
    }
    return points[2*count-1];
}
void parameter(std::uint8_t* p,unsigned o,float x) noexcept {tape::setTapeControlTarget(at<TapeControlParameter>(p,o),x);}
void gain(std::uint8_t* p,unsigned o,float x) noexcept {auto& g=at<LateSourceGain20>(p,o);GainState v{g.current,g.target,g.remaining};setGainTarget(v,{g.sampleRate,g.milliseconds},x);g.current=v.current;g.target=v.target;g.remaining=v.remainingSamples;}
bool design(LateFilter& f,unsigned type,float hz,float q,float linear,bool mac) noexcept {
    std::array<float,5> coefficients;
    if(mac) {
#if defined(__APPLE__) && defined(__aarch64__)
        namespace filters = reloaded::dsp::experimental::mac_room_prepare_v1;
        filters::FilterSection calculated{};
        calculated.sampleRate=f.sampleRate;
        if(filters::calculateSection(calculated,type,hz,q,linear,1.f,filters::selectedDispatch,
                                     filters::systemFilterMath())!=filters::FilterResult::updated)
            return false;
        coefficients=calculated.coefficients;
#else
        return false;
#endif
    } else {
        const auto c=makeRecoveredFilterCoefficients(static_cast<RecoveredFilterType>(type),hz,q,linear,f.sampleRate);
        std::memcpy(coefficients.data(),&c,sizeof(c));
    }
    f.frequency=hz;f.q=q;f.gain=linear;f.type=type;f.scale=1;
    f.coefficients=coefficients;
    return true;
}
bool prepareMacPlateReturn(std::uint8_t* bytes) noexcept {
    // The fixed Plate bands in the profile start with Windows coefficients.
    // Prepare their Mac coefficients using the same designer as the live controls.
    constexpr std::array<unsigned,3> bands{0xa50,0x990,0x8d0};
    for(const auto offset:bands){
        for(unsigned channel=0;channel<2;++channel){
            auto& filter=at<LateFilter>(bytes,offset+channel*sizeof(LateFilter));
            const float scale=filter.scale;
            if(!design(filter,filter.type,filter.frequency,filter.q,filter.gain,true))return false;
            filter.scale=scale;
        }
    }
    return true;
}
bool flushBand(std::uint8_t* p,bool mac) noexcept {
    if(!at<std::uint8_t>(p,0x1e0))return true;
    for(unsigned j=0;j<2;++j) {
        if(!design(at<LateFilter>(p,0x140+j*60),at<unsigned>(p,0x1dc),
                   at<float>(p,0x1d0),at<float>(p,0x1d4),at<float>(p,0x1d8),mac))
            return false;
    }
    at<std::uint8_t>(p,0x1e0)=0;
    return true;
}
void earlyScale(EarlyReflectionsState& s,float x,bool mac) noexcept {
    s.tapScale=x;
    auto& t=s.tables;
    const auto& shapedLeft=mac?macEarlyShapedLeft:t.shapedGainsLeft;
    const auto& shapedRight=mac?macEarlyShapedRight:t.shapedGainsRight;
    for(unsigned j=0;j<16;++j){
        t.gainsLeft[j]=(1.0f-x)*shapedLeft[j]+x*t.gainsCopyLeft[j];
        t.gainsRight[j]=(1.0f-x)*shapedRight[j]+x*t.gainsCopyRight[j];
    }
    s.taps.gainLeft=t.gainsLeft;
    s.taps.gainRight=t.gainsRight;
}
constexpr std::pair<unsigned,unsigned> groups[]{{0,7},{0x62060,2},{0x650,8},{0xad0,7},{0x33f30,6},{0x340f0,5},{0x3e8,5},{0x200,5}};
}
static bool applyCallback(ReverbObject& object,std::uint64_t callback,unsigned owner,float x,bool mac) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(owner>=object.bytes.size()||!std::isfinite(x))return false;auto* p=object.bytes.data()+owner;
    switch(callback){
    case 0x14058be50:
        setRecoveredReverbMode(p,x,mac?ReverbProcessingProfile::experimentalMacPrimitives
                                      :ReverbProcessingProfile::windowsPe);
        break;
    case 0x14058bf70:{x=std::clamp(x,0.0f,1.0f);at<float>(p,0x925dc)=x;const auto v=tape::recoveredTapeMixTargets(x);gain(p,0x925e0,v[0]);gain(p,0x925f4,v[1]);break;}
    case 0x14058c040:{
        const auto* decayCurve=reinterpret_cast<const float*>(p+0x92e14);
        const auto* plateCurve=reinterpret_cast<const float*>(p+0x92e3c);
        const auto* hallCurve=reinterpret_cast<const float*>(p+0x92e64);
        const float decay=curve(decayCurve,5,x);
        // The Mac Plate render depends on the binary32 rounding of both decay curves.
        const float plateFeedback=mac
            ? curve(plateCurve,5,curve(decayCurve,5,x,CurveOrder::positionFirst),CurveOrder::multiplyFirst)
            : curve(plateCurve,5,decay);
        parameter(p,0x690,plateFeedback);
        parameter(p,0x33f70,curve(hallCurve,4,decay));
        break;
    }
    case 0x14058c0b0:parameter(p,0x468,x);break;
    case 0x14058c0c0:parameter(p,0x62060,x);break;
    case 0x14058c0d0:{const bool bypass=std::round(x)>0;at<std::uint8_t>(p,0x925b0)=bypass;gain(p,0x925b4,bypass?1:0);gain(p,0x925c8,bypass?0:1);break;}
    case 0x14058aaf0:case 0x14058b630:{const bool a=callback==0x14058aaf0;float v=x*.01f;v=v*x;v=std::clamp(v*.01f,0.0f,1.0f);const unsigned o=a?0x334a8:0x2d478;at<float>(p,o)=v;gain(p,o+4,std::min(1.0f,(1.0f-v)*2.0f));gain(p,o+24,std::min(1.0f,v*2.0f));break;}
    case 0x14058aba0:parameter(p,0x4c0,x);break;
    case 0x14058abb0:parameter(p,0x480,x);break;
    case 0x14058abc0:parameter(p,0x500,x);break;
    case 0x14058abd0:parameter(p,0x540,x);break;
    case 0x14058abe0:parameter(p,0x580,x);break;
    case 0x14058abf0:parameter(p,0x5c0,x);break;
    case 0x14058ac00:parameter(p,0x600,x);break;
    case 0x14058b6e0:parameter(p,0x1c0,x);break;
    case 0x14058b6f0:parameter(p,0x200,x);break;
    case 0x14058b700:parameter(p,0x240,x);break;
    case 0x14058b710:parameter(p,0x280,x);break;
    case 0x14058b720:parameter(p,0x2c0,x);break;
    case 0x14058ddf0:at<float>(p,0x4d8)=x*.001f;at<std::uint32_t>(p,0x4dc)=static_cast<std::uint32_t>(std::round((x*.001f)*48000.0f));break;
    case 0x14058dde0:at<float>(p,0x4e0)=x;break;
    case 0x14058db10:at<std::uint32_t>(p,0x504)=static_cast<std::uint32_t>(static_cast<std::int64_t>(x));break;
    case 0x14058dbd0:case 0x14058db20:case 0x14058dd30:case 0x14058dc80:{
        const bool high=callback==0x14058dd30||callback==0x14058dc80;const bool frequency=callback==0x14058db20||callback==0x14058dc80;
        const unsigned gainOffset=high?0x4e4:0x4e8,frequencyOffset=high?0x4ec:0x4f0;
        at<float>(p,frequency?frequencyOffset:gainOffset)=frequency?x:1.0f-x;
        for(unsigned j=0;j<4;++j)if(!design(at<LateFilter>(p,(high?0x2f8:0x3e8)+j*60),high?8:6,at<float>(p,frequencyOffset),0x1.6a0902p-1f,at<float>(p,gainOffset),mac))return false;break;}
    case 0x14058af90:
        // The archived Hall return identifies the next binary32 word at this physical target.
        at<float>(p,0x358)=mac&&x==legacyHallFeedback?macHallFeedback:x;
        at<float>(p,0x360)=std::clamp(x-.225f,-.125f,.125f)+.375f;
        break;
    case 0x14058afe0:case 0x14058b100:{at<float>(p,callback==0x14058afe0?0x370:0x374)=callback==0x14058afe0?x:amps::pow10ForAudio(x*.05f);for(unsigned j=0;j<2;++j)if(!design(at<LateFilter>(p,0x260+j*60),6,at<float>(p,0x370),.7f,at<float>(p,0x374),mac))return false;break;}
    case 0x14058b230:at<float>(p,0x378)=x;for(unsigned j=0;j<2;++j)if(!design(at<LateFilter>(p,0x2d8+j*60),0,x,.7f,0,mac))return false;break;
    case 0x14058b3c0:at<std::uint32_t>(p,0x140)=static_cast<unsigned>(std::clamp(std::round(x),0.0f,26.0f));break;
    case 0x14058bae0:return setEarlyPredelayMilliseconds(at<EarlyReflectionsState>(p,0),x);
    case 0x14058bb20:earlyScale(at<EarlyReflectionsState>(p,0),x,mac);break;
    case 0x14058e760:at<std::int32_t>(p,0x1dc)=static_cast<std::int32_t>(std::round(x));at<std::uint8_t>(p,0x1e0)=1;break;
    case 0x14058e720:at<float>(p,0x1d8)=amps::pow10ForAudio(x*.05f);at<std::uint8_t>(p,0x1e0)=1;break;
    case 0x14058e6f0:at<float>(p,0x1d0)=std::max(1.0f,x);at<std::uint8_t>(p,0x1e0)=1;break;
    case 0x14058e6c0:at<float>(p,0x1d4)=std::max(x,.001f);at<std::uint8_t>(p,0x1e0)=1;break;
    case 0x14058e680:gain(p,0x1b8,amps::pow10ForAudio(x*.05f));break;
    default:return false;
    }return true;
}
bool applyRecoveredReverbCallback(ReverbObject& object,std::uint64_t callback,
                                  unsigned owner,float value) noexcept {
    return applyCallback(object,callback,owner,value,false);
}
bool advanceRecoveredReverbControls(ReverbObject& object,bool force) noexcept {
    return advanceRecoveredReverbControls(object,ReverbProcessingProfile::windowsPe,force);
}
bool advanceRecoveredReverbControls(ReverbObject& object,ReverbProcessingProfile profile,
                                    bool force) noexcept {
    const bool mac=profile==ReverbProcessingProfile::experimentalMacPrimitives;
    auto* bytes=object.bytes.data();
    if(mac&&force&&!prepareMacPlateReturn(bytes))return false;
    for(const auto [offset,count]:groups){for(unsigned j=0;j<count;++j){auto& p=at<TapeControlParameter>(bytes,offset+j*64);if(p.callback&&tape::advanceTapeControl(p,force)){
            if(p.owner==0||p.owner-1>=object.bytes.size()||!applyCallback(object,p.callback,static_cast<unsigned>(p.owner-1),p.current,mac))return false;}}
        if((offset==0x3e8||offset==0x200)&&!flushBand(bytes+offset,mac))return false;
    }return true;
}
} // namespace reloaded::dsp::timefx::late
