#include "RecoveredLeadAlternate.hpp"
#include "AmpFarLiteralReference.hpp"
#include <iostream>

using namespace reloaded::dsp::amps;
static_assert(sizeof(LeadAlternateFrontModelData)==54436 && sizeof(LeadAlternateBackModelData)==52260);
struct Case {
    LeadAlternateState state;
    std::array<float,5> continuous;
    std::array<std::uint32_t,3> categories;
    std::array<float,32> samples;
    std::uint32_t blocks,prepare;
};
static_assert(sizeof(Case)==2952);
#ifdef LEAD_ALTERNATE_X86
struct RawView {
    alignas(32) std::array<std::uint8_t,0x420> object {};
    std::array<std::uint32_t,3> dimensions {{2,2,2}};
    std::array<float,64> recurrentScratch {};
    template<class T>void put(unsigned at,T value){std::memcpy(object.data()+at,&value,sizeof(value));}
    template<class T>T get(unsigned at){T value;std::memcpy(&value,object.data()+at,sizeof(value));return value;}
    template<class Model>RawView(Model& model,LeadAlternateState& state,bool front,bool loader=false) {
        const unsigned base=front?0x200:0x100,hyper=front?0x2a0:0x1a0;
        put(base+0x18,model.network.input.data());put(base+0x20,model.network.recurrentFirst.data());
        put(base+0x28,model.network.inputHigher.data());put(base+0x30,model.network.recurrentHigher.data());
        put(base+0x38,model.network.output.data());put(base+0x40,model.network.biases.data());
        put(base+0x48,model.network.outputBias);put(base+0x50,model.scaleMatrix.data());
        put(base+0x58,model.scaleBias.data());put(base+0x60,model.offsetMatrix.data());put(base+0x68,model.offsetBias.data());
        put(base+0x70,state.recurrent.targetScale.data());put(base+0x78,state.recurrent.targetBias.data());
        put(base+0x80,state.recurrent.scale.data());put(base+0x88,state.recurrent.bias.data());
        put(base+0x90,loader?model.initialHidden.data():state.recurrent.hidden.data());put(base+0x98,recurrentScratch.data());
        put(hyper,model.hyperWeights.data());put(hyper+8,model.hyperBias.data());put(hyper+16,state.hyperScratch.data());
        if(front){put(0x2b8,model.embeddings.data());put(0x2c0,dimensions.data());}
    }
};
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=6)throw std::runtime_error("Usage: LeadAlternateReference PE front|back model|chain corpus output");
        const bool front=std::string(argv[2])=="front";
        if(!front&&std::string(argv[2])!="back")throw std::runtime_error("Unknown stage");
        const std::string mode=argv[3];const auto corpus=reloaded::oracle::readFile(argv[4]);
        std::ofstream output(argv[5],std::ios::binary);
#ifdef LEAD_ALTERNATE_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x14059b540,5186,true},{0x14059c990,1347,true},
            {0x14059cee0,5186,true},{0x14059e330,1140,true},{0x14058a1a0,766,true},
            {0x1405922c0,211,true},{0x140592420,87,true},{0x140586310,560,true},
            {0x1405a4990,1629,true},{0x1405a4500,1165,true},{0x1405960e0,181,true},
            {0x140584440,1992,true},{0x142191940,0x110,true},
            {0x141620e00,0xcc,true},{0x145eca8b0,8,false},
            {0x146243c84,1,false,true},
            {0x145ce1640,0x5a0,false},{0x145956a00,0x35c00,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        reloaded::oracle::AmpFarLiteralReference table(argv[1]);
#endif
        const auto runStage=[&](auto& model) {
#ifdef LEAD_ALTERNATE_X86
            LeadAlternateState temporary{};RawView loader(model,temporary,front,true);
            using Init=void(__attribute__((ms_abi))*)(void*,void*);
            reinterpret_cast<Init>(front?0x14059b540ull:0x14059cee0ull)(nullptr,loader.object.data()+(front?0x200:0x100));
            reinterpret_cast<Init>(front?0x14059c990ull:0x14059e330ull)(nullptr,loader.object.data()+(front?0x2a0:0x1a0));
            model.network.outputBias=loader.template get<float>((front?0x200:0x100)+0x48);
            if(front)std::memcpy(model.embeddings.data(),reinterpret_cast<const void*>(0x14597a960),512);
#endif
            if(mode=="model") {output.write(reinterpret_cast<const char*>(&model),sizeof(model));return;}
            if(mode!="chain"||corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed stage corpus");
            for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)) {
                Case item;std::memcpy(&item,corpus.data()+at,sizeof(item));
                if(item.prepare>1||item.blocks>1024||item.categories[0]>1||item.categories[1]>1||item.categories[2]>1)
                    throw std::runtime_error("Stage corpus bounds invalid");
                if(item.prepare){item.state=LeadAlternateState{};item.state.recurrent.hidden=model.initialHidden;}
#ifdef LEAD_ALTERNATE_X86
                RawView view(model,item.state,front);
                if(front) {
                    std::memcpy(view.object.data()+0x314,item.continuous.data(),20);
                    for(unsigned i=0;i<3;++i)view.put(0x328+i*4,float(item.categories[i]));
                }else std::memcpy(view.object.data()+0x1b8,item.continuous.data(),16);
                using Update=void(__attribute__((ms_abi))*)(void*);
                reinterpret_cast<Update>(front?0x1405922c0ull:0x140592420ull)(view.object.data());
                std::memcpy(item.state.features.data(),view.object.data()+(front?0x334:0x1c8),128);
                using Kernel=void(__attribute__((ms_abi))*)(float**,float**,void*,void*,void*,void*);
                float* samples=item.samples.data();const unsigned base=front?0x200:0x100;
                for(unsigned block=0;block<item.blocks;++block)
                    reinterpret_cast<Kernel>(0x140584440ull)(&samples,&samples,
                        view.object.data()+base+0x18,view.object.data()+base+0x40,
                        view.object.data()+base+0x70,view.object.data()+base+0x90);
#else
                if(front)updateLeadAlternateFrontCondition(item.continuous,{{bool(item.categories[0]),bool(item.categories[1]),bool(item.categories[2])}},item.state);
                else updateLeadAlternateBackCondition({{item.continuous[0],item.continuous[1],item.continuous[2],item.continuous[3]}},item.state);
                for(unsigned block=0;block<item.blocks;++block) {
                    if(front)processLeadAlternateFrontBlock32(item.samples.data(),item.state);
                    else processLeadAlternateBackBlock32(item.samples.data(),item.state);
                }
#endif
                output.write(reinterpret_cast<const char*>(&item),sizeof(item));
            }
        };
        if(front) {
#ifdef LEAD_ALTERNATE_X86
            LeadAlternateFrontModelData model{};
#else
            auto model=leadAlternateFrontModelData();
#endif
            runStage(model);
        }else{
#ifdef LEAD_ALTERNATE_X86
            LeadAlternateBackModelData model{};
#else
            auto model=leadAlternateBackModelData();
#endif
            runStage(model);
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
