// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace muse::android {
// A semantic label may consist of several fonts, but it must have one line.
// Text baselines coincide; decorative pictograms are optically centered on
// text ink, while music symbols put their lowest ink on the text baseline.
enum class UiInlineAnchor { Baseline, OpticalCenter, InkBottom };
struct UiInlineMetric {
    double advance=0., left=0., top=0., right=0., bottom=0.;
    UiInlineAnchor anchor=UiInlineAnchor::Baseline;
    double reservedWidth=0.;
};
struct UiInlinePlacement {
    double x=0., baseline=0.;
};
struct UiInlineLayout {
    double naturalWidth=0., horizontalScale=1.;
    std::vector<UiInlinePlacement> runs;
};
inline UiInlineLayout fitUiInlineGeometry(std::span<const UiInlineMetric> metrics,
                                         double width,double height,double gap=3.,
                                         double align=0.5)
{
    UiInlineLayout out;
    if(metrics.empty()||width<=0.||height<=0.)return out;
    gap=std::max(0.,gap);
    double referenceTop=0.,referenceBottom=0.;
    bool reference=false;
    for(auto& m:metrics)if(m.anchor==UiInlineAnchor::Baseline){
        if(!reference){referenceTop=m.top;referenceBottom=m.bottom;reference=true;}
        else{referenceTop=std::min(referenceTop,m.top);referenceBottom=std::max(referenceBottom,m.bottom);}
    }
    double x=0.,top=0.,bottom=0.;
    for(size_t i=0;i<metrics.size();++i) {
        const auto& m=metrics[i];
        if(!std::isfinite(m.advance)||!std::isfinite(m.left)||!std::isfinite(m.right)
            ||!std::isfinite(m.top)||!std::isfinite(m.bottom))return {};
        const double left=std::min(0.,m.left),right=std::max({0.,m.advance,m.right});
        const double natural=right-left;
        const double slot=std::max(natural,m.reservedWidth);
        const double shift=m.anchor==UiInlineAnchor::InkBottom?-m.bottom:
            m.anchor==UiInlineAnchor::OpticalCenter?(referenceTop+referenceBottom-m.top-m.bottom)*.5:0.;
        out.runs.push_back({x+(slot-natural)*.5-left,shift});
        if(i==0){top=m.top+shift;bottom=m.bottom+shift;}
        else{top=std::min(top,m.top+shift);bottom=std::max(bottom,m.bottom+shift);}
        x+=slot+(i+1<metrics.size()?gap:0.);
    }
    out.naturalWidth=x+1.5; // same common UI ink safety padding
    if(out.naturalWidth<=0.||bottom-top>height+1e-7)return {};
    out.horizontalScale=std::min(1.,width/out.naturalWidth);
    const double left=(width-out.naturalWidth*out.horizontalScale)*std::clamp(align,0.,1.);
    // Center text in the row, never reposition its baseline merely because
    // a taller inline pictogram joins it. Move only as far as required to
    // keep every run inside the cell.
    const double preferred=reference?(height-referenceBottom-referenceTop)*.5:(height-bottom-top)*.5;
    const double baseline=std::clamp(preferred,-top,height-bottom);
    for(auto& r:out.runs){r.x=left+(r.x+.75)*out.horizontalScale;r.baseline+=baseline;}
    return out;
}
}
