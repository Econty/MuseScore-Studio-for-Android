// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <limits>
#include "engraving/dom/rehearsalmark.h"
#include "engraving/dom/segment.h"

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

// Original SearchCommandsParser and NotationElements::search (4.7.8):
// absolute one-based measure, measure range, pN page, rA/A rehearsal prefix.
// Live searches clear the old selection, including invalid/empty queries.
std::optional<MeasureLocation> ScoreSession::findScoreLocation(const String& command)
{
    using namespace mu::engraving;
    if(!m_score||m_score->selection().isLocked())return {};
    const auto staff=m_score->inputState().isValid()?m_score->inputState().staffIdx():0;
    clearSelection();if(command.empty())return {};
    EngravingItem* first=nullptr;EngravingItem* last=nullptr;
    const auto measure=[&](unsigned n)->Measure* {return n&&n<=unsigned(std::numeric_limits<int>::max())?m_score->crMeasure(int(n)-1):nullptr;};
    const auto parts=command.split(Char(u'-'),SkipEmptyParts);
    bool parsed=false;
    if(parts.size()==2){
        bool ok1=false,ok2=false;const auto start=parts[0].toUInt(&ok1),end=parts[1].toUInt(&ok2);
        if(ok1&&ok2&&start<=end){parsed=true;first=measure(start);last=measure(end);if(!first){first=last;last=nullptr;}if(first==last)last=nullptr;}
    }else{
        bool ok=false;const auto index=command.toUInt(&ok);if(ok){parsed=true;first=measure(index);}
    }
    const auto lower=command.toLower();const auto& pages=m_score->pages();
    if(!parsed&&lower.startsWith(u'p')&&lower.size()>1&&Char(lower[1]).isDigit()){
        bool ok=false;const auto index=lower.mid(1).toUInt(&ok);if(ok){parsed=true;if(index&&index<=pages.size())first=pages[index-1];}
    }
    if(!parsed){
        const String prefix=lower.startsWith(u'r')&&lower.size()>1?lower.mid(1):lower;
        for(auto* segment=m_score->firstSegment(SegmentType::ChordRest);segment&&!first;segment=segment->next1(SegmentType::ChordRest))
            for(auto* item:segment->annotations())if(item->isRehearsalMark()&&toRehearsalMark(item)->plainText().toLower().startsWith(prefix)){
                first=item;break;
            }
    }
    if(!first)return {};
    m_score->select(first,SelectType::SINGLE,staff);if(last)m_score->select(last,SelectType::RANGE,staff);
    ++m_paintRevision;
    const Page* page=first->isPage()?toPage(first):nullptr;
    if(!page)if(auto* ancestor=first->findAncestor(ElementType::PAGE))page=toPage(ancestor);
    if(!page&&first->isMeasure())if(auto* system=toMeasure(first)->system())page=system->page();
    const auto index=std::find(pages.begin(),pages.end(),page);if(index==pages.end())return {};
    PointF center=first->pageBoundingRect().center();
    // Original showItem on a Page reveals the first measure of its first
    // system, not an arbitrary center of the paper.
    if(first->isPage()&&!page->systems().empty())if(const auto* system=page->systems().front();system&&!system->measures().empty())center=system->measures().front()->pageBoundingRect().center();
    return MeasureLocation{size_t(index-pages.begin()),center};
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
