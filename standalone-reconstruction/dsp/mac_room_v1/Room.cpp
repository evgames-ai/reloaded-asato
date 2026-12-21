#include "Room.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace reloaded::dsp::experimental::mac_room_v1 {
namespace {
namespace ar = ::reloaded::dsp::experimental::mac_cab_v1;
constexpr std::size_t blockBytes=roomBlockSize*sizeof(float);

template<class Range> bool finiteRange(const Range& values) noexcept {
    for(float x:values)if(!ar::finite(x))return false;
    return true;
}
bool finiteStereo(const RoomStereoBlock& values) noexcept {
    return finiteRange(values.left)&&finiteRange(values.right);
}
bool finiteGain(const PhysicalGain& gain) noexcept {
    return ar::finite(gain.value.current)&&ar::finite(gain.value.target)
        &&ar::finite(gain.value.remainingSamples);
}
bool finiteInput(const float* values) noexcept {
    for(unsigned i=0;i<roomBlockSize;++i)if(!ar::finite(values[i]))return false;
    return true;
}
bool blockSpan(const float* p,ar::AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p)&(alignof(float)-1u))
        &&ar::addressSpan(p,blockBytes,span);
}
bool networkStorage(const RoomNetworkState& state,const RoomProviders& providers,
                    const RoomWork& work) noexcept {
    ar::AddressSpan s,p,w;
    return ar::addressSpan(&state,sizeof(state),s)
        &&ar::addressSpan(&providers,sizeof(providers),p)
        &&ar::addressSpan(&work,sizeof(work),w)
        &&!ar::overlap(s,p)&&!ar::overlap(s,w)&&!ar::overlap(p,w);
}
bool networkConfiguration(const RoomNetworkState& state,
                          const RoomProviders& providers) noexcept {
    if(!providers.predelay||!providers.early||!providers.wave)return false;
    if(!ar::finite(state.phaseIncrement)||!finiteRange(state.phase)
       ||!finiteRange(state.lastEndpoint)||!ar::finite(state.depth)
       ||!ar::finite(state.spread)||!ar::finite(state.dampingBlend)
       ||!ar::finite(state.earlyScale)||!ar::finite(state.lateScale)
       ||!ar::finite(state.diffusion)||!ar::finite(state.earlyFeedback)
       ||!finiteRange(state.inputWeights)||!finiteRange(state.outputLeft)
       ||!finiteRange(state.outputRight))return false;
    for(const auto& row:state.matrix)if(!finiteRange(row))return false;
    for(unsigned j=0;j<6;++j)
        if(state.readHeads[j]<0||state.readHeads[j]>std::int32_t(roomLargeRingSize)
           ||state.writeHeads[j]<0||state.writeHeads[j]>std::int32_t(roomLargeRingSize))
            return false;
    for(const auto& delay:state.modulated)
        if(!ar::finite(delay.sampleRate)||!ar::finite(delay.delayMilliseconds)
           ||!ar::finite(delay.minimumMilliseconds)||delay.writeIndex<0
           ||delay.writeIndex>std::int32_t(roomModulatedRingSize))return false;
    for(const auto& diffuser:state.diffusers)
        if(!ar::finite(diffuser.coefficient)||diffuser.writeIndex<0
           ||diffuser.writeIndex>=256||diffuser.readIndex<0||diffuser.readIndex>=256)
            return false;
    for(const auto& gain:state.decay)if(!finiteGain(gain))return false;
    // The primitive also validates its actually used recurrence coefficients,
    // states and outputs. Unused timing/default fields are not inferred here.
    return true;
}
bool monoChecked(RoomBlock& values,PhysicalGain& gain) noexcept {
    ar::mono32(values.data(),gain);
    return finiteRange(values)&&finiteGain(gain);
}
bool stereoChecked(RoomStereoBlock& values,PhysicalGain& gain) noexcept {
    ar::stereo32(values.left.data(),values.right.data(),gain);
    return finiteStereo(values)&&finiteGain(gain);
}

// FMAXNM in the finite domain, including its positive-zero tie result.
float maxFinite(float a,float b) noexcept {
    if(a==0.f&&b==0.f)return ar::fromBits(ar::bits(a)&ar::bits(b));
    return a>b?a:b;
}
std::int32_t signedBits(std::uint32_t word) noexcept {
    std::int32_t result;std::memcpy(&result,&word,sizeof(result));return result;
}
bool signedRingIndex(std::uint32_t word,unsigned& index) noexcept {
    // Actual signed-remainder sequence; negative results are unsupported,
    // never silently mapped to unsigned ring cells.
    const auto remainder=signedBits(word)%std::int32_t(roomModulatedRingSize);
    if(remainder<0)return false;
    index=static_cast<unsigned>(remainder);return true;
}

