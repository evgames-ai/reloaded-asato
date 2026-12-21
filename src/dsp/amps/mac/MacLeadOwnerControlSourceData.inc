// Test-only data from bounded Source-static reads; no Source code execution.
constexpr std::array<unsigned,10> sourcePublicDestinations{{0,1,5,6,7,8,9,10,11,12}};
constexpr std::array<unsigned,13> sourceExternalDestinations{{0,1,2,255,3,4,5,6,7,8,9,10,11}};
constexpr std::array<std::array<unsigned,2>,12> sourceMonoDestinations{{
    {{9,255}},
    {{8,255}},
    {{11,255}},
    {{7,255}},
    {{6,255}},
    {{5,255}},
    {{4,255}},
    {{3,255}},
    {{2,255}},
    {{1,255}},
    {{0,10}},
    {{12,255}},
}};
constexpr std::array<std::uint32_t,6> sourceTaperWords{{0x00000000u,0x3e19999au,0x3e4ccccdu,0x3e4ccccdu,0x3f800000u,0x3f800000u}};
