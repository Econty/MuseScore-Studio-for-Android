// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "recent_scores.h"

namespace muse::android {
class HomeScreen
{
public:
    enum class Tab { Recent, Library, Help };
    void show(Tab tab);
    const String& libraryQuery() const { return m_libraryQuery; }
    void setLibraryQuery(const String& query);
    void toggleLibraryOrder();
    bool scroll(const PointF& start, double delta);
    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const std::vector<RecentScores::Entry>& recent, const std::vector<RecentScores::Entry>& library,
               bool scoreOperationsAvailable, const String& notice);

private:
    RectF m_viewport;
    double m_offset = 0.;
    double m_maxOffset = 0.;
    Tab m_tab = Tab::Recent;
    String m_libraryQuery;
    bool m_libraryByTitle = false;
};
}
