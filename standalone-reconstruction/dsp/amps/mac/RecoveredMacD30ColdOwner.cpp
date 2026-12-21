#include "RecoveredMacD30ColdOwner.hpp"
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
void store(float& value,std::uint32_t word) noexcept {std::memcpy(&value,&word,4);}
void operational(StarParameter64& node,std::uint32_t mode,std::uint32_t steps,
                 std::uint32_t target,std::uint32_t increment=0) noexcept {
    node.mode=mode;node.steps=steps;node.remaining=0;node.dirty=1;
    store(node.target,target);store(node.current,target);store(node.increment,increment);
}
}
void seedD30OwnerOperationalDefaults(D30OwnerState& owner) noexcept {
    D30OwnerState staged;
    std::memcpy(&staged,&owner,sizeof(staged));
    for(unsigned i=0;i<5;++i){
        const auto target=i==4?0u:0x3f000000u;
        operational(staged.publicD30[i],0,i==3?256u:0u,target);
        operational(staged.mono[i],0,0,target);
    }
    for(auto& node:staged.inner)operational(node,0,0,0x3f000000u);
    operational(staged.audio[0],0,0,0,0x80000000u);
    operational(staged.audio[1],2,0,0,0x80000000u);
    staged.nativeCurrent.fill(.5f);
    store(staged.levels.inputLinear,0x3e361887u);store(staged.levels.compensationLinear,0);
    store(staged.levels.outputLinear,0x3f8f9e4du);
    staged.outputTiming={48000,20};staged.polarityTiming={48000,100};
    staged.outputGain={0,0,0};staged.polarityGain={0,0,0};
    std::memcpy(&owner,&staged,sizeof(owner));
}
} // namespace reloaded::dsp::amps::mac
