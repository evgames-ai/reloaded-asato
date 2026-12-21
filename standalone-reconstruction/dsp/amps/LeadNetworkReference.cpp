#include "RecoveredLeadNetwork.hpp"
#include "../ReviewedPeImage.hpp"
#include <iostream>

using namespace reloaded::dsp::amps;
struct CorpusCase {NetworkWeights weights;NetworkCondition condition;NetworkState state;std::array<float,32> samples;};
static_assert(sizeof(CorpusCase)==22212);
int main(int argc,char** argv) {
    try {
        if(argc!=5)throw std::runtime_error("Usage: LeadNetworkReference PE corpus output layers(1|2)");
        const unsigned layers=unsigned(std::stoul(argv[4]));
        if(layers!=1&&layers!=2)throw std::runtime_error("Only recovered layer counts1/2 supported");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(CorpusCase))throw std::runtime_error("Malformed corpus");
#ifdef LEAD_NETWORK_X86
        const reloaded::oracle::Region regions[]{
            {layers==1?0x1405a3890ull:0x1405a3d60ull,layers==1?1227u:1940u,true},
            {0x145ce1640,0x5a0,false},
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
        using Kernel=void(__attribute__((ms_abi))*)(float**,float**,void*,void*,void*,void*);
        const auto kernel=reinterpret_cast<Kernel>(layers==1?0x1405a3890ull:0x1405a3d60ull);
#endif
        std::ofstream output(argv[3],std::ios::binary);
        for(std::size_t at=0;at<corpus.size();at+=sizeof(CorpusCase)) {
            CorpusCase item;std::memcpy(&item,corpus.data()+at,sizeof(item));
#ifdef LEAD_NETWORK_X86
            float* samples=item.samples.data();
            void* weights[]{item.weights.input.data(),item.weights.recurrentFirst.data(),
                item.weights.inputUpper.data(),item.weights.recurrentUpper.data(),item.weights.output.data()};
            struct Bias{float* pointer;float outputBias;}bias{item.weights.biases.data(),item.weights.outputBias};
            void* condition[]{item.condition.targetScale.data(),item.condition.targetOffset.data(),
                item.condition.currentScale.data(),item.condition.currentOffset.data()};
            void* state[]{item.state.hidden.data(),item.state.scratch.data()};
            kernel(&samples,&samples,weights,&bias,condition,state);
#else
            const auto process=layers==1?processLeadSingleLayerBlock32:processLeadTwoLayerBlock32;
            process(item.samples.data(),item.samples.data(),item.weights,item.condition,item.state);
#endif
            output.write(reinterpret_cast<const char*>(&item),sizeof(item));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
