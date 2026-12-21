#include "AuxPrework.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
bool auxPrework(const AuxPreworkState& state,std::uint32_t forceWord) noexcept {
    std::array<cab::AddressSpan,4> spans;
    unsigned count=0;
    auto add=[&](const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(count==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(pointer,bytes,span))return false;
        for(unsigned i=0;i<count;++i)if(cab::overlap(span,spans[i]))return false;
        spans[count++]=span;return true;
    };
    if(!add(&state,sizeof(state),alignof(AuxPreworkState))
       ||!add(state.controls.data(),2*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*)))
        return false;
    for(const auto* record:state.controls)
        if(!add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
    if(!stepScalarRecord(*state.controls[0],forceWord))return false;
    return stepScalarRecord(*state.controls[1],forceWord);
}
bool auxPreworkForce1(const AuxPreworkState& state) noexcept {
    return auxPrework(state,1u);
}
bool auxPreworkProvider(void* context,std::uint32_t forceWord) noexcept {
    if(!context)return false;
    return auxPrework(*static_cast<const AuxPreworkState*>(context),forceWord);
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
