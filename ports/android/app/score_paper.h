// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "draw/types/color.h"

namespace muse::draw {
class Pixmap;
}

namespace muse::android {
// Only used for on-screen notation. Wallpaper assets live in the activity.
struct ScorePaper {
    draw::Color color = draw::Color::WHITE;
    const draw::Pixmap* wallpaper = nullptr;
    bool invert = false;
    bool printPreview = false;
    bool operator==(const ScorePaper&) const = default;
};
}
