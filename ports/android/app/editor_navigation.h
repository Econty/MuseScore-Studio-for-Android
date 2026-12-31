// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

#include "window_theme.h"
#include "form_controls.h"
#include "editor_controls.h"
#include "interface_preferences.h"
#include "gles_painter.h"
#include "score_page_cache.h"
#include "score_session.h"
#include "navigator_grid_layout.h"
#include "navigator_refresh_queue.h"
#include "ui_cutout_controls.h"

namespace muse::android {
class PageNavigator
{
public:
    bool prepare(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score, const RectF& panel, double density, const ScorePaper& paper, bool horizontal = false, size_t currentPage = 0, bool noteInput = false)
    {
        bool changed = m_horizontal != horizontal;
        m_horizontal = horizontal;
        const RectF list = panel.adjusted(5., 2., -5., -3.);
        m_list = list.isValid() ? list : RectF();
        const auto sample=score.pageCount()?score.pageSize(std::min(currentPage,score.pageCount()-1)):SizeF();
        const double aspect=sample.height()>0.?sample.width()/sample.height():.72;
        const auto grid=navigatorGrid(m_list.width(),m_list.height(),aspect,horizontal);
        changed=changed||grid.lanes!=m_grid.lanes||std::abs(grid.stride()-m_grid.stride())>.01;
        m_grid=grid;
        if (changed) { m_scroll=0.; reveal(currentPage); }
        const size_t count = m_list.isValid() && m_grid.stride()>0. ? score.pageCount() : 0;
        const auto stride=std::max(1.,m_grid.stride());
        m_scroll = std::clamp(m_scroll, 0., std::max(0., m_grid.groups(count)*stride-span()));
        m_first = std::min(count,static_cast<size_t>(m_scroll/stride)*m_grid.lanes);
        m_end = std::min(count,m_first+(static_cast<size_t>(std::max(0.,std::ceil(span()/stride)))+1)*m_grid.lanes);
        for (auto entry = m_pages.begin(); entry != m_pages.end();) {
            const auto page = entry->first;
            if (page >= m_first && page < m_end) {
                ++entry;
            } else {
                entry->second.cache.release();
                entry = m_pages.erase(entry);
            }
        }
        // Only defer existing same-geometry previews during note entry.
        // A new document, part, layout mode, theme, density, page-count or
        // grid change must never display thumbnails from the old context.
        const bool documentChanged=m_invalidated||m_lastPart!=score.activePart();
        const bool contextChanged=documentChanged||changed||m_lastPaper!=std::optional<ScorePaper>(paper)
            ||m_lastDensity!=density||m_lastCount!=score.pageCount()
            ||m_lastLayout!=score.layoutMode();
        const bool bounded=m_refresh.begin(noteInput,contextChanged);
        m_invalidated=false;
        m_lastPaper=paper;m_lastDensity=density;m_lastCount=score.pageCount();
        m_lastPart=score.activePart();m_lastLayout=score.layoutMode();
        const auto revision=score.paintRevision();
        const auto refresh=[&](size_t page,Thumbnail& entry) {
            entry.ready=entry.scale>0.&&entry.cache.prepare(provider,score,page,RectF(PointF(),entry.size),
                         entry.scale*density,false,2048*2048,paper);
            // Even an unavailable raster is a completed attempt for this
            // revision. Do not spin additional frames on a failed GL target.
            entry.revision=revision;
        };
        std::vector<size_t> deferred;
        for (size_t page = m_first; page < m_end; ++page) {
            auto& entry = m_pages[page];
            if(documentChanged) {entry.cache.release();entry.ready=false;entry.revision.reset();}
            const auto size = score.pageSize(page);
            const auto geometry=navigatorTile(m_grid.width,m_grid.height,size.width(),size.height());
            const bool geometryChanged=entry.size!=size||std::abs(entry.scale-geometry.scale)>.000001;
            entry.size=size;entry.scale=geometry.scale;
            if(bounded&&!geometryChanged&&entry.revision==revision)continue;
            if(bounded&&!geometryChanged&&entry.ready&&page!=currentPage)deferred.push_back(page);
            else refresh(page,entry);
        }
        if(const auto next=m_refresh.choose(deferred))refresh(*next,m_pages.at(*next));
        return deferred.size()>1; // caller schedules the remaining previews
    }

