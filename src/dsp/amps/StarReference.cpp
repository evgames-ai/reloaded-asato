#include "RecoveredStar.hpp"
#include "RecoveredAmpPower.hpp"
#include "AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp::amps;
static_assert(sizeof(StarModelData)==102468 && sizeof(StarNeuralState)==5696);
struct ChainCase {StarNeuralState state; std::array<float,7> controls; std::array<float,32> samples; std::uint32_t blocks,prepare;};
struct MonoCase {StarMonoState state; std::array<float,32> samples; std::uint32_t blocks,prepare;};
static_assert(sizeof(ChainCase)==5860 && sizeof(MonoCase)==6424);
#ifdef STAR_X86
struct RawView {
    alignas(32) std::array<std::uint8_t,0x374> object {};
    template<class T> void put(unsigned at,T value) {std::memcpy(object.data()+at,&value,sizeof(value));}
    template<class T> T get(unsigned at) {T value;std::memcpy(&value,object.data()+at,sizeof(value));return value;}
    RawView(StarModelData& m,StarNeuralState& s,bool loader=false) {
        put(0x1d8,m.network.input.data());put(0x1e0,m.network.recurrentFirst.data());
        put(0x1e8,m.network.inputUpper.data());put(0x1f0,m.network.recurrentUpper.data());
        put(0x1f8,m.network.output.data());put(0x200,m.network.biases.data());put(0x208,m.network.outputBias);
        put(0x210,m.scaleMatrix.data());put(0x218,m.scaleBias.data());
        put(0x220,m.offsetMatrix.data());put(0x228,m.offsetBias.data());
        put(0x230,s.condition.targetScale.data());put(0x238,s.condition.targetOffset.data());
        put(0x240,s.condition.currentScale.data());put(0x248,s.condition.currentOffset.data());
        put(0x250,loader?m.initialHidden.data():s.recurrent.hidden.data());put(0x258,s.recurrent.scratch.data());
        put(0x260,m.hyperWeights.data());put(0x268,m.hyperBias.data());put(0x270,s.hyperScratch.data());
    }
};
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=5)throw std::runtime_error("Usage: StarReference PE model|gain|chain|mono corpus output");
        const std::string mode=argv[2];const auto corpus=reloaded::oracle::readFile(argv[3]);
        std::ofstream output(argv[4],std::ios::binary);StarModelData model {};
