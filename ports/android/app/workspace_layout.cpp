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
constexpr char formatV4[] = "musescore-android-layouts-v4";
constexpr std::array builtInNames { "Editing", "Review" };

bool validName(const std::string& name)
{
    return !name.empty() && name.size() <= 192 && name.find_first_of("\r\n") == std::string::npos
           && name.find('\0') == std::string::npos;
}

bool validDimension(double value)
{
    return value >= 0. && value <= 4096.;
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
    }
    return layout;
}

WorkspaceLayouts::WorkspaceLayouts(std::filesystem::path file)
    : m_file(std::move(file)), m_entries { { builtInNames[0], defaultWorkspace(WorkspaceProfile::Editing) },
                                           { builtInNames[1], defaultWorkspace(WorkspaceProfile::Review) } }
{
    std::error_code error;
    const auto bytes = std::filesystem::file_size(m_file, error);
    if (error || bytes > 32 * 1024) {
        return;
    }
    std::ifstream input(m_file);
    input.imbue(std::locale::classic());
    std::string format;
    size_t selected = 0;
    if (!(input >> format >> selected)) {
        return;
    }
    const int version = format == formatV4 ? 4 : format == formatV3 ? 3 : format == formatV2 ? 2 : format == formatV1 ? 1 : 0;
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
    output << formatV4 << ' ' << m_active << ' ' << m_entries.size() << '\n' << std::setprecision(17);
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
        output << '\n';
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
