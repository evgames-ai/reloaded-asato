#include "RecoveredTuner.hpp"
#include "../RecoveredFilterCoefficients.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::tuner {
namespace {
float f32(std::uint32_t bits) noexcept {float f;std::memcpy(&f,&bits,4);return f;}
std::int32_t rounded(float x) noexcept {return static_cast<std::int32_t>(std::round(x));}

// 142188300 is an unrolled transposed DF2. The state sum is rounded
// before adding the next sample's feed-forward term.
void filterInput32(float* p,TunerState& s) noexcept {
    const auto c=s.inputFilter;
    float z1=s.filterHistory[0],z2=s.filterHistory[1];
    for(unsigned i=0;i<32;++i){
        const float x=p[i];
        const float y=x*c.b0+z1;
        z1=(x*c.b1-y*c.a1)+z2;
        z2=x*c.b2-y*c.a2;
        p[i]=y;
    }
    s.filterHistory={{z1,z2}};
}
void deliver(unsigned parameter,float value,TunerState& s) noexcept {
    if(parameter==2){s.controls.referenceFrequency=value;s.detector.core.referenceFrequency=value;return;}
    const std::uint32_t on=std::round(value)>0.f;
    if(parameter==0){s.enabled=on;s.controls.enabled=value;}
    else {s.mute=on;s.controls.mute=value;}
    setGainTarget(s.muteGain,s.muteTiming,(s.enabled&&s.mute)?0.f:1.f);
}
}

float tunerLog2(float positive) noexcept {
    // Actual negative-selector branch of CRT141642c94 via141642e24.
    // Positive finite values take no CRT error/import path.
    if(!(positive>0.f)||!std::isfinite(positive))return std::log2(positive);
    int exponent;
    float mantissa=std::frexp(positive,&exponent);
    if(mantissa<f32(0x3f3504f3u)){mantissa=mantissa+mantissa;--exponent;}
    const float numerator=mantissa-1.f;
    const float ratio=numerator/(mantissa+1.f);
    const float square=ratio*ratio;
    float polynomial=square*f32(0x3e990215u)+f32(0x3eccae11u);
    polynomial=polynomial*square+f32(0x3f2aaac0u);
    polynomial=polynomial*square;
    float correction=ratio*(numerator-polynomial);
    correction=correction*f32(0x3fb8aa3bu);
    const float high=numerator*f32(0x32a57060u);
    const float low=numerator*f32(0x3fb8aa3bu);
    return ((high-correction)+low)+float(exponent);
}

void prepareTunerDetector(float rate,float reference,TunerDetectorState& s) noexcept {
    s=TunerDetectorState{};
    s.core.goodThreshold=.1f;
    s.core.energyThreshold=f32(0x3a1d4952u);
    s.core.sampleRate=double(rate);
    s.core.referenceFrequency=reference;
    s.normalized[0]=1.f;s.normalized[1]=1.f;
}

float interpolateTunerPeriod(std::uint32_t period,const TunerDetectorState& s) noexcept {
    const auto& c=s.core;
    if(period>1&&period!=558&&c.interpolate){
        const double left=double(s.difference[(period-1)%624]);
        const double middle=double(s.difference[period%624]);
        const double right=double(s.difference[(period+1)%624]);
        const double denominator=(middle*2.-right)-left;
        if(std::fabs(denominator)>=1.e-10){
            const double offset=(right-left)/(denominator*2.);
            return float(c.sampleRate/(offset+double(static_cast<std::int32_t>(period))));
        }
    }
    return float(c.sampleRate)/float(static_cast<std::int32_t>(period));
}

