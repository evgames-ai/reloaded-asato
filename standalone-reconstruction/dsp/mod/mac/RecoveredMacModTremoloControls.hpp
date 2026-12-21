#pragma once

namespace reloaded::dsp::mod::mac {
// Supplied finite OWN inputs, RN-even and inherited FZ. These map the selected
// ordinary callbacks; they do not establish native public/cold-state identity.
// Invalid input leaves the disjoint output scalar unchanged.
bool mapMacModTremoloRate(float normalized,float& hertz) noexcept;
bool mapMacModTremoloVoiceTarget(float value,float& target) noexcept;
bool mapMacModTremoloVoiceStep(float milliseconds,float sampleRate,float& step) noexcept;
}