// 1766f44..1767390. The phase endpoint and the emitted32-step recurrence are
// distinct. The first sample uses the FIRST stepped value, not the old one.
bool modulatedRead(RoomNetworkState& state,unsigned which,
                   const RoomProviders& providers,RoomWork& work,
                   RoomBlock& destination) noexcept {
    auto& delay=state.modulated[which];
    const float sum=ar::add(state.phaseIncrement,state.phase[which]);
    if(!ar::finite(sum))return false;
    const float phase=std::fmod(sum,ar::fromBits(0x40c90fdbu));
    if(!ar::finite(phase))return false;
    state.phase[which]=phase; // Before the opaque one-float provider call.
    float wave=std::numeric_limits<float>::quiet_NaN();
    if(!providers.wave(providers.waveContext,phase,wave)||!ar::finite(wave))return false;
    const float endpoint=std::fma(wave,.5f,-.5f);
    if(!ar::finite(endpoint))return false;
    float step=state.lastEndpoint[which];
    state.lastEndpoint[which]=endpoint;
    const float delta=ar::sub(endpoint,step);
    const float halfSpread=ar::mul(state.spread,.5f);
    if(!ar::finite(delta)||!ar::finite(halfSpread))return false;
    for(unsigned n=0;n<roomBlockSize;++n) {
        step=std::fma(delta,.03125f,step);
        work.offsets[n]=std::fma(step,state.depth,halfSpread);
        if(!ar::finite(step)||!ar::finite(work.offsets[n]))return false;
    }
    const auto initial=static_cast<std::uint32_t>(delay.writeIndex)+16383u;
    for(unsigned n=0;n<roomBlockSize;++n) {
        const float added=ar::add(work.offsets[n],delay.delayMilliseconds);
        if(!ar::finite(added))return false;
        const float clamped=maxFinite(added,delay.minimumMilliseconds);
        const float milliseconds=ar::mul(clamped,ar::fromBits(0x3a83126fu));
        const float samplePosition=ar::mul(milliseconds,delay.sampleRate);
        if(!ar::finite(milliseconds)||!ar::finite(samplePosition))return false;
        const float floorPosition=std::floor(samplePosition);
        if(!(floorPosition>=-2147483648.f&&floorPosition<2147483648.f))return false;
        const auto integral=static_cast<std::int32_t>(floorPosition);
        // FNMSUB is exact-product-minus-floor, NOT rounded(t)-floor(t).
        const float fraction=std::fma(milliseconds,delay.sampleRate,-floorPosition);
        const std::uint32_t base=initial+n-static_cast<std::uint32_t>(integral);
        unsigned a,b;
        if(!ar::finite(fraction)||!signedRingIndex(base,a)
           ||!signedRingIndex(base+1u,b))return false;
        const float previous=delay.ring[a],next=delay.ring[b];
        if(!ar::finite(previous)||!ar::finite(next))return false;
        const float difference=ar::sub(previous,next);
        if(!ar::finite(difference))return false;
        destination[n]=std::fma(fraction,difference,next);
        if(!ar::finite(destination[n]))return false;
    }
    return true;
}

