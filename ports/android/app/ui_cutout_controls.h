// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "gles_painter.h"
#include "cutout_motion.h"
#include "draw/painter.h"
namespace muse::android {
inline GlesPainter* uiCutoutPainter(draw::Painter& painter)
{
    return dynamic_cast<GlesPainter*>(painter.provider().get());
}
inline bool uiCutoutsActive(draw::Painter& painter)
{
    auto* p=uiCutoutPainter(painter);return p&&p->uiCutoutsActive();
}
inline RectF uiFitRow(draw::Painter& painter,const RectF& bounds,double minWidth=24.)
{
    const auto* provider=uiCutoutPainter(painter);
    return provider?provider->fitUiRow(bounds,minWidth):bounds;
}
inline RectF uiFitControl(draw::Painter& painter,const RectF& bounds,double minWidth=24.,double minHeight=20.)
{
    const auto* provider=uiCutoutPainter(painter);
    return provider?provider->fitUiControl(bounds,minWidth,minHeight):bounds;
}
inline std::vector<RectF> uiFitControls(draw::Painter& painter,const std::vector<RectF>& preferred,const RectF& row,double minWidth=24.)
{
    const auto* provider=uiCutoutPainter(painter);
    return provider?provider->fitUiControls(preferred,row,minWidth):preferred;
}
// Dense non-scrollable rows prefer the normal semantic plan. When no
// complete plan exists, compact all siblings together into one safe lane;
// this is an exceptional fallback, not the ordinary style/placement.
inline std::vector<RectF> uiFitDenseRow(draw::Painter& painter,const std::vector<RectF>& preferred,
                                     const RectF& row,double minWidth,double compactMinWidth=9.)
{
    auto plan=uiFitControls(painter,preferred,row,minWidth);
    if(preferred.empty()||std::all_of(plan.begin(),plan.end(),[](const auto& r){return r.isValid();}))return plan;
    double total=0.;for(const auto& r:preferred)total+=r.width();
    const auto lane=uiFitRow(painter,row,preferred.size()*compactMinWidth);
    if(!lane.isValid()||total<=0.)return plan;
    const double factor=std::min(1.,lane.width()/total);
    double x=lane.left();
    for(size_t i=0;i<preferred.size();++i){
        const double width=preferred[i].width()*factor;
        if(width<compactMinWidth)return plan;
        x+=width;
    }
    x=lane.left();
    for(size_t i=0;i<preferred.size();++i){
        const double width=preferred[i].width()*factor;
        plan[i]=RectF(x,preferred[i].top(),width,preferred[i].height());x+=width;
    }
    return plan;
}
// Fixed paged lists must base pagination on available row allocations, never
// silently discard the item assigned to a row that is fully covered.
inline std::vector<RectF> uiFixedRows(draw::Painter& painter,const RectF& list,double rowHeight,size_t count,double minimum=42.)
{
    std::vector<RectF> rows;rows.reserve(count);
    for(size_t i=0;i<count;++i){
        const auto row=uiFitRow(painter,RectF(list.left(),list.top()+i*rowHeight,list.width(),rowHeight),minimum);
        if(row.isValid())rows.push_back(row);
    }
    return rows;
}
// Pass an already allocated target plan and stable IDs for this semantic group.
// Draw and register hits at frame.bounds; scope frame.opacity per individual
// control only. Repaint while frame.animating in event-driven hosts.
inline CutoutMotionFrame uiAnimateControls(draw::Painter& painter,CutoutGroupMotion& motion,
                                          const std::vector<RectF>& preferred,const std::vector<RectF>& target,
                                          const RectF& row,const std::vector<uint64_t>& keys,double nowMs)
{
    const auto* provider=uiCutoutPainter(painter);
    const bool enabled=provider&&provider->uiCutoutMotionEnabled();
    return motion.update(preferred,target,enabled?provider->hardUiObstacles(row):std::vector<RectF>{},keys,nowMs,enabled);
}
inline std::vector<RectF> uiRowIntervals(draw::Painter& painter,const RectF& row)
{
    const auto* provider=uiCutoutPainter(painter);
    return provider?provider->uiRowIntervals(row):std::vector<RectF>{row};
}
// Scrollable content must be able to pass the obstruction, not abandon
// a fully covered row/cell. Reserve one complete row plus the vertical span
// of actual intersecting contours; keep the normal scrollbar gutter.
inline CutoutScrollPadding uiCutoutScrollPadding(draw::Painter& painter,const RectF& viewport,double rowHeight)
{
    const auto* provider=uiCutoutPainter(painter);
    if(!provider||!provider->uiCutoutsActive()||!viewport.isValid())return {};
    return cutoutScrollPadding(viewport,provider->hardUiObstacles(viewport),rowHeight);
}
// Fixed-cell callers without a wrapping container keep the old allocation
// when no usable rectangle exists; containers must handle invalid fit
// results via own row flow/scroll. Never move into a neighbor's allocation.
inline RectF uiFitOrOriginal(draw::Painter& painter,const RectF& bounds,double minWidth,double minHeight)
{
    const auto fitted=uiFitControl(painter,bounds,minWidth,minHeight);
    return fitted.isValid()?fitted:bounds;
}
}
