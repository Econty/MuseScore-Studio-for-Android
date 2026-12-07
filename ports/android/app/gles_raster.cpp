// SPDX-License-Identifier: GPL-3.0-only
#include "gles_raster.h"

#include <algorithm>
#include <GLES2/gl2.h>

namespace muse::android {
bool readFramebufferTile(RasterPage& target, const Rect& tile, std::vector<uint8_t>& scratch)
{
    const size_t stride = static_cast<size_t>(tile.width()) * 4;
    scratch.resize(stride * tile.height());
    glReadPixels(0, 0, tile.width(), tile.height(), GL_RGBA, GL_UNSIGNED_BYTE, scratch.data());
    if (glGetError() != GL_NO_ERROR) {
        return false;
    }
    for (int row = 0; row < tile.height(); ++row) {
        const auto* source = scratch.data() + static_cast<size_t>(tile.height() - row - 1) * stride;
        auto* destination = target.rgba.data() + (static_cast<size_t>(tile.y() + row) * target.size.width() + tile.x()) * 4;
        std::copy_n(source, stride, destination);
    }
    return true;
}

void unpremultiplyRaster(RasterPage& target)
{
    for (size_t i = 0; i < target.rgba.size(); i += 4) {
        const unsigned alpha = target.rgba[i + 3];
        if (alpha > 0 && alpha < 255) {
            for (size_t channel = 0; channel < 3; ++channel) {
                target.rgba[i + channel] = std::min(255u, (target.rgba[i + channel] * 255u + alpha / 2) / alpha);
            }
        }
    }
}
}
