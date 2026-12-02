// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "global/types/string.h"

namespace muse::android {
struct TimelineTrack {
    String name;
    bool visible;
    size_t firstStaff;
    size_t endStaff;
};

struct TimelineCell {
    size_t measure;
    std::optional<size_t> part;
};

struct TimelineSelection {
    int firstTick;
    int lastTick;
    size_t firstStaff;
    size_t endStaff;

    bool operator==(const TimelineSelection&) const = default;
};

enum class TimelineMark { Tempo, Key, Time, Rehearsal, Repeats, Count };
inline constexpr size_t timelineMarkCount = static_cast<size_t>(TimelineMark::Count);

struct TimelineMeasure {
    int number;
    bool irregular;
    int startTick;
    std::array<String, timelineMarkCount> marks;
    std::vector<size_t> soundingTracks;
};

struct TimelineData {
    std::vector<TimelineTrack> tracks;
    std::vector<TimelineMeasure> measures;
    std::optional<size_t> measureAtTick(int tick) const;
};
}
