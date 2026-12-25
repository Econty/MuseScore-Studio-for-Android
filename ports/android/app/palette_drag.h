// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>

#include "draw/types/geometry.h"

namespace muse::android {
// Distinguish a touch drag from palette list scrolling. Once started,
// the caller owns the gesture until release/cancel, regardless of direction.
inline bool startsPaletteDrag(const PointF& travel, bool mouse, bool overScore)
{
    return std::hypot(travel.x(), travel.y()) > 5.
           && (mouse || std::abs(travel.x()) > 1.25 * std::abs(travel.y()) || overScore);
}
}
