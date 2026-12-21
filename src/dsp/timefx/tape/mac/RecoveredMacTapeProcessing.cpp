#include "RecoveredMacTapeProcessing.hpp"
#include "compressor/mac/RecoveredMacCompBiquad.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Tape Mac numerical leaves require macOS ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::timefx::tape::mac {
namespace {
constexpr std::size_t frames=32;
using Block=std::array<float,frames>;
struct Span { std::uintptr_t begin,end; };
bool span(const void* p,std::size_t bytes,std::size_t alignment,Span& out) noexcept {
    // Address conversion is only for OWN overlap guards, never a Source cast.
    const auto a=reinterpret_cast<std::uintptr_t>(p);
    if(!p||!bytes||a%alignment||a>std::numeric_limits<std::uintptr_t>::max()-bytes)return false;
    out={a,a+bytes};return true;
}
bool separate(Span a,Span b) noexcept {return a.end<=b.begin||b.end<=a.begin;}
bool sameOrSeparate(Span a,Span b) noexcept {
    return (a.begin==b.begin&&a.end==b.end)||separate(a,b);
}
bool block(ReadBlock32 b,Span& s) noexcept {
    return b.frames==frames&&span(b.data,frames*sizeof(float),alignof(float),s);
}
bool block(WriteBlock32 b,Span& s) noexcept {return block(ReadBlock32{b.data,b.frames},s);}
template<class T>bool object(const T* p,Span& s) noexcept {
    return span(p,sizeof(T),alignof(T),s);
}
bool fpEnvironment() noexcept {
    std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v)::"memory");
    return v==0||v==(std::uint64_t{1}<<24);
}
bool finite(float x) noexcept {return std::isfinite(x);}
bool finite(ReadBlock32 b) noexcept {
    for(std::size_t i=0;i<frames;++i)if(!finite(b.data[i]))return false;
    return true;
}
float add(float a,float b) noexcept {
    float r;asm volatile("fadd %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float sub(float a,float b) noexcept {
    float r;asm volatile("fsub %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float mul(float a,float b) noexcept {
    float r;asm volatile("fmul %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float madd(float a,float b,float c) noexcept {
    float r;asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(r):"w"(a),"w"(b),"w"(c));return r;
}
float absoluteDifference(float a,float b) noexcept {
    float r;asm volatile("fabd %s0, %s1, %s2":"=w"(r):"w"(a),"w"(b));return r;
}
float fromWord(std::uint32_t w) noexcept {float r;std::memcpy(&r,&w,sizeof(r));return r;}
std::uint32_t word(float x) noexcept {std::uint32_t r;std::memcpy(&r,&x,sizeof(r));return r;}
void publish(WriteBlock32 out,const Block& b) noexcept {
    for(std::size_t i=0;i<frames;++i)out.data[i]=b[i];
}
bool finite(const GateCoefficients& c) noexcept {
    return finite(c.fast)&&finite(c.slow)&&finite(c.opening)&&finite(c.closing)&&finite(c.threshold);
}
bool finite(const GateHistory& h) noexcept {
    return finite(h.fastPower)&&finite(h.slowPower)&&finite(h.envelope);
}
bool finite(const BiquadCoefficients& c) noexcept {
    return finite(c.b0)&&finite(c.b1)&&finite(c.b2)&&finite(c.a1)&&finite(c.a2);
}
bool finite(const ReaderParameters& p,const ReaderHistory& h) noexcept {
    return finite(p.targetMilliseconds)&&p.targetMilliseconds>=0.f
        &&finite(p.sampleRate)&&p.sampleRate>0.f
        &&finite(p.upCoefficient)&&finite(p.downCoefficient)
        &&finite(h.currentMilliseconds)&&h.currentMilliseconds>=0.f
        &&finite(h.lastMilliseconds)&&h.lastMilliseconds>=0.f;
}
bool readerIndices(const RingReadView& r,std::size_t frame,std::int32_t delay,
                   std::size_t& current,std::size_t& previous) noexcept {
    auto c=std::int64_t{r.writeIndex}+static_cast<std::int64_t>(frame)-delay;
    auto p=c-1;
    constexpr auto minimum=std::numeric_limits<std::int32_t>::min();
    constexpr auto maximum=std::numeric_limits<std::int32_t>::max();
    if(c<minimum||c>maximum||p<minimum||p>maximum)return false;
    const auto n=static_cast<std::int64_t>(r.size);
    if(c<0)c+=n;
    if(p<0)p+=n;
    if(c<0||p<0||c>=n||p>=n)return false;
    current=static_cast<std::size_t>(c);previous=static_cast<std::size_t>(p);return true;
}
}

bool downmixBlock32(WriteBlock32 out,ReadBlock32 left,ReadBlock32 right) noexcept {
    Span o,l,r;
    if(!fpEnvironment()||!block(out,o)||!block(left,l)||!block(right,r)
       ||!sameOrSeparate(o,l)||!sameOrSeparate(o,r)||!sameOrSeparate(l,r)
       ||!finite(left)||!finite(right))return false;
    Block result;
    for(std::size_t i=0;i<frames;++i) {
        const float sum=add(right.data[i],left.data[i]); //16f59cc, not two half-products.
        if(!finite(sum))return false;
        result[i]=mul(sum,.5f);                         //16f59d4.
        if(!finite(result[i]))return false;
    }
    publish(out,result);return true;
}

bool gateBlock32(WriteBlock32 audio,ReadBlock32 detector,GateView view) noexcept {
    Span a,d,c,s;
    if(!fpEnvironment()||!block(audio,a)||!block(detector,d)
       ||!object(view.coefficients,c)||!object(view.history,s)
       ||!sameOrSeparate(a,d)||!separate(a,c)||!separate(a,s)
       ||!separate(d,c)||!separate(d,s)||!separate(c,s))return false;
    const auto p=*view.coefficients;auto h=*view.history;
    if(!finite(p)||!finite(h)||!finite(ReadBlock32{audio.data,audio.frames})||!finite(detector))return false;
    Block fast,slow,envelopes,result;
    for(std::size_t i=0;i<frames;++i) {
        const float power=mul(detector.data[i],detector.data[i]); //16f5d38.
        const float df=sub(h.fastPower,power),ds=sub(h.slowPower,power);
        if(!finite(power)||!finite(df)||!finite(ds))return false;
        h.fastPower=madd(p.fast,df,power);h.slowPower=madd(p.slow,ds,power); //16f5d48.
        if(!finite(h.fastPower)||!finite(h.slowPower))return false;
        fast[i]=h.fastPower;slow[i]=h.slowPower;
    }
    for(std::size_t i=0;i<frames;++i) {
        if(fast[i]>p.threshold||slow[i]>p.threshold) {
            const float difference=add(h.envelope,-1.f); //16f5dac FADD with-1.
            if(!finite(difference))return false;
            h.envelope=madd(difference,p.opening,1.f);    //16f5db0.
        } else h.envelope=mul(h.envelope,p.closing);     //16f5de0.
        if(!finite(h.envelope))return false;
        envelopes[i]=h.envelope;
    }
    for(std::size_t i=0;i<frames;++i) {
        result[i]=mul(audio.data[i],envelopes[i]);
        if(!finite(result[i]))return false;
    }
    publish(audio,result);*view.history=h;return true;
}

bool biquadBlock32(WriteBlock32 audio,BiquadView view) noexcept {
    Span a,c,s;
    if(!fpEnvironment()||!block(audio,a)||!object(view.coefficients,c)||!object(view.history,s)
       ||!separate(a,c)||!separate(a,s)||!separate(c,s))return false;
    const auto p=*view.coefficients;const auto h=*view.history;
    if(!finite(p)||!finite(h.z1)||!finite(h.z2)||!finite(ReadBlock32{audio.data,audio.frames}))return false;
    Block result;for(std::size_t i=0;i<frames;++i)result[i]=audio.data[i];
    compressor::Biquad32State local{p.b0,p.b1,p.b2,p.a1,p.a2,h.z1,h.z2};
    if(!compressor::mac::processBiquadBlock32(result.data(),local))return false;
    publish(audio,result);*view.history={local.z1,local.z2};return true;
}

bool readerBlock32(WriteBlock32 out,ReaderView view) noexcept {
    Span o,p,s,r;
    if(!fpEnvironment()||!block(out,o)||!object(view.parameters,p)||!object(view.history,s)
       ||view.ring.size==0||view.ring.size>static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())
       ||!span(view.ring.samples,view.ring.size*sizeof(float),alignof(float),r)
       ||!separate(o,p)||!separate(o,s)||!separate(o,r)||!separate(p,s)
       ||!separate(p,r)||!separate(s,r)||view.ring.writeIndex<0
       ||static_cast<std::size_t>(view.ring.writeIndex)>=view.ring.size)return false;
    const auto parameters=*view.parameters;auto history=*view.history;
    if(!finite(parameters,history))return false;
    const float epsilon=fromWord(0x36aec33eu),millisecondsScale=fromWord(0x3a83126fu);
    Block result;
    for(std::size_t i=0;i<frames;++i) {
        const float target=parameters.targetMilliseconds;
        float coefficient=0.f;
        if(history.currentMilliseconds<target)coefficient=parameters.upCoefficient;
        else if(history.currentMilliseconds>target)coefficient=parameters.downCoefficient;
        const float difference=sub(target,history.currentMilliseconds); //16f8efc.
        if(!finite(difference))return false;
        float current=madd(coefficient,difference,history.currentMilliseconds); //16f8f00.
        if(!finite(current)||current<0.f)return false;
        const float progress=absoluteDifference(current,history.lastMilliseconds);
        const float gap=absoluteDifference(current,target);
        if(!finite(progress)||!finite(gap))return false;
        if(progress<epsilon&&gap>epsilon) {
            auto bits=word(current);
            if(current<target)++bits;
            else if(current>target&&current>0.f)--bits;
            current=fromWord(bits); //Positive word-step, not generic nextafter.
            if(!finite(current)||current<0.f)return false;
        }
        const float time=mul(current,millisecondsScale); //16f8f54.
        const float samples=mul(time,parameters.sampleRate); //16f8f5c.
        if(!finite(time)||!finite(samples)||samples<0.f||samples>=0x1p31f)return false;
        std::int32_t integer;
        asm volatile("fcvtzs %w0, %s1":"=r"(integer):"w"(samples)); //16f8f60.
        std::size_t currentIndex,previousIndex;
        if(!readerIndices(view.ring,i,integer,currentIndex,previousIndex))return false;
        float integral,fraction;
        asm volatile("frintz %s0, %s1":"=w"(integral):"w"(samples)); //16f8ea4.
        // FNMSUB=a*b-c: retain the exact product residue, not samples-integer.
        asm volatile("fnmsub %s0, %s1, %s2, %s3":"=w"(fraction)
                     :"w"(time),"w"(parameters.sampleRate),"w"(integral)); //16f8ea8.
        if(!finite(integral)||!finite(fraction))return false;
        const float zero=0.f,one=1.f;
        asm volatile("fmaxnm %s0, %s1, %s2":"=w"(fraction):"w"(fraction),"w"(zero));
        asm volatile("fminnm %s0, %s1, %s2":"=w"(fraction):"w"(fraction),"w"(one));
        const float previousSample=view.ring.samples[previousIndex]; //16f8eb4.
        const float currentSample=view.ring.samples[currentIndex];   //16f8eb8.
        if(!finite(previousSample)||!finite(currentSample))return false;
        const float distance=sub(previousSample,currentSample);     //16f8ebc.
        if(!finite(distance))return false;
        result[i]=madd(distance,fraction,currentSample);              //16f8ec0.
        if(!finite(result[i]))return false;
        history.currentMilliseconds=current;history.lastMilliseconds=current;
    }
    publish(out,result);*view.history=history;return true;
}
} // namespace reloaded::dsp::timefx::tape::mac
