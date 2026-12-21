#include "WidePrepare.hpp"
#include "../mac_cab_v1/Arithmetic.hpp"
#include <cmath>
#include <cstring>
#include <math.h>

#if !defined(__aarch64__)
#error "The selected-CF wide preparation owner requires an ARM64 target."
#endif

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace room=::reloaded::dsp::experimental::mac_room_v1;

bool storage(const WidePrepareState& s,const WidePrepareConfig& config,
             const WidePrepareHooks& hooks,const FilterDispatch& dispatch,
             const FilterMath& math) noexcept {
    if(&s.fdn.network!=&s.room.network||!s.filtersInCallOrder[0]||!s.filtersInCallOrder[1]
       ||&s.filtersInCallOrder[0]->network!=&s.room.network.filters[0]
       ||&s.filtersInCallOrder[1]->network!=&s.room.network.filters[1])return false;
    std::array<ar::AddressSpan,14> spans;
    const std::array<const void*,14> addresses{&s,&config,&hooks,&dispatch,&math,&s.room,&s.fdn,
        &s.fdn.predelay,&s.fdn.early,s.filtersInCallOrder[0],s.filtersInCallOrder[1],
        &s.flagGains,&s.postGains,&s.selectedSend};
    const std::array<std::size_t,14> sizes{sizeof(s),sizeof(config),sizeof(hooks),sizeof(dispatch),sizeof(math),
        sizeof(s.room),sizeof(s.fdn),sizeof(s.fdn.predelay),sizeof(s.fdn.early),
        sizeof(FilterPairPrepareState),sizeof(FilterPairPrepareState),sizeof(s.flagGains),sizeof(s.postGains),sizeof(s.selectedSend)};
    for(unsigned i=0;i<spans.size();++i) {
        if(!ar::addressSpan(addresses[i],sizes[i],spans[i]))return false;
        for(unsigned j=0;j<i;++j)if(ar::overlap(spans[i],spans[j]))return false;
    }
    const std::array<const void*,2> contexts{hooks.context,math.context};
    for(const void* context:contexts)if(context) {
        ar::AddressSpan point;if(!ar::addressSpan(context,1,point))return false;
        for(const auto span:spans)if(ar::overlap(point,span))return false;
    }
    return true;
}

float floor32(float x) noexcept {float y;asm volatile("frintm %s0, %s1":"=w"(y):"w"(x));return y;}
float round32(float x) noexcept {float y;asm volatile("frinta %s0, %s1":"=w"(y):"w"(x));return y;}
bool floorUnsigned(float x,std::uint32_t& value) noexcept {
    if(!ar::finite(x)||!(x>=0.f&&x<4294967296.f))return false;
    asm volatile("fcvtmu %w0, %s1":"=r"(value):"w"(x));return true;
}
bool floorSigned(float x,std::int32_t& value) noexcept {
    if(!ar::finite(x)||!(x>=-2147483648.f&&x<2147483648.f))return false;
    asm volatile("fcvtms %w0, %s1":"=r"(value):"w"(x));return true;
}
bool roundSigned(float x,std::int32_t& value) noexcept {
    if(!ar::finite(x)||!(x>=-2147483648.f&&x<2147483648.f))return false;
    asm volatile("fcvtas %w0, %s1":"=r"(value):"w"(x));return true;
}
std::int32_t signedWord(std::uint32_t value) noexcept {
    std::int32_t out;std::memcpy(&out,&value,4);return out;
}
float maxFinite(float x,float y) noexcept {
    if(x==0.f&&y==0.f)return ar::fromBits(ar::bits(x)&ar::bits(y));
    return x>y?x:y;
}

