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

namespace muse::android {
class PageNavigator
{
public:
    void prepare(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score, const RectF& panel, double density, const ScorePaper& paper, bool horizontal = false)
    {
        const bool changed = m_horizontal != horizontal;
        m_horizontal = horizontal;
        const RectF list = panel.adjusted(5., 2., -5., -3.);
        if (changed) { m_scroll = 0.; }

        m_list = list.isValid() ? list : RectF();
        const size_t count = m_list.isValid() ? score.pageCount() : 0;
        m_scroll = std::clamp(m_scroll, 0., std::max(0., count * rowHeight - span()));
        m_first = std::min(count, static_cast<size_t>(m_scroll / rowHeight));
        m_end = std::min(count, m_first + static_cast<size_t>(std::max(0., std::ceil(span() / rowHeight))) + 1);
        for (auto entry = m_pages.begin(); entry != m_pages.end();) {
            const auto page = entry->first;
            if (page >= m_first && page < m_end) {
                ++entry;
            } else {
                entry->second.cache.release();
                entry = m_pages.erase(entry);
            }
        }
        for (size_t page = m_first; page < m_end; ++page) {
            auto& entry = m_pages[page];
            const auto size = score.pageSize(page);
            entry.size = size;
            entry.scale = size.width() > 0. && size.height() > 0. ? (m_horizontal ? std::min((std::max(1.,m_list.height()-18.)) / size.height(), 84. / size.width()) : std::min(80. / size.height(), (m_list.width() * .47) / size.width())) : 0.;
            entry.ready = entry.cache.prepare(provider, score, page, RectF(PointF(), size), entry.scale * density, false, 2048 * 2048, paper);
        }
    }

    void paint(draw::Painter& painter, GlesPainter& provider, std::vector<EditorButton>& buttons,
               const RectF& panel, size_t currentPage) const
    {
        using namespace draw;
        painter.fillRect(panel, windowTheme::background);
        painter.fillRect(RectF(panel.right() - 1, panel.top(), 1, panel.height()), Color("#CED1D4"));
        if (!m_list.isValid()) {
            return;
        }

        painter.save();
        painter.setClipRect(m_list);
        for (size_t page = m_first; page < m_end; ++page) {
            const double offset = page * rowHeight - m_scroll;
            const RectF row = m_horizontal ? RectF(m_list.left()+offset,m_list.top(),rowHeight-4.,m_list.height())
                                            : RectF(m_list.left(),m_list.top()+offset,m_list.width(),rowHeight-4.);
            const RectF target = row.intersected(m_list);
            if (!target.isValid()) {
                continue;
            }
            windowTheme::fill(painter, row, Color(page == currentPage ? "#DAE6F4" : "#EBEDF0"));
            const auto& entry = m_pages.at(page);
            if (entry.ready) {
                const PointF origin(m_horizontal ? row.center().x()-entry.size.width()*entry.scale*.5 : row.left()+6., m_horizontal ? row.top()+2. : row.center().y()-entry.size.height()*entry.scale*.5);
                painter.save();
                painter.translate(origin);
                painter.scale(entry.scale, entry.scale);
                entry.cache.paint(provider);
                painter.restore();
            }
            label(painter, m_horizontal ? row.adjusted(0.,row.height()-18.,0.,0.) : row.adjusted(row.width()*.52,0.,-3.,0.),
                  uiText(u"Page ") + String::number(page + 1), 12, Color("#111132"));
            buttons.push_back({ target, Action::Page, static_cast<int>(page) });
        }
        painter.restore();
    }

    bool contains(const PointF& point) const { return m_list.isValid() && m_list.contains(point); }
    void scroll(const PointF& delta) { m_scroll += m_horizontal && std::abs(delta.x()) > .01 ? delta.x() : delta.y(); }
    void reveal(size_t page)
    {
        const double top = page * rowHeight;
        if (!m_list.isValid() || top < m_scroll) {
            m_scroll = top;
        } else if (top + rowHeight > m_scroll + span()) {
            m_scroll = top + rowHeight - span();
        }
    }
    void release()
    {
        for (auto& [page, entry] : m_pages) {
            entry.cache.release();
        }
        m_pages.clear();
        m_list = {};
    }

private:
    struct Thumbnail {
        ScorePageCache cache;
        SizeF size;
        double scale = 0.;
        bool ready = false;
    };

    double span() const { return m_horizontal ? m_list.width() : m_list.height(); }
    bool m_horizontal = false;
    static constexpr double rowHeight = 92.;
    RectF m_list;
    double m_scroll = 0.;
    size_t m_first = 0;
    size_t m_end = 0;
    std::unordered_map<size_t, Thumbnail> m_pages;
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