bool networkBody(RoomNetworkState& state,const RoomProviders& providers,
                 RoomWork& work) noexcept {
    // 17668e4: right+left is one FADD, then one FMUL by0.5.
    for(unsigned n=0;n<roomBlockSize;++n) {
        const float sum=ar::add(work.wet.right[n],work.wet.left[n]);
        work.mono[n]=ar::mul(sum,.5f);
    }
    if(!finiteRange(work.mono)
       ||!providers.predelay(providers.predelayContext,work.mono)
       ||!finiteRange(work.mono)
       ||!providers.early(providers.earlyContext,work.mono,work.earlyLeft,work.earlyRight)
       ||!finiteRange(work.mono)||!finiteRange(work.earlyLeft)
       ||!finiteRange(work.earlyRight))return false;

    // R1038 is held before the four actual allpass loops.
    const float heldDiffusion=state.diffusion;
    if(!processDiffuser32(work.mono.data(),work.diffused.data(),state.diffusers[0]))
        return false;
    for(unsigned j=1;j<4;++j)
        if(!processDiffuser32(work.diffused.data(),work.diffused.data(),state.diffusers[j]))
            return false;
    const float earlyFeedback=ar::mul(state.earlyFeedback,1.5f);
    if(!ar::finite(earlyFeedback))return false;
    for(unsigned n=0;n<roomBlockSize;++n) {
        const float difference=ar::sub(work.diffused[n],work.mono[n]);
        const float diffused=std::fma(difference,heldDiffusion,work.mono[n]);
        const float earlySum=ar::add(work.earlyRight[n],work.earlyLeft[n]);
        work.excitation[n]=std::fma(earlySum,earlyFeedback,diffused);
        if(!ar::finite(difference)||!ar::finite(diffused)||!ar::finite(earlySum)
           ||!ar::finite(work.excitation[n]))return false;
    }

    // 1766cd8..1766d18 explicitly clear Q before copy/math helper calls.
    work.output.left.fill(0.f);work.output.right.fill(0.f);
    for(unsigned j=0;j<6;++j) {
        if(!readRing32(state.largeRing.data(),roomLargeRingSize,state.readHeads[j],
                       work.tapped[j+1].data())||!finiteRange(work.tapped[j+1]))
            return false;
    }
    if(!modulatedRead(state,0,providers,work,work.tapped[0])
       ||!modulatedRead(state,1,providers,work,work.tapped[7]))return false;

    // 17673a8 bzero's full8x32 buffer before the output-tap accumulation.
    // The first matrix term is FMA with +0, not an initial FMUL.
    for(auto& row:work.feedback)row.fill(0.f);
    // Ascending J0..J7: each sample/channel has eight ordered FMADDs.
    for(unsigned j=0;j<roomTaps;++j)
        for(unsigned n=0;n<roomBlockSize;++n) {
            work.output.left[n]=std::fma(work.tapped[j][n],state.outputLeft[j],
                                         work.output.left[n]);
            work.output.right[n]=std::fma(work.tapped[j][n],state.outputRight[j],
                                          work.output.right[n]);
        }
    if(!finiteStereo(work.output))return false;

    for(unsigned row=0;row<roomTaps;++row)
        for(unsigned column=0;column<roomTaps;++column)
            for(unsigned n=0;n<roomBlockSize;++n)
                work.feedback[row][n]=std::fma(work.tapped[column][n],
                    state.matrix[row][column],work.feedback[row][n]);
    for(const auto& row:work.feedback)if(!finiteRange(row))return false;

    // 1767dc8: blend is held through all eight recurrence-filter passes.
    float heldBlend=state.dampingBlend;
    for(unsigned row=0;row<roomTaps;++row) {
        work.filtered=work.feedback[row];
        if(!processDamping32(work.filtered.data(),state.damping[row]))return false;
        for(unsigned n=0;n<roomBlockSize;++n) {
            const float difference=ar::sub(work.feedback[row][n],work.filtered[n]);
            work.feedback[row][n]=std::fma(heldBlend,difference,work.filtered[n]);
            if(!ar::finite(difference)||!ar::finite(work.feedback[row][n]))return false;
        }
    }
    for(unsigned row=0;row<roomTaps;++row) {
        // Old input weight precedes the physical gain call. First heldBlend
        // is retained from damping; subsequent rows have a fresh field load.
        const float oldWeight=state.inputWeights[row];
        if(!monoChecked(work.feedback[row],state.decay[row]))return false;
        const float scale=std::fma(-heldBlend,oldWeight,oldWeight);
        if(!ar::finite(scale))return false;
        for(unsigned n=0;n<roomBlockSize;++n) {
            work.feedback[row][n]=std::fma(work.excitation[n],scale,work.feedback[row][n]);
            if(!ar::finite(work.feedback[row][n]))return false;
        }
        if(row+1<roomTaps)heldBlend=state.dampingBlend;
    }
    for(unsigned j=0;j<6;++j)
        if(!writeRing32(state.largeRing.data(),roomLargeRingSize,state.writeHeads[j],
                        work.feedback[j+1].data()))return false;
    if(!writeRing32(state.modulated[0].ring.data(),roomModulatedRingSize,
                    state.modulated[0].writeIndex,work.feedback[0].data())
       ||!writeRing32(state.modulated[1].ring.data(),roomModulatedRingSize,
                      state.modulated[1].writeIndex,work.feedback[7].data()))return false;

    // 176838c..17684d0: separately rounded late FMUL, then early FMLA.
    for(unsigned n=0;n<roomBlockSize;++n) {
        const float lateLeft=ar::mul(work.output.left[n],state.lateScale);
        const float lateRight=ar::mul(work.output.right[n],state.lateScale);
        work.wet.left[n]=std::fma(work.earlyLeft[n],state.earlyScale,lateLeft);
        work.wet.right[n]=std::fma(work.earlyRight[n],state.earlyScale,lateRight);
        if(!ar::finite(lateLeft)||!ar::finite(lateRight)
           ||!ar::finite(work.wet.left[n])||!ar::finite(work.wet.right[n]))return false;
    }
    // Actual orderF2L/F2R/sharedGain, thenF1L/F1R/sharedGain.
    for(auto& pair:state.filters)
        if(!processBiquadPair32(work.wet.left.data(),work.wet.right.data(),pair))return false;
    return finiteStereo(work.wet);
}

