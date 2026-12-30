// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstddef>
#include "draw/types/geometry.h"
namespace muse::android {
// Keep the original two-column hierarchy, but use tighter touch-friendly
// margins and tonal groups. On tall narrow screens the groups stack.
struct ExportDialogGeometry {
    RectF partsHeader, parts, selectAll, clearSelection, settingsHeader, settings, cancel, submit;
    RectF partsGroup, settingsGroup;
};
inline ExportDialogGeometry exportDialogGeometry(const RectF& panel)
{
    const double margin = 12.;
    const double left = panel.left() + margin, right = panel.right() - margin;
    const double top = panel.top() + 37., bottom = panel.bottom() - 12.;
    const double footer = bottom - 34.;
    ExportDialogGeometry g;
    const bool wide = panel.width() >= 540. || panel.height() < 300.;
    const double gap = wide ? 18. : 0.;
    const double w = (right - left - gap) / (wide ? 2. : 1.);
    const double settingsX = wide ? left + w + gap : left;
    const double headerHeight=20.;
    const double headerGap=6.;
    const double bodyOffset=headerHeight+headerGap;
    const double buttonGap=8.;
    const double partsBottom = wide ? bottom : top + std::max(32., (footer - top) * .40);
    g.partsHeader = { left, top, w, headerHeight };
    g.parts = { left, top + bodyOffset, w, std::max(0., partsBottom - 30. - buttonGap - top - bodyOffset) };
    const double btnGap=8.;
    const double half = (w - btnGap) / 2.;
    g.selectAll = { left, partsBottom - 30., half, 30. };
    g.clearSelection = { left + half + btnGap, partsBottom - 30., half, 30. };
    const double settingsTop = wide ? top : partsBottom + 12.;
    g.settingsHeader = { settingsX, settingsTop, w, headerHeight };
    g.settings = { settingsX, settingsTop + bodyOffset, w, std::max(0., footer - buttonGap - settingsTop - bodyOffset) };
    const double submitW = std::min(112., (right - settingsX - btnGap) / 2.);
    g.submit = { right - submitW, footer, submitW, 34. };
    g.cancel = { right - 2. * submitW - btnGap, footer, submitW, 34. };
    const auto group=[](const RectF& heading,const RectF& last) {
        return RectF(heading.left()-5.,heading.top()-4.,
                     heading.width()+10.,last.bottom()-heading.top()+8.);
    };
    g.partsGroup=group(g.partsHeader,g.clearSelection);
    g.settingsGroup=group(g.settingsHeader,g.settings);
    return g;
}

// Drop-down choices occupy an independent popup, never expand or reset the
// underlying settings scroll. Prefer below the field, then above when the
// latter has more space. The screen-bounded fallback still fits a row
// even on extreme short viewports.
inline constexpr double exportPopupRowHeight=36.;
inline constexpr double exportPopupPadding=6.;
inline double exportPopupContentHeight(size_t count) {return count*exportPopupRowHeight+2.*exportPopupPadding;}
inline RectF exportPopupGeometry(const RectF& screen,const RectF& anchor,size_t count)
{
    if(!screen.isValid()||!anchor.isValid()||!count)return {};
    const auto area=screen.adjusted(6.,6.,-6.,-6.);
    if(!area.isValid())return {};
    const double width=std::min(area.width(),std::max(180.,anchor.width()));
    const double x=std::clamp(anchor.left(),area.left(),area.right()-width);
    const double full=exportPopupContentHeight(count);
    const double below=std::max(0.,area.bottom()-anchor.bottom()-3.);
    const double above=std::max(0.,anchor.top()-area.top()-3.);
    if(below>=full||below>=above) {
        const double h=std::min(full,below);
        if(h>=exportPopupRowHeight+2.*exportPopupPadding)return {x,anchor.bottom()+3.,width,h};
    } else {
        const double h=std::min(full,above);
        if(h>=exportPopupRowHeight+2.*exportPopupPadding)return {x,anchor.top()-3.-h,width,h};
    }
    const double h=std::min(full,area.height());
    return {x,area.center().y()-h/2.,width,h};
}
inline double exportPopupMaxScroll(size_t count,double viewportHeight)
{
    return std::max(0.,exportPopupContentHeight(count)-viewportHeight);
}
inline double exportPopupReveal(size_t count,size_t focused,double scroll,double viewportHeight)
{
    const double start=exportPopupPadding+focused*exportPopupRowHeight;
    if(start<scroll)scroll=start-exportPopupPadding;
    if(start+exportPopupRowHeight>scroll+viewportHeight-exportPopupPadding)
        scroll=start+exportPopupRowHeight+exportPopupPadding-viewportHeight;
    return std::clamp(scroll,0.,exportPopupMaxScroll(count,viewportHeight));
}
}
