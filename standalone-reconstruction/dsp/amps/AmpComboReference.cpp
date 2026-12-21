#include "RecoveredAmpCombo.hpp"
#include "RecoveredAmpPower.hpp"
#include "AmpFarLiteralReference.hpp"
#include <iostream>
using namespace reloaded::dsp;
using namespace reloaded::dsp::amps;
struct Case {AmpComboState state;std::array<float,32> samples;std::uint32_t blocks,requestAt;float selector;};
#ifdef AMP_COMBO_X86
#include "LeadMonoRawView.hpp"
struct Raw {
    alignas(32) std::array<std::uint8_t,0x3600> object {};
    reloaded::oracle::amp_reference::LeadMonoRawView lead;
    template<class T>void put(unsigned at,T value){std::memcpy(object.data()+0x600+at,&value,sizeof(value));}
    template<class T>T get(unsigned at){T value;std::memcpy(&value,object.data()+0x600+at,sizeof(value));return value;}
    void gain(unsigned at,const GainState& value,const GainTiming& timing) {
        put(at,timing.sampleRate);put(at+4,timing.smoothingMilliseconds);put(at+8,value.current);
        put(at+12,value.target);put(at+16,value.remainingSamples);
    }
    template<class Model,class State>
    void neural(unsigned at,unsigned base,unsigned hyper,const Model& m,State& s) {
        put(at+base+0x18,m.network.input.data());put(at+base+0x20,m.network.recurrentFirst.data());
        put(at+base+0x28,m.network.inputUpper.data());put(at+base+0x30,m.network.recurrentUpper.data());
        put(at+base+0x38,m.network.output.data());put(at+base+0x40,m.network.biases.data());put(at+base+0x48,m.network.outputBias);
        put(at+base+0x50,m.scaleMatrix.data());put(at+base+0x58,m.scaleBias.data());
        put(at+base+0x60,m.offsetMatrix.data());put(at+base+0x68,m.offsetBias.data());
        put(at+base+0x70,s.condition.targetScale.data());put(at+base+0x78,s.condition.targetOffset.data());
        put(at+base+0x80,s.condition.currentScale.data());put(at+base+0x88,s.condition.currentOffset.data());
        put(at+base+0x90,s.recurrent.hidden.data());put(at+base+0x98,s.recurrent.scratch.data());
        put(at+hyper,m.hyperWeights.data());put(at+hyper+8,m.hyperBias.data());put(at+hyper+16,s.hyperScratch.data());
    }
    explicit Raw(AmpComboState& s):lead(s.lead) {
        auto* inner=object.data()+0x600;
        std::memcpy(inner+0xfb0,lead.object.data(),lead.object.size());
        neural(0x270,0x100,0x1a0,d30ModelData(),s.clean.neural);
        neural(0x810,0x1c0,0x260,starModelData(),s.crunch.neural);
        std::memcpy(inner+0x428,s.clean.controls.data(),16);std::memcpy(inner+0x438,s.clean.neural.features.data(),64);
        std::memcpy(inner+0xa88,s.crunch.controls.data(),28);std::memcpy(inner+0xaa4,s.crunch.neural.features.data(),128);
        put(0x518,pow10ForAudio(-.75f));put(0x268,pow10ForAudio(.05f));put(0x4d0,s.clean.compensationGain);
        float input;std::uint32_t word=0xbee66667;std::memcpy(&input,&word,4);
        put(0xbc0,pow10ForAudio(input));put(0x808,pow10ForAudio(.15f));put(0xb7c,s.crunch.compensationGain);
        gain(0x200,s.clean.outputGain,s.clean.outputTiming);gain(0x214,s.clean.polarityGain,s.clean.polarityTiming);
        gain(0x7a0,s.crunch.outputGain,s.crunch.outputTiming);gain(0x7b4,s.crunch.polarityGain,s.crunch.polarityTiming);
        gain(0xf88,s.lead.shiftGain,s.lead.outputTiming);gain(0xf9c,s.lead.shiftPolarity,s.lead.polarityTiming);
        for(unsigned i=0;i<3;++i) {
            gain(0x28c8+i*20,s.modelFade[i],s.fadeTiming);
            put(0x2914+i*4,s.alignment[i].delaySamples);put(0x2920+i*4,s.alignment[i].writeIndex);
            std::memcpy(inner+0x292c+i*512,s.alignment[i].samples.data(),512);
        }
        put(0x2904,s.requestedModel);put(0x2908,s.currentModel);put(0x290c,s.modelTransition);
    }
    void read(AmpComboState& s) {
        auto* inner=object.data()+0x600;
        std::memcpy(lead.object.data(),inner+0xfb0,lead.object.size());lead.read(s.lead);
        std::memcpy(s.clean.neural.features.data(),inner+0x438,64);std::memcpy(s.crunch.neural.features.data(),inner+0xaa4,128);
        std::memcpy(&s.clean.outputGain,inner+0x208,12);std::memcpy(&s.clean.polarityGain,inner+0x21c,12);
        std::memcpy(&s.crunch.outputGain,inner+0x7a8,12);std::memcpy(&s.crunch.polarityGain,inner+0x7bc,12);
        std::memcpy(&s.lead.shiftGain,inner+0xf90,12);std::memcpy(&s.lead.shiftPolarity,inner+0xfa4,12);
        for(unsigned i=0;i<3;++i) {
            std::memcpy(&s.modelFade[i],inner+0x28d0+i*20,12);
            s.alignment[i].writeIndex=get<std::uint32_t>(0x2920+i*4);
            std::memcpy(s.alignment[i].samples.data(),inner+0x292c+i*512,512);
        }
        s.currentModel=get<std::uint32_t>(0x2908);s.requestedModel=get<std::uint32_t>(0x2904);
        s.modelTransition=get<std::uint32_t>(0x290c)&0xffu;
    }
};
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=4)throw std::runtime_error("Usage: AmpComboReference PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed combo corpus");
        std::ofstream output(argv[3],std::ios::binary);
