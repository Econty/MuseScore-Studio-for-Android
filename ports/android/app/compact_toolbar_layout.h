// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
namespace muse::android {
// One continuous 34 dp row, in the same logical order as the desktop toolbar.
// The whole row is clipped and scrollable, including the adjacent overview/parts/mixer group.
inline constexpr double compactToolbarCell=34.;
inline constexpr double compactToolbarGroupWidth=3.*compactToolbarCell;
inline constexpr double compactToolbarHeight=36.;
struct CompactToolbarLayout {
    double viewportWidth=0.,contentWidth=0.,scroll=0.,overflow=0.;
};
inline CompactToolbarLayout compactToolbarLayout(double width,double content,double scroll)
{
    CompactToolbarLayout result;
    result.viewportWidth=std::max(0.,width);
    result.contentWidth=std::max(0.,content);
    result.overflow=std::max(0.,result.contentWidth-result.viewportWidth);
    result.scroll=std::clamp(std::isfinite(scroll)?scroll:0.,0.,result.overflow);
    return result;
}
}
