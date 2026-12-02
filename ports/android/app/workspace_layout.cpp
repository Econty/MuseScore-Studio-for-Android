// SPDX-License-Identifier: GPL-3.0-only
#include "workspace_layout.h"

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
constexpr char format[] = "musescore-android-layouts-v1";

bool readLayout(std::istream& input, WorkspaceLayout& layout)
{
    int dock = 0;
    input >> dock >> layout.properties >> layout.mixer >> layout.timeline >> layout.swapped >> layout.noteToolbar
          >> layout.sidebarFraction >> layout.propertiesFraction;
    if (!input || dock < static_cast<int>(Dock::Hidden) || dock > static_cast<int>(Dock::Instruments)
        || !std::isfinite(layout.sidebarFraction) || layout.sidebarFraction < .16 || layout.sidebarFraction > .40
        || !std::isfinite(layout.propertiesFraction) || layout.propertiesFraction < .16 || layout.propertiesFraction > .35) {
        return false;
    }
    layout.dock = static_cast<Dock>(dock);
    return true;
}
}

WorkspaceLayout defaultWorkspace(WorkspaceProfile profile)
{
    if (profile == WorkspaceProfile::Review) {
        return { .dock = Dock::Pages, .timeline = true, .noteToolbar = false };
    }
    return {};
}

WorkspaceLayouts::WorkspaceLayouts(std::filesystem::path file)
    : m_file(std::move(file)), m_layouts { defaultWorkspace(WorkspaceProfile::Editing), defaultWorkspace(WorkspaceProfile::Review) }
{
    std::ifstream input(m_file);
    input.imbue(std::locale::classic());
    std::string version;
    int selected = 0;
    auto restored = m_layouts;
    if (input >> version >> selected && version == format && selected >= 0 && selected < static_cast<int>(restored.size())
        && readLayout(input, restored[0]) && readLayout(input, restored[1])) {
        m_layouts = restored;
        m_active = static_cast<WorkspaceProfile>(selected);
    }
}

const WorkspaceLayout& WorkspaceLayouts::current() const
{
    return m_layouts[static_cast<size_t>(m_active)];
}

void WorkspaceLayouts::remember(const WorkspaceLayout& layout)
{
    m_layouts[static_cast<size_t>(m_active)] = layout;
}

bool WorkspaceLayouts::save() const
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << format << ' ' << static_cast<int>(m_active) << '\n' << std::setprecision(17);
    for (const auto& layout : m_layouts) {
        output << static_cast<int>(layout.dock) << ' ' << layout.properties << ' ' << layout.mixer << ' '
               << layout.timeline << ' ' << layout.swapped << ' ' << layout.noteToolbar << ' '
               << layout.sidebarFraction << ' ' << layout.propertiesFraction << '\n';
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
