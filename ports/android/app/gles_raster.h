// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "page_export.h"

namespace muse::android {
// OpenGL returns rows bottom-up with premultiplied colors. PNG uses straight alpha.
bool readFramebufferTile(RasterPage& target, const Rect& tile, std::vector<uint8_t>& scratch);
void unpremultiplyRaster(RasterPage& target);
}
