// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>

namespace muse::android {
// Shared geometry for docked toolbar and panel grips.
inline constexpr double panelDockGripWidth = 28.;
inline constexpr double panelTouchGripSize = 44.;
enum class Panel : size_t {
    Palettes, Instruments, Navigator, Properties, Layout, SelectionFilter, History,
    Mixer, Timeline, Piano, Drumset, Percussion, Playback, NoteInput, Extensions, ScoreControls, Count
};

enum class DockEdge { None, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight };

constexpr DockEdge horizontalDock(DockEdge edge)
{
    switch (edge) {
    case DockEdge::Left: case DockEdge::TopLeft: case DockEdge::BottomLeft: return DockEdge::Left;
    case DockEdge::Right: case DockEdge::TopRight: case DockEdge::BottomRight: return DockEdge::Right;
    default: return DockEdge::None;
    }
}

constexpr DockEdge verticalDock(DockEdge edge)
{
    switch (edge) {
    case DockEdge::Top: case DockEdge::TopLeft: case DockEdge::TopRight: return DockEdge::Top;
    case DockEdge::Bottom: case DockEdge::BottomLeft: case DockEdge::BottomRight: return DockEdge::Bottom;
    default: return DockEdge::None;
    }
}

constexpr DockEdge combineDock(DockEdge horizontal, DockEdge vertical)
{
    if (horizontal == DockEdge::None) {
        return vertical;
    }
    if (vertical == DockEdge::None) {
        return horizontal;
    }
    if (horizontal == DockEdge::Left) {
        return vertical == DockEdge::Top ? DockEdge::TopLeft : DockEdge::BottomLeft;
    }
    return vertical == DockEdge::Top ? DockEdge::TopRight : DockEdge::BottomRight;
}

// NotationPage.qml: verticalPanelDropDestinations and horizontalPanelDropDestinations.
// Instruments is a separate view of Layout in the port.
inline constexpr std::array dockTabs { Panel::Palettes, Panel::Layout, Panel::Properties, Panel::Instruments,
    Panel::SelectionFilter, Panel::History, Panel::Mixer, Panel::Timeline, Panel::Piano, Panel::Percussion, Panel::Drumset, Panel::Navigator, Panel::Extensions };

constexpr bool verticalPanel(Panel p)
{
    return p == Panel::Palettes || p == Panel::Layout || p == Panel::Properties || p == Panel::Instruments
           || p == Panel::SelectionFilter || p == Panel::History;
}
constexpr bool horizontalPanel(Panel p)
{
    return p == Panel::Mixer || p == Panel::Timeline || p == Panel::Piano || p == Panel::Percussion || p == Panel::Drumset || p == Panel::Extensions;
}
inline constexpr double navigatorSideWidth=144.;
inline constexpr double navigatorSideMinimum=116.;
inline constexpr double navigatorHorizontalHeight=196.;
// Navigator uses the same dock as Properties on the sides and Mixer at
// the top/bottom; its orientation is a property of the selected edge.
constexpr bool verticalDockPanel(Panel p,DockEdge edge)
{
    return verticalPanel(p) || (p==Panel::Navigator && horizontalDock(edge)!=DockEdge::None);
}
constexpr bool horizontalDockPanel(Panel p,DockEdge edge)
{
    return horizontalPanel(p) || (p==Panel::Navigator && verticalDock(edge)!=DockEdge::None);
}
constexpr DockEdge panelDestination(Panel p, DockEdge edge)
{
    if (verticalPanel(p)) {
        return horizontalDock(edge);
    }
    // Unlike the desktop Drumset Tools pane's fixed 64 px strip, the port
    // deliberately lets it float and dock at top or bottom like Percussion.
    // Playback redocks only to the fixed header, not to the deck edges.
    if (p == Panel::Playback) return DockEdge::None;
    if (horizontalPanel(p)) {
        return verticalDock(edge);
    }
    if (p == Panel::NoteInput || p == Panel::ScoreControls) {
        return verticalDock(edge) == DockEdge::Top ? DockEdge::Top : DockEdge::None;
    }
    if (p==Panel::Navigator) {
        const auto side=horizontalDock(edge);
        return side!=DockEdge::None ? side : verticalDock(edge);
    }
    return edge;
}

// Fixed-header toolbars share one actual target. Preserve saved Top state
// for score controls, but do not create a second workspace-edge magnet.
constexpr DockEdge panelDragDestination(Panel panel, DockEdge edge)
{
    return panel == Panel::ScoreControls || panel == Panel::Playback
        ? DockEdge::None : panelDestination(panel,edge);
}

struct PanelPlacement {
    bool open = false;
    DockEdge edge = DockEdge::None;
    double x = .5;
    double y = .5;
    double width = 0.;
    double height = 0.;
    size_t layer = 0;
    // Legacy positions are fractions; moved floating windows use screen dp.
    bool absolute = false;
};

using PanelPlacements = std::array<PanelPlacement, static_cast<size_t>(Panel::Count)>;
constexpr size_t panelIndex(Panel panel) { return static_cast<size_t>(panel); }
}
