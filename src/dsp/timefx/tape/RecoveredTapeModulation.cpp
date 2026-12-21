#include "RecoveredTapeModulation.hpp"
#include "../../RecoveredEqLeaf.hpp"
#include "../../RecoveredFilterMath.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../../mac_room_prepare_v1/Filter.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
namespace sharedFilter=::reloaded::dsp::experimental::mac_room_prepare_v1;
#include "RecoveredModulationTables.inc"

// Four-point cubic arithmetic, with the source's individual operations and
// grouping. The same polynomial is used with different point orders below.
float cubic(float phase,float p0,float p1,float p2,float p3) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float f=phase*.0069444445f+1.0f;
    const float m1=f-1.0f,m2=f-2.0f,m3=f-3.0f;
    const float q=(m2*m1)*.16666667f;
    return (((((m3*m2)*f)*.5f)*p0-(q*m3)*p1)
            -(((f*.5f)*m1)*m3)*p2)+(q*f)*p3;
}

float filter(float x,ModulationFilter& f) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const auto& c=f.coefficients;
    const float y=x*c[0]+f.history[0];
    f.history[0]=(x*c[1]-y*c[3])+f.history[1];
    f.history[1]=x*c[2]-y*c[4];
    return y;
}

float parameter(const TapeModulationModel& m,std::size_t offset) noexcept {
    float value;
    std::memcpy(&value,m.parameterData.data()+offset-0xf0,sizeof(value));
    return value;
}

float curve(const TapeModulationModel& m,std::size_t offset,float value) noexcept {
    for (unsigned point=1;point<3;++point) {
        const auto previous=offset+(point-1)*8,current=offset+point*8;
        const float boundary=parameter(m,current);
        if (value<=boundary)
            return ((parameter(m,current+4)-parameter(m,previous+4))
                    /(boundary-parameter(m,previous)))*(value-parameter(m,previous))
                   +parameter(m,previous+4);
    }
    return parameter(m,offset+20);
}

void shelf(ModulationFilter& f,bool high) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const float root=std::fmax(0.0f,std::sqrt(f.gain));
    const float minus=root-1.0f,plus=root+1.0f;
    const float angle=(std::fmax(f.frequency,2.0f)*6.2831855f)/f.sampleRate;
    const float cosine=crtFilterCos(angle),sine=crtFilterSin(angle);
    const float first=plus-cosine*minus;
    const float third=cosine*minus+plus;
    const float cosinePlus=cosine*plus;
    const float damping=(sine*std::sqrt(root))/f.q;
    auto& c=f.coefficients;
    if (high) {
        const float norm=1.0f/(first+damping);
        c[0]=((third+damping)*root)*norm;
        c[1]=((cosinePlus+minus)*(root*-2.0f))*norm;
        c[2]=((third-damping)*root)*norm;
        c[4]=(first-damping)*norm;
        c[3]=((minus-cosinePlus)*2.0f)*norm;
    } else {
        const float norm=1.0f/(third+damping);
        c[0]=((first+damping)*root)*norm;
        c[1]=((minus-cosinePlus)*(root*2.0f))*norm;
        c[2]=((first-damping)*root)*norm;
        c[4]=(third-damping)*norm;
        c[3]=(minus*-2.0f-cosinePlus*2.0f)*norm;
    }
}

bool macCoefficients(ModulationFilter& filter,const sharedFilter::FilterMath& math) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    // Explicit OWN projection: the two types have different field orders.
    sharedFilter::FilterSection work{};
    work.sampleRate=filter.sampleRate;
    const auto result=sharedFilter::calculateSection(work,filter.type,
        filter.frequency,filter.q,filter.gain,1.0f,sharedFilter::selectedDispatch,math);
    if(result!=sharedFilter::FilterResult::updated)return false;
    filter.coefficients=work.coefficients;
    return true;
#else
    (void)filter;(void)math;
    return false;
#endif
}
} // namespace

const std::array<float,tapeModulationTableSize>& recoveredWowTable() noexcept {return wowSamples;}
const std::array<float,tapeModulationTableSize>& recoveredFlutterTable() noexcept {return flutterSamples;}

void bindTapeWowFlutterStorage(TapeWowFlutterState& state) noexcept {
    state.model.wowTable=wowSamples.data();
    state.model.flutterTable=flutterSamples.data();
    state.ring=state.ringStorage.data();
}

