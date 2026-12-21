#include "Channel.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::experimental::mac_cab_v1 {
namespace {
constexpr std::size_t audioBytes=blockSize*sizeof(float);

bool bufferSpan(const float* p,AddressSpan& span) noexcept {
    return !(reinterpret_cast<std::uintptr_t>(p)&(alignof(float)-1u))
        &&addressSpan(p,audioBytes,span);
}
template<class Range> bool finiteRange(const Range& range) noexcept {
    for(float x:range)if(!finite(x))return false;
    return true;
}
bool finiteBlock(const float* p) noexcept {
    for(unsigned i=0;i<blockSize;++i)if(!finite(p[i]))return false;
    return true;
}
bool finiteGain(const PhysicalGain& gain) noexcept {
    return finite(gain.value.current)&&finite(gain.value.target)
        &&finite(gain.value.remainingSamples);
}
bool ringAdmission(const float* left,const float* right,const ChannelState& state,
                   const ChannelWork& work) noexcept {
    AddressSpan l,r,s,w;
    if(!bufferSpan(left,l)||!bufferSpan(right,r)
       ||!addressSpan(&state,sizeof(state),s)||!addressSpan(&work,sizeof(work),w)
       ||overlap(l,r)||overlap(l,s)||overlap(l,w)||overlap(r,s)||overlap(r,w)
       ||overlap(s,w))return false;
    if(!finiteBlock(left)||!finiteBlock(right))return false;
    for(const auto& delay:state.delays)
        if(delay.head>=channelRingSize||!finiteRange(delay.left)
           ||!finiteRange(delay.right))return false;
    return true;
}
bool processAdmission(const float* left,const float* right,const ChannelState& state,
                      const ChannelIRViews& ir,const ChannelWork& work) noexcept {
    if(!ringAdmission(left,right,state,work))return false;
    for(const auto& gain:state.selection)if(!finiteGain(gain))return false;
    AddressSpan l,r,s,w,v;
    if(!bufferSpan(left,l)||!bufferSpan(right,r)
       ||!addressSpan(&state,sizeof(state),s)||!addressSpan(&work,sizeof(work),w)
       ||!addressSpan(&ir,sizeof(ir),v)||overlap(v,l)||overlap(v,r)
       ||overlap(v,s)||overlap(v,w))return false;
    if(state.current>=channelBanks)return true; // Source skip-cases branch.
    const auto& bank=state.banks[state.current];
    if(!finiteGain(bank.preRight)||!finiteGain(bank.sharedLevelPhase)
       ||!finiteGain(bank.merge)||!finiteGain(bank.panLeft)
       ||!finiteGain(bank.panRight))return false;
    std::array<AddressSpan,4> objects;
    unsigned count=0;
    for(const auto& view:ir[state.current]) {
        if(!view.ready||!view.fir||!view.loader||view.selector<0||view.selector>1)
            return false;
        AddressSpan f,g;
        if((reinterpret_cast<std::uintptr_t>(view.fir)&(alignof(ConvolutionState)-1u))
           ||(reinterpret_cast<std::uintptr_t>(view.loader)&(alignof(PhysicalGain)-1u))
           ||!addressSpan(view.fir,sizeof(*view.fir),f)
           ||!addressSpan(view.loader,sizeof(*view.loader),g))return false;
        const std::array<AddressSpan,2> parts{f,g};
        for(const auto span:parts) {
            if(overlap(span,l)||overlap(span,r)||overlap(span,s)||overlap(span,w)
               ||overlap(span,v))return false;
            for(unsigned i=0;i<count;++i)if(overlap(span,objects[i]))return false;
            objects[count++]=span;
        }
        if(!finiteGain(*view.loader))return false;
    }
    return true;
}

// CHANNEL_PROCESS_REVIEW:1769184..17692ac. All pairs run for each input sample,
// including banks whose FIR case is inactive. The read follows the write.
void advanceRings(const float* left,const float* right,ChannelState& state,
                  ChannelWork& work) noexcept {
    std::array<std::uint32_t,channelBanks> heads;
    for(unsigned k=0;k<channelBanks;++k)heads[k]=state.delays[k].head;
    for(unsigned i=0;i<blockSize;++i) {
        const float inLeft=left[i],inRight=right[i];
        for(unsigned k=0;k<channelBanks;++k) {
            auto& delay=state.delays[k];
            const std::uint32_t head=heads[k];
            delay.left[head]=inLeft;
            delay.right[head]=inRight;
            const std::uint32_t read=(head-delay.lag)&(channelRingSize-1u);
            work.bank[k].left[i]=delay.left[read];
            work.bank[k].right[i]=delay.right[read];
            heads[k]=(head+1u)&(channelRingSize-1u);
        }
    }
    for(unsigned k=0;k<channelBanks;++k)state.delays[k].head=heads[k];
}

// Keep the captured FIR-result block copy order, despite the disjoint-buffer
// admission making these moves numerically order-independent.
void copyConvolutionResult(float* destination,const ChannelBlock& result) noexcept {
    constexpr unsigned offsets[]={0,16,20,24,28,4,8,12};
    for(unsigned offset:offsets)
        std::memcpy(destination+offset,result.data()+offset,4*sizeof(float));
}
bool monoChecked(float* values,PhysicalGain& gain) noexcept {
    mono32(values,gain);
    return finiteBlock(values)&&finiteGain(gain);
}
bool stereoChecked(ChannelStereoBlock& values,PhysicalGain& gain) noexcept {
    stereo32(values.left.data(),values.right.data(),gain);
    return finiteRange(values.left)&&finiteRange(values.right)&&finiteGain(gain);
}
float* selectedBuffer(ChannelStereoBlock& values,std::int32_t selector) noexcept {
    return selector==0?values.left.data():values.right.data();
}

// Source case0/1/2 are the same graph at bases0/45c0/8b80. No IR prework,
// callback invocation, selector projection or hidden asset selection occurs.
bool processSelectedBank(ChannelBankState& state,const std::array<ChannelIRView,2>& ir,
                         ChannelStereoBlock& values,ChannelWork& work) noexcept {
    if(!monoChecked(values.right.data(),state.preRight))return false;
    for(unsigned i=0;i<2;++i) {
        // Stable selectors/table are explicit premises. Equal selectors use
        // the already-updated buffer on the second FIR, as the actual calls do.
        float* selected=selectedBuffer(values,ir[i].selector);
        if(!convolve32(selected,work.convolutionOutput.data(),*ir[i].fir))return false;
        copyConvolutionResult(selected,work.convolutionOutput);
        selected=selectedBuffer(values,ir[i].selector); // fresh logical slot
        if(!monoChecked(selected,*ir[i].loader))return false;
    }
    if(!stereoChecked(values,state.sharedLevelPhase))return false;
    // Root's shared envelope helper emits the direct31-FMA graph, with no
    // extra FMUL-by-one or implicit current snap on the running branch.
    render32(work.mergeEnvelope.data(),state.merge);
    if(!finiteRange(work.mergeEnvelope)||!finiteGain(state.merge))return false;
    mergeChannel32(values.right.data(),values.left.data(),work.mergeEnvelope.data());
    if(!finiteRange(values.right))return false;
    captureChannelSend32(state.roomSend.data(),values.left.data(),values.right.data());
    if(!finiteRange(state.roomSend))return false;
    return monoChecked(values.left.data(),state.panLeft)
        &&monoChecked(values.right.data(),state.panRight);
}
bool scheduled(PhysicalGain& gain,float target) noexcept {
    return scheduleTarget(gain,target)!=TargetResult::unsupported;
}
} // namespace