bool shellStorage(float* left,float* right,const RoomState& state,
                  const RoomProviders& providers,const RoomWork& work) noexcept {
    ar::AddressSpan l,r,s,p,w;
    if(!blockSpan(left,l)||!blockSpan(right,r)
       ||!ar::addressSpan(&state,sizeof(state),s)
       ||!ar::addressSpan(&providers,sizeof(providers),p)
       ||!ar::addressSpan(&work,sizeof(work),w))return false;
    const std::array<ar::AddressSpan,5> spans{l,r,s,p,w};
    for(unsigned i=0;i<spans.size();++i)
        for(unsigned j=0;j<i;++j)if(ar::overlap(spans[i],spans[j]))return false;
    return true;
}
} // namespace

bool processRoomNetwork32(RoomNetworkState& state,const RoomProviders& providers,
                          RoomWork& work) noexcept {
    if(!networkStorage(state,providers,work)||!networkConfiguration(state,providers)
       ||!finiteStereo(work.wet))return false;
    return networkBody(state,providers,work);
}

bool advanceRoomAlignment32(RoomState& state,RoomWork& work) noexcept {
    ar::AddressSpan s,w;
    if(!ar::addressSpan(&state,sizeof(state),s)||!ar::addressSpan(&work,sizeof(work),w)
       ||ar::overlap(s,w))return false;
    auto& align=state.alignment;
    if(align.branch>1||align.head>=128||!finiteStereo(work.dry)||!finiteStereo(work.wet)
       ||!finiteRange(align.left)||!finiteRange(align.right))return false;
    auto& selected=align.branch==0?work.dry:work.wet;
    std::uint32_t head=align.head;
    for(unsigned n=0;n<roomBlockSize;++n) {
        align.left[head]=selected.left[n];align.right[head]=selected.right[n];
        const auto read=(head-align.lag)&127u;
        selected.left[n]=align.left[read];selected.right[n]=align.right[read];
        head=(head+1u)&127u;
    }
    align.head=head;return true;
}

bool completeRoomSelection(RoomState& state) noexcept {
    const auto old=state.current,next=state.requested;
    if(old>1||next>1||old==next)return true;
    auto& outgoing=old==0?state.dryMaster:state.wetMaster;
    auto& incoming=next==0?state.dryMaster:state.wetMaster;
    if(!finiteGain(outgoing)||!finiteGain(incoming))return false;
    const float difference=ar::sub(outgoing.value.target,outgoing.value.current);
    if(!ar::finite(difference))return false;
    if(!(std::fabs(difference)<=ar::gainEpsilon||outgoing.value.remainingSamples<=0.f))
        return true;
    state.current=next;state.transitionFlag=0;
    const float targetGap=ar::add(incoming.value.target,-1.f);
    if(!ar::finite(targetGap))return false;
    if(std::fabs(targetGap)<=ar::gainEpsilon)return true;
    return ar::scheduleTarget(incoming,1.f)!=ar::TargetResult::unsupported;
}

bool processRoom32(float* left,float* right,RoomState& state,
                   const RoomProviders& providers,RoomWork& work) noexcept {
    if(!shellStorage(left,right,state,providers,work)||!finiteInput(left)||!finiteInput(right)
       ||!finiteGain(state.dryMaster)||!finiteGain(state.wetMaster))return false;
    if(state.current==0&&(!finiteGain(state.dryLeft)||!finiteGain(state.dryRight)))return false;
    if(state.current==1&&(!finiteGain(state.wetLeft)||!finiteGain(state.wetRight)
       ||!networkConfiguration(state.network,providers)))return false;
    std::memcpy(work.dry.left.data(),left,blockBytes);
    std::memcpy(work.dry.right.data(),right,blockBytes);
    work.wet=work.dry;
    if(!advanceRoomAlignment32(state,work))return false;
    if(state.current==0) {
        if(!monoChecked(work.dry.left,state.dryLeft)
           ||!monoChecked(work.dry.right,state.dryRight))return false;
    } else if(state.current==1) {
        if(!monoChecked(work.wet.left,state.wetLeft)
           ||!monoChecked(work.wet.right,state.wetRight)
           ||!processRoomNetwork32(state.network,providers,work))return false;
    }
    // These clocks always advance once, independently of which case ran.
    if(!stereoChecked(work.dry,state.dryMaster)||!stereoChecked(work.wet,state.wetMaster))
        return false;
    for(unsigned n=0;n<roomBlockSize;++n) {
        work.output.left[n]=ar::add(work.wet.left[n],work.dry.left[n]);
        work.output.right[n]=ar::add(work.wet.right[n],work.dry.right[n]);
    }
    if(!finiteStereo(work.output)||!completeRoomSelection(state))return false;
    std::memcpy(left,work.output.left.data(),blockBytes);
    std::memcpy(right,work.output.right.data(),blockBytes);
    return true;
}
} // namespace reloaded::dsp::experimental::mac_room_v1
