#pragma once
#include "Controls.hpp"

namespace reloaded::dsp::experimental::mac_common_controls_v1 {
// Project only the qualified LOCAL constructor stores on the actual first31
// scalar owners: mode/requested/current/increment/dirty/N/remaining, plus
// selectionToggle/choices/live. Transport callback/context/probe, Main cache
// and counter, other common groups and all downstream DSP are preserved.
// No callback, arithmetic, normalization or inferred descriptor/default seed.
//
// These stores precede Source child call1770188. This is not a full native
// constructor, proof of later preservation, public defaults or a prepared
// graph. Caller supplies accessible initialized live typed owners and stable
// disjoint administration. Address/identity admission precedes every write;
// it is not VM/lifetime validation. No concurrent writers or reentry.
bool projectLocalCommonCtor(const CommonControlState&) noexcept;
} // namespace reloaded::dsp::experimental::mac_common_controls_v1