void updateTunerNote(float input,TunerDetectorState& s) noexcept {
    auto& c=s.core;
    if(input<0.f){c.noteIndex=12;c.cents=0.f;return;}
    float frequency=input;
    if(c.resetNote&&!c.newLongPeriod){
        c.frequency=input;
        const float initial=tunerLog2(input/c.referenceFrequency)*12.f;
        c.semitones=initial;c.previousSemitones=initial;c.olderSemitones=initial;
        c.previousFraction=std::fabs(initial-std::floor(initial+.5f));
        c.resetNote=0;c.recentFrequency=0.f;c.olderFrequency=0.f;c.medianCount=0;
    }else{
        c.newLongPeriod=0;
        if(c.medianCount==0)c.medianCount=1;
        else{
            if(c.medianCount==1)c.medianCount=2;
            const float old=c.recentFrequency,older=c.olderFrequency;
            const float delta=input-old;
            if((old-older)*delta>0.f)frequency=old;
            else if((input-older)*delta>0.f)frequency=older;
        }
        c.olderFrequency=c.recentFrequency;c.recentFrequency=input;
    }
    const float semitones=tunerLog2(frequency/c.referenceFrequency)*12.f;
    const float roundedNote=std::floor(semitones+.5f);
    const float fraction=std::fabs(semitones-roundedNote);
    const float delta=semitones-c.previousSemitones;
    const float oldDelta=c.previousSemitones-c.olderSemitones;
    float motion=delta;
    if(oldDelta*delta>0.f)motion=semitones-c.olderSemitones;
    else if((semitones-c.olderSemitones)*delta<=0.f)motion=oldDelta;
    bool stable=false;
    if(c.age<1){
        stable=std::fabs(motion)<.001f;
        c.previousSemitones=semitones;c.olderSemitones=semitones;
    }
    const float old=c.semitones;
    const bool changedOrCloser=static_cast<int>(std::floor(old+.5f))!=static_cast<int>(roundedNote)
        ||fraction-c.previousFraction<=0.f;
    const bool far=std::fabs(semitones-old)>.5f;
    const float base=(changedOrCloser||far)?c.fastBase:c.slowBase;
    const float scale=far?c.fastScale*1.5f:(changedOrCloser?c.fastScale:c.slowScale);
    const float alpha=scale*c.previousFraction+base;
    const float smoothed=(stable&&far)?semitones:(1.f-alpha)*old+alpha*semitones;
    c.semitones=smoothed;c.frequency=frequency;
    const float note=std::floor(smoothed+.5f);
    const float cents=smoothed-note;
    c.previousFraction=std::fabs(cents);c.cents=cents*100.f;
    c.noteIndex=(static_cast<int>(note)-3)%12;
    if(c.noteIndex<0)c.noteIndex+=12;
    c.previousFrequency=frequency;
}

