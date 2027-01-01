// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include "draw/types/geometry.h"

namespace muse::android {
// The document is one continuous coordinate space. Center its whole bounds,
// not the first sheet, in axes that fit; leave overflowing axes at their
// original inset so negative panning and zoom anchoring work as before.
inline PointF scoreViewportOrigin(const RectF& canvas, const RectF& document,
                                  double scale, double marginX, double marginY,
                                  bool centerX, bool centerY)
{
    const double x = centerX ? std::max(marginX, (canvas.width() - document.width() * scale) / 2.) : marginX;
    const double y = centerY ? std::max(marginY, (canvas.height() - document.height() * scale) / 2.) : marginY;
    return canvas.topLeft() + PointF(x, y) - document.topLeft() * scale;
}

inline PointF scoreMinimumPan(const RectF& canvas, const RectF& document,
                              double scale, double marginX, double marginY)
{
    return { std::min(0., canvas.width() - document.width() * scale - 2. * marginX),
             std::min(0., canvas.height() - document.height() * scale - 2. * marginY) };
}

inline PointF clampScorePan(const PointF& pan, const PointF& minimum)
{
    return { std::clamp(pan.x(), minimum.x(), 0.), std::clamp(pan.y(), minimum.y(), 0.) };
}

// Keep this inverse transform shared by note seeking and pinch anchoring.
inline PointF scoreDocumentPoint(const PointF& screen, const PointF& origin, const PointF& pan, double scale)
{
    return (screen - origin - pan) * (1. / scale);
}
inline PointF scorePanForAnchor(const PointF& screen, const PointF& origin, const PointF& document, double scale)
{
    return screen - origin - document * scale;
}

struct ScorePinchStep {
    PointF previousCenter, center;
    double zoomFactor=1.;
};

// A pinch is a moving two-finger frame, not only a change in spacing.
// Rebase whenever the set of contributing fingers changes; this prevents
// jumps when either finger is lifted or a third finger joins.
class ScorePinchGesture {
public:
    void reset(){m_previous.reset();}
    void begin(const PointF& first,const PointF& second){m_previous=state(first,second);}
    std::optional<ScorePinchStep> update(const PointF& first,const PointF& second)
    {
        const auto next=state(first,second);
        const auto previous=m_previous;
        m_previous=next;
        if(!previous)return {};
        const auto factor=previous->distance>=2.&&next.distance>=2.?next.distance/previous->distance:1.;
        if(!std::isfinite(factor))return {};
        return ScorePinchStep{previous->center,next.center,factor};
    }
private:
    struct Sample { PointF center; double distance; };
    static Sample state(const PointF& first,const PointF& second){
        return {(first+second)*.5,std::hypot(first.x()-second.x(),first.y()-second.y())};
    }
    std::optional<Sample> m_previous;
};

// The user zoom remains a ratio of the undocked workspace's natural scale.
// Both axes now participate: a bottom dock must not simply clip the score.
inline double scoreDockFitRatio(const RectF& viewport,const RectF& reference,
                                 double marginX,double referenceMarginX,double marginY)
{
    if(!viewport.isValid()||!reference.isValid())return 1.;
    const double x=std::max(1.,viewport.width()-2.*marginX)/std::max(1.,reference.width()-2.*referenceMarginX);
    const double y=std::max(1.,viewport.height()-2.*marginY)/std::max(1.,reference.height()-2.*marginY);
    return std::clamp(std::min(x,y),.02,1.);
}

// Stable document-space focal point for workspace changes. Clamping at a
// temporary small viewport must not destroy the anchor on the return path.
// Any deliberate user/cursor pan, zoom, document or mode change rebases it.
class ScoreViewportReflow {
public:
    void reset(){m_previous.reset();m_anchor.reset();}
    PointF update(const RectF& viewport,const RectF& document,const PointF& origin,double scale,
                  double intent,const PointF& pan,const PointF& minimum)
    {
        if(!viewport.isValid()||!document.isValid()||!(scale>0.)){reset();return pan;}
        const bool same=m_previous&&m_previous->document==document&&m_previous->intent==intent
                        &&m_previous->pan==pan;
        const bool geometry=same&&(m_previous->viewport!=viewport||m_previous->scale!=scale||m_previous->origin!=origin);
        auto next=pan;
        if(!same)m_anchor.reset();
        if(geometry){
            if(!m_anchor)m_anchor=scoreDocumentPoint(m_previous->viewport.center(),m_previous->origin,m_previous->pan,m_previous->scale);
            next=clampScorePan(scorePanForAnchor(viewport.center(),origin,*m_anchor,scale),minimum);
        }
        m_previous=State{viewport,document,origin,next,scale,intent};
        return next;
    }
    // Playback, selection and text reveal are explicit camera commands,
    // and take priority over the passive reflow anchor.
    void observe(const PointF& pan){if(m_previous&&m_previous->pan!=pan){m_previous->pan=pan;m_anchor.reset();}}
private:
    struct State{RectF viewport,document;PointF origin,pan;double scale,intent;};
    std::optional<State> m_previous;
    std::optional<PointF> m_anchor;
};
}
