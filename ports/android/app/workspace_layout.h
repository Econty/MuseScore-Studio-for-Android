// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "panel_placement.h"
#include "note_toolbar_visibility.h"
#include <vector>

namespace muse::android {
enum class Dock { Hidden, Palettes, Pages, Instruments };
enum class WorkspaceProfile { Editing, Review };

struct FloatingDock {
    bool visible = false;
    double x = .5;
    double y = .5;
    double width = 0.;
    double height = 0.;
};

enum BottomPanel { TimelinePanel, MixerPanel, PlaybackPanel, BottomPanelCount };
using BottomPanelHeights = std::array<double, BottomPanelCount>;

struct WorkspaceLayout {
    Dock dock = Dock::Palettes;
    bool properties = false;
    bool mixer = false;
    bool timeline = false;
    bool swapped = false;
    bool noteToolbar = true;
    double sidebarFraction = .245;
    double propertiesFraction = .25;
    uint64_t toolbarItems = defaultNoteToolbar;
    FloatingDock sidebarFloat;
    FloatingDock propertiesFloat;
    bool playback = false;
    double noteToolbarHeight = 56.;
    BottomPanelHeights bottomHeights { 0., 411., 51. };
    std::optional<PanelPlacements> panels;
    bool statusBar = true;
    bool playbackToolbar = true;
};

WorkspaceLayout defaultWorkspace(WorkspaceProfile profile);
PanelPlacements migratePanelPlacements(const WorkspaceLayout& layout);

class WorkspaceLayouts
{
public:
    struct Entry {
        std::string name;
        WorkspaceLayout layout;
    };
    static constexpr size_t builtInCount = 2;
    static constexpr size_t maxCount = 24;

    explicit WorkspaceLayouts(std::filesystem::path file);

    size_t active() const { return m_active; }
    const std::vector<Entry>& entries() const { return m_entries; }
    const WorkspaceLayout& current() const;
    bool select(size_t index);
    bool create(std::string name, const WorkspaceLayout& layout);
    bool renameActive(std::string name);
    void remember(const WorkspaceLayout& layout);
    bool save() const;

private:
    const std::filesystem::path m_file;
    size_t m_active = 0;
    std::vector<Entry> m_entries;
};
}
