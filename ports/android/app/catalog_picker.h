// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <optional>
#include <vector>

#include "editor_controls.h"
#include "score_session.h"

namespace muse::android {
RectF drawScoreMetadata(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const ScoreMetadata& metadata, bool newScore, const RectF& panel);

class CatalogPicker
{
public:
    enum class Mode { Closed, NewScore, AddInstruments };

    void open(Mode mode);
    void close();
    bool isOpen() const { return m_mode != Mode::Closed; }
    bool addingInstruments() const { return m_mode == Mode::AddInstruments; }
    bool usingTemplate() const { return m_templates; }
    bool canFinish() const;
    bool editingDetails() const { return m_showDetails; }
    Action nextAction() const;
    size_t selectedTemplate() const { return *m_template; }
    const std::vector<size_t>& instruments() const { return m_instruments; }
    const NewScoreSettings& settings() const { return m_settings; }
    ScoreMetadata& metadata() { return m_metadata; }
    bool activate(Action action, int argument);
    RectF paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel);
    bool scroll(const PointF& origin, double delta);

private:
    void selectTab(bool templates);
    const std::vector<CatalogEntry>& entries() const;

    struct Group {
        String name;
        size_t first;
        size_t count;
    };

    Mode m_mode = Mode::Closed;
    bool m_templates = false;
    bool m_showSettings = false;
    bool m_showDetails = false;
    size_t m_group = 0;
    NewScoreSettings m_settings;
    ScoreMetadata m_metadata;
    std::optional<size_t> m_template;
    std::vector<Group> m_groups;
    std::vector<size_t> m_instruments;
    std::array<RectF, 3> m_lists {};
    std::array<double, 3> m_scroll {};
    std::array<double, 3> m_scrollMax {};
};
}