bool advanceChannelRings32(const float* left,const float* right,
                           ChannelState& state,ChannelWork& work) noexcept {
    if(!ringAdmission(left,right,state,work))return false;
    advanceRings(left,right,state,work);
    return true;
}

void mergeChannel32(float* right,const float* left,const float* envelope) noexcept {
    // Closed helper176a578: one FMADD(G_i,L_i,oldR_i), not MUL then ADD.
    for(unsigned i=0;i<blockSize;++i)
        right[i]=std::fma(envelope[i],left[i],right[i]);
}
void captureChannelSend32(float* send,const float* left,const float* right) noexcept {
    std::memcpy(send,left,audioBytes);
    //176a020 is oldDest+src. This send is deliberately captured before pan.
    for(unsigned i=0;i<blockSize;++i)send[i]=add(send[i],right[i]);
}
void sumChannelBanks32(ChannelWork& work) noexcept {
    //1769ae8..1769b5c: positive zero, then three ordered, separate FADDs.
    for(float& x:work.mixedOutput.left)x=0.f;
    for(unsigned k=0;k<channelBanks;++k)
        for(unsigned i=0;i<blockSize;++i)
            work.mixedOutput.left[i]=add(work.mixedOutput.left[i],work.bank[k].left[i]);
    for(float& x:work.mixedOutput.right)x=0.f;
    for(unsigned k=0;k<channelBanks;++k)
        for(unsigned i=0;i<blockSize;++i)
            work.mixedOutput.right[i]=add(work.mixedOutput.right[i],work.bank[k].right[i]);
}

