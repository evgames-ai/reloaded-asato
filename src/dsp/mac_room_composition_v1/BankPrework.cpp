#include "BankPrework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
namespace {
bool structuralAdmission(const BankPreworkState& state) noexcept {
    if(state.bank>=cab::bankCount)return false;
    std::array<cab::AddressSpan,13> spans;
    unsigned count=0;
    auto add=[&](const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(count==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(pointer,bytes,span))return false;
        for(unsigned i=0;i<count;++i)if(cab::overlap(span,spans[i]))return false;
        spans[count++]=span;return true;
    };
    if(!add(&state,sizeof(state),alignof(BankPreworkState))
       ||!add(state.controls.data(),7*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*))
       ||!add(&state.assets,sizeof(state.assets),alignof(cab::AssetView))
       ||!add(&state.first,sizeof(state.first),alignof(cab::IRState))
       ||!add(&state.second,sizeof(state.second),alignof(cab::IRState)))return false;
    for(const auto* record:state.controls)
        if(!add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
    return true;
}
} // namespace

bool bankPrework(const BankPreworkState& state,std::uint32_t forceWord) noexcept {
    if(!structuralAdmission(state))return false;
    for(auto* record:state.controls)if(!stepScalarRecord(*record,forceWord))return false;
    const bool forced=(forceWord&1u)!=0;
    if(cab::updateIR(state.first,state.assets,state.bank,forced)==cab::UpdateResult::unsupported)
        return false;
    // The captured second edge is a tailB with the restored original force.
    // Preserve its placement and return OWN support, not the Source ABI value.
    return cab::updateIR(state.second,state.assets,state.bank,forced)!=cab::UpdateResult::unsupported;
}

bool bankPreworkForce1(const BankPreworkState& state) noexcept {
    return bankPrework(state,1u);
}

bool bankPreworkProvider(void* context,std::uint32_t forceWord) noexcept {
    if(!context)return false;
    return bankPrework(*static_cast<const BankPreworkState*>(context),forceWord);
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
