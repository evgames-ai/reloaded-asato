#include "Processing.hpp"
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "The selected processing projection requires Apple ARM64."
#endif

namespace reloaded::dsp::experimental::mac_host_processing_v1 {
namespace {
namespace df=::reloaded::dsp::experimental::mac_host_defaults_v1;
namespace io=::reloaded::dsp::experimental::mac_io_clock_v1;
namespace cp=::reloaded::dsp::experimental::mac_room_composition_v1;
namespace in=::reloaded::dsp::experimental::mac_room_initialization_v1;
constexpr std::size_t frameBytes=32*sizeof(float);

struct Extra {
    std::array<cab::AddressSpan,160> spans{};
    std::size_t count=0;
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(count==spans.size()||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        if(!cab::addressSpan(pointer,bytes,spans[count]))return false;
        ++count;return true;
    }
    template<class T>bool object(const T& v) noexcept {return add(&v,sizeof(v),alignof(T));}
    template<class Table>bool records(const Table& table,bool includeTable) noexcept {
        if(!table.data()||table.size()>SIZE_MAX/sizeof(cab::ScalarRecord*))return false;
        if(includeTable&&!add(table.data(),table.size()*sizeof(cab::ScalarRecord*),
                              alignof(cab::ScalarRecord*)))return false;
        for(const auto* record:table)
            if(!add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
        return true;
    }
};

bool structure(const RouteState& s,const Frame32& f,const RouteWork& w) noexcept {
    // No live counts, FP values or resource pointer VALUE are read here.
    // Base.records is already covered by Main's Base administrative span.
    if(&s.host.ranges!=&s.main.graph.base.records)return false;
    if(!w.saved.valid())return false;
    const auto& saved=w.saved.views();
    if(saved.elements.size()!=64u||saved.channels.size()!=2u
       ||saved.channels[0]!=saved.elements.data()
       ||saved.channels[1]!=saved.elements.data()+32)return false;
    if(!mn::admitMainStorage32(f.channels[0],f.channels[1],s.main,w.main,{}))return false;
    Extra extra;
    const auto& base=s.main.graph.base;
    if(!extra.object(s)||!extra.object(f)||!extra.object(f.channels)||!extra.object(w)
       ||!extra.object(s.host)||!extra.object(s.host.controlMode)
       ||!extra.object(s.host.flag10)||!extra.object(s.host.flag11)||!extra.object(s.host.flag12)
       ||!extra.object(s.host.mix)||!extra.object(s.host.outputFactor)
       ||!extra.object(s.host.savedInputFactor)||!extra.object(s.dirty)
       ||!extra.object(s.inputCount)||!extra.object(s.outputCount)||!extra.object(s.savedResource)
       ||!extra.object(base.ready)||!extra.object(base.blockSize)
       ||!extra.object(base.flag0)||!extra.object(base.flag1)
       ||!extra.object(w.saved)||!extra.object(saved)
       ||!extra.add(w.saved.elementBacking().data(),
                    w.saved.elementBacking().size_bytes(),alignof(float))
       ||!extra.add(w.saved.channelBacking().data(),
                    w.saved.channelBacking().size_bytes(),alignof(float*)))return false;
    for(const auto range:s.host.ranges) {
        if(range.size()<2||range.size()>SIZE_MAX/sizeof(hc::ClockRecord)
           ||!extra.add(range.data(),range.size()*sizeof(hc::ClockRecord),alignof(hc::ClockRecord)))return false;
    }
    const auto& p=s.main.graph.prework;
    if(!extra.records(p.common.first31,true)||!extra.records(p.common.afterModules8,true)
       ||!extra.records(p.common.afterAuxiliary2,true)||!extra.records(p.common.final11,true)
       ||!extra.records(p.auxiliary.controls,true))return false;
    // The first Main admission proved these bank/table addresses. All seven
    // scalar records are now used by actual BoundPrework, not only1/5/6.
    for(const auto* bank:p.banks)if(!extra.records(bank->controls,false))return false;
    return mn::admitMainStorage32(f.channels[0],f.channels[1],s.main,w.main,
                                 {extra.spans.data(),extra.count});
}

std::uint8_t acquire(const std::uint8_t& value) noexcept {
    unsigned result;
    asm volatile("ldarb %w0, [%1]":"=r"(result):"r"(&value):"memory");
    return static_cast<std::uint8_t>(result);
}
void releaseClear(std::uint8_t& value) noexcept {
    asm volatile("stlrb wzr, [%0]"::"r"(&value):"memory");
}
bool zero(float value) noexcept {
    unsigned result;
    asm volatile("fcmp %s1, #0.0\n\tcset %w0, eq":"=r"(result):"w"(value):"cc");
    return result!=0;
}
RouteResult failure(RouteStage stage) noexcept {return {RouteStatus::unsupported,stage};}
enum class Decision {main,skip,bypass,unsupported};
Decision choose(const RouteState& s) noexcept {
    const auto& first=s.host.ranges[1][0];
    const float increment=cab::fromBits(first.preserved[2]);
    if(!cab::finite(increment))return Decision::unsupported;
    if(!zero(increment)) {
        if(s.host.controlMode==2u)(void)acquire(s.host.flag12);
        return Decision::main; // current is not consumed by this predicate.
    }
    const float current=cab::fromBits(first.preserved[0]);
    const std::uint32_t mode=s.host.controlMode;
    if(mode==2u) {
        const std::uint8_t flag=acquire(s.host.flag12); // BEFORE current comparison.
        if(!cab::finite(current))return Decision::unsupported;
        if(!zero(current)||!(flag&1u))return Decision::main;
    } else {
        if(!cab::finite(current))return Decision::unsupported;
        if(!zero(current))return Decision::main;
    }
    // The second read is intentional. This is the SAME host.flag12/I7a.
    return acquire(s.host.flag12)&1u?Decision::bypass:Decision::skip;
}
} // namespace

RouteResult processPostPrescaleDirect32(const RouteState& s,Frame32& f,RouteWork& w) noexcept {
    if(!structure(s,f,w))return failure(RouteStage::structure);
    const auto math=in::systemFilterUpdateMath();
    if(!cp::boundPrework(s.main.graph.prework,0u,in::selectedUpdateDispatch,math))
        return failure(RouteStage::ordinaryPrework);
    if(acquire(s.dirty)&1u) {
        releaseClear(s.dirty);
        const auto providers=df::localDefaultProviders();
        if(!hc::forceHostTargets(s.host,providers,0u))return failure(RouteStage::hostTargets);
    }
    if(s.inputCount!=2u)return failure(RouteStage::savedInput);
    if(s.savedResource!=0u)return failure(RouteStage::savedInput);
    if(!structure(s,f,w))return failure(RouteStage::savedInput);
    std::memcpy(w.saved.views().channels[0],f.channels[0],frameBytes);
    std::memcpy(w.saved.views().channels[1],f.channels[1],frameBytes);

    const auto decision=choose(s);
    if(decision==Decision::unsupported)return failure(RouteStage::decision);
    if(decision==Decision::bypass)return failure(RouteStage::bypass);
    const bool runMain=decision==Decision::main;
    if(runMain) {
        std::uint32_t ignored=0;
        if(!df::defaultProbe(nullptr,ignored,s.host))return failure(RouteStage::inputClocks);
        // Ignore actual G0 result. Fresh count/pointer values follow that call.
        if(s.inputCount!=2u||!structure(s,f,w))return failure(RouteStage::inputClocks);
        for(unsigned channel=0;channel<2;++channel)
            if(!io::multiplyClock32(f.channels[channel],s.host.ranges[2][channel]))
                return failure(RouteStage::inputClocks);
        if(!mn::processMain32(f.channels[0],f.channels[1],s.main,w.main))
            return failure(RouteStage::main);
    }
    if(s.outputCount!=2u||!structure(s,f,w))return failure(RouteStage::outputClocks);
    for(unsigned channel=0;channel<2;++channel)
        if(!io::multiplyClock32(f.channels[channel],s.host.ranges[1][channel]))
            return failure(RouteStage::outputClocks);
    // Fixed stereo admission at the fresh min(outputCount,inputCount) boundary.
    if(s.outputCount!=2u||s.inputCount!=2u||!structure(s,f,w))return failure(RouteStage::savedMix);
    if(!io::mixClock32(f.channels[0],w.saved.views().channels[0],s.host.ranges[0][0]))
        return failure(RouteStage::savedMix);
    if(!io::mixClock32(f.channels[1],w.saved.views().channels[1],s.host.ranges[0][1]))
        return failure(RouteStage::savedMix);
    return {runMain?RouteStatus::completeMain:RouteStatus::completeSkip,RouteStage::complete};
}
} // namespace reloaded::dsp::experimental::mac_host_processing_v1
