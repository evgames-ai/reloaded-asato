#pragma once
#include <cstdint>

namespace reloaded::dsp::mod {
struct ModBlockRamp {
    // The renderer reads factor/current/target/epsilon/active. Its first two
    // setup words are retained verbatim; their physical units are not assumed.
    float configuration=48000.f,coefficient=0.f,factor=0.f,current=0.f,target=0.f,epsilon=.01f;
    std::uint32_t active=0;
};
static_assert(sizeof(ModBlockRamp)==28);
// 1406084f0: emits current+i*delta; retained endpoint is sample31, not32.
void renderModBlockRamp32(float* output,ModBlockRamp&) noexcept;

struct ModSlewState {
    float sampleRate=44100.f,attack=0.f,attackStep=1.f,release=0.f,releaseStep=1.f;
    float upTime=0.f,upCurve=1.f,downTime=0.f,downCurve=1.f,minimumStep=.01f,timeScale=1.f;
    std::uint32_t mode=0,useTimeScale=0;
    float target=0.f,intermediate=0.f,current=0.f;
};
static_assert(sizeof(ModSlewState)==64);
// Full14218fdf0..14218fff3, all five native modes0..4.
void advanceModSlew(ModSlewState&) noexcept;

struct ModCosineWaveState {
    float phase=0.f,previousPhase=0.f,phaseOffset=0.f,split=.5f,warp=0.f;
    std::int32_t wrap=1;
    std::uint32_t invert=0;
};
// The actual shape0 branch of14218f7c0 plus14218f640; this is the
// fixed primary shape used by the Mod Tremolo public controls. Other hidden
// waveform IDs, including random shapes11..13, are not substituted here.
float modCosineWaveSample(float phase,ModCosineWaveState&) noexcept;
}
