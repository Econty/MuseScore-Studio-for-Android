// SPDX-License-Identifier: GPL-3.0-only
#include "../app/workspace_layout.h"
#include <cassert>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>
using namespace muse::android;
int main()
{
    char path[] = "/tmp/muse-score-controls-XXXXXX";
    const auto* dir = mkdtemp(path);
    assert(dir);
    const auto current = std::filesystem::path(dir) / "workspaces.cfg";
    const auto legacy = std::filesystem::path(dir) / "legacy.cfg";
    WorkspaceLayouts layouts(current);
    auto work = layouts.current();
    assert(work.panels && (*work.panels)[panelIndex(Panel::ScoreControls)].open);
    (*work.panels)[panelIndex(Panel::Palettes)].width = 327.;
    auto& controls = (*work.panels)[panelIndex(Panel::ScoreControls)];
    controls = {false, DockEdge::None, .3, .4, 350., 111., 33};
    layouts.remember(work);
    assert(layouts.save());
    WorkspaceLayouts restored(current);
    const auto& panel = (*restored.current().panels)[panelIndex(Panel::ScoreControls)];
    assert(!panel.open && panel.edge == DockEdge::None && panel.width == 350. && panel.layer == 33);
    assert((*restored.current().panels)[panelIndex(Panel::NoteInput)].open);

    // Recreate a v6 profile by removing the appended seven placement fields,
    // leaving the previous workspaces and final status-bar field untouched.
    std::ifstream in(current);
    std::ofstream out(legacy);
    std::string line;
    std::getline(in, line);
    line.replace(line.find("-v7"), 3, "-v6");
    out << line << '\n';
    while (std::getline(in, line)) {
        std::istringstream stream(line);
        std::vector<std::string> tokens;
        std::string token;
        while (stream >> token) tokens.push_back(token);
        assert(tokens.size() > 8);
        tokens.erase(tokens.end() - 8, tokens.end() - 1);
        for (const auto& value : tokens) out << value << ' ';
        out << '\n';
    }
    out.close();
    WorkspaceLayouts migrated(legacy);
    const auto& old = *migrated.current().panels;
    assert(old[panelIndex(Panel::ScoreControls)].open && old[panelIndex(Panel::ScoreControls)].edge == DockEdge::Top);
    assert(old[panelIndex(Panel::NoteInput)].open);
    assert(old[panelIndex(Panel::Palettes)].width == 327.);
    assert(migrated.entries().size() == 2);
    std::filesystem::remove_all(dir);
}
