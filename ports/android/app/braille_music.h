// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <optional>
#include <string_view>
#include "engraving/dom/score.h"

namespace muse::android {
struct BrailleCell {
    int step = -1;
    mu::engraving::Pad duration = mu::engraving::Pad::NOTE4;
};

constexpr unsigned brailleDots(std::string_view dots)
{
    unsigned pattern = 0;
    for (const auto dot : dots) {
        pattern |= 1u << (dot - '1');
    }
    return pattern;
}

constexpr char16_t brailleCharacter(unsigned dots)
{
    return static_cast<char16_t>(0x2800 + (dots & 63u));
}

// Music Braille note shapes use the same signs for the large and small value groups.
inline constexpr std::array<unsigned, 7> brailleEighths {
    brailleDots("145"), brailleDots("15"), brailleDots("124"), brailleDots("1245"),
    brailleDots("125"), brailleDots("24"), brailleDots("245")
};
inline constexpr std::array<unsigned, 4> brailleRests {
    brailleDots("134"), brailleDots("136"), brailleDots("1236"), brailleDots("1346")
};
inline constexpr std::array<unsigned, 4> brailleValueDots {
    brailleDots("36"), brailleDots("3"), brailleDots("6"), 0
};

inline std::optional<BrailleCell> decodeBrailleMusic(unsigned dots, bool shortValues)
{
    using mu::engraving::Pad;
    constexpr std::array longPads { Pad::NOTE1, Pad::NOTE2, Pad::NOTE4, Pad::NOTE8 };
    constexpr std::array shortPads { Pad::NOTE16, Pad::NOTE32, Pad::NOTE64, Pad::NOTE128 };
    const auto& pads = shortValues ? shortPads : longPads;
    for (size_t value = 0; value < pads.size(); ++value) {
        if (dots == brailleRests[value]) {
            return BrailleCell { -1, pads[value] };
        }
        for (size_t step = 0; step < brailleEighths.size(); ++step) {
            if (dots == (brailleEighths[step] | brailleValueDots[value])) {
                return BrailleCell { static_cast<int>(step), pads[value] };
            }
        }
    }
    return std::nullopt;
}
}
