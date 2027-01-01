// SPDX-License-Identifier: GPL-3.0-only
#include "workspace_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unistd.h>
#include <utility>

namespace muse::android {
namespace {
constexpr char formatV1[] = "musescore-android-layouts-v1";
constexpr char formatV2[] = "musescore-android-layouts-v2";
constexpr char formatV3[] = "musescore-android-layouts-v3";
constexpr char formatV5[] = "musescore-android-layouts-v5";
constexpr char formatV8[] = "musescore-android-layouts-v8";
constexpr char formatV10[] = "musescore-android-layouts-v10";
constexpr char formatV9[] = "musescore-android-layouts-v9";
constexpr char formatV7[] = "musescore-android-layouts-v7";
constexpr char formatV6[] = "musescore-android-layouts-v6";
constexpr char formatV4[] = "musescore-android-layouts-v4";
constexpr std::array builtInNames { "Editing", "Review" };

bool validName(const std::string& name)
{
    return !name.empty() && name.size() <= 192 && name.find_first_of("\r\n") == std::string::npos
           && name.find('\0') == std::string::npos;
}

bool validDimension(double value)
{
    return value >= 0. && value <= 16384.;
}

bool validFloatingDock(const FloatingDock& dock)
{
    return dock.x >= 0. && dock.x <= 1. && dock.y >= 0. && dock.y <= 1.
           && validDimension(dock.width) && validDimension(dock.height);
}

bool readLayout(std::istream& input, WorkspaceLayout& layout, int version)
{
    int dock = 0;
    input >> dock >> layout.properties >> layout.mixer >> layout.timeline >> layout.swapped >> layout.noteToolbar
          >> layout.sidebarFraction >> layout.propertiesFraction;
    if (version >= 2) {
        input >> layout.toolbarItems;
        // Older workspaces used all-on defaults. Hide the rarely used
        // buttons once, while keeping all other saved choices and allowing
        // their explicit re-enablement in the new format.
        if(version<10)layout.toolbarItems=migrateNoteToolbarVisibility(layout.toolbarItems);
    }
    if (version >= 3) {
        input >> layout.sidebarFloat.visible >> layout.sidebarFloat.x >> layout.sidebarFloat.y
              >> layout.propertiesFloat.visible >> layout.propertiesFloat.x >> layout.propertiesFloat.y;
    }
    if (version >= 4) {
        input >> layout.sidebarFloat.width >> layout.sidebarFloat.height
              >> layout.propertiesFloat.width >> layout.propertiesFloat.height
              >> layout.playback >> layout.noteToolbarHeight;
        for (double& height : layout.bottomHeights) {
            input >> height;
        }
    }
    if (!input || dock < static_cast<int>(Dock::Hidden) || dock > static_cast<int>(Dock::Instruments)
        || !std::isfinite(layout.sidebarFraction) || layout.sidebarFraction < .16 || layout.sidebarFraction > .40
        || !std::isfinite(layout.propertiesFraction) || layout.propertiesFraction < .16 || layout.propertiesFraction > .35
        || !validFloatingDock(layout.sidebarFloat) || !validFloatingDock(layout.propertiesFloat)
        || layout.noteToolbarHeight < 39. || layout.noteToolbarHeight > 100.
        || !std::all_of(layout.bottomHeights.begin(), layout.bottomHeights.end(), validDimension)) {
        return false;
    }
    if (version >= 5) {
        PanelPlacements panels {};
        for (size_t index = 0; index < (version >= 7 ? panels.size() : panelIndex(Panel::ScoreControls)); ++index) {
            auto& panel = panels[index];
            int edge = 0;
            if (!(input >> panel.open >> edge >> panel.x >> panel.y >> panel.width >> panel.height >> panel.layer)
                || edge < 0 || edge > int(DockEdge::BottomRight) || !std::isfinite(panel.x) || !std::isfinite(panel.y) || !validDimension(panel.width) || !validDimension(panel.height)
                || panel.layer > 1000000) {
                return false;
            }
            if (version >= 8 && !(input >> panel.absolute)) return false;
            if ((!panel.absolute && !(panel.x >= 0. && panel.x <= 1. && panel.y >= 0. && panel.y <= 1.))
                || (panel.absolute && (edge != int(DockEdge::None) || panel.width <= 0. || panel.height <= 0.
                                        || std::abs(panel.x) > 1e7 || std::abs(panel.y) > 1e7))) return false;
            panel.edge = static_cast<DockEdge>(edge);
        }
        if (version < 7) panels[panelIndex(Panel::ScoreControls)] = { panels[panelIndex(Panel::NoteInput)].open, DockEdge::Top, .5, 0., 0., 0., 0 };
        auto& mixer = panels[panelIndex(Panel::Mixer)];
        if (mixer.height == 183. && mixer.edge == DockEdge::Bottom && layout.bottomHeights[MixerPanel] == 183.) {
            mixer.height = 411.;
            layout.bottomHeights[MixerPanel] = 411.;
        }
        layout.panels = panels;
    }
    if (version >= 6 && !(input >> layout.statusBar)) {
        return false;
    }
    if (version >= 9 && !(input >> layout.playbackToolbar)) return false;
    layout.dock = static_cast<Dock>(dock);
    return true;
}
}

WorkspaceLayout defaultWorkspace(WorkspaceProfile profile)
{
    WorkspaceLayout layout;
    if (profile == WorkspaceProfile::Review) {
        layout.dock = Dock::Pages;
        layout.timeline = true;
        layout.noteToolbar = false;
    } else {
        auto panels = migratePanelPlacements(layout);
        constexpr double sidebarWidth = 300.;
        panels[panelIndex(Panel::Palettes)] = { true, DockEdge::Left, 0., 0., sidebarWidth, 0., panelIndex(Panel::Count) + 1 };
        for (const auto panel : { Panel::Layout, Panel::Properties }) {
            panels[panelIndex(panel)] = { true, DockEdge::Left, 0., 0., sidebarWidth, 0., panelIndex(panel) + 1 };
        }
        layout.panels = panels;
    }
    return layout;
}

PanelPlacements migratePanelPlacements(const WorkspaceLayout& layout)
{
    PanelPlacements panels {};
    const auto set = [&](Panel panel, bool open, DockEdge edge, double x, double y, double width, double height) {
        panels[panelIndex(panel)] = { open, edge, x, y, width, height, panelIndex(panel) + 1 };
    };
    const auto left = layout.swapped ? DockEdge::Right : DockEdge::Left;
    const auto right = layout.swapped ? DockEdge::Left : DockEdge::Right;
    const auto side = [&](Panel panel, bool open, const FloatingDock& old, DockEdge edge, double width) {
        set(panel, open, old.visible ? DockEdge::None : edge, old.visible ? old.x : .5, old.visible ? old.y : 1.,
            old.width > 0. ? old.width : width, old.height);
    };
    const double width = std::clamp(layout.sidebarFraction * 960., 202., 360.);
    side(Panel::Palettes, layout.dock == Dock::Palettes, layout.sidebarFloat, left, width);
    side(Panel::Instruments, layout.dock == Dock::Instruments, layout.sidebarFloat, left, width);
    side(Panel::Navigator, layout.dock == Dock::Pages, layout.sidebarFloat, DockEdge::Bottom, width);
    side(Panel::Properties, layout.properties, layout.propertiesFloat, right, layout.propertiesFraction * 960.);
    set(Panel::Layout, false, left, .70, .28, 0., 0.);
    set(Panel::SelectionFilter, false, left, .75, .38, 0., 0.);
    set(Panel::History, false, right, .80, .55, 0., 0.);
    set(Panel::Mixer, layout.mixer, DockEdge::Bottom, .65, 1., 0., layout.bottomHeights[MixerPanel] == 183. ? 411. : layout.bottomHeights[MixerPanel]);
    set(Panel::Timeline, layout.timeline, DockEdge::Bottom, .35, 1., 0., layout.bottomHeights[TimelinePanel]);
    set(Panel::Piano, false, DockEdge::Bottom, .50, 1., 0., 0.);
    set(Panel::Drumset, false, DockEdge::Bottom, .45, .35, 0., 0.);
    set(Panel::Percussion, false, DockEdge::Bottom, .65, 1., 0., 0.);
    set(Panel::Playback, layout.playback, DockEdge::Bottom, .5, 1., 0., std::max(98., layout.bottomHeights[PlaybackPanel]));
    set(Panel::NoteInput, layout.noteToolbar, DockEdge::Top, .5, 0., 0., std::max(100., layout.noteToolbarHeight + 48.));
    set(Panel::Extensions, false, DockEdge::Top, .80, 0., 0., 0.);
    set(Panel::ScoreControls, layout.noteToolbar, DockEdge::Top, .5, 0., 0., 0.);
    panels[panelIndex(Panel::ScoreControls)].layer = 0;
    return panels;
}

WorkspaceLayouts::WorkspaceLayouts(std::filesystem::path file)
    : m_file(std::move(file)), m_entries { { builtInNames[0], defaultWorkspace(WorkspaceProfile::Editing) },
                                           { builtInNames[1], defaultWorkspace(WorkspaceProfile::Review) } }
{
    std::error_code error;
    const auto bytes = std::filesystem::file_size(m_file, error);
    if (error || bytes > 128 * 1024) {
        return;
    }
    std::ifstream input(m_file);
    input.imbue(std::locale::classic());
    std::string format;
    size_t selected = 0;
    if (!(input >> format >> selected)) {
        return;
    }
    const int version = format == formatV10 ? 10 : format == formatV9 ? 9 : format == formatV8 ? 8 : format == formatV7 ? 7 : format == formatV6 ? 6 : format == formatV5 ? 5 : format == formatV4 ? 4
                        : format == formatV3 ? 3 : format == formatV2 ? 2 : format == formatV1 ? 1 : 0;
    size_t count = builtInCount;
    if (!version || (version >= 3 && !(input >> count)) || count < builtInCount || count > maxCount || selected >= count) {
        return;
    }
    std::vector<Entry> restored;
    for (size_t index = 0; index < count; ++index) {
        Entry entry;
        if (version >= 3) {
            if (!(input >> std::quoted(entry.name)) || !validName(entry.name)
                || (index < builtInCount && entry.name != builtInNames[index])
                || std::any_of(restored.begin(), restored.end(), [&](const Entry& other) { return other.name == entry.name; })) {
                return;
            }
        } else {
            entry.name = builtInNames[index];
        }
        if (!readLayout(input, entry.layout, version)) {
            return;
        }
        restored.push_back(std::move(entry));
    }
    m_entries = std::move(restored);
    m_active = selected;
}

const WorkspaceLayout& WorkspaceLayouts::current() const
{
    return m_entries[m_active].layout;
}

bool WorkspaceLayouts::select(size_t index)
{
    if (index >= m_entries.size()) {
        return false;
    }
    m_active = index;
    return true;
}

bool WorkspaceLayouts::create(std::string name, const WorkspaceLayout& layout)
{
    if (m_entries.size() >= maxCount || !validName(name)
        || std::any_of(m_entries.begin(), m_entries.end(), [&](const Entry& other) { return other.name == name; })) {
        return false;
    }
    m_entries.push_back({ std::move(name), layout });
    m_active = m_entries.size() - 1;
    return true;
}

bool WorkspaceLayouts::renameActive(std::string name)
{
    if (m_active < builtInCount || !validName(name)) {
        return false;
    }
    for (size_t index = 0; index < m_entries.size(); ++index) {
        if (index != m_active && m_entries[index].name == name) {
            return false;
        }
    }
    m_entries[m_active].name = std::move(name);
    return true;
}

void WorkspaceLayouts::remember(const WorkspaceLayout& layout)
{
    m_entries[m_active].layout = layout;
}

bool WorkspaceLayouts::save() const
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << formatV10 << ' ' << m_active << ' ' << m_entries.size() << '\n' << std::setprecision(17);
    for (const auto& entry : m_entries) {
        const auto& layout = entry.layout;
        output << std::quoted(entry.name) << ' ' << static_cast<int>(layout.dock) << ' ' << layout.properties << ' ' << layout.mixer << ' '
               << layout.timeline << ' ' << layout.swapped << ' ' << layout.noteToolbar << ' '
               << layout.sidebarFraction << ' ' << layout.propertiesFraction << ' ' << layout.toolbarItems << ' '
               << layout.sidebarFloat.visible << ' ' << layout.sidebarFloat.x << ' ' << layout.sidebarFloat.y << ' '
               << layout.propertiesFloat.visible << ' ' << layout.propertiesFloat.x << ' ' << layout.propertiesFloat.y << ' '
               << layout.sidebarFloat.width << ' ' << layout.sidebarFloat.height << ' '
               << layout.propertiesFloat.width << ' ' << layout.propertiesFloat.height << ' '
               << layout.playback << ' ' << layout.noteToolbarHeight;
        for (double height : layout.bottomHeights) {
            output << ' ' << height;
        }
        const auto panels = layout.panels.value_or(migratePanelPlacements(layout));
        for (const auto& panel : panels) {
            output << ' ' << panel.open << ' ' << static_cast<int>(panel.edge) << ' ' << panel.x << ' ' << panel.y
                   << ' ' << panel.width << ' ' << panel.height << ' ' << panel.layer << ' ' << panel.absolute;
        }
        output << ' ' << layout.statusBar << ' ' << layout.playbackToolbar << '\n';
    }
    const auto contents = output.str();
    std::string temporary = m_file.string() + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd == -1) {
        return false;
    }
    auto* file = fdopen(fd, "wb");
    bool written = false;
    if (file) {
        written = std::fwrite(contents.data(), 1, contents.size(), file) == contents.size();
        written = std::fclose(file) == 0 && written;
    } else {
        close(fd);
    }
    const bool saved = written && std::rename(temporary.c_str(), m_file.c_str()) == 0;
    if (!saved) {
        unlink(temporary.c_str());
    }
    return saved;
}
}