bool clock(room::PhysicalGain& gain) noexcept {
    const auto& t=gain.timing;
    if(!ar::finite(t.sampleRate)||!ar::finite(t.smoothingMilliseconds))return false;
    const float a=ar::mul(t.sampleRate,ar::fromBits(0x3a83126fu));
    const float duration=ar::mul(a,t.smoothingMilliseconds);
    if(!ar::finite(a)||!ar::finite(duration))return false;
    const float n=floor32(duration),r=::fmodf(n,32.f),plus=ar::add(n,32.f);
    if(!ar::finite(n)||!ar::finite(r)||!ar::finite(plus))return false;
    const float gap=ar::sub(r<16.f?n:plus,r);
    if(!ar::finite(gap))return false;
    const float count=round32(gap);if(!ar::finite(count))return false;
    gain.value.remainingSamples=count;return true;
}
bool schedule(room::PhysicalGain& gain,float target) noexcept {
    if(!ar::finite(gain.value.target)||!ar::finite(target))return false;
    const float gap=ar::sub(gain.value.target,target);if(!ar::finite(gap))return false;
    if(!(std::fabs(gap)>ar::gainEpsilon))return true;
    gain.value.target=target;return clock(gain);
}
bool panTarget(room::PhysicalGain& gain,float pan,float scale) noexcept {
    if(!ar::finite(gain.value.target))return false;
    //1774ef8/4f68 compare fused OLD-target minus pan*scale, BEFORE separately
    // rounded target multiplication. Generic schedule(roundedTarget) differs.
    const float gap=std::fma(-pan,scale,gain.value.target);
    if(!ar::finite(gap))return false;
    if(!(std::fabs(gap)>ar::gainEpsilon))return true;
    const float target=ar::mul(pan,scale);if(!ar::finite(target))return false;
    gain.value.target=target;return clock(gain);
}
bool snap(room::PhysicalGain& gain,float target,float fs) noexcept {
    gain.timing.sampleRate=fs;
    if(!ar::finite(target)||!ar::finite(gain.value.target))return false;
    const float gap=ar::sub(gain.value.target,target);if(!ar::finite(gap))return false;
    if(std::fabs(gap)>ar::gainEpsilon)gain.value.target=target;
    gain.value.current=gain.value.target;gain.value.remainingSamples=0.f;return true;
}
bool snapExisting(room::PhysicalGain& gain,float fs) noexcept {
    gain.timing.sampleRate=fs;
    if(!ar::finite(gain.value.target))return false;
    gain.value.current=gain.value.target;gain.value.remainingSamples=0.f;return true;
}

bool predelay(WidePrepareState& s,float fs,float factor,float control) noexcept {
    const float bounded=control>1.f?control:1.f;
    const float shifted=ar::add(bounded,ar::fromBits(0x3faa9fbeu));
    const float samples=ar::mul(factor,shifted);std::uint32_t count;
    s.predelaySourceFs=fs;
    if(!ar::finite(shifted)||!floorUnsigned(samples,count))return false;
    count=count>32u?count:32u;
    auto& p=s.fdn.predelay;p.active=0;p.delaySamples={count,count};
    if(!snap(p.gains[0],1.f,fs)||!snap(p.gains[1],0.f,fs))return false;
    p.pending=false;return true; // head/history not yet reset on this path.
}
bool diffusers(WidePrepareState& s,float fs) noexcept {
    constexpr std::array<std::uint32_t,4> words{0x3b399913u,0x3ac91080u,0x3a798fa3u,0x3994e5d6u};
    for(unsigned j=0;j<4;++j) {
        const float samples=ar::mul(fs,ar::fromBits(words[j]));std::int32_t count;
        if(!floorSigned(samples,count))return false;
        count=count<255?count:255;
        const std::int64_t read=256-std::int64_t(count);
        // No invented min1/mask: Source read256 is outside the process owner's
        // admitted index domain, hence an explicit unsupported preparation.
        if(read<0||read>=256)return false;
        auto& d=s.room.network.diffusers[j];d.writeIndex=0;d.readIndex=std::int32_t(read);
        std::memset(d.ring.data(),0,d.ring.size()*sizeof(float));
    }
    return true;
}
bool modulated(WidePrepareState& s,float fs,float factor,float reciprocal) noexcept {
    const float minimum=ar::mul(32000.f,reciprocal),scale=ar::mul(1000.f,reciprocal);
    if(!ar::finite(minimum)||!ar::finite(scale))return false;
    for(unsigned which=0;which<2;++which) {
        const float base=s.fdn.delayMilliseconds[which?7:0];
        if(!ar::finite(base))return false;
        const float shifted=ar::add(base,ar::fromBits(0x3faa9fbeu));
        auto& delay=s.room.network.modulated[which];
        delay.sampleRate=fs;delay.minimumMilliseconds=minimum;
        const float selected=maxFinite(shifted,minimum);
        const float product=ar::mul(factor,selected),rounded=round32(product);
        const float result=ar::mul(rounded,scale);
        if(!ar::finite(shifted)||!ar::finite(product)||!ar::finite(rounded)||!ar::finite(result))return false;
        delay.delayMilliseconds=result;
        delay.writeIndex=0;std::memset(delay.ring.data(),0,delay.ring.size()*sizeof(float));
    }
    return true;
}
bool headsAndDamping(WidePrepareState& s,float factor,float reciprocal) noexcept {
    std::array<std::uint32_t,6> sums;std::uint32_t sum=0;
    for(unsigned j=0;j<6;++j) {
        const float time=s.fdn.delayMilliseconds[j+1];std::int32_t count;
        if(!ar::finite(time)||!roundSigned(ar::mul(factor,time),count))return false;
        sum+=static_cast<std::uint32_t>(count);sums[j]=sum;
    }
    std::array<std::int32_t,6> reads,writes;
    writes[0]=262144;
    for(unsigned j=1;j<6;++j)writes[j]=signedWord(262144u-128u*j-sums[j-1]);
    for(unsigned j=0;j<6;++j)reads[j]=signedWord(262080u-128u*j-sums[j]);
    for(unsigned j=0;j<6;++j)
        if(reads[j]<0||reads[j]>262144||writes[j]<0||writes[j]>262144)return false;
    auto& n=s.room.network;
    n.writeHeads=writes;n.readHeads=reads;
    std::memset(n.largeRing.data(),0,n.largeRing.size()*sizeof(float));
    for(auto& d:n.damping) {
        d.sampleRate=reciprocal; // actual scale F+28*j, not a Fs-units claim.
        d.previousIntermediate=0.f;d.previousInput=0.f;d.previousOutput=0.f;
    }
    return true;
}
bool settleDecay(WidePrepareState& s) noexcept {
    // Explicit repeated wide-prepare sequence5460..5610, BEFORE resetFDN.
    for(unsigned j=0;j<8;++j)
        if(!snap(s.room.network.decay[j],s.fdn.gainCache[j],ar::fromBits(0x473b8000u)))return false;
    return true;
}
bool postPrepare(WidePrepareState& s) noexcept {
    // Actual177767c. Currents are NOT snapped by this later scheduler.
    const bool f0=s.flags[0]!=0,f1=s.flags[1]!=0;
    if(f0||f1) {
        if(!schedule(s.postGains[0],s.cachedMainLevels[f0&&f1?0:1])
           ||!schedule(s.postGains[1],1.f)||!schedule(s.postGains[2],0.f))return false;
    } else if(!schedule(s.postGains[1],0.f)||!schedule(s.postGains[2],1.f))return false;
    return true;
}
} // namespace

