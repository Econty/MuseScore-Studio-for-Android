// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_preview_paper.h"

#include <cassert>
#include <vector>

using muse::android::hasPrintablePreviewPaper;
int main()
{
    constexpr int width = 144, height = 200;
    std::vector<uint8_t> rgba(width * height * 4, 255);
    const auto pixel = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        auto* p = rgba.data() + (y * width + x) * 4;
        p[0] = r;
        p[1] = g;
        p[2] = b;
        p[3] = a;
    };
    // A printed score can contain black staves, colored notes, and large
    // images. Detect the paper, not the content.
    for (int y = 8; y < height - 8; ++y) {
        for (int x = 8; x < width - 8; ++x) {
            pixel(x, y, 0, 0, 0);
        }
    }
    pixel(9, 3, 0, 0, 0);
    assert(hasPrintablePreviewPaper(width, height, rgba));
    // Exact dark theme mapping for white paper/black ink used by old builds.
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const bool ink = rgba[(y * width + x) * 4] == 0;
            pixel(x, y, ink ? 236 : 22, ink ? 239 : 25, ink ? 246 : 31);
        }
    }
    assert(!hasPrintablePreviewPaper(width, height, rgba));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            pixel(x, y, 255, 255, 255, 0);
        }
    }
    assert(!hasPrintablePreviewPaper(width, height, rgba));
    assert(!hasPrintablePreviewPaper(0, height, rgba));
    assert(!hasPrintablePreviewPaper(width, height, {}));
}
