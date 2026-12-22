// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <bitset>
#include "editor_controls.h"
#include "score_layout.h"

namespace muse::android {
class InspectorPanel
{
public:
    void paint(draw::Painter&, std::vector<EditorButton>&, const RectF&, double& scroll, const ScoreSession&);
    void activate(Action, int argument, ScoreSession&);

private:
    enum Section { Show, ScoreAppearance, Measures, Visibility, General, Text, Note, Accidental, Tuplet, Notation, Parts, Count };
    enum Popup { None, Playback, Appearance, EmptyStaves, Insert };
    enum Tab { Head, Stem, Beam };
    std::bitset<Count> m_collapsed;
    int m_popup = None;
    int m_tab = Head;
    bool m_more = false;
    bool m_colors = false;
    double m_popupScroll = 0.;
    double m_lastScroll = 0.;
    std::optional<ItemProperty> m_choice;
    std::optional<uint64_t> m_revision;
    ItemPropertyValues m_values;
    String m_selectionName;
    int m_context = -1;
};
}
