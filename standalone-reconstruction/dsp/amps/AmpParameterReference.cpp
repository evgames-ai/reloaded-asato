#include "RecoveredAmpParameter.hpp"
#include "../ReviewedPeImage.hpp"
#include <csetjmp>
#include <memory>
#include <iostream>
using namespace reloaded::dsp::amps;
struct Case {
    std::array<AmpParameterRamp,24> ramps;
    std::array<float,24> targets;
    std::array<std::uint32_t,24> setTarget,enabled;
    std::array<std::array<float,128>,24> trace;
    std::array<std::uint32_t,24> calls;
    std::uint32_t blocks;
};
static_assert(sizeof(AmpParameterRamp)==28&&sizeof(Case)==13348);
#ifdef AMP_PARAMETER_X86
namespace {
std::jmp_buf loopExit;
struct Capture {Case* item;unsigned index;};
void __attribute__((ms_abi)) capture(void* context,float value) {
    auto& c=*static_cast<Capture*>(context);
    const auto index=c.item->calls[c.index]++;
    c.item->trace[c.index][index]=value;
    // Stop in our owned callback at node23; never execute the next native
    // controller loop or any host/module code. No original bytes are patched.
    if(c.index==23)std::longjmp(loopExit,1);
}
struct Raw {
    alignas(32)std::array<std::uint8_t,0x8c0> object{};
    std::array<Capture,24> captures;
    template<class T>void put(unsigned node,unsigned at,T value){std::memcpy(object.data()+0x2c0+node*64+at,&value,sizeof(value));}
    explicit Raw(Case& item) {
        for(unsigned i=0;i<24;++i) {
            const auto& r=item.ramps[i];captures[i]={&item,i};
            put(i,0,r.mode);put(i,0x18,item.enabled[i]?&capture:nullptr);put(i,0x20,&captures[i]);
            put(i,0x28,r.target);put(i,0x2c,std::uint8_t(r.dirty));put(i,0x30,r.steps);
            put(i,0x34,r.remaining);put(i,0x38,r.increment);put(i,0x3c,r.current);
        }
    }
    void read(Case& item) {
        for(unsigned i=0;i<24;++i) {
            auto& r=item.ramps[i];const auto* node=object.data()+0x2c0+i*64;
            std::memcpy(&r.target,node+0x28,4);r.dirty=node[0x2c];std::memcpy(&r.remaining,node+0x34,4);
            std::memcpy(&r.increment,node+0x38,4);std::memcpy(&r.current,node+0x3c,4);
        }
    }
};
}
#endif
int main(int argc,char** argv) {
    try {
        if(argc!=4)throw std::runtime_error("Usage: AmpParameterReference PE corpus output");
        const auto corpus=reloaded::oracle::readFile(argv[2]);
        if(corpus.empty()||corpus.size()%sizeof(Case))throw std::runtime_error("Malformed parameter-ramp corpus");
        std::ofstream output(argv[3],std::ios::binary);
#ifdef AMP_PARAMETER_X86
        static constexpr reloaded::oracle::Region regions[]{
            {0x14057a640,75,true},
            {0x1405a2e20,0x7e,true}, // Reviewed prologue and first24-node loop only.
        };
        reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
#endif
        for(std::size_t at=0;at<corpus.size();at+=sizeof(Case)) {
            // The controlled nonlocal return only changes heap data. No changed
            // nonvolatile automatic objects are inspected after setjmp/longjmp.
            auto item=std::make_unique<Case>();std::memcpy(item.get(),corpus.data()+at,sizeof(Case));
            if(item->blocks>128||item->enabled[23]!=1)throw std::runtime_error("Parameter-ramp bounds invalid");
            for(unsigned i=0;i<24;++i)if(item->ramps[i].dirty>1||item->enabled[i]>1)throw std::runtime_error("Invalid parameter flags");
#ifdef AMP_PARAMETER_X86
            auto raw=std::make_unique<Raw>(*item);
            using Set=void(__attribute__((ms_abi))*)(void*,float);
            for(unsigned i=0;i<24;++i)if(item->setTarget[i])reinterpret_cast<Set>(0x14057a640ull)(raw->object.data()+0x2c0+i*64,item->targets[i]);
            using Tick=void(__attribute__((ms_abi))*)(void*,void*);
            for(unsigned block=0;block<item->blocks;++block) {
                raw->put(23,0x2c,std::uint8_t(1));
                if(setjmp(loopExit)==0)reinterpret_cast<Tick>(0x1405a2e20ull)(raw->object.data(),nullptr);
            }
            raw->read(*item);
#else
            for(unsigned i=0;i<24;++i)if(item->setTarget[i])setAmpParameterTarget(item->ramps[i],item->targets[i]);
            for(unsigned block=0;block<item->blocks;++block) {
                item->ramps[23].dirty=1;
                for(unsigned i=0;i<24;++i) {
                    float value;
                    if(advanceAmpParameterBlock(item->ramps[i],value,bool(item->enabled[i])))
                        item->trace[i][item->calls[i]++]=value;
                }
            }
#endif
            output.write(reinterpret_cast<const char*>(item.get()),sizeof(Case));
        }
        if(!output)throw std::runtime_error("Output failure");
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