#ifdef STAR_X86
        static constexpr reloaded::oracle::Region regions[] {
            {0x140597e70,6423,true},{0x140599790,1172,true},{0x1405a6710,846,true},
            {0x140590c90,553,true},{0x1405a5b70,1229,true},{0x1405a5360,2064,true},
            {0x142191940,0x110,true},{0x141620e00,0xcc,true},
            {0x145930010,0x16b40,false},{0x145978460,0x2500,false},
            {0x145ce1640,0x5a0,false},{0x145eca8b0,8,false},{0x146243c84,1,false,true},
            {0x140596270,0x467,true},{0x140596d60,1566,true},{0x140596ab0,675,true},
            {0x14213f380,0xae,true},{0x140581f40,382,true},{0x1403e9550,9,true},
            {0x1416429a8,100,true},{0x1416464b0,73,true},
            {0x145cdf7a8,4,false},{0x145cdf7e0,4,false},{0x145cdf870,4,false},
            {0x145cdfba0,4,false},{0x145ce0338,4,false},{0x145ce1330,16,false},
            {0x140590c40,0x40,true},{0x1405961e0,129,true},
            {0x145cdf880,4,false},{0x145ce0278,4,false},
            {0x141644c60,0x1a6,true},{0x141645120,0x3b,true},
            {0x141645190,8,true},{0x141645200,0x1a,true},
            {0x14530b4b4,48,false},{0x14530b540,64,false},{0x14530b780,8,false},
            {0x145311010,8,false},{0x145310c10,512,false},{0x14624559c,4,false,true},
            {0x140590ec0,162,true},{0x14057a640,75,true},{0x145ce10a0,16,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
        StarNeuralState temporary {};RawView loader(model,temporary,true);
        using Init=void(__attribute__((ms_abi))*)(void*,void*);
        reinterpret_cast<Init>(0x140597e70)(nullptr,loader.object.data()+0x1c0);
        reinterpret_cast<Init>(0x140599790)(nullptr,loader.object.data()+0x260);
        model.network.outputBias=loader.get<float>(0x208);
#else
        model=starModelData();
#endif
        if(mode=="model")output.write(reinterpret_cast<const char*>(&model),sizeof(model));
        else if(mode=="gain") {
            if(corpus.size()%4)throw std::runtime_error("Malformed gain corpus");
            for(std::size_t at=0;at<corpus.size();at+=4) {
                float value;std::memcpy(&value,corpus.data()+at,4);
                if(!(value>=0.f&&value<=1.f))throw std::runtime_error("Gain outside domain");
#ifdef STAR_X86
                alignas(32)std::array<std::uint8_t,0x340> object {};
                using Control=void(__attribute__((ms_abi))*)(void*,float);
                reinterpret_cast<Control>(0x140590ec0)(object.data(),value);
                std::memcpy(&value,object.data()+0x318,4);
#else
                value=starGainControl(value);
#endif
                output.write(reinterpret_cast<const char*>(&value),4);
            }
        } else if(mode=="chain") {
            if(corpus.empty()||corpus.size()%sizeof(ChainCase))throw std::runtime_error("Malformed chain corpus");
            for(std::size_t at=0;at<corpus.size();at+=sizeof(ChainCase)) {
                ChainCase item;std::memcpy(&item,corpus.data()+at,sizeof(item));
                if(item.prepare>1||item.blocks>1024)throw std::runtime_error("Invalid chain bounds");
                if(item.prepare){item.state=StarNeuralState{};item.state.recurrent.hidden=model.initialHidden;}
#ifdef STAR_X86
                RawView view(model,item.state);std::memcpy(view.object.data()+0x278,item.controls.data(),28);
                using Update=void(__attribute__((ms_abi))*)(void*);
                reinterpret_cast<Update>(0x140590c90)(view.object.data());
                std::memcpy(item.state.features.data(),view.object.data()+0x294,128);
                using Kernel=void(__attribute__((ms_abi))*)(float**,float**,void*,void*,void*,void*);
                float* samples=item.samples.data();
                for(unsigned block=0;block<item.blocks;++block)
                    reinterpret_cast<Kernel>(0x1405a5360)(&samples,&samples,view.object.data()+0x1d8,
                        view.object.data()+0x200,view.object.data()+0x230,view.object.data()+0x250);
#else
                updateStarCondition(item.controls,model,item.state);
                for(unsigned block=0;block<item.blocks;++block)processStarNeuralBlock32(item.samples.data(),item.samples.data(),item.state);
#endif
                output.write(reinterpret_cast<const char*>(&item),sizeof(item));
            }
        } else if(mode=="mono") {
            if(corpus.empty()||corpus.size()%sizeof(MonoCase))throw std::runtime_error("Malformed mono corpus");
            for(std::size_t at=0;at<corpus.size();at+=sizeof(MonoCase)) {
                MonoCase item;std::memcpy(&item,corpus.data()+at,sizeof(item));
                if(item.prepare>1||item.blocks>1024||item.state.alignment.writeIndex>=128)throw std::runtime_error("Invalid mono bounds");
                if(item.prepare) {
                    item.state.neural=StarNeuralState{};item.state.neural.recurrent.hidden=model.initialHidden;
                    item.state.alignment.samples.fill(0.f);item.state.alignment.writeIndex=0;
                    reloaded::dsp::resetGainToTarget(item.state.outputGain);reloaded::dsp::resetGainToTarget(item.state.polarityGain);
                }
#ifdef STAR_X86
                alignas(32)std::array<std::uint8_t,0x3000> inner {};RawView view(model,item.state.neural);
                std::memcpy(inner.data()+0x810,view.object.data(),view.object.size());
                const auto put=[&](unsigned offset,auto value){std::memcpy(inner.data()+offset,&value,sizeof(value));};
                const auto gain=[&](unsigned at,const reloaded::dsp::GainState& s,const reloaded::dsp::GainTiming& t){
                    put(at,t.sampleRate);put(at+4,t.smoothingMilliseconds);put(at+8,s.current);put(at+12,s.target);put(at+16,s.remainingSamples);};
                std::memcpy(inner.data()+0xa88,item.state.controls.data(),28);
                std::memcpy(inner.data()+0xaa4,item.state.neural.features.data(),128);
                const std::uint32_t curve[]{0,0xc2895c29,0x3dcccccd,0xc1e8e148,0x3e4ccccd,0xc15051ec,
                    0x3e99999a,0xc0e4cccd,0x3ecccccd,0xc08d1eb8,0x3f000000,0xc04a3d71,
                    0x3f19999a,0xc01ccccd,0x3f333333,0xbfa51eb8,0x3f4ccccd,0xbf0a3d71,
                    0x3f666666,0xbd23d70a,0x3f800000,0};
                std::memcpy(inner.data()+0xb24,curve,sizeof(curve));
                using Control=void(__attribute__((ms_abi))*)(void*,float);
                reinterpret_cast<Control>(0x140590c40)(inner.data()+0x810,item.state.controls[5]);
                using Power=float(__attribute__((ms_abi))*)(float,float);
                float inputExponent;const std::uint32_t exponentBits=0xbee66667;std::memcpy(&inputExponent,&exponentBits,4);
                put(0xbc0,reinterpret_cast<Power>(0x141644c60)(10.f,inputExponent));
                put(0x808,reinterpret_cast<Power>(0x141644c60)(10.f,.15f));
                gain(0x7a0,item.state.outputGain,item.state.outputTiming);gain(0x7b4,item.state.polarityGain,item.state.polarityTiming);
                const reloaded::dsp::GainTiming clock{};
                gain(0x28c8,{0.f,0.f,0.f},clock);gain(0x28dc,{1.f,1.f,0.f},clock);gain(0x28f0,{0.f,0.f,0.f},clock);
                put(0x2904,std::uint32_t(1));put(0x2908,std::uint32_t(1));
                put(0x2918,item.state.alignment.delaySamples);put(0x2924,item.state.alignment.writeIndex);
                std::memcpy(inner.data()+0x2b2c,item.state.alignment.samples.data(),512);
                float* samples=item.samples.data();using Process=void(__attribute__((ms_abi))*)(void*,float**);
                for(unsigned block=0;block<item.blocks;++block)reinterpret_cast<Process>(0x140596270)(inner.data(),&samples);
                std::memcpy(item.state.neural.features.data(),inner.data()+0xaa4,128);
                std::memcpy(&item.state.compensationGain,inner.data()+0xb7c,4);
                std::memcpy(&item.state.outputGain,inner.data()+0x7a8,12);std::memcpy(&item.state.polarityGain,inner.data()+0x7bc,12);
                std::memcpy(&item.state.alignment.writeIndex,inner.data()+0x2924,4);
                std::memcpy(item.state.alignment.samples.data(),inner.data()+0x2b2c,512);
#else
                item.state.compensationGain=reloaded::dsp::amps::pow10ForAudio(starCompensationDecibels(item.state.controls[5])*.05f);
                for(unsigned block=0;block<item.blocks;++block)processStarMonoBlock32(item.samples.data(),item.state);
#endif
                output.write(reinterpret_cast<const char*>(&item),sizeof(item));
            }
        } else throw std::runtime_error("Unknown mode");
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
