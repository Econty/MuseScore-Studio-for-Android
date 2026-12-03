// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>

#include "engraving/dom/drumset.h"
#include "global/types/bytearray.h"

namespace muse::android {
inline constexpr size_t maxDrumsetFileSize = 1024 * 1024;

std::optional<mu::engraving::Drumset> readDrumset(const ByteArray& data);
ByteArray writeDrumset(const mu::engraving::Drumset& drumset);
}
