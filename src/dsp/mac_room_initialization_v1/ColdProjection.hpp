#pragma once
#include "../mac_room_prepare_v1/WidePrepare.hpp"

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
// Project ONLY qualified immediate local constructor writes onto one coherent
// OWN view. This is not a full constructor, ready-to-process/default state,
// native instance/public binding or final cold/lifecycle policy. Later actual
// parameter/callback writes may replace these local values.
//
// In particular this DOES NOT initialize FDN read/write heads, damping
// coefficient groups or gainCache; predelay delaySamples; early weights or
// read/write heads; modulation rate/increment/phases/endpoints; raw wide
// controls,flags/main levels,flag/post/selected-send gains. Those caller-owned
// fields retain their incoming bits. All storage must already be live and
// initialized by the caller; preserving it is not evidence for its values.
//
// Known stores include FDN rings/prefixes/control slots/clocks/tables; actual
// predelay Fs/head/flags/two clocks/history; early histories/table inputs;
// diffuser coefficients/heads/rings and four mix scales. Qualified Room gain
// clocks,cached dry values and selector/alignment scalars are projected too;
// neither128-float alignment ring is covered by these cold stores.
//
// Reuses prepare::initializeFilterNumericProjection in actual F1-then-F2
// constructor order. Its typed OWN math providers/dispatch, normal return,
// qualified FP environment and the saved frame/I lineage remain premises.
// No Source/extracted pointer, allocation, capture, reader or runtime binding.
// Storage/view identity is checked before writes. On a later provider failure
// earlier projected fields can remain changed; caller must latch false.
bool projectKnownCold(
    ::reloaded::dsp::experimental::mac_room_prepare_v1::WidePrepareState&,
    const ::reloaded::dsp::experimental::mac_room_prepare_v1::FilterDispatch&,
    const ::reloaded::dsp::experimental::mac_room_prepare_v1::FilterMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