    void invalidate() {m_invalidated=true;m_refresh.reset();}

    void paint(draw::Painter& painter, GlesPainter& provider, std::vector<EditorButton>& buttons,
               const RectF& panel, size_t currentPage, bool roundedPages=true) const
    {
        using namespace draw;
        painter.fillRect(panel, windowTheme::background);
        if (!m_list.isValid()) {
            return;
        }

        painter.save();
        painter.setClipRect(m_list);
        for (size_t page = m_first; page < m_end; ++page) {
            const double offset=m_grid.offset(page)-m_scroll;
            const double cross=m_grid.cross(page);
            const RectF preferred(m_list.left()+(m_horizontal?offset:cross),
                                  m_list.top()+(m_horizontal?cross:offset),m_grid.width,m_grid.height);
            // Fit within the original lane and stride. The cache remains
            // keyed by page; only the intersected thumbnail is rescaled.
            // An occluded page remains in the virtual scroll model.
            const RectF row=uiFitControl(painter,preferred,std::min(52.,preferred.width()),std::min(48.,preferred.height()));
            const RectF target = row.intersected(m_list);
            if (!row.isValid() || !target.isValid()) {
                continue;
            }
            const bool active=page==currentPage;
            // Page tiles share the standard rounded control surface, while
            // the attached dock itself stays square. Hit areas remain contiguous.
            const auto& entry=m_pages.at(page);
            const auto geometry=navigatorTile(row.width(),row.height(),entry.size.width(),entry.size.height());
            if(geometry.scale<=0.)continue;
            const RectF tile(row.left()+geometry.tileX,row.top()+geometry.tileY,geometry.tileW,geometry.tileH);
            windowTheme::fill(painter,tile,active?windowTheme::selected:windowTheme::background);
            if(!active) {
                auto shade=windowTheme::title;
                shade.setAlpha(page%2 ? 14 : 6);
                windowTheme::fill(painter,tile,shade);
            }
            if (entry.ready) {
                const PointF origin(row.left()+geometry.sheetX,row.top()+geometry.sheetY);
                painter.save();
                const RectF sheet(origin,SizeF(geometry.sheetW,geometry.sheetH));
                if(roundedPages) {
                    const double radius=std::min({3.,sheet.width()*.06,sheet.height()*.06});
                    provider.setRoundedClipRect(sheet,radius);
                }
                painter.translate(origin);
                painter.scale(geometry.scale, geometry.scale);
                entry.cache.paint(provider);
                painter.restore();
            }
            const auto caption=uiText(u"Page ")+String::number(page+1);
            // Optically center the real glyph ink rather than font line
            // metrics, in the complete footer below the thumbnail.
            const RectF footer(tile.left(),row.top()+geometry.captionY,tile.width(),geometry.captionH);
            Font captionFont(u"Studio UI",Font::Type::Text);
            captionFont.setPointSizeF(12.*72./draw::DPI);
            auto ink=FontMetrics(captionFont).tightBoundingRect(caption);
            if(ink.isValid()&&footer.isValid()) {
                const double fit=std::min({1.,std::max(1.,footer.width()-4.)/ink.width(),
                                            std::max(1.,footer.height()-4.)/ink.height()});
                if(fit<1.) {
                    captionFont.setPointSizeF(12.*fit*72./draw::DPI);
                    ink=FontMetrics(captionFont).tightBoundingRect(caption);
                }
                painter.save();
                painter.setClipRect(footer);
                painter.setFont(captionFont);
                painter.setPen(Pen(windowTheme::title));
                painter.drawText(footer.center()-ink.center(),caption);
                painter.restore();
            }
            buttons.push_back({target,Action::Page,static_cast<int>(page),caption,active});
        }
        painter.restore();
    }

