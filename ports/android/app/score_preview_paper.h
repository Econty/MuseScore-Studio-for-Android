// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace muse::android {
// The cached raster of a printed score must read as white paper even in
// Night mode. Test the page margins, where notation occupies little area,
// rather than the score itself (which may have extensive dark illustrations).
// Transparent or dark margins are not acceptable: they let the UI
// theme show through instead of presenting opaque paper. A rejected preview is regenerated from the original score,
// not inverted, preserving intentional engraving/image colors.
inline bool hasPrintablePreviewPaper(int width, int height, std::span<const uint8_t> rgba)
{
    if (width <= 0 || height <= 0 || rgba.size() != size_t(width) * height * 4) {
        return false;
    }
    unsigned samples = 0;
    unsigned white = 0;
    const auto sample = [&](int x, int y) {
        const auto* pixel = rgba.data() + (size_t(y) * width + x) * 4;
        const int darkest = std::min({ int(pixel[0]), int(pixel[1]), int(pixel[2]) });
        white += darkest >= 235 && pixel[3] >= 250;
        ++samples;
    };
    // Take 32 samples along the page's perimeter, distributed across all
    // four margins. Ignore a few isolated ink/antialiasing pixels.
    for (int n = 0; n < 8; ++n) {
        const int x = std::min(width - 1, (2 * n + 1) * width / 16);
        const int y = std::min(height - 1, (2 * n + 1) * height / 16);
        sample(x, height / 64);
        sample(x, height - 1 - height / 64);
        sample(width / 64, y);
        sample(width - 1 - width / 64, y);
    }
    return white * 4 >= samples * 3;
}
}
