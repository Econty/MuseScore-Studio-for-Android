// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <map>
#include <algorithm>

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
    enum class ScrollArea { None, Sidebar, Content };
    ScrollArea scrollAreaAt(const PointF& point) const;
    bool scrollbarAt(ScrollArea area, const PointF& point) const;
    bool scroll(ScrollArea area, double distance);
    bool dragScrollbar(ScrollArea area, double distance);
    bool pageScroll(int direction);
    void change(Action action, int argument, ScoreSession& score);
    bool apply(ScoreSession& score);
    bool goBack();
    bool textMultiline(size_t field) const;
    String textLabel(size_t field) const;
    bool stageInstrumentReplacement(size_t catalog,const ScoreSession& score);
    std::optional<size_t> instrumentPartIndex() const { return m_kind==LayoutDialogKind::Staff ? m_partIndex : std::nullopt; }
    String textValue(size_t field) const;
    bool setTextValue(size_t field, const String& text, ScoreSession& score);
    bool importDrumset(const ByteArray& data);
    ByteArray exportDrumset() const;

private:
    enum class DrumPage { Main, Groups, Heads, Glyphs, Variant, VariantPitch, Articulation, Tremolo };

    RectF paintStaffPart(draw::Painter&,std::vector<EditorButton>&,const RectF&,const RectF&,const ScoreSession&);
    void readElementProperties(const ScoreSession& score);
    void showDrumPage(DrumPage page);
    void changeDrumField(int field, int sign);
    void changeTablatureField(int field, int sign);

    LayoutDialogKind m_kind;
    PageSettings m_page;
    StyleSettings m_style;
    bool m_optimizeFontStyle=true;
    std::vector<String> m_optimizedFonts;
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
    std::optional<InstrumentPartSettings> m_instrumentPart;
    std::optional<size_t> m_replacementCatalog;
    String m_longName;
    String m_shortName;
    bool m_includeParts = false;
    struct ScrollPane {
        RectF viewport;
        double content = 0.;
        double offset = 0.;
        double overflow() const { return std::max(0., content - viewport.height()); }
        bool scrollable() const { return viewport.isValid() && overflow() > 0.; }
        void layout(const RectF& rect, double height) {
            viewport = rect;
            content = height;
            offset = std::clamp(offset, 0., overflow());
        }
    };
    ScrollPane& pane(ScrollArea area) { return area == ScrollArea::Sidebar ? m_sidebar : m_content; }
    const ScrollPane& pane(ScrollArea area) const { return area == ScrollArea::Sidebar ? m_sidebar : m_content; }
    ScrollPane m_sidebar;
    ScrollPane m_content;
    bool m_inches = false;
    int m_popup = -1;
    StyleField m_styleChoiceField = StyleField::MusicFont;
    void setPageField(size_t field, double value);
    int m_measuresPerSystem = 4;
    int m_tab = 0;
    int m_firstPage = 0;
    String m_filter;
    String m_error;
};
}
