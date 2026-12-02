// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <vector>

#include "global/types/string.h"

namespace muse::android {
struct TimelineTrack {
    String name;
    bool visible;
};

struct TimelineMeasure {
    int number;
    bool irregular;
    std::vector<size_t> soundingTracks;
};

struct TimelineData {
    std::vector<TimelineTrack> tracks;
    std::vector<TimelineMeasure> measures;
};
}