bool prepareTapeWowFlutter(TapeWowFlutterState& state,const TapeModulationPreparation& p) noexcept {
    if (!(p.sampleRate>=8000 && p.sampleRate<=96000 && p.phaseIncrement>=0 && p.phaseIncrement<=144
          && p.wowLevel>=0 && p.wowLevel<=1 && p.flutterDepth>=0 && p.flutterDepth<=.1f
          && p.wowGain>=0 && p.wowGain<=3 && p.shape>=0 && p.shape<=1)) return false;
    for (const auto& f:p.filters)
        for (float x:f.coefficients) if (!std::isfinite(x)) return false;
    state={};
    state.model.sampleRate=p.sampleRate;
    state.model.wowLevel=p.wowLevel;
    state.model.flutterDepth=p.flutterDepth;
    state.model.wowGain=p.wowGain;
    state.model.shape=p.shape;
    state.model.phaseIncrement=p.phaseIncrement;
    state.model.filters=p.filters;
    for (auto& f:state.model.filters) f.history.fill(0.0f);
    state.model.wowTableSize=tapeModulationTableSize;
    state.model.flutterTableSize=state.model.flutterTableSizeCopy=tapeModulationTableSize;
    state.ringSize=tapeModulationRingSize;
    bindTapeWowFlutterStorage(state);
    return true;
}

bool setTapeModulationLevel(TapeWowFlutterState& state,float level) noexcept {
    if (!(level>=0.0f && level<=3.0f)) return false;
    state.model.wowLevel=level;
    state.model.flutterDepth=std::min(level,.5f)*.09f;
    return true;
}

void initializeTapeModulationParameters(TapeModulationModel& m) noexcept {
    // Four source interpolation curves and the five fixed frequency/Q values
    // written by constructor 0x14061aba0 at model +0xf0..+0x160.
    constexpr float values[] {
        0,4.9f,.5f,6.35f,1,7.8f,
        0,2.6f,.5f,0,1,-2.1f,
        0,-4,.5f,0,1,2.6f,
        0,0,.7f,0,1,9.5f,
        10,52,5,1,1.5f
    };
    std::memcpy(m.parameterData.data(),values,sizeof(values));
    const std::uint32_t size=tapeModulationTableSize;
    std::memcpy(m.parameterData.data()+0x74,&size,sizeof(size));
}

static bool setTapeModulationShapeImpl(TapeModulationModel& m,float shape,
                                       const sharedFilter::FilterMath* macMath) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if (!(shape>=0 && shape<=1)) return false;
    m.shape=shape;
    if (shape>.5f) {
        m.phaseIncrement=((shape-.5f)*1.02f)*2.0f+1.0f;
        m.wowGain=((1.0f-shape)*.73f)*2.0f+.27f;
    } else {
        m.phaseIncrement=(shape*.345f)*2.0f+.65f;
        m.wowGain=macMath ? std::fma(-shape,4.0f,3.0f) : ((.5f-shape)*2.0f)*2.0f+1.0f;
    }
    const float lowFrequency=curve(m,0xf0,shape);
    const float lowDb=curve(m,0x108,shape);
    const float highDb=curve(m,0x120,shape);
    const float peakDb=curve(m,0x138,shape);
    const float highGain=amps::pow10ForAudio(highDb*.05f);
    const float peakGain=amps::pow10ForAudio(peakDb*.05f);
    auto& low=m.filters[2];
    low.frequency=lowFrequency;low.q=parameter(m,0x158);
    low.gain=amps::pow10ForAudio(lowDb*.05f);low.type=6;low.scale=1.0f;
    if(macMath){if(!macCoefficients(low,*macMath))return false;}
    else shelf(low,false);
    auto& high=m.filters[1];
    high.frequency=parameter(m,0x150);high.q=parameter(m,0x15c);
    high.gain=highGain;high.type=8;high.scale=1.0f;
    if(macMath){if(!macCoefficients(high,*macMath))return false;}
    else shelf(high,true);
    auto& peak=m.filters[0];
    peak.frequency=parameter(m,0x154);peak.q=parameter(m,0x160);
    peak.gain=peakGain;peak.type=4;peak.scale=1.0f;
    if(macMath){if(!macCoefficients(peak,*macMath))return false;}
    else {
        const auto c=makeEqType4Coefficients(peak.frequency,peak.q,peak.gain,peak.sampleRate);
        peak.coefficients={c.b0,c.b1,c.b2,c.a1,c.a2};
    }
    return true;
}

bool setTapeModulationShape(TapeModulationModel& m,float shape) noexcept {
    return setTapeModulationShapeImpl(m,shape,nullptr);
}

bool setTapeModulationShapeForProfile(TapeModulationModel& m,float shape,
    TapeProcessingProfile profile,const sharedFilter::FilterMath* suppliedMath) noexcept {
    if(profile==TapeProcessingProfile::windowsPe)return setTapeModulationShape(m,shape);
    if(profile!=TapeProcessingProfile::experimentalMacPrimitives)return false;
#if defined(__APPLE__) && defined(__aarch64__)
    if(suppliedMath)return setTapeModulationShapeImpl(m,shape,suppliedMath);
    const auto math=sharedFilter::systemFilterMath();
    return setTapeModulationShapeImpl(m,shape,&math);
#else
    (void)m;(void)shape;(void)suppliedMath;
    return false;
#endif
}

