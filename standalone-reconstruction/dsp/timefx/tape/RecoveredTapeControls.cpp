#include "RecoveredTapeControls.hpp"
#include "../../amps/RecoveredParameterMapping.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
#include "RecoveredTapeProfile.inc"
template<std::size_t N>float curve(const std::array<float,N>&p,float x) noexcept {
    for(unsigned j=1;j<N/2;++j)if(x<=p[j*2]){
        const float slope=(p[j*2+1]-p[(j-1)*2+1])/(p[j*2]-p[(j-1)*2]);
        return slope*(x-p[(j-1)*2])+p[(j-1)*2+1];
    }
    return p[N-1];
}
template<class T>T get(const void* bytes,unsigned o) noexcept {T value;std::memcpy(&value,static_cast<const std::uint8_t*>(bytes)+o,sizeof(T));return value;}
template<class T>void put(void*bytes,unsigned o,const T&x) noexcept {std::memcpy(static_cast<std::uint8_t*>(bytes)+o,&x,sizeof(T));}
void parameter(void* bytes,unsigned offset,float value) noexcept {auto p=get<TapeControlParameter>(bytes,offset);setTapeControlTarget(p,value);put(bytes,offset,p);}
void gain(void* bytes,unsigned offset,float value) noexcept {auto g=get<SourceGain20>(bytes,offset);setTapeSourceGainTarget(g,value);put(bytes,offset,g);}
}
void setTapeControlTarget(TapeControlParameter& p,float x) noexcept {
    p.flags|=std::uint32_t(x!=p.target);
    if((p.flags&255u)!=0&&p.blocks!=0&&p.type==0)p.remaining=p.blocks;
    p.target=x;p.step=(x-p.current)/float(p.blocks==0?1:p.blocks);
}
bool advanceTapeControl(TapeControlParameter& p,bool force) noexcept {
    if((p.flags&255u)==0&&!force)return false;
    if(p.type==0&&p.remaining!=0&&!force){p.current=p.step+p.current;--p.remaining;}
    else{p.current=p.target;p.flags&=~255u;p.remaining=0;}
    return true;
}
std::array<float,2> recoveredTapeMixTargets(float x) noexcept {
    constexpr std::array<float,6> dry{{0,1,.82f,1,1,0}};
    constexpr std::array<float,8> wet{{0,0,.5f,.3f,.82f,1,1,1}};
    x=std::clamp(x,0.0f,1.0f);return {curve(dry,x),curve(wet,x)};
}
TapeDriveTargets recoveredTapeDriveTargets(float x) noexcept {
    const float db=amps::remapNormalizedParameter(x,-24.0f,0.0f,1.0f);
    return {db,curve(saturationOutputCurve,db),curve(driveCompensationCurve,x)};
}
TapeToneTargets recoveredTapeToneTargets(float treble,float bass) noexcept {
    return {curve(trebleGainCurve,treble),curve(trebleFrequencyCurve,treble),
            curve(bassGainCurve,bass),curve(bassFrequencyCurve,bass),
            curve(midGainCurve,bass),curve(midFrequencyCurve,bass)};
}
float recoveredTapeFeedbackPercent(float x) noexcept {return amps::remapNormalizedParameter(x,0,95,0x1.68f5c2p-1f);}
float recoveredTapeModulationLevel(float x) noexcept {return amps::remapNormalizedParameter(x,0,1,.5f)*3.0f;}
float recoveredTapeTimeShape(float x) noexcept {return 1.0f-(std::clamp(x,110.0f,340.0f)-110.0f)*0x1.1cf06ap-8f;}
void initializeRecoveredTapeProfileTables(void* bytes) noexcept {
    const auto copy=[bytes](unsigned offset,const auto&values){std::memcpy(static_cast<std::uint8_t*>(bytes)+offset,values.data(),sizeof(values));};
    copy(0x3b8,mode0);copy(0x408,mode1);copy(0x458,mode2);copy(0x4a8,mode3);
    copy(0x2ff0,trebleGainCurve);copy(0x3018,trebleFrequencyCurve);copy(0x3040,bassGainCurve);
    copy(0x3068,bassFrequencyCurve);copy(0x3090,midGainCurve);copy(0x30b8,midFrequencyCurve);
    copy(0x30e0,saturationOutputCurve);copy(0x3120,driveCompensationCurve);
}
bool applyRecoveredTapeControllerCallback(void* bytes,unsigned index,float x) noexcept {
    if(!bytes||!std::isfinite(x)||index>13||index==12)return false;
    const auto dirty=[&](){const auto v=std::uint8_t(get<std::uint8_t>(bytes,0x388)|1u);put(bytes,0x388,v);};
    if(index==0){x=std::clamp(x,0.0f,1.0f);put(bytes,0x27bc,x);auto m=recoveredTapeMixTargets(x);gain(bytes,0x27c0,m[0]);gain(bytes,0x27d4,m[1]);}
    else if(index==1){if(x!=get<float>(bytes,0x3a0)&&get<int>(bytes,0x38c)==2)dirty();put(bytes,0x3a0,x);}
    else if(index==2)put(bytes,0x53c,int(x));
    else if(index==3){if(int(x)!=get<int>(bytes,0x38c))dirty();put(bytes,0x38c,int(x));}
    else if(index==4){if(x!=get<float>(bytes,0x394))dirty();put(bytes,0x394,x);}
    else if(index==5){if(int(x)!=get<int>(bytes,0x390))dirty();put(bytes,0x390,int(x));}
    else if(index==6)parameter(bytes,0xbe8,recoveredTapeFeedbackPercent(x));
    else if(index==7){const float level=recoveredTapeModulationLevel(x);put(bytes,0x540,level);parameter(bytes,0x1190,level);}
    else if(index==8){const auto d=recoveredTapeDriveTargets(x);parameter(bytes,0x588,d.compensationDb);parameter(bytes,0xf78,d.inputDb);parameter(bytes,0xfb8,d.outputDb);}
    else if(index==9){const auto t=recoveredTapeToneTargets(x,.5f);parameter(bytes,0xa80,t.trebleFrequency);parameter(bytes,0xa40,t.trebleDb);}
    else if(index==10){const auto t=recoveredTapeToneTargets(.5f,x);parameter(bytes,0x898,t.bassFrequency);parameter(bytes,0x858,t.bassDb);parameter(bytes,0x6b0,t.midFrequency);parameter(bytes,0x670,t.midDb);}
    else if(index==11)put(bytes,0x384,x);
    else if(index==13){const bool bypass=std::round(x)>0;put(bytes,0x2790,std::uint8_t(bypass));gain(bytes,0x2794,float(bypass));gain(bytes,0x27a8,float(!bypass));}
    return true;
}
}
