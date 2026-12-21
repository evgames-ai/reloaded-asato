#include "RecoveredMacTapeSaturationAdapter.hpp"
#include "RecoveredMacTapeOuter.hpp"
#include "../../../amps/mac/RecoveredMacMonoGain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Tape neural adapter is selected only for the private Apple ARM64 profile"
#endif

namespace reloaded::dsp::timefx::tape {
namespace {
#include "../RecoveredTapeSaturationLiterals.inc"
void copyBits(float& target,const float& value) noexcept {std::memcpy(&target,&value,sizeof(float));}
bool reject(TapeProcessingContext& context) noexcept {rejectTapeProcessing(context);return false;}

// Accepted endpoint-only join12da3a53.../48words and literal expressions.
// Static constant initialization: no audio-thread lazy initialization/guard.
constexpr mac::ConditionerEndpoints fixedEndpoints{
    {{{-C145cdf9dc,-C145cdfb1c,C145cdfaa8,-C145cdfb34}},{{C145cdfae4,C145ce0610,C145cdfadc,C145ce05dc}},{{C145cdfb80,-C145cdfb00,C145cdfb60,C145cdfb04}}},
    {{{C145ce05d8,C145ce05b0,-C145cdf868,-C145cdf888}},{{-C145cdfa78,-C145cdf890,C145ce0590,C145ce05a4}},{{-C145cdfb90,C145ce05ac,C145cdf7fc,C145ce05a0}}},
    {{{-C145cdf884,C145ce0624,C145cdfa30,C145cdfb28}},{{C145ce05b4,-C145cdfb84,C145cdfa0c,C145cdfb3c}},{{-C145cdf910,-C145cdfb8c,C145cdf9c0,C145cdfb50}}},
    {{{C145cdf948,C145cdf8a0,-C145cdf84c,C145ce05c4}},{{C145cdf960,C145cdf8c0,C145ce0598,-C145cdf938}},{{C145cdf980,C145cdf8e0,C145ce058c,C145ce05c8}}}
};
}

namespace mac::binding {
NetworkModel gatherModel(const TapeSaturationArena& arena) noexcept {
    const auto& v=arena.values;NetworkModel result{};
    for(unsigned k=0;k<2;++k)for(unsigned q=0;q<6;++q)for(unsigned l=0;l<4;++l)
        copyBits(result.firstInput[k][q][l],v[24*k+4*q+l]);
    for(unsigned k=0;k<4;++k)for(unsigned q=0;q<6;++q)for(unsigned l=0;l<4;++l){
        copyBits(result.firstRecurrent[k][q][l],v[48+24*k+4*q+l]);
        copyBits(result.secondInput[k][q][l],v[144+24*k+4*q+l]);
        copyBits(result.secondRecurrent[k][q][l],v[240+24*k+4*q+l]);
    }
    for(unsigned k=0;k<4;++k)for(unsigned l=0;l<4;++l)
        copyBits(result.betweenStages[k][l],v[336+4*k+l]);
    for(unsigned l=0;l<4;++l)copyBits(result.finalProjection[l],v[356+l]);
    for(unsigned s=0;s<2;++s)for(unsigned k=0;k<4;++k)for(unsigned l=0;l<4;++l)
        copyBits(result.auxiliary[s][k][l],v[364+20*s+4*k+l]);
    for(unsigned s=0;s<2;++s)for(unsigned q=0;q<8;++q)for(unsigned l=0;l<4;++l)
        copyBits(result.bias[s][q][l],v[404+32*s+4*q+l]);
    return result;
}
NetworkState gatherState(const TapeSaturationArena& arena) noexcept {
    NetworkState result{};
    for(unsigned s=0;s<2;++s)for(unsigned l=0;l<4;++l){
        copyBits(result.A[s][l],arena.values[484+8*s+l]);
        copyBits(result.B[s][l],arena.values[468+8*s+l]);
    }
    return result;
}
void scatterState(const NetworkState& state,TapeSaturationArena& arena) noexcept {
    for(unsigned s=0;s<2;++s)for(unsigned l=0;l<4;++l){
        copyBits(arena.values[484+8*s+l],state.A[s][l]);
        copyBits(arena.values[468+8*s+l],state.B[s][l]);
    }
}
const ConditionerEndpoints& endpoints() noexcept {return fixedEndpoints;}
bool processArenaNetwork32(NetworkInputs32 input,Block32& output,TapeSaturationArena& arena) noexcept {
    const auto model=gatherModel(arena);auto state=gatherState(arena);Block32 rendered{};
    if(!processNetwork32(model,input,rendered,state))return false;
    scatterState(state,arena);output=rendered;return true;
}

bool processSourceGain32(float* audio,SourceGain20& source,TapeProcessingContext& context) noexcept {
    if(!validateTapeProcessing(context))return false;
    if(context.profile!=TapeProcessingProfile::experimentalMacPrimitives||!audio)return reject(context);
    if(!std::isfinite(source.current)||!std::isfinite(source.target)||!std::isfinite(source.remaining))
        return reject(context);
    Block32 staged{};
    for(unsigned i=0;i<32;++i){
        if(!std::isfinite(audio[i]))return reject(context);
        copyBits(staged[i],audio[i]);
    }
    GainState gain{source.current,source.target,source.remaining};
    amps::mac::processMonoGainBlock32(staged.data(),gain);
    if(!std::isfinite(gain.current)||!std::isfinite(gain.remainingSamples))return reject(context);
    for(float sample:staged)if(!std::isfinite(sample))return reject(context);
    // No hidden nonfinite coefficient can yield finite products at all32
    // consumed positions with finite inputs (zero*Inf also yields NaN).
    // Target/timing fields are never written. Earlier/later Tape stages are
    // outside this local publication boundary; FPSR is not transactional.
    for(unsigned i=0;i<32;++i)copyBits(audio[i],staged[i]);
    copyBits(source.current,gain.current);copyBits(source.remaining,gain.remainingSamples);
    return true;
}
}

bool processTapeMacSaturationBlock32(float* audio,TapeSaturationState& s,TapeSaturationArena& a,
                                   TapeProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(!validateTapeProcessing(context))return false;
    if(context.profile!=TapeProcessingProfile::experimentalMacPrimitives||!audio)return reject(context);
    if((s.dirty&255u)!=0){
        s.dirty&=~255u;loadRecoveredTapeSaturationWeights(a); // Existing OWN data load/32bank clear.
        mac::ConditionerValues values{};
        if(!mac::conditionDrive(s.drive,mac::binding::endpoints(),values))return reject(context);
        mac::NetworkState seeds{};seeds.A[0]=values.A0;seeds.A[1]=values.A1;
        seeds.B[0]=values.B0;seeds.B[1]=values.B1;mac::binding::scatterState(seeds,a);
        copyBits(s.previousDrive,values.previousDrive);copyBits(s.dcTarget,values.dcTarget);copyBits(s.dcCurrent,values.dcCurrent);
        s.dcCurrent=s.dcTarget;s.follower.rate=60;s.follower.envelope=0;
        setTapeSaturationFollowerTimes(s.follower,s.follower.attackMilliseconds,s.follower.releaseMilliseconds);
    }
    if(s.startupBlocks<15){if(s.startupBlocks==14){setTapeSourceGainTarget(s.wet,1);setTapeSourceGainTarget(s.dry,0);}++s.startupBlocks;}
    mac::outer::DriveResult drive;
    if(!mac::outer::drive32({s.drive,s.smoothing,s.previousDrive},drive))return reject(context);
    copyBits(s.previousDrive,drive.current); // Unscaled32-update endpoint.
    std::array<float,32> input,zero{},dry;
    for(unsigned j=0;j<32;++j){audio[j]=s.inputGain*audio[j];input[j]=C145ce1900*audio[j];dry[j]=audio[j];}
    mac::NetworkInputs32 inputs{};inputs.X=input;inputs.D=drive.scaled;inputs.Z=zero;
    mac::Block32 rendered{};
    if(!mac::binding::processArenaNetwork32(inputs,rendered,a))return reject(context);
    std::copy(rendered.begin(),rendered.end(),audio);
    mac::outer::DcInputs dcInput{{s.dcTarget,s.smoothing,s.dcCurrent},{}};
    std::copy_n(audio,32,dcInput.audio.begin());
    mac::outer::DcResult dc;
    if(!mac::outer::dc32(dcInput,dc))return reject(context);
    copyBits(s.dcCurrent,dc.current);std::copy(dc.audio.begin(),dc.audio.end(),audio);
    mac::outer::FilterInputs filterInput{s.dcFilter[3],s.dcFilter[4],s.dcFilter[5],s.dcFilter[0],s.dcFilter[1],{}};
    std::copy_n(audio,32,filterInput.audio.begin());
    mac::outer::FilterResult filter;
    if(!mac::outer::filter32(filterInput,filter))return reject(context);
    copyBits(s.dcFilter[0],filter.h0);copyBits(s.dcFilter[1],filter.h1);
    std::copy(filter.audio.begin(),filter.audio.end(),audio);
    for(unsigned j=0;j<32;++j)audio[j]=C145ce1720*audio[j];
    if(!mac::binding::processSourceGain32(audio,s.wet,context))return false;
    if(!mac::binding::processSourceGain32(dry.data(),s.dry,context))return false;
    float peak=0;
    for(unsigned j=0;j<32;++j){audio[j]=dry[j]+audio[j];peak=std::fmax(std::fabs(audio[j]),peak);}
    const float absolute=std::fabs(peak);
    const float c=absolute<=s.follower.envelope?s.follower.releaseCoefficient:s.follower.attackCoefficient;
    mac::outer::FollowerResult follower;
    if(!mac::outer::followerTail({absolute,c,s.follower.envelope},follower))return reject(context);
    copyBits(s.follower.envelope,follower.envelope);copyBits(s.follower.last,follower.last);
    for(unsigned j=0;j<32;++j)audio[j]=s.outputGain*audio[j];
    return true;
}
}
