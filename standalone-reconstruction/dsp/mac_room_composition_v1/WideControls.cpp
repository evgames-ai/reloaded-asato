#include "WideControls.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
namespace {
// One Aux view + two pointer tables + thirteen whole ScalarRecord owners.
struct Admission {
    std::array<cab::AddressSpan,16> spans;
    std::size_t size=0;
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(size==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(pointer,bytes,span))return false;
        for(std::size_t j=0;j<size;++j)
            if(cab::overlap(span,spans[j]))return false;
        spans[size++]=span;return true;
    }
};
template<std::size_t N>
bool table(Admission& a,PreworkRecords<N> records) noexcept {
    return a.add(records.data(),N*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*));
}
template<std::size_t N>
bool owners(Admission& a,PreworkRecords<N> records) noexcept {
    for(auto* record:records)
        if(!a.add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
    return true;
}
} // namespace

std::optional<prep::WidePrepareControls> bindWideControls(
    const AuxPreworkState& auxiliary,PreworkRecords<11> final11) noexcept {
    Admission a;
    if(!a.add(&auxiliary,sizeof(auxiliary),alignof(AuxPreworkState))
       ||!table(a,auxiliary.controls)||!table(a,final11)
       ||!owners(a,auxiliary.controls)||!owners(a,final11))return std::nullopt;
    // Actual requested identities: dry loads1774ec8/ecc; ten later loads
    //177500c/10/14/18/1c/20/24/28/30/34, qualified by the v92 Aux contract.
    // Binding these lvalues does not load any requested bits.
    return prep::WidePrepareControls{
        auxiliary.controls[0]->requested,auxiliary.controls[1]->requested,
        final11[0]->requested,final11[1]->requested,final11[2]->requested,
        final11[3]->requested,final11[4]->requested,final11[5]->requested,
        final11[6]->requested,final11[7]->requested,final11[8]->requested,
        final11[9]->requested};
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
