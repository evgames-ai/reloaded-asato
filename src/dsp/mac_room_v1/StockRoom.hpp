#pragma once
#include "../cab/RecoveredCabRoom.hpp"
#include "../mac_cab_v1/Channel.hpp"
#include "../mac_room_prepare_v1/FDNPrepare.hpp"

namespace reloaded::dsp::experimental::mac_room_v1 {

// The stock cabinet owns the two input channels. Room reads the selected
// pre-pan sends from those channels and returns only the ambience.
class StockRoom final {
public:
    using Sends = std::array<cab::RoomSendParameters, 2>;
    StockRoom() = default;
    StockRoom(const StockRoom&) = delete;
    StockRoom& operator=(const StockRoom&) = delete;
    bool prepare(float sampleRate, unsigned cabinet, const Sends&,
                 const std::array<bool, 2>& directEnabled, const std::array<float, 2>& directLevels,
                 std::array<PhysicalGain, 2>& directGains,
                 std::array<PhysicalGain, 3>& outputGains) noexcept;
    bool setParameters(unsigned cabinet, const Sends&) noexcept;
    bool process(const std::array<mac_cab_v1::ChannelState, 2>&,
                 mac_cab_v1::ChannelStereoBlock& output) noexcept;

private:
    bool setSendLevels(const Sends&) noexcept;
    bool selectMode(bool enabled) noexcept;

    RoomState room{};
    PredelayOwner predelay{};
    EarlyOwner early{};
    RoomWork work{};
    mac_room_prepare_v1::FDNPrepareState fdn{room.network, predelay.state, early.state, 0.f, 0.f, 0, {}, {}};
    PhysicalGain selectedSend{};
    Sends sends{};
    std::uint32_t cabinet=0, cachedCabinet=0, selectionBlocks=0;
};

} // namespace reloaded::dsp::experimental::mac_room_v1
