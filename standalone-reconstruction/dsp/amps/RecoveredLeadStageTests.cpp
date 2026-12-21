#include "RecoveredLeadStages.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace reloaded::dsp::amps;
namespace {
unsigned checks=0;
void require(bool value,const char* message) {
    ++checks;
    if(!value)throw std::runtime_error(message);
}
std::uint32_t bits(float value) {
    std::uint32_t word;std::memcpy(&word,&value,4);return word;
}
}
int main() {
    try {
        const std::array<float,5> continuous{{.5f,.5f,.5f,.5f,.5f}};
        const std::array<float,4> backControls{{.5f,.5f,.5f,.5f}};
        const std::array<bool,3> categories{{false,false,false}};
        // Independent original conditioned stages, freshly loaded state,
        // controls .5, categories000, one impulse block. All original bytes,
        // corpus and hashes are in lead-stage-reference/golden/.
        constexpr std::uint32_t frontGolden[32]{
            0x317b1419,0x31ba31bb,0x31b6c8a8,0x319473b6,0x3157732c,0x3110db3e,0x30b8286a,0x30601f44,
            0x3003a4c8,0x2f962a72,0x2f2715ac,0x2eb605d9,0x2e42d00e,0x2dcd894a,0x2d568f10,0x2cde8e64,
            0x2c668838,0x2befd3a4,0x2b7c1d60,0x2b06b238,0x2a92f9a8,0x2a242b58,0x29bba7f0,0x295ae250,
            0x2901aa4c,0x289b3a10,0x283ad128,0x27e10da0,0x27873830,0x2721a8c8,0x26bfe970,0x2661e798
        };
        constexpr std::uint32_t backGolden[32]{
            0xb9935d03,0xb9124af3,0xb890afc0,0xb80e8b2f,0xb78bdcdd,0xb708a42f,0xb684e034,0xb6008f98,
            0xb57760f6,0xb4ec809b,0xb4607758,0xb3d33c4a,0xb344c418,0xb2b50068,0xb223df5f,0xb1914b02,
            0xb0fa5108,0xb04eaf0d,0xaf9f626d,0xaed81d30,0xadd11768,0x2c079450,0x2d158e04,0x2d1355d8,
            0x2ce2f684,0x2c9d4e64,0x2c4db274,0x2c01a686,0x2b9f6f8c,0x2b40a4ab,0x2ae5c8cf,0x2a87ba4c
        };
        LeadNeuralState front,back;
        prepareLeadFront(continuous,categories,front);prepareLeadBack(backControls,back);
        float frontSamples[32]{1.f},backSamples[32]{1.f};
        processLeadFrontBlock32(frontSamples,frontSamples,front);
        processLeadBackBlock32(backSamples,backSamples,back);
        for(unsigned i=0;i<32;++i) {
            require(bits(frontSamples[i])==frontGolden[i],"Original lead front-stage golden changed");
            require(bits(backSamples[i])==backGolden[i],"Original lead back-stage golden changed");
        }
        require(front.condition.currentScale[0]!=0.f && back.condition.currentScale[0]!=0.f,
                "Conditioning smoothing did not advance");

        const auto previousFeatures=front.features;
        updateLeadFrontCondition(continuous,{{true,false,false}},front);
        require(front.features!=previousFeatures,"Learned category embedding update was ignored");
        prepareLeadFront(continuous,categories,front);
        require(front.condition.currentScale[0]==0.f && front.condition.currentOffset[0]==0.f,
                "Front reprepare leaked smoothing history");
        for(unsigned i=0;i<48;++i)
            require(front.recurrent.hidden[i]==leadFrontModelData().initialHidden[i],"Front initial hidden state changed");

        // The common storage deliberately contains spare layers. Qualified
        // leaf semantics leave every unused condition/hidden field untouched.
        for(unsigned i=192;i<288;++i)front.condition.currentScale[i]=.7f;
        for(unsigned i=32;i<48;++i)front.recurrent.hidden[i]=.123f;
        for(unsigned i=96;i<288;++i)back.condition.currentScale[i]=.7f;
        for(unsigned i=16;i<48;++i)back.recurrent.hidden[i]=.123f;
        processLeadFrontBlock32(frontSamples,frontSamples,front);
        processLeadBackBlock32(backSamples,backSamples,back);
        for(unsigned i=192;i<288;++i)require(front.condition.currentScale[i]==.7f,"Front touched spare condition state");
        for(unsigned i=96;i<288;++i)require(back.condition.currentScale[i]==.7f,"Back touched spare condition state");
        for(unsigned i=32;i<48;++i)require(front.recurrent.hidden[i]==.123f,"Front touched spare hidden state");
        for(unsigned i=16;i<48;++i)require(back.recurrent.hidden[i]==.123f,"Back touched spare hidden state");

        LeadNeuralState a,b;
        prepareLeadFront(continuous,categories,a);b=a;
        float input[32],inplace[32],separate[32];
        for(unsigned i=0;i<32;++i)input[i]=inplace[i]=.02f*std::sin(float(i));
        processLeadFrontBlock32(inplace,inplace,a);processLeadFrontBlock32(input,separate,b);
        require(std::memcmp(inplace,separate,sizeof(inplace))==0&&std::memcmp(&a,&b,sizeof(a))==0,
                "Front in-place processing changed");
        prepareLeadBack(backControls,a);b=a;
        for(unsigned i=0;i<32;++i)inplace[i]=input[i];
        processLeadBackBlock32(inplace,inplace,a);processLeadBackBlock32(input,separate,b);
        require(std::memcmp(inplace,separate,sizeof(inplace))==0&&std::memcmp(&a,&b,sizeof(a))==0,
                "Back in-place processing changed");

        prepareLeadFront(continuous,categories,front);prepareLeadBack(backControls,back);
        for(unsigned block=0;block<128;++block) {
            if(block%16==0)updateLeadFrontCondition(continuous,{{bool(block&16),bool(block&32),bool(block&64)}},front);
            for(unsigned i=0;i<32;++i)frontSamples[i]=backSamples[i]=.05f*std::sin(float(block*32+i)*.03f);
            processLeadFrontBlock32(frontSamples,frontSamples,front);processLeadBackBlock32(backSamples,backSamples,back);
            for(unsigned i=0;i<32;++i) {
                require(std::isfinite(frontSamples[i]),"Front stage produced nonfinite output");
                require(std::isfinite(backSamples[i]),"Back stage produced nonfinite output");
            }
        }
        std::cout<<checks<<" lead stage checks passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
