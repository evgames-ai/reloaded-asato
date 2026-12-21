#pragma once

namespace reloaded::dsp::mod::mac {
struct TremoloVcaFrame {
    float wave,extra,mix,output;
};
// Supplied-input OWN primary-voice VCA graph. Three explicit fused nodes and
// (input*mix)*extra ordering; no state, clamping or FPCR changes. Finite bounded
// RN-even arithmetic; FZ is inherited. Native/public/cold identity is separate.
TremoloVcaFrame evaluateMacTremoloVca(float input,float depth,float voiceOutput,
    float voiceLevel,float baseline,float level) noexcept;
}
