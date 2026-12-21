#include "Prepare.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected host preparation projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_host_prepare_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace df=::reloaded::dsp::experimental::mac_host_defaults_v1;
constexpr std::size_t maxChannels=255,maxElements=32*maxChannels;
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
static_assert(sizeof(float*)==8);

template<class T>
bool append(std::span<T>& view,T*& storage,std::size_t& capacity,
            std::size_t additional,std::size_t limit,
            const OwnedHostBuffers& owner) noexcept {
    const auto oldSize=view.size();
    if(additional>limit-oldSize)return false;
    const auto length=oldSize+additional;
    if(additional<=capacity-oldSize) {
        if(additional) {
            for(auto i=oldSize;i<length;++i)std::construct_at(storage+i,T{});
            view={storage,length};
        }
        return true;
    }
    if(storage)return false; // Do not substitute opaque nonnull-old cleanup.
    auto* const memory=static_cast<T*>(std::malloc(length*sizeof(T)));
    if(!memory)return false;
    if(!owner.valid()) {std::free(memory);return false;}
    for(std::size_t i=0;i<length;++i)std::construct_at(memory+i,T{});
    // Source copies the SAVED null old begin/zero byte count after tail clear.
    // Its empty memory effect needs no C++ memmove with a null source argument.
    storage=memory;capacity=length;view={memory,length};
    return true;
}

float maximumNumber(float x,float y) noexcept {
    float result;
    asm volatile("fmaxnm %s0, %s1, %s2":"=w"(result):"w"(x),"w"(y));
    return result;
}
bool updateTime(std::span<cs::Record> records,float time) noexcept {
    const auto bulk=records.size()&~std::size_t{3};
    std::size_t at=0;
    for(;at<bulk;at+=4) {
        std::array<float,4> rates;
        for(std::size_t j=0;j<4;++j)rates[j]=records[at+j].sampleRate;
        for(float rate:rates)if(!ar::finite(rate))return false;
        std::array<float,4> products;
        for(std::size_t j=0;j<4;++j)products[j]=ar::mul(rates[j],time);
        for(float product:products)if(!ar::finite(product))return false;
        std::array<float,4> samples;
        for(std::size_t j=0;j<4;++j)samples[j]=maximumNumber(products[j],1.f);
        for(std::size_t j=0;j<4;++j) {
            records[at+j].timeValue=time;
            records[at+j].samples=samples[j];
        }
    }
    for(;at<records.size();++at) {
        auto& record=records[at];
        record.timeValue=time; // Source scalar stores Time before loading Fs.
        const float rate=record.sampleRate;
        if(!ar::finite(rate))return false;
        const float product=ar::mul(rate,time);
        if(!ar::finite(product))return false;
        record.samples=maximumNumber(product,1.f);
    }
    return true;
}
}

OwnedHostBuffers::OwnedHostBuffers(BufferViews& views) noexcept:views_(views) {
    bound_=views.elements.data()==nullptr&&views.elements.empty()
        &&views.channels.data()==nullptr&&views.channels.empty();
}
OwnedHostBuffers::~OwnedHostBuffers() noexcept {
    if(bound_)views_={};
    std::free(elements_);std::free(channels_);
}
bool OwnedHostBuffers::valid() const noexcept {
    return supported()&&views_.elements.data()==elements_
        &&views_.channels.data()==channels_
        &&views_.elements.size()<=elementCapacity_
        &&views_.channels.size()<=channelCapacity_
        &&elementCapacity_<=maxElements&&channelCapacity_<=maxChannels
        &&((elements_==nullptr)==(elementCapacity_==0))
        &&((channels_==nullptr)==(channelCapacity_==0));
}
bool OwnedHostBuffers::resetElements() noexcept {
    if(!valid())return fail();
    views_.elements={elements_,0};return true;
}
bool OwnedHostBuffers::resetChannels() noexcept {
    if(!valid())return fail();
    views_.channels={channels_,0};return true;
}
bool OwnedHostBuffers::appendElements(std::size_t additional) noexcept {
    if(!valid()||!append(views_.elements,elements_,elementCapacity_,additional,
                         maxElements,*this))return fail();
    return true;
}
bool OwnedHostBuffers::appendChannels(std::size_t additional) noexcept {
    if(!valid()||!append(views_.channels,channels_,channelCapacity_,additional,
                         maxChannels,*this))return fail();
    return true;
}
bool OwnedHostBuffers::populateChannels(std::size_t count,std::uint32_t stride) noexcept {
    if(!valid()||count>views_.channels.size())return fail();
    // Validate the largest offset BEFORE forming a C++ pointer. The Source
    // loop reloads both begins each iteration and uses ONE captured stride.
    if(count&&((count-1)>SIZE_MAX/std::max(std::size_t(stride),std::size_t{1})
        ||(count-1)*std::size_t(stride)>views_.elements.size()))return fail();
    if(count&&views_.elements.data()==nullptr)return fail();
    std::size_t offset=0;
    for(std::size_t i=0;i<count;++i) {
        views_.channels[i]=views_.elements.data()+offset;
        offset+=stride;
    }
    return true;
}
bool OwnedHostBuffers::clearElements() noexcept {
    if(!valid())return fail();
    if(!views_.elements.empty())std::memset(views_.elements.data(),0,views_.elements.size_bytes());
    return true;
}

