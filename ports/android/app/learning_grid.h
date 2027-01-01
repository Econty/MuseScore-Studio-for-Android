// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include "gallery_spacing.h"

namespace muse::android {
struct LearningHeader {
    bool inlineTabs=false;
    double titleWidth=0., tabsX=0., tabsY=0., contentY=0.;
};
inline LearningHeader learningHeader(double width,double titleWidth,double searchWidth,double tabWidth)
{
    const double title=std::min(std::max(0.,width-searchWidth-8.),titleWidth+8.);
    const bool inlineTabs=title+12.+2.*tabWidth+12.+searchWidth<=width;
    return {inlineTabs,inlineTabs?title:std::max(0.,width-searchWidth-8.),
            inlineTabs?title+12.:0.,inlineTabs?3.:40.,inlineTabs?43.:78.};
}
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
    const double gap=gallerySpacing(compact).columnGap;
    const double preferred = compact ? 184. : 244.;
    const int columns = std::max(1, int(std::lround((width + gap) / (preferred + gap))));
    return { columns, (width - (columns - 1) * gap) / columns, gap };
}
}
