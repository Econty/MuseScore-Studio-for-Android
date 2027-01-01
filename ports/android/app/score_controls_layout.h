// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace muse::android {
inline constexpr double scoreControlCell = 34.;
inline constexpr double scoreControlIconWidth = 34.;
inline constexpr double scoreControlsLabelPadding = 7.;
inline constexpr double scoreControlsHeaderInset = 46.;
struct ScoreControlSlot { double x,y,width,height; };
struct ScoreControlsLayout {
    bool labelled=false;
    double height=0.;
    std::vector<ScoreControlSlot> slots;
};
inline double scoreControlsLabelWidth(double measured)
{
    return std::max(scoreControlCell, std::ceil(measured)+scoreControlIconWidth+2.*scoreControlsLabelPadding);
}
inline double scoreControlsCompactHeight(double width,size_t count)
{
    const auto columns=std::max<size_t>(1,size_t(std::max(0.,std::floor(width/scoreControlCell))));
    return ((count+columns-1)/columns)*scoreControlCell;
}
// Redistribute only when the safe lane is smaller than the actually used
// row. A cutout must not compress labels just because unused viewport
// width disappeared. Preserve glyph/hit width before compacting text.
inline std::vector<ScoreControlSlot> scoreControlsFitLane(std::span<const ScoreControlSlot> slots,double width)
{
    std::vector<ScoreControlSlot> result;
    if(slots.empty()||width<=0.)return result;
    double used=0.;for(auto& slot:slots)used+=slot.width;
    const double base=std::min(scoreControlCell,width/double(slots.size()));
    const double extra=std::max(0.,used-base*slots.size());
    const double ratio=width>=used?1.:extra>0.?std::clamp((width-base*slots.size())/extra,0.,1.):0.;
    double x=0.;
    for(const auto& slot:slots){
        const double w=base+(slot.width-base)*ratio;
        result.push_back({x,slot.y,w,slot.height});x+=w;
    }
    return result;
}
inline ScoreControlsLayout scoreControlsLayout(double width,double height,std::span<const double> labelWidths,bool allowLabels=true)
{
    auto pack=[&](bool labelled) {
        ScoreControlsLayout layout;
        layout.labelled=labelled;
        if (width<=0. || labelWidths.empty()) return layout;
        double x=0.,y=0.;
        for (const double measured : labelWidths) {
            const double w=labelled ? scoreControlsLabelWidth(measured) : scoreControlCell;
            if (labelled && w>width) return ScoreControlsLayout{};
            if (x>0. && x+w>width) { x=0.; y+=scoreControlCell; }
            layout.slots.push_back({x,y,w,scoreControlCell});
            x+=w;
        }
        layout.height=y+scoreControlCell;
        return layout;
    };
    auto labels=pack(true);
    if (allowLabels && labels.labelled && labels.slots.size()==labelWidths.size() && labels.height<=height+.01) return labels;
    return pack(false);
}
}
