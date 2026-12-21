#include "RecoveredMacLeadPath0Controls.hpp"
#include <bit>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath0Controls requires Apple ARM64 and libSystem __exp10f.
#endif

namespace reloaded::dsp::amps::mac {
namespace {
// Immutable data only. All66 words, including3 final pairs overwritten by
// the normal Source constructor, have a separate bounded Source comparison.
#include "../LeadCompensationData.inc"
float linearCurrent(float current,const std::array<std::uint32_t,22>& curve) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    float decibels=std::bit_cast<float>(curve[21]);
    for(unsigned rightIndex=1;rightIndex<11;++rightIndex){
        const float right=std::bit_cast<float>(curve[rightIndex*2]);
        if(current<=right){
            const float left=std::bit_cast<float>(curve[(rightIndex-1)*2]);
            const float low=std::bit_cast<float>(curve[(rightIndex-1)*2+1]);
            const float high=std::bit_cast<float>(curve[rightIndex*2+1]);
            const float width=right-left;
            const float height=high-low;
            const float delta=current-left;
            const float product=height*delta;
            const float ratio=product/width;
            decibels=ratio+low;
            break;
        }
    }
    return ::__exp10f(decibels*.05f);
}
std::uint32_t category(float current) noexcept {
    std::uint32_t result;
    asm("fcvtzu %w0, %s1":"=r"(result):"w"(current));
    return result;
}
}
bool deliverLeadPath0FrontCurrent(unsigned slot,float current,
    LeadPath0FrontControlValues& output) noexcept {
    if(slot>=8||!std::isfinite(current))return false;
    output.raw[slot]=current;
    if(slot==0)output.postGain=linearCurrent(current,normalFrontCurve);
    return true;
}
bool deliverLeadPath0BackCurrent(unsigned slot,float current,
    LeadPath0BackControlValues& output) noexcept {
    if(slot>=4||!std::isfinite(current))return false;
    output.raw[slot]=current;
    if(slot==1)output.postGain=linearCurrent(current,normalBackPostCurve);
    if(slot==2)output.preGain=linearCurrent(current,normalBackPreCurve);
    return true;
}
bool assembleLeadPath0FrontInputs(const LeadPath0FrontControlValues& values,
    const LeadFrontModelData& model,LeadPath0FrontInputFrame& output) noexcept {
    for(float value:values.raw)if(!std::isfinite(value))return false;
    const std::array<std::uint32_t,3> categories{
        category(values.raw[5]),category(values.raw[6]),category(values.raw[7])};
    for(auto value:categories)if(value>=2)return false;
    const unsigned index=categories[0]+2u*(categories[1]+2u*categories[2]);
    output.categories=categories;
    std::memcpy(output.embedding.data(),model.embeddings.data()+index*16u,64);
    std::memcpy(output.inputs.data(),values.raw.data(),20);
    std::memcpy(output.inputs.data()+5,output.embedding.data(),64);
    return true;
}
} // namespace reloaded::dsp::amps::mac
