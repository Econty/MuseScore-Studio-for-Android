// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "desktop_header_layout.h"
#include "panel_deck.h"

namespace muse::android {
// The fixed header has its own destinations, not PanelDeck's edge magnets.
// A valid region is the exact destination accepted by the release handler.
// Reuse the predicate for preview and release (including the touch band).
inline RectF headerDockRegion(Panel panel, const PointF& pointer,
                              const PlaybackHeaderDockTarget& playback,
                              const RectF& scoreControls)
{
    if (panel == Panel::Playback && playback.accepts(pointer.x(), pointer.y()))
        return { playback.left, playback.top, playback.right - playback.left, playback.bottom - playback.top };
    if (panel == Panel::ScoreControls && scoreControls.isValid()) {
        const PlaybackHeaderDockTarget target{scoreControls.left(),scoreControls.top(),scoreControls.right(),scoreControls.bottom()};
        if(target.accepts(pointer.x(),pointer.y()))return scoreControls;
    }
    return {};
}

struct WorkspaceDockCue {
    RectF stage;
    RectF bounds;
    DockEdge edge = DockEdge::None;
    bool valid() const { return edge != DockEdge::None && stage.isValid() && bounds.isValid(); }
};

// All dockable workspace windows use one cue. No whole-toolbar frame:
// fixed-header drops use the same small accent bar and caption as deck edges.
// Called after floating windows and over the frozen E-Ink snapshot alike.
inline WorkspaceDockCue workspaceDockCue(const PanelDeck& deck,
                                         const PlaybackHeaderDockTarget& playback,
                                         const RectF& scoreControls)
{
    const auto panel = deck.inputPanel();
    const auto pointer = deck.movePointer();
    if (!panel || !pointer) return {};
    const auto bounds = deck.outlineBounds().value_or(deck.bounds(*panel));
    if (const auto region = headerDockRegion(*panel, *pointer, playback, scoreControls); region.isValid()) {
        return { region, bounds, DockEdge::Top };
    }
    return { deck.panelStage(*panel), bounds, deck.candidate() };
}
}
