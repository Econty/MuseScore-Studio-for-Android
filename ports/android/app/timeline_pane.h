// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

#include "editor_controls.h"
#include "score_session.h"
#include "score_timeline.h"

namespace muse::android {
class TimelinePane
{
public:
    double requestedHeight(double workHeight) const
    {
        return std::min(headingHeight + rowHeight * std::max<size_t>(1, m_data.tracks.size()), workHeight * .36);
    }

    void update(const ScoreSession& score)
    {
        if (m_revision && *m_revision == score.paintRevision()) {
            return;
        }
        m_data = score.timelineData();
        m_revision = score.paintRevision();
        if (m_selected && *m_selected >= m_data.measures.size()) {
            m_selected.reset();
        }
    }

    void reset()
    {
        m_scroll = {};
        m_selected.reset();
        m_requestedMeasure.reset();
        m_revision.reset();
    }

    void reveal(size_t index)
    {
        m_selected = index;
        m_requestedMeasure = index;
    }

    bool scroll(double x, double y)
    {
        const PointF before = m_scroll;
        m_scroll += PointF(x, y);
        clampScroll();
        return before != m_scroll;
    }

    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel)
    {
        using namespace draw;
        if (!panel.isValid()) {
            return;
        }
        const double trackWidth = std::min(panel.width() * .30, 155.);
        const double headerHeight = std::min(panel.height(), headingHeight);
        const double gridLeft = panel.left() + trackWidth;
        m_gridWidth = panel.width() - trackWidth;
        m_rowsHeight = panel.height() - headerHeight;
        if (m_requestedMeasure) {
            const double left = *m_requestedMeasure * columnWidth;
            const double right = left + columnWidth;
            if (left < m_scroll.x()) {
                m_scroll.setX(left);
            } else if (right > m_scroll.x() + m_gridWidth) {
                m_scroll.setX(right - m_gridWidth);
            }
            m_requestedMeasure.reset();
        }
        clampScroll();

        const Color ink("#111132");
        const Color muted("#5B6071");
        const Color separator("#DDDFE3");
        const RectF heading(panel.left(), panel.top(), panel.width(), headerHeight);
        painter.save();
        painter.setClipRect(panel);
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(heading, Color("#E6E9ED"));
        painter.fillRect(RectF(panel.left(), panel.top(), panel.width(), 1.), separator);
        label(painter, RectF(panel.left() + 8., panel.top(), trackWidth - 10., headerHeight), u"Timeline", 13, ink);

        const auto firstRow = static_cast<size_t>(m_scroll.y() / rowHeight);
        const auto lastRow = std::min(m_data.tracks.size(), static_cast<size_t>(std::ceil((m_scroll.y() + m_rowsHeight) / rowHeight)));
        const auto firstColumn = static_cast<size_t>(m_scroll.x() / columnWidth);
        const auto lastColumn = std::min(m_data.measures.size(), static_cast<size_t>(std::ceil((m_scroll.x() + m_gridWidth) / columnWidth)));
        const auto rowTop = [&](size_t row) { return heading.bottom() + row * rowHeight - m_scroll.y(); };
        const RectF trackNames(panel.left(), heading.bottom(), trackWidth, m_rowsHeight);
        if (trackNames.isValid()) {
            painter.save();
            painter.setClipRect(trackNames);
            for (size_t row = firstRow; row < lastRow; ++row) {
                const auto& track = m_data.tracks[row];
                const RectF line(trackNames.left(), rowTop(row), trackWidth, rowHeight);
                painter.fillRect(RectF(line.left(), line.bottom() - 1., line.width(), 1.), separator);
                label(painter, line.adjusted(8., 0., -3., 0.), track.name, 12, track.visible ? ink : muted);
            }
            painter.restore();
        }

        const RectF grid(gridLeft, panel.top(), m_gridWidth, panel.height());
        painter.save();
        painter.setClipRect(grid);
        for (size_t column = firstColumn; column < lastColumn; ++column) {
            const auto& measure = m_data.measures[column];
            const double left = gridLeft + column * columnWidth - m_scroll.x();
            const RectF header(left, panel.top(), columnWidth, headerHeight);
            const bool selected = m_selected == column;
            if (selected) {
                painter.fillRect(RectF(left, panel.top() + 1., columnWidth, panel.height() - 1.), Color("#BCD9F3"));
            }
            painter.fillRect(RectF(left, panel.top(), 1., panel.height()), separator);
            label(painter, header, measure.irregular ? String(u"–") : String::number(measure.number), 12, ink, AlignCenter);
            buttons.push_back({ RectF(left, panel.top(), columnWidth, panel.height()).intersected(grid),
                                Action::TimelineMeasure, static_cast<int>(column) });

            const auto first = std::lower_bound(measure.soundingTracks.begin(), measure.soundingTracks.end(), firstRow);
            for (auto row = first; row != measure.soundingTracks.end() && *row < lastRow; ++row) {
                const double top = std::max(heading.bottom(), rowTop(*row) + 3.);
                const double bottom = std::min(panel.bottom(), rowTop(*row) + rowHeight - 3.);
                if (bottom > top) {
                    const auto color = m_data.tracks[*row].visible ? Color("#799EC3") : Color("#B7C1CD");
                    painter.fillRect(RectF(left + 3., top, columnWidth - 6., bottom - top), color);
                }
            }
        }
        for (size_t row = firstRow; row < lastRow; ++row) {
            const auto y = rowTop(row) + rowHeight - 1.;
            if (y >= heading.bottom()) {
                painter.fillRect(RectF(gridLeft, y, m_gridWidth, 1.), separator);
            }
        }
        painter.fillRect(RectF(gridLeft, heading.bottom() - 1., m_gridWidth, 1.), separator);
        painter.restore();
        painter.restore();
    }

private:
    void clampScroll()
    {
        m_scroll.setX(std::clamp(m_scroll.x(), 0., std::max(0., m_data.measures.size() * columnWidth - m_gridWidth)));
        m_scroll.setY(std::clamp(m_scroll.y(), 0., std::max(0., m_data.tracks.size() * rowHeight - m_rowsHeight)));
    }

    static constexpr double headingHeight = 29.;
    static constexpr double columnWidth = 38.;
    static constexpr double rowHeight = 24.;
    TimelineData m_data;
    PointF m_scroll;
    double m_gridWidth = 0.;
    double m_rowsHeight = 0.;
    std::optional<size_t> m_selected;
    std::optional<size_t> m_requestedMeasure;
    std::optional<uint64_t> m_revision;
};
}
