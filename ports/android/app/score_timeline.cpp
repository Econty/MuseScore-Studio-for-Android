// SPDX-License-Identifier: GPL-3.0-only
#include "score_timeline.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/rehearsalmark.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/segment.h"

#include "score_session.h"

namespace muse::android {
using namespace mu::engraving;

namespace {
void addMark(TimelineMeasure& entry, TimelineMark kind, const String& label)
{
    if (label.empty()) {
        return;
    }
    auto& value = entry.marks[static_cast<size_t>(kind)];
    if (!value.empty()) {
        value += u" / ";
    }
    value += label;
}
}

std::optional<size_t> TimelineData::measureAtTick(int tick) const
{
    const auto next = std::upper_bound(measures.begin(), measures.end(), tick,
                                       [](int position, const TimelineMeasure& measure) { return position < measure.startTick; });
    return next == measures.begin() ? std::nullopt : std::optional(static_cast<size_t>(next - measures.begin() - 1));
}

std::optional<TimelineSelection> ScoreSession::timelineSelection() const
{
    if (!hasSelection()) {
        return {};
    }
    const auto& selection = m_score->selection();
    const auto* element = selection.element();
    const auto tick = element ? element->tick() : selection.tickStart();
    if (tick < Fraction(0, 1)) {
        return {};
    }
    const int first = tick.ticks();
    if (selection.isRange()) {
        return TimelineSelection { first, std::max(first, selection.tickEnd().ticks() - 1),
                                   selection.staffStart(), selection.staffEnd() };
    }
    const auto staff = element ? element->staffIdx() : muse::nidx;
    if (staff < m_score->nstaves()) {
        return TimelineSelection { first, first, staff, staff + 1 };
    }
    return TimelineSelection { first, first, 0, m_score->nstaves() };
}

bool ScoreSession::selectTimelineRange(TimelineCell first, TimelineCell last)
{
    if (!m_score || m_score->selection().isLocked() || !m_score->nstaves()) {
        return false;
    }
    const auto& parts = m_score->parts();
    if ((first.part && *first.part >= parts.size()) || (last.part && *last.part >= parts.size())) {
        return false;
    }
    size_t staffStart = 0;
    size_t staffEnd = m_score->nstaves();
    if (first.part && last.part) {
        const auto* firstPart = parts[*first.part];
        const auto* lastPart = parts[*last.part];
        staffStart = std::min(firstPart->startTrack(), lastPart->startTrack()) / VOICES;
        staffEnd = std::max(firstPart->endTrack(), lastPart->endTrack()) / VOICES;
    }
    if (staffStart >= staffEnd || staffEnd > m_score->nstaves()) {
        return false;
    }
    const auto [low, high] = std::minmax(first.measure, last.measure);
    const Measure* firstMeasure = nullptr;
    const Measure* lastMeasure = nullptr;
    size_t index = 0;
    for (const auto* measure = m_score->firstMeasure(); measure; measure = measure->nextMeasure(), ++index) {
        if (index == low) {
            firstMeasure = measure->coveringMMRestOrThis();
        }
        if (index == high) {
            lastMeasure = measure->coveringMMRestOrThis();
            break;
        }
    }
    if (!firstMeasure || !lastMeasure || !firstMeasure->first()) {
        return false;
    }
    const auto* next = lastMeasure->nextMeasureMM();
    auto* end = next ? next->first() : nullptr;
    if (next && !end) {
        return false;
    }
    auto& selection = m_score->selection();
    selection.setRange(firstMeasure->first(), end, staffStart, staffEnd);
    selection.updateSelectedElements();
    m_score->setUpdateAll();
    ++m_paintRevision;
    return true;
}

TimelineData ScoreSession::timelineData() const
{
    TimelineData data;
    if (!m_score) {
        return data;
    }

    const auto& parts = m_score->parts();
    std::vector<std::pair<track_idx_t, track_idx_t>> ranges;
    for (const auto* part : parts) {
        ranges.emplace_back(part->startTrack(), part->endTrack());
        String name = part->partName();
        if (name.empty()) {
            name = part->instrumentName();
        }
        data.tracks.push_back({ std::move(name), part->show(), part->startTrack() / VOICES, part->endTrack() / VOICES });
    }

    const auto* referenceStaff = m_score->nstaves() ? m_score->staff(0) : nullptr;
    Key previousKey = Key::INVALID;
    Fraction previousTime(0, 1);
    std::vector<bool> sounding(parts.size());
    for (const auto* measure = m_score->firstMeasure(); measure; measure = measure->nextMeasure()) {
        std::fill(sounding.begin(), sounding.end(), false);
        size_t remaining = ranges.size();
        for (const auto* segment = measure->first(SegmentType::ChordRest); segment && remaining;
             segment = segment->next(SegmentType::ChordRest)) {
            for (size_t i = 0; i < parts.size(); ++i) {
                if (sounding[i]) {
                    continue;
                }
                const auto [first, last] = ranges[i];
                for (auto track = first; track < last; ++track) {
                    const auto* item = segment->element(track);
                    if (item && (item->isChord() || item->isMeasureRepeat())) {
                        sounding[i] = true;
                        --remaining;
                        break;
                    }
                }
            }
        }
        TimelineMeasure entry { measure->no() + 1, measure->irregular(), measure->tick().ticks(), {}, {} };
        if (referenceStaff) {
            const auto key = referenceStaff->key(measure->tick());
            if (key != Key::INVALID && key != previousKey) {
                const int fifths = static_cast<int>(key);
                addMark(entry, TimelineMark::Key, String::number(std::abs(fifths)) + (fifths < 0 ? u"♭" : fifths > 0 ? u"♯" : u""));
                previousKey = key;
            }
        }
        const auto time = measure->timesig();
        if (!time.identical(previousTime)) {
            addMark(entry, TimelineMark::Time, String::number(time.numerator()) + u"/" + String::number(time.denominator()));
            previousTime = time;
        }
        if (measure->repeatStart()) {
            addMark(entry, TimelineMark::Repeats, u"|:");
        }
        if (measure->repeatEnd()) {
            const auto count = measure->repeatCount();
            addMark(entry, TimelineMark::Repeats, count > 2 ? u":|×" + String::number(count) : String(u":|"));
        }
        for (const auto* segment = measure->first(); segment; segment = segment->next()) {
            for (const auto* item : segment->annotations()) {
                if (item->type() == ElementType::TEMPO_TEXT) {
                    const double bpm = toTempoText(item)->tempo().toBPM().val;
                    if (std::isfinite(bpm) && bpm > 0. && bpm <= 10000.) {
                        addMark(entry, TimelineMark::Tempo, String::number(static_cast<int>(std::lround(bpm))));
                    }
                } else if (item->type() == ElementType::REHEARSAL_MARK) {
                    addMark(entry, TimelineMark::Rehearsal, toRehearsalMark(item)->plainText());
                }
            }
        }
        for (size_t i = 0; i < sounding.size(); ++i) {
            if (sounding[i]) {
                entry.soundingTracks.push_back(i);
            }
        }
        data.measures.push_back(std::move(entry));
    }
    return data;
}
}
