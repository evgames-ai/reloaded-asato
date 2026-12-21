#pragma once
#include "RecoveredCompMono.hpp"
#include <cstring>

// Private oracle object ABI. Origin is the five-handler constructor5f7db0;
// audio89d0 receives+140 and wet9620 receives+3a8. Never app-linked.
namespace reloaded::oracle::comp_reference {
using namespace reloaded::dsp;
using namespace reloaded::dsp::compressor;
struct RawView {
    alignas(32) std::array<std::uint8_t,0x11c0> object{};
    static constexpr unsigned outer=0x140,wet=0x3a8,network=wet+0x810;
    template<class T> void put(unsigned offset,const T& value){std::memcpy(object.data()+offset,&value,sizeof(value));}
    template<class T> T get(unsigned offset)const{T value;std::memcpy(&value,object.data()+offset,sizeof(value));return value;}
    void putGain(unsigned offset,const GainState& s,const GainTiming& t){put(offset,t);put(offset+8,s);}
    void getGain(unsigned offset,GainState& s)const{s=get<GainState>(offset+8);}
    void putRing(unsigned offset,const RingDelay128State& s){put(offset,s.delaySamples);put(offset+4,s.writeIndex);put(offset+8,s.samples);}
    void getRing(unsigned offset,RingDelay128State& s)const{s.delaySamples=get<std::uint32_t>(offset);s.writeIndex=get<std::uint32_t>(offset+4);s.samples=get<std::array<float,128>>(offset+8);}
    explicit RawView(CompMonoState& s){
        const auto& model=compModelData();auto& w=s.wet;
        put(wet+0x40,w.fixedLevel);put(wet+0x88,w.tone);
        put(wet+0x598,w.lowerShelf);put(wet+0x594,w.lowerScale);putGain(wet+0x5bc,w.lowerLevel,w.shelfTiming);
        put(wet+0x740,w.upperShelf);put(wet+0x73c,w.upperScale);putGain(wet+0x764,w.upperLevel,w.shelfTiming);
        put(wet+0x7e8,w.highpass);put(wet+0x7e4,w.highpassScale);put(wet+0x80c,w.highpassAfterScale);
        put(wet+0x1e0,w.lowpass);put(wet+0x1dc,w.lowpassScale);put(wet+0x204,w.lowpassAfterScale);
        put(wet+0x208,std::uint8_t(w.eqBypassCurrent));put(wet+0x209,std::uint8_t(w.eqBypassRequested));put(wet+0x20a,std::uint8_t(w.eqBypassPending));
        putGain(wet+0x20c,w.filteredFade,w.eqFadeTiming);putGain(wet+0x220,w.dryFade,w.eqFadeTiming);putRing(wet+0x234,w.eqAlignment);
        put(network+0x58,model.network.inputFirst.data());put(network+0x60,model.network.recurrentFirst.data());
        put(network+0x68,model.network.inputSecond.data());put(network+0x70,model.network.recurrentSecond.data());
        put(network+0x78,model.network.output.data());put(network+0x80,model.network.biases.data());put(network+0x88,model.network.outputBias);
        put(network+0x90,model.scaleMatrix.data());put(network+0x98,model.scaleBias.data());put(network+0xa0,model.offsetMatrix.data());put(network+0xa8,model.offsetBias.data());
        put(network+0xb0,w.neural.condition.targetScale.data());put(network+0xb8,w.neural.condition.targetOffset.data());
        put(network+0xc0,w.neural.condition.currentScale.data());put(network+0xc8,w.neural.condition.currentOffset.data());
        put(network+0xd0,w.neural.recurrent.hidden.data());put(network+0xd8,w.neural.recurrent.scratch.data());
        put(network+0xe0,model.hyperWeights.data());put(network+0xe8,model.hyperBias.data());put(network+0xf0,w.neural.hyperScratch.data());
        put(network+0xf8,w.compression);put(network+0xfc,w.neural.features);
        putGain(outer+0xc0,s.bypassMagnitude,s.bypassMagnitudeTiming);putGain(outer+0xd4,s.bypassPolarity,s.bypassPolarityTiming);
        put(outer+0xbf8,s.wetInputLevel);put(outer+0xc00,s.blend);
        putGain(outer+0xc04,s.blendDry,s.blendTiming);putGain(outer+0xc18,s.blendWet,s.blendTiming);putRing(outer+0xc2c,s.blendAlignment);
        putGain(outer+0xe38,s.bypassFade,s.fadeTiming);putGain(outer+0xe4c,s.compressedFade,s.fadeTiming);
        put(outer+0xe60,s.requestedPath);put(outer+0xe64,s.currentPath);put(outer+0xe68,std::uint8_t(s.pending));
        put(outer+0xe70,s.alignment.delaySamples); // alignmentPath lies between delay and index.
        put(outer+0xe74,s.alignmentPath);put(outer+0xe78,s.alignment.writeIndex);put(outer+0xe7c,s.alignment.samples);
    }
    void read(CompMonoState& s)const{
        auto& w=s.wet;w.tone=get<Tone32State>(wet+0x88);
        w.fixedLevel=get<float>(wet+0x40);w.compression=get<float>(network+0xf8);
        w.lowerScale=get<float>(wet+0x594);w.upperScale=get<float>(wet+0x73c);
        w.highpassScale=get<float>(wet+0x7e4);w.highpassAfterScale=get<float>(wet+0x80c);
        w.lowpassScale=get<float>(wet+0x1dc);w.lowpassAfterScale=get<float>(wet+0x204);
        w.lowerShelf=get<Biquad32State>(wet+0x598);w.upperShelf=get<Biquad32State>(wet+0x740);
        w.highpass=get<Biquad32State>(wet+0x7e8);w.lowpass=get<Biquad32State>(wet+0x1e0);
        getGain(wet+0x5bc,w.lowerLevel);getGain(wet+0x764,w.upperLevel);getGain(wet+0x20c,w.filteredFade);getGain(wet+0x220,w.dryFade);
        getRing(wet+0x234,w.eqAlignment);w.eqBypassCurrent=get<std::uint8_t>(wet+0x208);w.eqBypassRequested=get<std::uint8_t>(wet+0x209);w.eqBypassPending=get<std::uint8_t>(wet+0x20a);
        w.neural.features=get<std::array<float,16>>(network+0xfc);
        getGain(outer+0xc0,s.bypassMagnitude);getGain(outer+0xd4,s.bypassPolarity);
        getGain(outer+0xc04,s.blendDry);getGain(outer+0xc18,s.blendWet);getRing(outer+0xc2c,s.blendAlignment);
        getGain(outer+0xe38,s.bypassFade);getGain(outer+0xe4c,s.compressedFade);
        s.requestedPath=get<std::uint32_t>(outer+0xe60);s.currentPath=get<std::uint32_t>(outer+0xe64);s.pending=get<std::uint8_t>(outer+0xe68);
        s.alignment.delaySamples=get<std::uint32_t>(outer+0xe70);s.alignment.writeIndex=get<std::uint32_t>(outer+0xe78);s.alignment.samples=get<std::array<float,128>>(outer+0xe7c);
    }
};
}
