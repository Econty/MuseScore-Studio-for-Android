// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>

namespace muse::android {
enum class Panel : size_t {
    Palettes, Instruments, Navigator, Properties, Layout, SelectionFilter, History,
    Mixer, Timeline, Piano, Drumset, Percussion, Playback, NoteInput, Extensions, Count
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

struct PanelPlacement {
    bool open = false;
    DockEdge edge = DockEdge::None;
    double x = .5;
    double y = .5;
    double width = 0.;
    double height = 0.;
    size_t layer = 0;
};

using PanelPlacements = std::array<PanelPlacement, static_cast<size_t>(Panel::Count)>;
constexpr size_t panelIndex(Panel panel) { return static_cast<size_t>(panel); }
}
