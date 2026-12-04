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
        return std::min(headingHeight + rowHeight * std::max<size_t>(1, rowCount()), workHeight * .47);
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
        m_scoreSelection.reset();
        m_playing.reset();
        m_requestedMeasure.reset();
        m_revision.reset();
    }

    void reveal(size_t index)
    {
        m_selected = index;
        m_requestedMeasure = index;
    }

    void sync(std::optional<TimelineSelection> selection, std::optional<int> playback, bool follow)
    {
        const auto playing = playback ? m_data.measureAtTick(*playback) : std::nullopt;
        if (selection != m_scoreSelection) {
            m_scoreSelection = selection;
            m_selected.reset();
            if (follow && selection && !playing && !m_requestedMeasure) {
                m_requestedMeasure = m_data.measureAtTick(selection->firstTick);
            }
        }
        if (playing != m_playing) {
            m_playing = playing;
            if (follow && playing) {
                m_requestedMeasure = playing;
            }
        }
    }

    std::optional<TimelineCell> cellAt(const PointF& point) const
    {
        if (!m_hitGrid.isValid() || !m_hitGrid.contains(point)) {
            return {};
        }
        const auto column = static_cast<size_t>((point.x() - m_hitGrid.left() + m_scroll.x()) / columnWidth);
        if (column >= m_data.measures.size()) {
            return {};
        }
        if (m_marksVisible || point.y() < m_rowsTop) {
            return TimelineCell { column, std::nullopt };
        }
        const auto row = static_cast<size_t>((point.y() - m_rowsTop + m_scroll.y()) / rowHeight);
        return row < m_data.tracks.size() ? std::optional(TimelineCell { column, row }) : std::nullopt;
    }

    bool selecting() const { return m_selecting; }
    void toggleSelecting() { m_selecting = !m_selecting; }

    void toggleMarks()
    {
        m_marksVisible = !m_marksVisible;
        m_scroll.setY(0.);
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
        m_hitGrid = {};
        if (!panel.isValid()) {
            return;
        }
        const double trackWidth = std::min(panel.width() * .30, 155.);
        const double headerHeight = std::min(headingHeight, std::ceil(panel.height() * .70));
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
        const double half = trackWidth / 2.;
        textButton(painter, buttons, RectF(panel.left() + 1., panel.top(), half - 2., headerHeight),
                   m_marksVisible ? u"Parts" : u"Marks", Action::TimelineMetadata, 0, m_marksVisible);
        textButton(painter, buttons, RectF(panel.left() + half + 1., panel.top(), half - 2., headerHeight),
                   u"Range", Action::TimelineSelect, 0, m_selecting);

        const auto firstRow = static_cast<size_t>(m_scroll.y() / rowHeight);
        const auto lastRow = std::min(rowCount(), static_cast<size_t>(std::ceil((m_scroll.y() + m_rowsHeight) / rowHeight)));
        const auto firstColumn = static_cast<size_t>(m_scroll.x() / columnWidth);
        const auto lastColumn = std::min(m_data.measures.size(), static_cast<size_t>(std::ceil((m_scroll.x() + m_gridWidth) / columnWidth)));
        const auto rowTop = [&](size_t row) { return heading.bottom() + row * rowHeight - m_scroll.y(); };
        const RectF trackNames(panel.left(), heading.bottom(), trackWidth, m_rowsHeight);
        if (trackNames.isValid()) {
            painter.save();
            painter.setClipRect(trackNames);
            for (size_t row = firstRow; row < lastRow; ++row) {
                const RectF line(trackNames.left(), rowTop(row), trackWidth, rowHeight);
                painter.fillRect(RectF(line.left(), line.bottom() - 1., line.width(), 1.), separator);
                if (m_marksVisible) {
                    label(painter, line.adjusted(8., 0., -3., 0.), markNames[row], 12, ink);
                } else {
                    const auto& track = m_data.tracks[row];
                    label(painter, line.adjusted(8., 0., -3., 0.), track.name, 12, track.visible ? ink : muted);
                }
            }
            painter.restore();
        }

        const RectF grid(gridLeft, panel.top(), m_gridWidth, panel.height());
        m_hitGrid = grid;
        m_rowsTop = heading.bottom();
        const auto firstSelected = m_scoreSelection ? m_data.measureAtTick(m_scoreSelection->firstTick) : std::nullopt;
        const auto lastSelected = m_scoreSelection ? m_data.measureAtTick(m_scoreSelection->lastTick) : std::nullopt;
        painter.save();
        painter.setClipRect(grid);
        for (size_t column = firstColumn; column < lastColumn; ++column) {
            const auto& measure = m_data.measures[column];
            const double left = gridLeft + column * columnWidth - m_scroll.x();
            const RectF header(left, panel.top(), columnWidth, headerHeight);
            const bool selected = firstSelected && lastSelected && column >= *firstSelected && column <= *lastSelected;
            if (m_selected == column || (selected && m_marksVisible)) {
                painter.fillRect(RectF(left, panel.top() + 1., columnWidth, panel.height() - 1.), Color("#BCD9F3"));
            } else if (selected) {
                painter.fillRect(header, Color("#BCD9F3"));
                for (size_t row = firstRow; row < lastRow; ++row) {
                    const auto& part = m_data.tracks[row];
                    if (part.firstStaff < m_scoreSelection->endStaff && part.endStaff > m_scoreSelection->firstStaff) {
                        const double top = std::max(heading.bottom(), rowTop(row));
                        const double bottom = std::min(panel.bottom(), rowTop(row) + rowHeight);
                        if (bottom > top) {
                            painter.fillRect(RectF(left, top, columnWidth, bottom - top), Color("#BCD9F3"));
                        }
                    }
                }
            }
            painter.fillRect(RectF(left, panel.top(), 1., panel.height()), separator);
            if (m_playing == column) {
                painter.fillRect(header, Color("#0065BF"));
                painter.fillRect(RectF(left + 1., heading.bottom(), 2., m_rowsHeight), Color("#0065BF"));
            }
            label(painter, header, measure.irregular ? String(u"–") : String::number(measure.number), 12,
                  m_playing == column ? Color::WHITE : ink, AlignCenter);
            buttons.push_back({ RectF(left, panel.top(), columnWidth, panel.height()).intersected(grid),
                                Action::TimelineMeasure, static_cast<int>(column) });

            if (m_marksVisible && m_rowsHeight > 0.) {
                for (size_t row = firstRow; row < lastRow; ++row) {
                    const RectF cell(left + 2., rowTop(row), columnWidth - 4., rowHeight);
                    const auto clip = cell.intersected(RectF(gridLeft, heading.bottom(), m_gridWidth, m_rowsHeight));
                    if (!measure.marks[row].empty() && clip.isValid()) {
                        painter.save();
                        painter.setClipRect(clip);
                        label(painter, cell, measure.marks[row], 11, ink, AlignCenter);
                        painter.restore();
                    }
                }
            } else {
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
    size_t rowCount() const { return m_marksVisible ? timelineMarkCount : m_data.tracks.size(); }

    void clampScroll()
    {
        m_scroll.setX(std::clamp(m_scroll.x(), 0., std::max(0., m_data.measures.size() * columnWidth - m_gridWidth)));
        m_scroll.setY(std::clamp(m_scroll.y(), 0., std::max(0., rowCount() * rowHeight - m_rowsHeight)));
    }

    static constexpr double headingHeight = 29.;
    static constexpr double columnWidth = 62.;
    static constexpr std::array<const char16_t*, timelineMarkCount> markNames { u"Tempo (BPM)", u"Key signature",
                                                                                u"Time signature", u"Rehearsal", u"Repeats" };
    static constexpr double rowHeight = 24.;
    TimelineData m_data;
    PointF m_scroll;
    double m_gridWidth = 0.;
    double m_rowsHeight = 0.;
    RectF m_hitGrid;
    double m_rowsTop = 0.;
    bool m_marksVisible = false;
    bool m_selecting = false;
    std::optional<size_t> m_selected;
    std::optional<TimelineSelection> m_scoreSelection;
    std::optional<size_t> m_playing;
    std::optional<size_t> m_requestedMeasure;
    std::optional<uint64_t> m_revision;
};
}
