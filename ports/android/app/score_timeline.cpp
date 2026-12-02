// SPDX-License-Identifier: GPL-3.0-only
#include "score_timeline.h"

#include <algorithm>
#include <utility>

#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"

#include "score_session.h"

namespace muse::android {
using namespace mu::engraving;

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
        data.tracks.push_back({ std::move(name), part->show() });
    }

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
        TimelineMeasure entry { measure->no() + 1, measure->irregular(), {} };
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
