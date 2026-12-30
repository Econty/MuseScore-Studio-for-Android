// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include "draw/types/geometry.h"
namespace muse::android {
inline constexpr size_t mixerCascadeCapacity=4; // source, bank, group, subgroup
// Preserve adjacent, entirely visible popups whenever possible. On very narrow
// displays overlap only enough to retain an accessible strip of every parent.
inline std::array<RectF,mixerCascadeCapacity> mixerCascadeBounds(double width,double height,double top,
    PointF anchor,std::span<const double> naturalWidths,std::span<const double> heights,
    std::span<const double> parentRowOffsets,bool leftwards)
{
    std::array<RectF,mixerCascadeCapacity> boxes{};
    const size_t count=std::min(naturalWidths.size(),mixerCascadeCapacity);
    if(!count||width<=2.||height<=top+2.)return boxes;
    const double usable=width-2.;
    std::array<double,mixerCascadeCapacity> widths{};
    double total=0.;for(size_t i=0;i<count;++i){widths[i]=std::clamp(naturalWidths[i],1.,usable);total+=widths[i];}
    // Preserve minimum readable row width on phones if the full cluster fits;
    // otherwise only the extra wide menus shrink before overlap is necessary.
    if(total>usable){const double minimum=std::min(130.,usable);double excess=0.;
        for(size_t i=0;i<count;++i)excess+=std::max(0.,widths[i]-minimum);
        if(excess>0.){const double fraction=std::min(1.,(total-usable)/excess);for(size_t i=0;i<count;++i)widths[i]-=fraction*std::max(0.,widths[i]-minimum);}
    }
    total=0.;for(size_t i=0;i<count;++i)total+=widths[i];
    const double overlap=count>1?std::max(0.,(total-usable)/double(count-1)):0.;
    const double span=total-overlap*double(count-1);
    const double rootX=leftwards?anchor.x()-widths[0]:anchor.x();
    const double start=std::clamp(leftwards?rootX-(span-widths[0]):rootX,0.,std::max(0.,usable-span));
    double x=leftwards?start+span-widths[0]:start;
    double y=anchor.y();
    for(size_t i=0;i<count;++i){
        const double h=std::clamp(heights[i],1.,height-top-2.);
        if(i){x+=leftwards?-(widths[i]-overlap):widths[i-1]-overlap;y=boxes[i-1].top()+parentRowOffsets[i-1];}
        y=std::clamp(y,top,height-h-2.);
        boxes[i]=RectF(x,y,widths[i],h);
    }
    return boxes;
}
}
