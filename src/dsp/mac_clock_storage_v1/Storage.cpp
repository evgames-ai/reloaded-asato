#include "Storage.hpp"
#include <bit>
#include <cstdlib>
#include <memory>
#include <type_traits>

namespace reloaded::dsp::experimental::mac_clock_storage_v1 {
namespace {
constexpr std::size_t maximumConfiguredRecords=255;
static_assert(std::is_trivially_copyable_v<Record>);
static_assert(std::is_trivially_destructible_v<Record>);

Record initialRecord() noexcept {
    // Five explicit zero words, captured D0 pack, then immediate Fs. N starts
    // at1; no time*Fs calculation, zero-filled unknown or inferred seed.
    return Record{{0,0,0,0,0},std::bit_cast<float>(0x3c23d70au),
                  std::bit_cast<float>(0x3f800000u),
                  std::bit_cast<float>(0x473b8000u)};
}
void construct(Record* memory,std::size_t first,std::size_t last) noexcept {
    for(auto i=first;i<last;++i) std::construct_at(memory+i,initialRecord());
}
}

OwnedClockRanges::OwnedClockRanges(Ranges& ranges) noexcept : ranges_(ranges) {
    bound_=true;
    for(const auto view:ranges_) {
        if(view.data()!=nullptr || !view.empty()) bound_=false;
    }
}

OwnedClockRanges::~OwnedClockRanges() noexcept {
    // Own teardown only. This is not the Source non-null-old-buffer callback
    // path: append explicitly does not support reaching that path.
    if(bound_) for(auto& view:ranges_) view={};
    for(auto* memory:storage_) std::free(memory);
}

bool OwnedClockRanges::shape() const noexcept {
    if(!supported()) return false;
    for(std::size_t i=0;i<3;++i) {
        if(ranges_[i].data()!=storage_[i] ||
           ranges_[i].size()>capacity_[i] ||
           capacity_[i]>maximumConfiguredRecords ||
           ((storage_[i]==nullptr)!=(capacity_[i]==0))) return false;
    }
    return true;
}

bool OwnedClockRanges::append(std::size_t index,std::size_t additional) noexcept {
    if(index>=3 || !shape()) return fail();
    const auto oldSize=ranges_[index].size();
    if(additional>maximumConfiguredRecords-oldSize) return fail();
    const auto length=oldSize+additional;
    if(additional<=capacity_[index]-oldSize) {
        if(additional!=0) {
            construct(storage_[index],oldSize,length);
            ranges_[index]=std::span<Record>(storage_[index],length);
        }
        return true;
    }
    if(storage_[index]!=nullptr) return fail();

    // On the admitted empty triple, size/capacity are0 and Source's recommend
    // arithmetic chooses exactly the positive requested length.
    auto* const memory=static_cast<Record*>(std::malloc(length*sizeof(Record)));
    if(memory==nullptr) return fail();
    // Source freshly reloads its begin after the allocator. Never silently
    // use the earlier view if an outside allocation hook changed any view.
    if(!shape()) { std::free(memory); return fail(); }
    construct(memory,0,length);
    // The supported Source old begin/end are null: memmove's byte count is0.
    // Represent its empty memory effect without passing null to a C++ library
    // nonnull parameter. No hook/call-trace/global/errno equivalence is claimed.
    storage_[index]=memory;
    capacity_[index]=length;
    ranges_[index]=std::span<Record>(memory,length);
    return true;
}

bool OwnedClockRanges::shrink(std::size_t index,std::size_t length) noexcept {
    if(index>=3 || !shape() || length>ranges_[index].size()) return fail();
    if(storage_[index]!=nullptr)
        ranges_[index]=std::span<Record>(storage_[index],length);
    return true;
}
} // namespace reloaded::dsp::experimental::mac_clock_storage_v1