bool prepareWide(WidePrepareState& s,WidePrepareConfig& config,const WidePrepareHooks& hooks,
                 const FilterDispatch& dispatch,const FilterMath& math) noexcept {
    if(!hooks.base||!hooks.channel||!hooks.prework||!hooks.finish
       ||!storage(s,config,hooks,dispatch,math))return false;
    if(!hooks.base(hooks.context,s,config)||!storage(s,config,hooks,dispatch,math))return false;
    const float fs=config.sampleRate; // actual4ea8, AFTER opaque base17764b0.
    if(!ar::finite(fs)||!(fs>0.f))return false;
    if(!hooks.channel(hooks.context,0,fs,s)||!hooks.channel(hooks.context,1,fs,s)
       ||!storage(s,config,hooks,dispatch,math))return false;

    const float dryScale=s.controls.dryScale;
    const float dryPan=s.controls.dryPan;
    s.cachedDryPan=dryPan;s.cachedDryScale=dryScale;
    if(!ar::finite(dryScale)||!ar::finite(dryPan))return false;
    const float rightCandidate=std::fma(dryPan,ar::fromBits(0x3c23d70au),1.f);
    const float leftCandidate=std::fma(-dryPan,ar::fromBits(0x3c23d70au),1.f);
    if(!ar::finite(rightCandidate)||!ar::finite(leftCandidate))return false;
    const float right=rightCandidate<1.f?rightCandidate:1.f;
    const float left=leftCandidate<1.f?leftCandidate:1.f;
    if(!panTarget(s.room.dryLeft,left,dryScale)||!panTarget(s.room.dryRight,right,dryScale))return false;
    if(!snapExisting(s.room.wetLeft,fs)||!snapExisting(s.room.wetRight,fs))return false;

    // Source500c..5034: ten VALUE snapshots in load order. Copying controls
    // would copy references, allowing later helper/provider writes to change
    // the intended earlier values. No control reference is read below here.
    const float predelayInput=s.controls.predelay;
    const float diffusionInput=s.controls.diffusion;
    const float earlyFeedbackInput=s.controls.earlyFeedback;
    const float decayInput=s.controls.decay;
    const float firstValueInput=s.controls.firstValue;
    const float firstGainInput=s.controls.firstGain;
    const float secondValueInput=s.controls.secondValue;
    const float secondGainInput=s.controls.secondGain;
    const float phaseRateInput=s.controls.phaseRate;
    const float depthInput=s.controls.depth;
    if(!ar::finite(predelayInput)||!ar::finite(diffusionInput)
       ||!ar::finite(earlyFeedbackInput)||!ar::finite(decayInput)
       ||!ar::finite(firstValueInput)||!ar::finite(firstGainInput)
       ||!ar::finite(secondValueInput)||!ar::finite(secondGainInput)
       ||!ar::finite(phaseRateInput)||!ar::finite(depthInput))return false;
    auto& n=s.room.network;n.diffusion=diffusionInput;n.earlyFeedback=earlyFeedbackInput;
    const float factor=ar::mul(fs,ar::fromBits(0x3a83126fu));
    if(!ar::finite(factor)||!predelay(s,fs,factor,predelayInput)||!diffusers(s,fs))return false;
    if(!room::prepareEarly(s.fdn.early,fs,s.earlyTables.timesLeft,s.earlyTables.weightsLeft,
                            s.earlyTables.timesRight,s.earlyTables.weightsRight))return false;
    s.fdn.sampleRate=fs;n.depth=depthInput;s.fdn.decayParameter=decayInput;
    s.modulationSourceFs=fs;s.modulationSourceRate=phaseRateInput;
    const float rateProduct=ar::mul(phaseRateInput,ar::fromBits(0x43490fdbu));
    const float reciprocal=ar::div(1.f,fs);
    n.phaseIncrement=ar::mul(rateProduct,reciprocal);
    if(!ar::finite(rateProduct)||!ar::finite(reciprocal)||!ar::finite(n.phaseIncrement))return false;
    // Current R6 VA4f22e10: lastLFO1 is bf000001, not a second -.5 literal.
    n.phase={ar::fromBits(0x00000000u),ar::fromBits(0x40490fdbu)};
    n.lastEndpoint={ar::fromBits(0xbf000000u),ar::fromBits(0xbf000001u)};
    if(!modulated(s,fs,factor,reciprocal)||!headsAndDamping(s,factor,reciprocal)
       ||!prepareFirstGroup(s.fdn,firstValueInput,firstGainInput)
       ||!prepareSecondGroup(s.fdn,secondValueInput,secondGainInput))return false;
    // Both actual decay calls: ordinary may be inhibited; explicit force
    // clears the existing dampingBlend alias, then recomputes all eight.
    if(!prepareDecay(s.fdn,s.fdn.decayParameter)||!forceDecay(s.fdn,s.fdn.decayParameter)
       ||!settleDecay(s)||!resetFDN(s.fdn))return false;
    if(!prepareFilterPair(*s.filtersInCallOrder[0],fs,dispatch,math)
       ||!prepareFilterPair(*s.filtersInCallOrder[1],fs,dispatch,math))return false;

    s.room.current=s.room.requested;
    if(!snap(s.room.dryMaster,s.room.requested==0?1.f:0.f,fs)
       ||!snap(s.room.wetMaster,s.room.requested==1?1.f:0.f,fs))return false;
    // Actual56c4 clears only the two128-float alignment rings, not head/lag,
    // branch, requested/current fields or the transition byte.
    std::memset(s.room.alignment.left.data(),0,s.room.alignment.left.size()*sizeof(float));
    std::memset(s.room.alignment.right.data(),0,s.room.alignment.right.size()*sizeof(float));
    if(!snap(s.flagGains[0],s.flags[0]?1.f:0.f,fs)
       ||!snap(s.flagGains[1],s.flags[1]?1.f:0.f,fs)
       ||!snap(s.postGains[0],s.cachedMainLevels[0],fs)
       ||!snap(s.postGains[1],1.f,fs)||!snap(s.postGains[2],0.f,fs)
       ||!snap(s.selectedSend,0.f,fs)||!postPrepare(s))return false;
    if(!hooks.prework(hooks.context,1u,s))return false; //582c,actual1765e20.
    return hooks.finish(hooks.context,s); //5830..5888 is an opaque OWN hook.
}
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
