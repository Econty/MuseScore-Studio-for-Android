// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "recent_scores.h"

namespace muse::android {
class HomeScreen
{
public:
    void showHelp(bool help);
    bool scroll(const PointF& start, double delta);
    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const std::vector<RecentScores::Entry>& recent, bool scoreOperationsAvailable, const String& notice);

private:
    RectF m_viewport;
    double m_offset = 0.;
    double m_maxOffset = 0.;
    bool m_showHelp = false;
};
}
