#pragma once
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_prepare_v1::cold_data {
// Readonly word projections of immediate local selected-CF constructor stores.
// Not a Source ABI, complete constructor initializer, native instance binding,
// final persistent cold state, public projection or lifecycle/default policy.
// Clock stack-derived words require the valid/preserved caller-frame premise:
// latest STP17703b4 writes FA0 at SP190 and F90 at SP1a0, overwriting001c.
// A712B represented-code gap and later opaque effects remain open.
// Result752B SHA256: 85caa36c32666aeafef6e1b1bab0a8f96d7d7337ce45b74ae690c122f3cb4af3
// I+13d1ac: immediates41a00000/42700000 +VA4f22de0/4f1c5e8.
inline constexpr std::array<std::uint32_t,8> fdnDelayWords{{0x41a00000u,0x41daaaa4u,0x41f00000u,0x42255552u,0x42280000u,0x424d5552u,0x42655552u,0x42700000u}};
// I+13d1cc <-VA57c9ff4.
inline constexpr std::array<std::uint32_t,8> fdnInputWords{{0x3f3dd855u,0x3f01a3e1u,0x3f4b6141u,0x3f5f1c59u,0x3f3ee629u,0x3f6a9b0du,0x3f3a50a1u,0x3f756901u}};
// I+13d1ec <-VA57ca014.
inline constexpr std::array<std::uint32_t,8> fdnLeftWords{{0x3e666666u,0x3ee66666u,0x00000000u,0x00000000u,0x3ee66666u,0x3e666666u,0x3ee66666u,0x00000000u}};
// I+13d20c <-VA57ca034.
inline constexpr std::array<std::uint32_t,8> fdnRightWords{{0x3e666666u,0x00000000u,0x3ee66666u,0x3ee66666u,0x00000000u,0x3e666666u,0x00000000u,0x3ee66666u}};
// I+13d22c <-VA57ca054: source row/column order, no transpose.
inline constexpr std::array<std::array<std::uint32_t,8>,8> fdnMatrixWords{{
    {{0xbed0d54au,0x3d28bb6du,0x3ed84ab4u,0x3eefd10bu,0x3ea4916cu,0x3e32b389u,0x3d8a0380u,0x3f0b3a36u}},
    {{0xbed25b0cu,0xbdbf1e6bu,0x3eef205cu,0xbe232057u,0xbf250691u,0x3db810f1u,0x3ea901d8u,0xbe5c91f9u}},
    {{0xbe8abce9u,0xbf046fa7u,0xbed9d346u,0x3eb42776u,0xbea49cd9u,0x3e93153fu,0xbed1eb8au,0x3c450314u}},
    {{0xbee55ec6u,0x3e2bae6cu,0xbdd2b642u,0xbf36690cu,0x3dff570bu,0x3e5a2e09u,0xbeb90d26u,0x3e7d953du}},
    {{0xbece4d2du,0x3ea2329du,0x3defa71bu,0x3e80d2edu,0x3ddef3a5u,0xbee2cfeeu,0xbee60fedu,0xbf0012d1u}},
    {{0xbe199defu,0x3e188f82u,0xbe1789dfu,0x3d9f3ab9u,0x3eba9752u,0x3f26e871u,0x3e92d365u,0xbf0932a8u}},
    {{0xbeb7f513u,0x3eaf9c73u,0xbf1cde0cu,0x3debe83au,0xbe1e19acu,0xbe8b2a5du,0x3ef3a819u,0x3e4da465u}},
    {{0xbe8ddc16u,0xbf2c6d4fu,0xbce0df03u,0xbe4f91f4u,0x3ee15a08u,0xbebe6f09u,0x3e8e36a2u,0xbe0b561cu}},
}};
// I+16ef34 <-VA57ca154.
inline constexpr std::array<std::uint32_t,16> earlyTimesLeftWords{{0x41283055u,0x414054cau,0x41693c9fu,0x41a9cc64u,0x41bc0a72u,0x41d70866u,0x41e5b611u,0x420c6d43u,0x42103f97u,0x42196320u,0x421e9e1bu,0x422202deu,0x4223ae63u,0x4226f8bbu,0x422eed5du,0x423079a7u}};
// I+16ef74 <-VA57ca354.
inline constexpr std::array<std::uint32_t,16> earlyTimesRightWords{{0x411c758eu,0x416a6666u,0x4173816fu,0x41921f56u,0x41ad5d98u,0x41bc6704u,0x41d23c6au,0x420a9965u,0x42123d08u,0x4217b732u,0x42189bf5u,0x42214659u,0x42249cfbu,0x4227e2b7u,0x422f063fu,0x422fccb3u}};
// I+16efb4 <-VA57ca254.
inline constexpr std::array<std::uint32_t,16> earlyWeightsLeftWords{{0x3f1ba5e3u,0x3f081d7eu,0xbece8a72u,0xbe8de00du,0x3e6bb98cu,0x3e4e2196u,0xbe31758eu,0xbe2b851fu,0x3e19999au,0xbe04ea4bu,0x3dec8b44u,0xbdfbb2ffu,0x3e075f70u,0xbdf41f21u,0x3dd66cf4u,0x3dd49518u}};
// I+16eff4 <-VA57ca454.
inline constexpr std::array<std::uint32_t,16> earlyWeightsRightWords{{0x3f275254u,0x3edf62b7u,0xbec5d639u,0xbea4d014u,0x3e7f9724u,0x3e6b367au,0xbe41f213u,0xbe130be1u,0x3e00346eu,0xbe1eb852u,0x3e113405u,0x3de8a71eu,0xbdf79a6bu,0xbdcd9e84u,0x3dfd21ffu,0xbde7d567u}};
// VA4f1c338 ->I+11cf58 andI+12cf68; first2 words only.
inline constexpr std::array<std::uint32_t,2> modulatedFsDelayWords{{0x473b8000u,0x3f800000u}};
// VA4f1c5d8 ->I+13d0d4: controlFs/depth, not modulated Fs.
inline constexpr std::array<std::uint32_t,2> controlFsDepthWords{{0x473b8000u,0x00000000u}};
// VA4f1c5e0 ->I+13d0dc: control scalar/spread.
inline constexpr std::array<std::uint32_t,2> controlScalarSpreadWords{{0x40a00000u,0x40000000u}};
// VA4f22dd0 ->I+13cf94+28*j: scale +3histories, NOT whole row.
inline constexpr std::array<std::uint32_t,4> dampingPrefixWords{{0x37aec33eu,0x00000000u,0x00000000u,0x00000000u}};
inline constexpr std::uint32_t modulatedMinimumWord=0x3a2ec33eu;
inline constexpr std::uint32_t dampingBlendWord=0x00000000u;
// Direct STRB WZR at1770a44; distinct from the dampingBlend word.
inline constexpr std::uint8_t decayInhibitByte=0;
// I+13d0ec+14*j. These are5-word numeric records, not binary casts.
struct GainClockWords {
    std::uint32_t sampleRate,smoothingMilliseconds,current,target,remainingSamples;
};
inline constexpr std::array<GainClockWords,8> fdnGainClocks{{
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
    {0x473b8000u,0x41200000u,0x00000000u,0x00000000u,0x00000000u},
}};
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1::cold_data
