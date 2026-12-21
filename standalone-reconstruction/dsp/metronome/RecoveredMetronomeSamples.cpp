#include "RecoveredMetronomeSamples.hpp"
namespace reloaded::dsp::metronome {
namespace {
#include "MetronomeSamples.inc"
}
MetronomeSampleView metronomeSample(unsigned soundset,unsigned voice)noexcept{
    return soundset<6&&voice<3?metronomeSampleViews[soundset][voice]:MetronomeSampleView{};
}
}
