// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "score_layout.h"

namespace muse::android {
enum class LayoutDialogKind { Page, Style, Measure, Elements, Systems, Transpose, Staff, Harp, Strings };

class LayoutDialog
{
public:
    LayoutDialog(LayoutDialogKind kind, const ScoreSession& score);
    RectF paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                double offset, const ScoreSession& score);
    void change(Action action, int argument, ScoreSession& score);
    bool apply(ScoreSession& score);
    const String& styleText(size_t field) const { return m_style[field].text; }
    void setStyleText(size_t field, const String& text) { m_style[field].text = text; }

private:
    void readElementProperties(const ScoreSession& score);

    LayoutDialogKind m_kind;
    PageSettings m_page;
    StyleSettings m_style;
    MeasureSettings m_measure;
    StaffSettings m_staff;
    std::array<int, 7> m_harp;
    StringTuningSettings m_strings;
    std::array<ItemPropertyValue, static_cast<size_t>(ItemProperty::Reset)> m_itemProperties;
    TransposeSettings m_transpose;
    int m_measuresPerSystem = 4;
    int m_tab = 0;
    int m_firstPage = 0;
    String m_error;
};
}