    bool contains(const PointF& point) const { return m_list.isValid() && m_list.contains(point); }
    void scroll(const PointF& delta) { m_scroll += m_horizontal && std::abs(delta.x()) > .01 ? delta.x() : delta.y(); }
    void reveal(size_t page)
    {
        const double top = m_grid.offset(page);
        if (!m_list.isValid() || top < m_scroll) {
            m_scroll = top;
        } else if (top + m_grid.stride() > m_scroll + span()) {
            m_scroll = top + m_grid.stride() - span();
        }
    }
    void release()
    {
        for (auto& [page, entry] : m_pages) {
            entry.cache.release();
        }
        m_pages.clear();
        m_list = {};
        invalidate();
    }

private:
    struct Thumbnail {
        ScorePageCache cache;
        SizeF size;
        double scale = 0.;
        bool ready = false;
        std::optional<uint64_t> revision;
    };

    double span() const { return m_horizontal ? m_list.width() : m_list.height(); }
    bool m_horizontal = false;
    NavigatorGrid m_grid;
    RectF m_list;
    double m_scroll = 0.;
    size_t m_first = 0;
    size_t m_end = 0;
    std::unordered_map<size_t, Thumbnail> m_pages;
    NavigatorRefreshQueue m_refresh;
    bool m_invalidated=true;
    std::optional<ScorePaper> m_lastPaper;
    double m_lastDensity=0.;
    size_t m_lastCount=0;
    std::optional<size_t> m_lastPart;
    std::optional<mu::engraving::LayoutMode> m_lastLayout;
};

inline void renderMeasureDialog(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                const RectF& panel, size_t number, bool found)
{
    using namespace draw;
    const double width = panel.width(), height = panel.height();
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const Color ink("#111132");
    label(painter, RectF(panel.left() + 12., panel.top() + 4., width - 24., 28.), u"Go to measure", 17, ink);
    const String current = number ? String::number(number) : String(u"—");
    drawFormField(painter,RectF(panel.left()+12.,panel.top()+33.,width-24.,26.),current);
    const double keyWidth = (width - 38.) / 3.;
    const double keyHeight = (height - 112.) / 4.;
    for (int digit = 1; digit <= 9; ++digit) {
        const int index = digit - 1;
        const RectF key(panel.left() + 13. + index % 3 * (keyWidth + 6.),
                        panel.top() + 64. + index / 3 * (keyHeight + 1.), keyWidth, keyHeight - 2.);
        textButton(painter, buttons, key, String::number(digit), Action::MeasureDigit, digit);
    }
    const double lastRow = panel.top() + 64. + 3. * (keyHeight + 1.);
    textButton(painter, buttons, RectF(panel.left() + 13. + keyWidth + 6., lastRow, keyWidth, keyHeight - 2.),
               u"0", Action::MeasureDigit);
    textButton(painter, buttons, RectF(panel.right() - 13. - keyWidth, lastRow, keyWidth, keyHeight - 2.),
               u"⌫", Action::MeasureErase, 0, false, number != 0);
    textButton(painter, buttons, RectF(panel.left() + 12., panel.bottom() - 38., 78., 29.), u"Cancel", Action::MeasureCancel);
    textButton(painter, buttons, RectF(panel.right() - 90., panel.bottom() - 38., 78., 29.),
               u"Go", Action::MeasureGo, 0, true, found);
}

inline void renderZoomDialog(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                             const RectF& panel, bool twoPages)
{
    using namespace draw;
    const double width = panel.width();
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::ZoomCancel });
    buttons.push_back({ panel, Action::BlockInput });
    windowTheme::frame(painter, panel);
    label(painter, RectF(panel.left() + 12., panel.top() + 11., width - 24., 28.), u"Zoom", 17, Color("#111132"));
    constexpr const char16_t* labels[] { u"Page width", u"Whole page", u"Two pages", u"50%", u"75%", u"100%", u"150%", u"200%" };
    constexpr int presets[] { 0, -1, -2, 50, 75, 100, 150, 200 };
    const double cell = (width - 30.) / 2.;
    const double rowHeight = std::max(1., (panel.height() - 57.) / 4.);
    for (size_t index = 0; index < std::size(labels); ++index) {
        textButton(painter, buttons, RectF(panel.left() + 12. + (index % 2) * (cell + 6.),
                                          panel.top() + 40. + (index / 2) * rowHeight, cell, rowHeight - 2.),
                   labels[index], Action::ZoomPreset, presets[index], false, presets[index] != -2 || twoPages);
    }
}
}
