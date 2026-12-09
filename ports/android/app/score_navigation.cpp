// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>

#include "engraving/dom/measure.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"
#include "engraving/dom/system.h"

namespace muse::android {
size_t ScoreSession::measureCount() const
{
    size_t count = 0;
    if (m_score) {
        for (auto* measure = m_score->firstMeasure(); measure; measure = measure->nextMeasure()) {
            ++count;
        }
    }
    return count;
}

std::optional<size_t> ScoreSession::measureIndexForNumber(int number) const
{
    std::optional<size_t> irregular;
    size_t index = 0;
    for (auto* measure = m_score ? m_score->firstMeasure() : nullptr; measure; measure = measure->nextMeasure(), ++index) {
        if (measure->no() + 1 == number) {
            if (!measure->irregular()) {
                return index;
            }
            if (!irregular) {
                irregular = index;
            }
        }
    }
    return irregular;
}

std::optional<MeasureLocation> ScoreSession::measureLocation(size_t index) const
{
    auto* measure = m_score ? m_score->firstMeasure() : nullptr;
    while (measure && index > 0) {
        measure = measure->nextMeasure();
        --index;
    }
    if (!measure) {
        return {};
    }
    measure = measure->coveringMMRestOrThis();
    const auto* system = measure->system();
    if (!system) {
        return {};
    }
    const auto& pages = m_score->pages();
    const auto page = std::find(pages.begin(), pages.end(), system->page());
    if (page == pages.end()) {
        return {};
    }
    return MeasureLocation { static_cast<size_t>(page - pages.begin()), measure->pageBoundingRect().center() };
}

bool ScoreSession::showsInvisible() const
{
    return m_score && m_score->isShowInvisible();
}

bool ScoreSession::showsUnprintable() const
{
    return m_score && m_score->showUnprintable();
}

bool ScoreSession::showsMark(ScoreDisplayMark mark) const
{
    if (m_score) {
        switch (mark) {
        case ScoreDisplayMark::Frames: return m_score->showFrames();
        case ScoreDisplayMark::PageMargins: return m_score->showPageborders();
        case ScoreDisplayMark::IrregularMeasures: return m_score->markIrregularMeasures();
        case ScoreDisplayMark::SoundFlags: return m_score->showSoundFlags();
        }
    }
    return false;
}

void ScoreSession::toggleShowMark(ScoreDisplayMark mark)
{
    if (!m_score) {
        return;
    }
    const bool show = !showsMark(mark);
    for (auto* score : m_score->scoreList()) {
        switch (mark) {
        case ScoreDisplayMark::Frames: score->setShowFrames(show); break;
        case ScoreDisplayMark::PageMargins: score->setShowPageborders(show); break;
        case ScoreDisplayMark::IrregularMeasures: score->setMarkIrregularMeasures(show); break;
        case ScoreDisplayMark::SoundFlags: score->setShowSoundFlags(show); break;
        }
    }
    if (mark == ScoreDisplayMark::SoundFlags) {
        m_score->doLayout();
    }
    ++m_paintRevision;
}

void ScoreSession::toggleShowInvisible()
{
    if (m_score) {
        const bool show = !showsInvisible();
        for (auto* score : m_score->scoreList()) {
            score->setShowInvisible(show);
        }
        ++m_paintRevision;
    }
}

void ScoreSession::toggleShowUnprintable()
{
    if (m_score) {
        const bool show = !showsUnprintable();
        for (auto* score : m_score->scoreList()) {
            score->setShowUnprintable(show);
        }
        ++m_paintRevision;
    }
}
}
