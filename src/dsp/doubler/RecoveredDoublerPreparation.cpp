#include "RecoveredDoubler.hpp"
#include "../RecoveredGain.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>

namespace reloaded::dsp::doubler {
namespace {
void target(DoublerSourceGain& s,float value) noexcept {GainState g{s.current,s.target,s.remaining};setGainTarget(g,{s.sampleRate,s.milliseconds},value);s.target=g.target;s.remaining=g.remainingSamples;}
void snap(DoublerSourceGain& s) noexcept {s.current=s.target;s.remaining=0;}
void initialiseGain(DoublerSourceGain& s,float milliseconds) noexcept {s.sampleRate=48000;s.milliseconds=milliseconds;s.current=0;s.target=0;s.remaining=0;}
template<std::size_t N>float curve(const std::array<float,N>&p,float x) noexcept {
    for(unsigned j=1;j<N/2;++j)if(x<=p[j*2]){const float slope=(p[j*2+1]-p[(j-1)*2+1])/(p[j*2]-p[(j-1)*2]);return slope*(x-p[(j-1)*2])+p[(j-1)*2+1];}
    return p[N-1];
}
}
void applyDoublerSourceCallback(DoublerSourceState& s,unsigned index,float value) noexcept {
    if(index==0){s.enabled=static_cast<std::uint8_t>(std::round(value)>0);target(s.wetGain,static_cast<float>(s.enabled));target(s.dryGain,static_cast<float>(!s.enabled));}
    else if(index==1){const float a=curve(s.core.spreadFirstCurve,value),b=curve(s.core.spreadSecondCurve,value);s.core.delayBase=a;s.core.spreadFirst=a;s.core.delayScale=b;s.core.spreadSecond=b;}
    else if(index==2){const float g=value>-40.0f?amps::pow10ForAudio(value*0.05f):0.0f;s.core.leftGainValue=g;target(s.core.leftGain,g);}
    else if(index==3){const float g=value>-40.0f?amps::pow10ForAudio(value*0.05f):0.0f;s.core.rightGainValue=g;target(s.core.rightGain,g);}
}
void setDoublerControlTarget(DoublerControlParameter& p,float value) noexcept {
    p.flags|=static_cast<std::uint32_t>(value!=p.target);
    if((p.flags&255u)&&p.blocks&&p.type==0)p.remaining=p.blocks;
    p.target=value;p.step=(value-p.current)/static_cast<float>(p.blocks?p.blocks:1);
}
bool advanceDoublerControl(DoublerControlParameter& p) noexcept {
    if((p.flags&255u)==0)return false;
    if(p.type==0&&p.remaining){p.current=p.step+p.current;--p.remaining;}
    else{p.current=p.target;p.flags&=~255u;p.remaining=0;}
    return true;
}
void initialiseDoublerSource(DoublerSourceState& s,DoublerStorage& storage) noexcept {
    constexpr std::array<float,4> defaults{1,6,0,1.3f},minimum{0,3,-40,-40},maximum{1,60,12,12};
    constexpr std::array<std::uint64_t,4> callbacks{0x1405fff80,0x140600020,0x140600090,0x1406000e0};
    for(unsigned i=0;i<4;++i){auto& p=s.parameters[i];p.type=i==0?2:0;p.defaultValue=defaults[i];p.minimum=minimum[i];p.maximum=maximum[i];p.skew=1;p.callback=callbacks[i];p.owner=reinterpret_cast<std::uintptr_t>(&s);p.target=defaults[i];p.flags=(p.flags&~255u)|1u;p.blocks=0;p.remaining=0;p.step=0;p.current=defaults[i];}
    initialiseGain(s.wetGain,10);initialiseGain(s.dryGain,10);
    auto& c=s.core;auto& d=storage.adaptive;c.adaptive=&d;
    c.envelopeTarget=1;initialiseDoublerRandom(c.envelopeRandom);c.envelopeSampleRate=48000;c.opaque124=1;c.attackBlocks=2;c.opaque12c=40;c.releaseBlocks=60;c.attackReciprocal=.5f;c.releaseReciprocal=0x1.111112p-6f;c.upStep=1;c.downStep=1;c.envelopeCountdown=-1;c.envelopeCurrent=1;c.envelopeDepth=.5f;c.sampleRate=48000;c.triggerCountdown=0;c.triggerAdvance=100;c.spreadFirst=10;c.spreadSecond=20;
    d.lastBlock=-1;d.carriedBlock=127;d.previousSample=0;d.writeIndex=0;d.periodCounter=0;d.sampleRate=c.sampleRate*.001f;d.samplesPerMillisecond=c.sampleRate*.001f;d.millisecondsPerSample=1000.0f/c.sampleRate;d.maximumMilliseconds=65;d.activeMilliseconds=1;d.targetMilliseconds=15;d.delaySamples=static_cast<int>(d.samplesPerMillisecond);d.previousDelaySamples=d.delaySamples;d.randomMilliseconds=15;d.fading=0;d.fadeSeconds=.0079f;d.fadeLength=static_cast<int>(c.sampleRate*d.fadeSeconds);d.fadePosition=0;d.fadeReciprocal=1.0f/static_cast<float>(d.fadeLength);d.blockIndex=0;d.searchWidth=10;d.historyThreshold=2.5f;d.acceptanceSpan=4.6f;d.opaque74=4.6f;d.previousCandidate=-1;d.searchAnchor=0;
    initialiseDoublerDetector(c.detector);initialiseDoublerRandom(c.delayRandom);
    c.sampleRateCopy=48000;c.rightGainValue=1;c.leftGainValue=1;c.delayBase=3;c.delayScale=10;c.spreadFirstCurve={3,3,10,10,20,20,50,27,60,30};c.spreadSecondCurve={3,10,20,10,50,25,60,30};
    initialiseGain(c.leftGain,20);initialiseGain(c.rightGain,20);
    c.ring=storage.ring.data();c.crossings=storage.crossings.data();c.periods=storage.periods.data();
    storage.ring.fill(0);storage.crossings.fill(127);storage.periods.fill(100);d.samples=c.ring;d.crossingOffsets=c.crossings;d.periods=c.periods;
    s.enabled=1;c.detector.threshold=amps::pow10ForAudio(-5.5f);
}
void prepareDoublerSource(DoublerSourceState& s,float rate) noexcept {
    s.wetGain.sampleRate=rate;target(s.wetGain,static_cast<float>(s.enabled));snap(s.wetGain);
    s.dryGain.sampleRate=rate;target(s.dryGain,static_cast<float>(!s.enabled));snap(s.dryGain);
    auto& c=s.core;auto& d=*c.adaptive;c.sampleRateCopy=rate;resetDoublerDetector(c.detector);c.sampleRate=rate;
    d.sampleRate=rate;d.samplesPerMillisecond=rate*.001f;d.millisecondsPerSample=1000.0f/rate;d.fadeLength=static_cast<int>(rate*d.fadeSeconds);d.fadeReciprocal=1.0f/static_cast<float>(d.fadeLength);d.lastBlock=-1;d.previousSample=0;d.writeIndex=0;d.blockIndex=0;
    c.envelopeSampleRate=c.sampleRate;c.upStep=(1000.0f/c.sampleRate)/c.opaque124;c.downStep=(1000.0f/c.sampleRate)/c.opaque12c;c.envelopeCountdown=-1;c.triggerAdvance=static_cast<int>(c.sampleRate*.002f);
    c.leftGain.sampleRate=rate;target(c.leftGain,c.leftGainValue);snap(c.leftGain);
    c.rightGain.sampleRate=rate;target(c.rightGain,c.rightGainValue);snap(c.rightGain);
    std::fill_n(c.ring,3200,0.0f);std::fill_n(c.crossings,100,127);std::fill_n(c.periods,100,100);
    for(unsigned i=0;i<4;++i){auto& p=s.parameters[i];if(p.callback){p.current=p.target;p.flags&=~255u;p.remaining=0;applyDoublerSourceCallback(s,i,p.current);}}
}
} // namespace reloaded::dsp::doubler
