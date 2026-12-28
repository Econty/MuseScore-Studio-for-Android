// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "page_export.h"

namespace muse::android {
void registerImageProvider();
Size rasterImageSize(const ByteArray& data);
RasterPage decodeRasterImage(const ByteArray& data, int dimensionLimit);
bool hasPrintableScorePreview(const ByteArray& png, int dimensionLimit);
ByteArray encodeScorePreview(const ByteArray& png, int dimensionLimit);
}