void processTunerDetector(const float* input,std::uint32_t count,TunerDetectorState& s) noexcept {
    auto& c=s.core;
    if(count>32||c.filled>624)return;
    const auto oldPeriod=c.period;
    const auto copied=static_cast<std::uint32_t>(std::min<std::uint64_t>(count,624-c.filled));
    for(std::uint32_t i=0;i<copied;++i){
        const float x=input[i];s.window[c.filled+i]=x;c.energy=x*x+c.energy;
    }
    c.filled+=copied;
    if(count<=copied)return;
    bool resetPending=true,repeatFrequency=true;
    if(c.energy>c.energyThreshold){
        float sum=0.f;unsigned candidateCount=0;bool full=false;
        for(unsigned lag=1;lag<560;++lag){
            std::array<float,4>a{},b{};
            for(unsigned group=0;group<8;++group){
                for(unsigned lane=0;lane<4;++lane){
                    const unsigned n=group*8+lane;
                    const float da=s.window[n]-s.window[n+lag];
                    const float db=s.window[n+4]-s.window[n+4+lag];
                    a[lane]=da*da+a[lane];b[lane]=db*db+b[lane];
                }
            }
            for(unsigned lane=0;lane<4;++lane)a[lane]=a[lane]+b[lane];
            const float difference=(a[0]+a[2])+(a[1]+a[3]);
            s.difference[lag]=difference;sum=sum+difference;
            const float normalized=difference/(sum/float(lag)+f32(0x2b8cbcccu));
            s.normalized[lag]=normalized;
            if(full)break;
            if(lag>2){
                const float previous=s.normalized[lag-1];
                if(previous<c.localThreshold&&previous<normalized&&previous<s.normalized[lag-2]){
                    c.candidates[candidateCount++]=previous<c.goodThreshold?int(lag)-1:1-int(lag);
                    full=candidateCount==24;
                }
            }
        }
        if(candidateCount){
            bool locked=false,matched=false,immediate=false,finished=false;
            for(unsigned i=0;i<candidateCount;++i){
                bool matchedThis=false;
                const int p=c.candidates[i];
                if(oldPeriod>0&&c.age<c.maximumAge){
                    const int magnitude=std::abs(p);
                    if(float(std::abs(magnitude-oldPeriod))<=float(rounded(float(oldPeriod)*.03f))){
                        if(s.normalized[magnitude]<s.normalized[c.period])c.period=magnitude;
                        matched=true;matchedThis=true;c.age=0;
                    }
                }
                bool high=false,eligible=false;
                if(p>0&&p<280&&!locked){
                    for(unsigned j=i+1;j<candidateCount;++j){
                        const double distance=std::fabs(double(p*2)-std::fabs(double(c.candidates[j])));
                        if(distance<=double(rounded((float(p)*.03f)*2.f)+1)||p>280)eligible=true;
                    }
                }else if(p>279&&!locked){high=true;eligible=true;}
                if(!eligible)continue;
                if(c.pendingCount>=0){
                    if(std::fabs(double(p-c.pendingPeriod))<=double(rounded(float(c.pendingPeriod)*.03f)+1)){
                        if(c.pendingCount>=c.requiredCount)continue;
                        bool better=c.period==0;
                        if(c.period!=0){
                            const double d1=std::fabs(double(p-c.period*2));
                            const double d2=std::fabs(double(p*2-c.period));
                            const double t1=double(rounded(float(p)*.065f));
                            const double t2=double(rounded(float(c.period)*.065f));
                            if(d1>t1&&d2>t2)better=true;
                            else better=std::fabs(s.normalized[p])<std::fabs(s.normalized[c.period]);
                        }
                        ++c.pendingCount;
                        if(c.pendingCount!=c.requiredCount){
                            locked=locked||better;c.pendingPeriod=p;
                            c.olderPendingFrequency=c.pendingFrequency;
                            c.pendingFrequency=interpolateTunerPeriod(static_cast<std::uint32_t>(p),s);
                        }else{
                            const bool accept=!matchedThis&&(c.age>2||std::abs(p)<std::abs(c.period))&&better;
                            c.pendingPeriod=p;c.age=0;
                            if(c.requiredCount>2)c.newLongPeriod=1;
                            if(accept){c.period=p;c.resetNote=1;immediate=true;repeatFrequency=false;}
                            finished=true;break;
                        }
                    }
                }else if(c.pendingCount==-1){
                    c.pendingPeriod=p;c.pendingCount=0;c.requiredCount=high?4:2;locked=true;
                }
            }
            if(!finished)resetPending=!locked;
            if(!immediate){
                if(matched)repeatFrequency=false;
                else if(c.age<c.maximumAge)++c.age;
            }
        }else if(c.age<c.maximumAge)++c.age;
    }else if(c.age<c.maximumAge)++c.age;
    if(resetPending){
        c.pendingPeriod=-1;c.pendingCount=-1;
        if(c.newLongPeriod&&c.resetNote){c.recentFrequency=c.pendingFrequency;c.olderFrequency=c.olderPendingFrequency;}
        else {c.pendingFrequency=0.f;c.olderPendingFrequency=0.f;}
    }
    if(c.age<c.maximumAge&&c.period>0){
        updateTunerNote(repeatFrequency?c.previousFrequency:interpolateTunerPeriod(static_cast<std::uint32_t>(c.period),s),s);
        c.energy=0.f;
        const int hop=c.hops[c.hopIndex<=0?0:(c.hopIndex==1?1:2)];
        c.hopIndex=c.hopIndex==2?0:c.hopIndex+1;
        const auto retained=static_cast<std::uint32_t>(624-hop);
        for(std::uint32_t i=0;i<retained;++i){const float x=s.window[i+hop];s.window[i]=x;c.energy=x*x+c.energy;}
        const auto remaining=count-copied;
        for(std::uint32_t i=0;i<remaining;++i){const float x=input[copied+i];s.window[retained+i]=x;c.energy=x*x+c.energy;}
        c.filled=retained+remaining;
    }else{
        c.resetNote=1;c.period=0;c.filled=0;c.energy=0.f;updateTunerNote(-100.f,s);
    }
}

