// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <filesystem>

namespace muse::android {
enum class Dock { Hidden, Palettes, Pages, Instruments };
enum class WorkspaceProfile { Editing, Review };

struct WorkspaceLayout {
    Dock dock = Dock::Palettes;
    bool properties = false;
    bool mixer = false;
    bool timeline = false;
    bool swapped = false;
    bool noteToolbar = true;
    double sidebarFraction = .245;
    double propertiesFraction = .25;
};

WorkspaceLayout defaultWorkspace(WorkspaceProfile profile);

class WorkspaceLayouts
{
public:
    explicit WorkspaceLayouts(std::filesystem::path file);

    WorkspaceProfile active() const { return m_active; }
    const WorkspaceLayout& current() const;
    void select(WorkspaceProfile profile) { m_active = profile; }
    void remember(const WorkspaceLayout& layout);
    bool save() const;

private:
    const std::filesystem::path m_file;
    WorkspaceProfile m_active = WorkspaceProfile::Editing;
    std::array<WorkspaceLayout, 2> m_layouts;
};
}