DirectPreparation::DirectPreparation(DirectHostState& state,cs::OwnedClockRanges& clocks,
                                     OwnedHostBuffers& buffers,hc::HostTargetState& targets) noexcept
    :state_(state),clocks_(clocks),buffers_(buffers),targets_(targets) {}

bool DirectPreparation::structure() const noexcept {
    const auto& b=state_.base;
    if(&clocks_.ranges()!=&b.records||&targets_.ranges!=&b.records
       ||!clocks_.valid()||!buffers_.valid())return false;
    std::array<ar::AddressSpan,31> spans{};std::size_t count=0;
    const auto add=[&]<class T>(const T& value) noexcept {
        if(count==spans.size()||!ar::addressSpan(&value,sizeof(T),spans[count]))return false;
        for(std::size_t j=0;j<count;++j)if(ar::overlap(spans[j],spans[count]))return false;
        ++count;return true;
    };
    return add(*this)&&add(state_)&&add(b)&&add(clocks_)&&add(buffers_)
        &&add(buffers_.views())&&add(targets_)
        &&add(b.ready)&&add(b.blockSize)&&add(b.mode)&&add(b.flag0)&&add(b.flag1)
        &&add(state_.inputCount)&&add(state_.outputCount)&&add(state_.copiedCount)
        &&add(state_.savedStride)&&add(state_.resourceMode)&&add(state_.slot0)
        &&add(state_.slot1)&&add(state_.smoothingTime)
        &&add(targets_.controlMode)&&add(targets_.flag10)&&add(targets_.flag11)
        &&add(targets_.flag12)&&add(targets_.mix)&&add(targets_.outputFactor)
        &&add(targets_.savedInputFactor);
}

bool DirectPreparation::configure(std::uint8_t input,std::uint8_t output) noexcept {
    if(failed_||!structure())return fail();
    auto& b=state_.base;
    b.blockSize=32u;
    state_.inputCount=input;state_.outputCount=output;
    auto resize=[&](std::size_t role,std::size_t length) noexcept {
        const auto old=b.records[role].size();
        return old<length?clocks_.append(role,length-old)
                         :old>length?clocks_.shrink(role,length):clocks_.supported();
    };
    // No allocator hooks/reentry: the conditional W2 reload after range0
    // growth observes the SAME actual word. Counts are not converted to bool.
    const bool grewFirst=b.records[0].size()<input;
    if(!resize(0,input))return fail();
    const auto outputCount=grewFirst?state_.outputCount:std::uint32_t(output);
    if(!resize(1,std::max(outputCount,1u)))return fail();
    if(!resize(2,state_.inputCount))return fail();
    if(state_.resourceMode!=0u)return fail(); // Reached unknown builder edge.
    auto* const oldHandle=state_.slot1;
    state_.slot0=0;state_.slot1=nullptr;
    if(oldHandle)return fail(); // Pair exchange is retained; no handle access.

    const std::uint32_t count=state_.inputCount;
    const std::uint32_t block=b.blockSize;
    state_.copiedCount=count;state_.savedStride=block;
    if(!buffers_.resetElements())return fail();
    const auto requested=std::size_t(std::max(block,1u))*count;
    if(requested&&!buffers_.appendElements(requested))return fail();
    if(!buffers_.resetChannels())return fail();
    if(count&&!buffers_.appendChannels(count))return fail();
    if(count&&!buffers_.populateChannels(count,state_.savedStride))return fail();
    if(!buffers_.clearElements())return fail();

    const float time=state_.smoothingTime;
    if(!ar::finite(time))return fail();
    const float clamped=maximumNumber(time,0.f);
    state_.smoothingTime=clamped;
    for(const auto range:b.records)if(!updateTime(range,clamped))return fail();
    return true;
}

bool DirectPreparation::initialize(void* p,std::uint8_t input,std::uint8_t output,
                                   in::BasePrepareState& base,in::BasePrepareConfig&) noexcept {
    auto& self=*static_cast<DirectPreparation*>(p);
    if(&base!=&self.state_.base)return self.fail();
    return self.configure(input,output);
}
bool DirectPreparation::force(void* p,std::uint32_t value,in::BasePrepareState& base,
                              in::BasePrepareConfig&) noexcept {
    auto& self=*static_cast<DirectPreparation*>(p);
    if(self.failed_||&base!=&self.state_.base)return self.fail();
    const auto providers=df::localDefaultProviders();
    if(!hc::forceHostTargets(self.targets_,providers,value))return self.fail();
    return true;
}
bool DirectPreparation::mode(void* p,std::uint32_t value,in::BasePrepareState& base,
                             in::BasePrepareConfig&) noexcept {
    auto& self=*static_cast<DirectPreparation*>(p);
    if(self.failed_||&base!=&self.state_.base)return self.fail();
    if(self.state_.resourceMode==value)return true; // Actual equal branch.
    self.state_.resourceMode=value; //1643aac precedes the new resource builder.
    return self.fail();
}
in::BasePrepareResult DirectPreparation::prepare(in::BasePrepareConfig& config) noexcept {
    if(failed_)return in::BasePrepareResult::unsupported;
    const auto hooks=baseHooks();
    const auto result=in::prepareBase(state_.base,config,hooks);
    if(result==in::BasePrepareResult::unsupported)fail();
    return result;
}
} // namespace reloaded::dsp::experimental::mac_host_prepare_v1