bool prepareTapeModulationModel(TapeModulationModel& m,float sampleRate) noexcept {
    if (!(sampleRate>=8000 && sampleRate<=96000 && m.shape>=0 && m.shape<=1)) return false;
    m.sampleRate=sampleRate;
    m.wowPhase=m.flutterPhase=0.0f;
    for (auto& f:m.filters) {
        f.sampleRate=333.333343505859375f; // raw source bits 0x43a6aaab
        f.history.fill(0.0f);
    }
    m.wowPointIndex=0;
    m.wowPoints.fill(0.0f);
    // The original first computes the previous filter types, then recomputes
    // all three using shape. Those transient coefficients are overwritten;
    // only final state/return values are reconstructed, not FP exception flags.
    return setTapeModulationShape(m,m.shape);
}

bool resetRecoveredTapeWowFlutter(TapeWowFlutterState& state,float sampleRate,
                                  float level,float shape) noexcept {
    if (!(sampleRate>=8000 && sampleRate<=96000 && level>=0 && level<=3 && shape>=0 && shape<=1)) return false;
    state={};
    auto& m=state.model;
    m.wowLevel=1.0f;m.flutterDepth=.09f;m.wowGain=1.0f;m.shape=shape;m.phaseIncrement=1.0f;
    m.wowTableSize=tapeModulationTableSize;
    m.flutterTableSize=m.flutterTableSizeCopy=tapeModulationTableSize;
    initializeTapeModulationParameters(m);
    state.ringSize=tapeModulationRingSize;
    bindTapeWowFlutterStorage(state);
    if (!prepareTapeModulationModel(m,sampleRate)) return false;
    return setTapeModulationLevel(state,level);
}

void renderTapeWowBlock32(float* output,TapeModulationModel& m) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (std::size_t i=0;i<tapeBlockSize;++i) {
        const auto index=m.wowPointIndex;
        // Multiply wowGain by wowLevel before scaling the cubic result to
        // preserve the reference rounding at 0x14218437a. The decompiler
        // associates the products differently.
        output[i]=cubic(m.wowPhase,m.wowPoints[(index+2)&3],m.wowPoints[(index+1)&3],
                        m.wowPoints[(index-1)&3],m.wowPoints[index])*(m.wowGain*m.wowLevel);
        m.wowPhase=m.phaseIncrement+m.wowPhase;
        if (m.wowPhase>144.0f) {
            m.wowPointIndex=(index+1)&3;
            m.wowPhase=m.wowPhase-144.0f;
            float sample=m.wowTable[m.wowTableIndex];
            for (auto& f:m.filters) sample=filter(sample,f);
            m.wowPoints[m.wowPointIndex]=sample;
            m.wowTableIndex=(m.wowTableIndex+1)%m.wowTableSize;
        }
    }
}

void renderTapeFlutterBlock32(float* output,TapeModulationModel& m) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (std::size_t i=0;i<tapeBlockSize;++i) {
        const auto index=m.flutterTableIndex;
        const auto next=(index+1)%m.flutterTableSize;
        const float value=(cubic(m.flutterPhase,m.flutterTable[next],m.flutterTable[index],
                                 m.flutterTable[(index+2)%m.flutterTableSize],
                                 m.flutterTable[(index+3)%m.flutterTableSize])-1.0f)*m.flutterDepth+1.0f;
        output[i]=std::max(value,0.0f);
        m.flutterPhase=m.flutterPhase+m.phaseIncrement;
        if (m.flutterPhase>144.0f) {
            m.flutterPhase=m.flutterPhase-144.0f;
            m.flutterTableIndex=next;
        }
    }
}

void processTapeWowFlutterBlock32(float* mono,TapeWowFlutterState& state) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float,tapeBlockSize> delay,amplitude;
    renderTapeWowBlock32(delay.data(),state.model);
    renderTapeFlutterBlock32(amplitude.data(),state.model);
    for (std::size_t i=0;i<tapeBlockSize;++i) {
        delay[i]=delay[i]*48.000004f+240.00002f;
        mono[i]=amplitude[i]*mono[i];
    }
    auto write=state.writeIndex;
    const auto size=state.ringSize;
    for (std::size_t i=0;i<tapeBlockSize;++i) {
        const float d=std::fmax(delay[i],2.0f);
        const auto ceiling=static_cast<std::uint32_t>(std::ceil(d));
        const float fraction=static_cast<float>(ceiling)-d;
        const auto read=(size-ceiling+write)%size;
        const auto preceding=read+size;
        const float m1=fraction-1.0f,m2=fraction-2.0f,m3=fraction-3.0f;
        const float q=(m2*m1)*.16666667f;
        const float half=fraction*.5f;
        const float original=mono[i];
        mono[i]=((((m3*m2)*half)*state.ring[(preceding-1)%size]
                   -(q*m3)*state.ring[(preceding-2)%size])
                  -((half*m1)*m3)*state.ring[read])
                 +(q*fraction)*state.ring[(read+1)%size];
        state.ring[write]=original;
        write=(write+1)%size;
    }
    state.writeIndex=write;
}

} // namespace reloaded::dsp::timefx::tape