#ifdef AMP_COMBO_X86
        static constexpr reloaded::oracle::Region regions[]{
#include "LeadMonoReferenceRegions.inc"
            {0x140596270,0x467,true},{0x140596d60,1566,true},{0x140596ab0,675,true},{0x14213f380,0xae,true},
            {0x140591900,553,true},{0x1405a4ff0,877,true},{0x140590c90,553,true},{0x1405a5b70,1229,true},
            {0x1405a5360,2064,true},{0x140595c60,0x1fb,true},{0x141642a0c,100,true},{0x145cdffc8,4,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
#endif
        for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)) {
            Case item;std::memcpy(&item,corpus.data()+at,sizeof(item));
            if(item.blocks>1024||item.state.currentModel>2||item.state.requestedModel>2)throw std::runtime_error("Combo bounds invalid");
            for(const auto& ring:item.state.alignment)if(ring.writeIndex>127)throw std::runtime_error("Ring bounds invalid");
#ifdef AMP_COMBO_X86
            Raw raw(item.state);float* samples=item.samples.data();
            using Process=void(__attribute__((ms_abi))*)(void*,float**);
            using Select=void(__attribute__((ms_abi))*)(void*,float);
            for(unsigned block=0;block<item.blocks;++block) {
                if(block==item.requestAt)reinterpret_cast<Select>(0x140595c60ull)(raw.object.data(),item.selector);
                reinterpret_cast<Process>(0x140596270ull)(raw.object.data()+0x600,&samples);
            }
            raw.read(item.state);
#else
            // Same leaf parameter bookkeeping as the independently qualified
            // raw callbacks; conditioning remains scheduled by the processor.
            setLeadMonoControls(item.state.lead.controls,item.state.lead);
            for(unsigned block=0;block<item.blocks;++block) {
                if(block==item.requestAt)requestAmpComboModel(item.selector,item.state);
                processAmpComboBlock32(item.samples.data(),item.state);
            }
#endif
            output.write(reinterpret_cast<const char*>(&item),sizeof(item));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
