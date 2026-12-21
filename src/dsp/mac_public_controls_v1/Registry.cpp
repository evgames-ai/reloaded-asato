#include "Registry.hpp"
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected physical scalar/default projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_public_controls_v1 {
namespace {
void rawStore(float& target,float value) noexcept {std::memcpy(&target,&value,4);}
float unsigned32(std::uint32_t value) noexcept {
    float result;asm volatile("ucvtf %s0, %w1":"=w"(result):"r"(value));return result;
}
struct Admission {
    std::array<cab::AddressSpan,34> spans{};
    unsigned count=0;
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        cab::AddressSpan next;
        if(count==spans.size()||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u))
           ||!cab::addressSpan(pointer,bytes,next))return false;
        for(unsigned i=0;i<count;++i)if(cab::overlap(next,spans[i]))return false;
        spans[count++]=next;return true;
    }
};
} // namespace

bool Registry::bind() noexcept {
    if(bound_||failed_||!common_.supported()) {failed_=true;return false;}
    const auto records=common_.view().graph.prework.common.first31;
    Admission admission;
    if(!admission.add(this,sizeof(*this),alignof(Registry))
       ||!admission.add(&common_,sizeof(common_),alignof(common::Binding))
       ||!admission.add(records.data(),records.size_bytes(),alignof(cab::ScalarRecord*))) {
        failed_=true;return false;
    }
    // Complete shape admission before descriptor/slot/context publication.
    // This validates typed address identities, not VM or Source ABI/lifetime.
    for(unsigned i=0;i<31;++i) {
        const auto* record=records[i];
        const auto& seed=selected_data::descriptors[i];
        if(!admission.add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord))
           ||!common_.owns(i,*record)||record->mode!=seed.controlMode||seed.id.empty()) {
            failed_=true;return false;
        }
        for(unsigned j=0;j<i;++j)if(seed.id==selected_data::descriptors[j].id) {
            failed_=true;return false;
        }
    }
    for(unsigned i=0;i<31;++i) {
        const auto& seed=selected_data::descriptors[i];
        const auto& bits=seed.candidateLowerUpperIntervalSkew;
        auto& descriptor=descriptors_[i];
        descriptor={seed.id,seed.name,seed.unit,seed.controlMode,seed.kind,
            {cab::fromBits(bits[0]),cab::fromBits(bits[1]),cab::fromBits(bits[2]),
             cab::fromBits(bits[3])},cab::fromBits(bits[4])};
        contexts_[i]={records[i],&common_,i,false};
        slots_[i]={&descriptor.defaults,descriptor.defaults.candidate,&contexts_[i],deliver};
    }
    bound_=true;return true;
}

bool Registry::deliver(void* pointer,float value) noexcept {
    auto& context=*static_cast<Context*>(pointer);
    if(context.failed||!context.binding->owns(context.index,*context.record)) {
        context.failed=true;return false;
    }
    auto& record=*context.record;
    //17746cc..177473c: do not call its downstream common callback here.
    const float oldRequested=record.requested;
    if(!cab::finite(oldRequested)||!cab::finite(value)) {
        context.failed=true;return false;
    }
    const bool dirty=record.dirty||(oldRequested!=value);
    const std::uint32_t n=record.transitionSamples; // BEFORE dirty store.
    record.dirty=dirty;
    if(dirty&&n&&record.mode==0)record.remaining=n;
    rawStore(record.requested,value);
    const float current=record.current; // Fresh AFTER requested store.
    if(!cab::finite(current)) {context.failed=true;return false;}
    const float denominator=n?unsigned32(n):1.f;
    const float difference=cab::sub(value,current);
    if(!cab::finite(difference)) {context.failed=true;return false;}
    const float increment=cab::div(difference,denominator);
    if(!cab::finite(increment)) {context.failed=true;return false;}
    rawStore(record.increment,increment);
    return true;
}

bool Registry::applyDefaults() noexcept {
    if(!supported())return false;
    if(!init::applyControlDefaults(slots_)) {failed_=true;return false;}
    return true;
}

bool Registry::invokePhysical(std::string_view id,float value) noexcept {
    if(!supported())return false;
    for(unsigned i=0;i<31;++i)if(descriptors_[i].id==id) {
        if(!deliver(&contexts_[i],value)) {failed_=true;return false;}
        return true;
    }
    return false;
}

const cab::ScalarRecord* Registry::record(unsigned index) const noexcept {
    return bound_&&index<31?contexts_[index].record:nullptr;
}
const float* Registry::parameterValue(unsigned index) const noexcept {
    return bound_&&index<31?&slots_[index].value:nullptr;
}
} // namespace reloaded::dsp::experimental::mac_public_controls_v1