bool completeChannelSelection(ChannelState& state) noexcept {
    // Source routes1769b60..1769de0: old clock is tested AFTER common gains.
    const auto old=state.current,next=state.requested;
    if(old>=channelBanks||next>=channelBanks||old==next)return true;
    const auto& previous=state.selection[old];
    if(!finiteGain(previous))return false;
    const float gap=sub(previous.value.target,previous.value.current);
    if(!finite(gap))return false;
    if(!(std::fabs(gap)<=gainEpsilon||previous.value.remainingSamples<=0.f))return true;
    auto& incoming=state.selection[next];
    if(!finiteGain(incoming))return false;
    state.current=next;
    state.transitionFlag=0;
    const float targetGap=add(incoming.value.target,-1.f);
    if(!finite(targetGap))return false;
    // Preserve the old target/count exactly when already within epsilon.
    if(std::fabs(targetGap)<=gainEpsilon)return true;
    return scheduled(incoming,1.f);
}

bool processChannel32(float* left,float* right,ChannelState& state,
                      const ChannelIRViews& ir,ChannelWork& work) noexcept {
    if(!processAdmission(left,right,state,ir,work))return false;
    advanceRings(left,right,state,work);
    // Fresh-source dispatches after calls reduce to this single case only
    // under the explicit stable-current/nonalias/no-callback premises.
    const auto current=state.current;
    if(current<channelBanks
       &&!processSelectedBank(state.banks[current],ir[current],work.bank[current],work))
        return false;
    for(unsigned k=0;k<channelBanks;++k)
        if(!stereoChecked(work.bank[k],state.selection[k]))return false;
    sumChannelBanks32(work);
    if(!finiteRange(work.mixedOutput.left)||!finiteRange(work.mixedOutput.right))return false;
    if(!completeChannelSelection(state))return false;
    // OWN staged-output admission: failures latch upstream, with caller audio
    // untouched. Earlier rings/FIR/gain/send/transition writes are not rolled back.
    std::memcpy(left,work.mixedOutput.left.data(),audioBytes);
    std::memcpy(right,work.mixedOutput.right.data(),audioBytes);
    return true;
}

bool scheduleChannelPanTargets(ChannelBankState& bank,float cachedPan,bool stereo) noexcept {
    //17780d0..17784dc, Q=U+40. Arguments are physical cached values, not public.
    if(stereo) {
        const float halfPower=fromBits(0x3f353bf3u);
        return scheduled(bank.panLeft,halfPower)&&scheduled(bank.panRight,halfPower)
            &&scheduled(bank.preRight,1.f)&&scheduled(bank.merge,0.f);
    }
    if(!finite(cachedPan))return false;
    if(!scheduled(bank.preRight,0.f)||!scheduled(bank.merge,1.f))return false;
    const float t=mul(cachedPan,.5f);
    const std::array<float,2> q{sub(.5f,t),add(t,.5f)};
    const float quadratic=fromBits(0xbf54efbdu),linear=fromBits(0x3fea77deu);
    std::array<float,2> gains;
    for(unsigned i=0;i<2;++i) {
        const float squared=mul(q[i],q[i]);
        const float second=mul(squared,quadratic);
        gains[i]=std::fma(linear,q[i],second);
        if(!finite(q[i])||!finite(squared)||!finite(second)||!finite(gains[i]))return false;
    }
    bank.cachedPanGains=gains;
    return scheduled(bank.panLeft,gains[0])&&scheduled(bank.panRight,gains[1]);
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