void prepareTuner(float rate,const TunerControls& controls,TunerState& s) noexcept {
    auto requested=controls;
    const bool supportedRate=rate==48000.f;
    if(!supportedRate){rate=48000.f;requested={0.f,0.f,440.f};}
    s=TunerState{};s.controls=requested;
    if(!supportedRate)s.snapshot.valid=0;
    s.analysisSampleRate=double(rate);s.decimation=1;
    while(s.analysisSampleRate>12001.){s.analysisSampleRate*=.5;s.decimation*=2;}
    prepareTunerDetector(float(s.analysisSampleRate),requested.referenceFrequency,s.detector);
    s.publicationInterval=static_cast<std::int32_t>(std::floor(s.analysisSampleRate*(1./30.)));
    s.muteTiming={rate,10.f};
    s.inputFilter=makeRecoveredFilterCoefficients(RecoveredFilterType::lowpassSecond,3600.f,1.2f,1.f,rate);
    const float values[]{requested.enabled,requested.mute,requested.referenceFrequency};
    for(unsigned i=0;i<3;++i){
        s.parameters[i]=amps::AmpParameterRamp{};
        s.parameters[i].target=values[i];s.parameters[i].current=values[i];
        float emitted;amps::resetAmpParameterToTarget(s.parameters[i],emitted);
        deliver(i,values[i],s);
    }
    resetGainToTarget(s.muteGain);
}

void setTunerControls(const TunerControls& controls,TunerState& s) noexcept {
    const float values[]{controls.enabled,controls.mute,controls.referenceFrequency};
    for(unsigned i=0;i<3;++i)amps::setAmpParameterTarget(s.parameters[i],values[i]);
}

void processTunerBlock32(float* samples,TunerState& s) noexcept {
    for(unsigned i=0;i<3;++i){float value;if(amps::advanceAmpParameterBlock(s.parameters[i],value))deliver(i,value,s);}
    if(s.enabled){
        std::array<float,32> filtered{},decimated{};
        std::copy_n(samples,32,filtered.begin());filterInput32(filtered.data(),s);
        const int count=static_cast<int>(std::floor((s.analysisSampleRate*(1./48000.))*32.));
        for(int i=0;i<count;++i)decimated[i]=filtered[static_cast<unsigned>(i*s.decimation)];
        processTunerDetector(decimated.data(),static_cast<unsigned>(count),s.detector);
        s.publicationCounter+=count;
        if(s.publicationCounter>s.publicationInterval){
            s.publicationCounter=0;s.snapshot.valid=s.detector.core.noteIndex<12;
            if(s.snapshot.valid){s.snapshot.frequency=s.detector.core.frequency;s.snapshot.noteIndex=s.detector.core.noteIndex;s.snapshot.cents=s.detector.core.cents;}
        }
    }
    processGainBlock32(samples,s.muteGain);
}

const TunerSnapshot& tunerSnapshot(const TunerState& s) noexcept {return s.snapshot;}
} // namespace reloaded::dsp::tuner
