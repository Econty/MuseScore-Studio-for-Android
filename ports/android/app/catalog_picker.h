// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <map>
#include <optional>
#include <vector>

#include "editor_controls.h"
#include "score_session.h"

namespace muse::android {
RectF drawScoreMetadata(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const ScoreMetadata& metadata, bool newScore, const RectF& panel, const ScoreProjectDetails* details = nullptr);
void drawCustomMetadata(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const RectF& panel, const std::map<String, String>& fields, int& page);

class CatalogPicker
{
public:
    enum class Mode { Closed, NewScore, AddInstruments, PickInstrument };

    void open(Mode mode);
    void replaceInstrument(const String& templateId);
    void editInstruments(std::vector<ScoreInstrument> existing, size_t order);
    std::optional<size_t> chosenOrder() const { return m_chosenOrder; }
    const auto& plan() const { return m_plan; }
    void close();
    bool isOpen() const { return m_mode != Mode::Closed; }
    bool addingInstruments() const { return m_mode == Mode::AddInstruments; }
    bool pickingInstrument() const { return m_mode == Mode::PickInstrument; }
    const String& query() const { return m_query; }
    void setQuery(const String& query);
    const NewScoreSettings* templateSettings() const { return m_useTemplateSettings ? nullptr : &m_settings; }
    std::vector<size_t> soloists() const;
    bool usingTemplate() const { return m_templates; }
    bool canFinish() const;
    bool editingDetails() const { return m_showDetails; }
    bool instrumentDropdownOpen() const { return m_traitMenu.has_value() || m_genreMenu || m_orderMenu; }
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
    void paintInstruments(draw::Painter&, std::vector<EditorButton>&, const RectF&);
    void paintScoreInfo(draw::Painter&, std::vector<EditorButton>&, const RectF&, const RectF&);
    void syncNewInstrumentPlan();
    void selectTemplate(size_t);
    std::unique_ptr<ScoreSession> m_templatePreview;
    std::optional<size_t> m_previewTemplate;
    RectF m_previewViewport;
    double m_previewZoom=1.,m_previewOffset=0.,m_previewOverflow=0.;
    bool newInstrumentSelection() const { return m_mode == Mode::NewScore && !m_templates && !m_showDetails; }
    int m_infoPopup=0; // key, time, tempo, measures
    bool m_minorKey=false;
    int m_denominatorMenu=0,m_savedPickup=1;
    int m_savedTempo=120, m_savedNumerator=4, m_savedDenominator=4;
    size_t m_savedGenre=0,m_savedGroup=0;
    bool m_searchGenreSaved=false;
    String partName(const InstrumentRow& row) const;
    std::vector<InstrumentRow> m_plan;
    std::vector<ScoreInstrument> m_existing;
    std::optional<size_t> m_highlight, m_selected;
    std::optional<String> m_traitMenu;
    std::map<String, size_t> m_variant;
    void dismissInstrumentDropdown();
    RectF m_dropdownViewport;
    double m_dropdownOffset=0.,m_dropdownOverflow=0.;
    bool m_dropdownInitial=false;
    std::vector<String> m_genres;
    size_t m_genre = 0;
    bool m_genreMenu = false;
    bool m_orderMenu = false;
    size_t m_order = 0;
    std::optional<size_t> m_chosenOrder;
    void sortInstruments();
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
    bool m_useTemplateSettings = true;
    bool m_filterByCategory = true;
    String m_query;
    size_t m_group = 0;
    NewScoreSettings m_settings;
    ScoreMetadata m_metadata;
    std::optional<size_t> m_template;
    std::vector<Group> m_groups;
    std::vector<size_t> m_instruments;
    std::vector<bool> m_solo;
    std::array<RectF, 3> m_lists {};
    std::array<double, 3> m_scroll {};
    std::array<double, 3> m_scrollMax {};
};
}
