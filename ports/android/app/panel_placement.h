// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>

namespace muse::android {
enum class Panel : size_t {
    Palettes, Instruments, Navigator, Properties, Layout, SelectionFilter, History,
    Mixer, Timeline, Piano, Drumset, Percussion, Playback, NoteInput, Extensions, Count
};

enum class DockEdge { None, Left, Right, Top, Bottom };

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
