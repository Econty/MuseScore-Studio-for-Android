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
    controls = {false, DockEdge::None, -185., 1800., 350., 111., 33, true};
    work.playbackToolbar = false;
    layouts.remember(work);
    assert(layouts.save());
    WorkspaceLayouts restored(current);
    const auto& panel = (*restored.current().panels)[panelIndex(Panel::ScoreControls)];
    assert(!panel.open && panel.edge == DockEdge::None && panel.width == 350. && panel.layer == 33 && panel.absolute && panel.x == -185. && panel.y == 1800.);
    assert((*restored.current().panels)[panelIndex(Panel::NoteInput)].open);
    assert(!restored.current().playbackToolbar);

    // A v8 workspace predates the independent playback visibility flag.
    const auto v8 = std::filesystem::path(dir) / "v8.cfg";
    {
        std::ifstream in(current);
        std::ofstream out(v8);
        std::string line;
        std::getline(in, line);
        line.replace(line.find("-v9"), 3, "-v8");
        out << line << '\n';
        while (std::getline(in, line)) {
            const auto last = line.find_last_of(' ');
            assert(last != std::string::npos);
            out << line.substr(0, last) << '\n';
        }
    }
    WorkspaceLayouts oldV8(v8);
    assert(oldV8.entries().size() == 2 && oldV8.current().playbackToolbar);

    // Recreate a v6 profile by removing new absolute flags and appended ScoreControls fields,
    // leaving the previous workspaces and final status-bar field untouched.
    std::ifstream in(v8);
    std::ofstream out(legacy);
    std::string line;
    std::getline(in, line);
    line.replace(line.find("-v8"), 3, "-v6");
    out << line << '\n';
    while (std::getline(in, line)) {
        std::istringstream stream(line);
        std::vector<std::string> tokens;
        std::string token;
        while (stream >> token) tokens.push_back(token);
        assert(tokens.size() > panelIndex(Panel::Count) * 8 + 1);
        const size_t placements = tokens.size() - panelIndex(Panel::Count) * 8 - 1;
        for (size_t i = panelIndex(Panel::Count); i-- > 0;) tokens.erase(tokens.begin() + placements + 8 * i + 7);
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
    assert(migrated.entries().size() == 2 && migrated.current().playbackToolbar);
    std::filesystem::remove_all(dir);
}
