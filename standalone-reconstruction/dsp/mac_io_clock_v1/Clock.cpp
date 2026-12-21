#include "Clock.hpp"
#include <cmath>
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected Mac I/O clock projection requires Apple ARM64."
#endif
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif

namespace reloaded::dsp::experimental::mac_io_clock_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
static_assert(sizeof(std::uint32_t)==4&&sizeof(ClockRecord)==32);
constexpr std::size_t audioBytes=clockBlockSize*sizeof(float);
enum Word : unsigned {currentWord,targetWord,incrementWord,lowerWord,upperWord};

// A copied scalar is transient arithmetic, never a persistent clock mirror.
// No float reference/pointer is formed over the uint32 owning storage.
float load(const ClockRecord& record,Word index) noexcept {
    float result;
    std::memcpy(&result,&record.preserved[index],sizeof(result));
    return result;
}
void store(ClockRecord& record,Word index,float value) noexcept {
    std::memcpy(&record.preserved[index],&value,sizeof(value));
}

float minNumber(float a,float upper) noexcept {
    float result;
    asm volatile("fminnm %s0, %s1, %s2":"=w"(result):"w"(a),"w"(upper));
    return result;
}
float maxNumber(float lower,float b) noexcept {
    float result;
    asm volatile("fmaxnm %s0, %s1, %s2":"=w"(result):"w"(lower),"w"(b));
    return result;
}
bool equal(float a,float b) noexcept {
    unsigned result;
    asm volatile("fcmp %s1, %s2\n\tcset %w0, eq"
                 :"=r"(result):"w"(a),"w"(b):"cc");
    return result!=0;
}

bool audioSpan(const float* samples,ar::AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(samples)&(alignof(float)-1u))
        &&ar::addressSpan(samples,audioBytes,span);
}
bool recordSpan(const ClockRecord& record,ar::AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(&record)&(alignof(ClockRecord)-1u))
        &&ar::addressSpan(&record,sizeof(record),span);
}
bool multiplyShape(const float* samples,const ClockRecord& record) noexcept {
    ar::AddressSpan audio,owner;
    return audioSpan(samples,audio)&&recordSpan(record,owner)&&!ar::overlap(audio,owner);
}
bool mixShape(const float* processed,const float* saved,const ClockRecord& record) noexcept {
    ar::AddressSpan out,in,owner;
    return audioSpan(processed,out)&&audioSpan(saved,in)&&recordSpan(record,owner)
        &&!ar::overlap(out,in)&&!ar::overlap(out,owner)&&!ar::overlap(in,owner);
}

// Each bound is loaded only at its reached arithmetic use. No target/time/N/Fs
// scan is hidden here. Nonfinite rejection is OWN admission, not a Source guard.
bool candidate(const ClockRecord& record,float increment,float current,float& next) noexcept {
    if(!ar::finite(increment)||!ar::finite(current))return false;
    const float sum=ar::add(increment,current);
    if(!ar::finite(sum))return false;
    const float upper=load(record,upperWord);
    if(!ar::finite(upper))return false;
    const float bounded=minNumber(sum,upper);
    if(!ar::finite(bounded))return false;
    const float lower=load(record,lowerWord);
    if(!ar::finite(lower))return false;
    next=maxNumber(lower,bounded);
    return ar::finite(next);
}
bool advance(ClockRecord& record,float& next) noexcept {
    const float increment=load(record,incrementWord);
    const float current=load(record,currentWord);
    if(!candidate(record,increment,current,next))return false;
    store(record,currentWord,next); // BEFORE this sample's audio is consumed.
    return true;
}
bool finish(ClockRecord& record) noexcept {
    const float increment=load(record,incrementWord);
    if(!ar::finite(increment))return false;
    if(equal(increment,0.f))return true;
    const float current=load(record,currentWord);
    float prediction;
    if(!candidate(record,increment,current,prediction))return false;
    if(!equal(prediction,current))return true;
    // Consume target only NOW, as RAW words: no FP admission/canonicalization.
    const std::uint32_t target=record.preserved[targetWord];
    record.preserved[currentWord]=target;
    record.preserved[lowerWord]=target;
    record.preserved[upperWord]=target;
    record.preserved[incrementWord]=0u;
    return true;
}
} // namespace

bool multiplyClock32(float* samples,ClockRecord& record) noexcept {
    if(!multiplyShape(samples,record))return false;
    for(unsigned i=0;i<clockBlockSize;++i) {
        float next;
        if(!advance(record,next))return false;
        const float input=samples[i];
        if(!ar::finite(input))return false;
        const float output=ar::mul(next,input);
        if(!ar::finite(output))return false;
        samples[i]=output;
    }
    return finish(record);
}
bool mixClock32(float* processed,const float* savedInput,ClockRecord& record) noexcept {
    if(!mixShape(processed,savedInput,record))return false;
    for(unsigned i=0;i<clockBlockSize;++i) {
        float next;
        if(!advance(record,next))return false;
        const float saved=savedInput[i],old=processed[i];
        if(!ar::finite(saved)||!ar::finite(old))return false;
        const float output=std::fma(next,saved,old);
        if(!ar::finite(output))return false;
        processed[i]=output;
    }
    return finish(record);
}
} // namespace reloaded::dsp::experimental::mac_io_clock_v1
