#include "StockRoom.hpp"
#include "Wave.hpp"
#include "../mac_main_v1/Main.hpp"
#include "../mac_room_initialization_v1/ColdProjection.hpp"
#include <cmath>
#include <math.h>

namespace reloaded::dsp::experimental::mac_room_v1 {
namespace mc = mac_cab_v1;
namespace prep = mac_room_prepare_v1;

namespace {
bool schedule(PhysicalGain& gain, float value) noexcept {
    return mc::scheduleTarget(gain, value) != mc::TargetResult::unsupported;
}
bool enabled(const StockRoom::Sends& sends) noexcept {
    return sends[0].active || sends[1].active;
}
} // namespace

bool StockRoom::prepare(float sampleRate, unsigned selection, const Sends& next,
                        const std::array<bool, 2>& directEnabled, const std::array<float, 2>& directLevels,
                        std::array<PhysicalGain, 2>& directGains,
                        std::array<PhysicalGain, 3>& outputGains) noexcept {
    // Fixed cabinet ambience at 48 kHz. The direct contribution is mixed by
    // the cabinet, so this owner uses a zero dry send.
    constexpr float dry=0.f, prepareDelayMs=50.f, defaultDelayMs=5.f, diffusion=.1f, earlyFeedback=.5f;
    constexpr float prepareDecay=5.f, defaultDecay=.5f;
    constexpr float lowDampingHz=100.f, lowDampingDb=-15.f, highDampingHz=4000.f, highDampingDb=-20.f;
    constexpr float motionHz=1.3f, motionDepthMs=2.f, blend=.7f;
    const prep::WidePrepareControls controls{dry, dry, prepareDelayMs, diffusion, earlyFeedback, prepareDecay,
        lowDampingHz, lowDampingDb, highDampingHz, highDampingDb, motionHz, motionDepthMs};
    prep::FilterPairPrepareState lowPass{room.network.filters[0], 0.f, {}, {}};
    prep::FilterPairPrepareState highPass{room.network.filters[1], 0.f, {}, {}};
    selectedSend={{sampleRate,50.f},{0.f,0.f,0.f}};
    prep::WidePrepareState state{room, fdn, {&lowPass, &highPass}, directGains, outputGains,
        selectedSend, controls, {},
        {std::uint8_t(directEnabled[0]), std::uint8_t(directEnabled[1])}, directLevels,
        0.f,0.f,0.f,0.f,0.f};
    const auto math=prep::systemFilterMath();
    if (!mac_room_initialization_v1::projectKnownCold(state, prep::selectedDispatch, math))
        return false;
    constexpr float butterworthQ=0x1.6a09e6p-1f;
    lowPass.parameters.fill({sampleRate,4000.f,butterworthQ,1.f,1u});
    highPass.parameters.fill({sampleRate,80.f,butterworthQ,1.f,3u});

    // Stock channel preparation and prework are owned by the surrounding
    // cabinet. The wide helper is used here for the common Room initialization.
    const prep::WidePrepareHooks hooks{nullptr,
        [](void*, auto&, auto&) noexcept { return true; },
        [](void*, unsigned, float, auto&) noexcept { return true; },
        [](void*, std::uint32_t, auto&) noexcept { return true; },
        [](void*, auto&) noexcept { return true; }};
    prep::PrepareConfig config{sampleRate};
    if (!prep::prepareWide(state, config, hooks, prep::selectedDispatch, math))
        return false;

    if (!setSendLevels(next))
        return false;
    if (enabled(next)) {
        if (!prep::resetFDN(fdn) || !schedule(room.dryMaster, 0.f) || !schedule(room.wetMaster, 1.f))
            return false;
        room.current=room.requested=1;
    }

    // The initial control pass follows prepare. It selects the 5 ms tap and
    // the medium decay, and uses a division for the modulation phase step.
    auto& network=room.network;
    network.phaseIncrement=mc::div(mc::mul(motionHz, mc::fromBits(0x43490fdbu)), sampleRate);
    network.earlyScale=1.f;
    network.lateScale=std::fma(-blend, 2.f, 2.f);
    auto& delay=predelay.state;
    delay.delaySamples[1]=static_cast<std::uint32_t>(mc::mul(sampleRate,
        std::fma(defaultDelayMs, .001f, mc::fromBits(0x3aaeb80fu))));
    delay.pending=true;
    if (!schedule(delay.gains[0], 0.f) || !prep::prepareDecay(fdn,defaultDecay))
        return false;
    sends=next;
    cabinet=selection;
    cachedCabinet=0;
    selectionBlocks=0;
    return true;
}

bool StockRoom::setSendLevels(const Sends& values) noexcept {
    const auto left=::__exp10f(mc::mul(values[0].levelDecibels,.05f));
    const auto right=::__exp10f(mc::mul(values[1].levelDecibels,.05f));
    return schedule(room.wetLeft, values[0].active?left:0.f)
        && schedule(room.wetRight, values[1].active?right:0.f);
}

bool StockRoom::selectMode(bool enable) noexcept {
    const auto requested=static_cast<std::uint32_t>(enable);
    if (room.transitionFlag && room.current!=room.requested) {
        room.current=room.requested;
        if (!schedule(room.current?room.wetMaster:room.dryMaster,1.f))
            return false;
    }
    room.transitionFlag=0;
    if (room.requested==requested)
        return true;
    room.requested=requested;
    if (room.current!=requested
        && !schedule(room.current?room.wetMaster:room.dryMaster,0.f))
        return false;
    room.transitionFlag=1;
    return true;
}

bool StockRoom::setParameters(unsigned selection, const Sends& next) noexcept {
    if (cabinet!=selection) {
        cabinet=selection;
        if (cabinet!=cachedCabinet) {
            selectedSend.timing.smoothingMilliseconds=10.f;
            if (!schedule(selectedSend,0.f))
                return false;
            selectionBlocks=0;
        }
    }
    if (sends[0].active==next[0].active && sends[1].active==next[1].active
        && sends[0].levelDecibels==next[0].levelDecibels && sends[1].levelDecibels==next[1].levelDecibels)
        return true;
    if (!setSendLevels(next) || !selectMode(enabled(next))
        || (enabled(next) && !enabled(sends) && !prep::resetFDN(fdn)))
        return false;
    sends=next;
    return true;
}

bool StockRoom::process(const std::array<mc::ChannelState, 2>& channels,
                        mc::ChannelStereoBlock& output) noexcept {
    std::uint32_t selected=0;
    if (!mac_main_v1::advancePeriodicSend(selectionBlocks,cabinet,cachedCabinet,selectedSend,selected))
        return false;
    if (room.current==0 && room.requested==0) {
        // Count cabinet-selection time even when there is no Room output.
        output={};
        mc::stereo32(output.left.data(),output.right.data(),selectedSend);
        return true;
    }
    output.left=channels[0].banks[selected].roomSend;
    output.right=channels[1].banks[selected].roomSend;
    mc::stereo32(output.left.data(),output.right.data(),selectedSend);
    const RoomProviders providers{&predelay,predelayProvider,&early,earlyProvider,nullptr,systemSine};
    return processRoom32(output.left.data(),output.right.data(),room,providers,work);
}

} // namespace reloaded::dsp::experimental::mac_room_v1
