#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace reloaded::dsp::experimental::mac_public_controls_v1::selected_data {
// Exact internal DSP IDs and native descriptor bits from qualified captures.
// These names do not replace the application's Portuguese UI labels.
// No SDK numeric ID, group namespace, restore codec or normalized mapping.
struct Seed {
    std::string_view id,name,unit;
    std::uint32_t controlMode,kind;
    std::array<std::uint32_t,5> candidateLowerUpperIntervalSkew;
};
inline constexpr std::array<Seed,31> descriptors{{
    {"linkedState","Cab Linked State","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"cabSelectLinked","Cab Select Linked","",1u,2u,{0x00000000u,0x00000000u,0x40000000u,0x3f800000u,0x3f800000u}},
    {"cabSelectUnlinked","Cab Select Unlinked","",1u,2u,{0x00000000u,0x00000000u,0x40000000u,0x3f800000u,0x3f800000u}},
    {"activeL","Cab L Active","",2u,3u,{0x3f800000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"mic0L","Cab 0 L Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"mic1L","Cab 1 L Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"mic2L","Cab 2 L Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"levelL","Cab L Level","dB",0u,1u,{0x00000000u,0xc2200000u,0x40c00000u,0x3dcccccdu,0x409eb439u}},
    {"panL","Cab L Pan","",0u,1u,{0x00000000u,0xbf800000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"distanceL","Cab L Distance","",0u,1u,{0x00000000u,0x00000000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"positionL","Cab L Position","",0u,1u,{0x00000000u,0x00000000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"phaseL","Cab L Phase","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"stereoL","Cab L Stereo","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"activeR","Cab R Active","",2u,3u,{0x3f800000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"mic0R","Cab 0 R Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"mic1R","Cab 1 R Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"mic2R","Cab 2 R Microphone","",1u,2u,{0x00000000u,0x00000000u,0x41200000u,0x3f800000u,0x3f800000u}},
    {"levelR","Cab R Level","dB",0u,1u,{0x00000000u,0xc2200000u,0x40c00000u,0x3dcccccdu,0x409eb439u}},
    {"panR","Cab R Pan","",0u,1u,{0x00000000u,0xbf800000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"distanceR","Cab R Distance","",0u,1u,{0x00000000u,0x00000000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"positionR","Cab R Position","",0u,1u,{0x00000000u,0x00000000u,0x3f800000u,0x3a83126fu,0x3f800000u}},
    {"phaseR","Cab R Phase","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"stereoR","Cab R Stereo","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"roomActiveL","Room Active L","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"roomSendL","Room Send L","dB",0u,1u,{0xc0c00000u,0xc2200000u,0x40c00000u,0x3dcccccdu,0x409eb439u}},
    {"roomActiveR","Room Active R","",2u,3u,{0x00000000u,0x00000000u,0x3f800000u,0x3f800000u,0x3f800000u}},
    {"roomSendR","Room Send R","dB",0u,1u,{0xc0c00000u,0xc2200000u,0x40c00000u,0x3dcccccdu,0x409eb439u}},
    {"roomPredelay","Room Pre Delay","ms",0u,1u,{0x40a00000u,0x3f800000u,0x42c80000u,0x3dcccccdu,0x3f19999au}},
    {"roomHpf","Room Rev High Pass","Hz",0u,1u,{0x42a00000u,0x41a00000u,0x44480000u,0x3f800000u,0x3f19999au}},
    {"roomLpf","Room Rev Low Pass","Hz",0u,1u,{0x457a0000u,0x44480000u,0x469c4000u,0x3f800000u,0x3f19999au}},
    {"roomSize","Room Size","",1u,2u,{0x3f800000u,0x00000000u,0x40000000u,0x3f800000u,0x3f800000u}},
}};
} // namespace reloaded::dsp::experimental::mac_public_controls_v1::selected_data
