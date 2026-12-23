// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <map>

#include "editor_controls.h"
#include "score_drumset.h"
#include "score_layout.h"
#include "score_text_styles.h"

namespace muse::android {
enum class LayoutDialogKind { Page, Style, Measure, Elements, Systems, Transpose, Staff, Harp, Strings, Drums, TextStyles, Capo, Harmony, FretLegend };

class LayoutDialog
{
public:
    LayoutDialog(LayoutDialogKind kind, const ScoreSession& score);
    SizeF preferredSize() const;
    RectF paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                const RectF& panel, const ScoreSession& score);
    void change(Action action, int argument, ScoreSession& score);
    bool apply(ScoreSession& score);
    bool goBack();
    String textLabel(size_t field) const;
    String textValue(size_t field) const;
    bool setTextValue(size_t field, const String& text, ScoreSession& score);
    bool importDrumset(const ByteArray& data);
    ByteArray exportDrumset() const;

private:
    enum class DrumPage { Main, Groups, Heads, Glyphs, Variant, VariantPitch, Articulation, Tremolo };

    void readElementProperties(const ScoreSession& score);
    void showDrumPage(DrumPage page);
    void changeDrumField(int field, int sign);
    void changeTablatureField(int field, int sign);

    LayoutDialogKind m_kind;
    PageSettings m_page;
    StyleSettings m_style;
    std::optional<TextStyleSettings> m_textStyle;
    std::map<int, TextStyleSettings> m_textDrafts;
    MeasureSettings m_measure;
    size_t m_measureStaff = 0;
    StaffSettings m_staff;
    std::optional<int> m_staffPreset;
    CapoSettings m_capo;
    std::array<int, 7> m_harp;
    StringTuningSettings m_strings;
    std::unique_ptr<mu::engraving::Drumset> m_drumset;
    int m_drumPitch = 35;
    bool m_showUnassignedDrums = false;
    DrumPage m_drumPage = DrumPage::Main;
    mu::engraving::NoteHeadType m_drumHeadDuration = mu::engraving::NoteHeadType::HEAD_QUARTER;
    mu::engraving::DrumInstrumentVariant m_variant;
    std::optional<size_t> m_variantIndex;
    String m_drumChoiceFilter;
    ItemPropertyValues m_itemProperties;
    std::optional<ItemProperty> m_itemChoice;
    int m_propertyPage = 0;
    TransposeSettings m_transpose;
    bool m_useChordSettings = true;
    bool m_harmonyLiteral = true;
    int m_harmonyVoicing = 0;
    int m_harmonyDuration = 0;
    StringList m_legendOrder;
    enum class LockMode { Interval, Each, Remove };
    LockMode m_lockMode = LockMode::Interval;
    std::optional<size_t> m_partIndex;
    String m_longName;
    String m_shortName;
    bool m_includeParts = false;
    int m_sectionPage = 0;
    bool m_inches = false;
    int m_popup = -1;
    void setPageField(size_t field, double value);
    int m_measuresPerSystem = 4;
    int m_tab = 0;
    int m_firstPage = 0;
    String m_filter;
    String m_error;
};
}
