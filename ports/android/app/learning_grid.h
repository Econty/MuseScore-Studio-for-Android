// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>

namespace muse::android {
struct LearningGrid {
    int columns;
    double tile;
    double gap;
};

// Use logical units so the grid naturally gains columns as UI scale falls.
// Select the column count closest to the preferred card size; stretch the
// equally-sized cards to fill the row exactly (the scrollbar is separate).
inline LearningGrid learningGrid(double available, bool compact)
{
    const double width = std::max(1., available);
    const double gap = compact ? 14. : 24.;
    const double preferred = compact ? 184. : 244.;
    const int columns = std::max(1, int(std::lround((width + gap) / (preferred + gap))));
    return { columns, (width - (columns - 1) * gap) / columns, gap };
}
}
