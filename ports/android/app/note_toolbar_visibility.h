// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace muse::android {
// Persisted indices: 44=1024th; 45/46/47=double/triple/quadruple dot.
// They remain available in Customize toolbar and Rhythm and Tuplets.
inline constexpr uint64_t advancedNoteToolbarMask=(uint64_t{0xf}<<44);
inline constexpr uint64_t defaultNoteToolbar=~advancedNoteToolbarMask;
inline constexpr uint64_t migrateNoteToolbarVisibility(uint64_t oldMask){return oldMask&defaultNoteToolbar;}
}
