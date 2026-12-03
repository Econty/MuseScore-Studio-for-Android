// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <unordered_set>

#include "engraving/dom/excerpt.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"

namespace muse::android {
using namespace mu::engraving;

std::vector<String> ScoreSession::partNames() const
{
    std::vector<String> names;
    if (m_masterScore) {
        for (const auto* excerpt : m_masterScore->excerpts()) {
            names.push_back(excerpt->name());
        }
    }
    return names;
}

std::vector<ScoreInstrument> ScoreSession::availableParts() const
{
    std::vector<ScoreInstrument> result;
    if (!canChangeParts()) {
        return result;
    }
    std::unordered_set<uint64_t> existing;
    for (const auto* excerpt : m_masterScore->excerpts()) {
        existing.insert(excerpt->initialPartId().toUint64());
    }
    for (const auto* part : m_masterScore->parts()) {
        const auto id = part->id().toUint64();
        if (!existing.contains(id)) {
            result.push_back({ part->partName(), part->show(), part->nstaves(), id });
        }
    }
    return result;
}

std::optional<size_t> ScoreSession::activePart() const
{
    if (!m_masterScore || m_score == m_masterScore.get()) {
        return std::nullopt;
    }
    const auto& excerpts = m_masterScore->excerpts();
    const auto found = std::find_if(excerpts.begin(), excerpts.end(), [this](const Excerpt* excerpt) {
        return excerpt->excerptScore() == m_score;
    });
    return found == excerpts.end() ? std::nullopt : std::optional<size_t>(found - excerpts.begin());
}

bool ScoreSession::switchPart(std::optional<size_t> index)
{
    if (!m_masterScore || (index && *index >= m_masterScore->excerpts().size())) {
        return false;
    }
    Score* next = index ? m_masterScore->excerpts()[*index]->excerptScore() : m_masterScore.get();
    if (!next) {
        return false;
    }
    if (index) {
        m_closedPartTabs.erase(m_masterScore->excerpts()[*index]);
    }
    if (next != m_score) {
        endNoteInput();
        m_score = next;
        m_playbackEvents.reset();
        ++m_paintRevision;
    }
    return true;
}

bool ScoreSession::isPartTabOpen(size_t index) const
{
    return m_masterScore && index < m_masterScore->excerpts().size()
           && !m_closedPartTabs.contains(m_masterScore->excerpts()[index]);
}

bool ScoreSession::closePartTab(size_t index)
{
    if (!isPartTabOpen(index)) {
        return false;
    }
    if (activePart() == index && !switchPart(std::nullopt)) {
        return false;
    }
    m_closedPartTabs.insert(m_masterScore->excerpts()[index]);
    return true;
}

bool ScoreSession::createParts(std::optional<uint64_t> instrumentId)
{
    if (!canChangeParts()) {
        return false;
    }
    const auto candidates = availableParts();
    std::unordered_set<uint64_t> ids;
    for (const auto& candidate : candidates) {
        if (!instrumentId || *instrumentId == candidate.id) {
            ids.insert(candidate.id);
        }
    }
    std::vector<Part*> selected;
    for (auto* part : m_masterScore->parts()) {
        if (ids.contains(part->id().toUint64())) {
            selected.push_back(part);
        }
    }
    if (selected.empty()) {
        return false;
    }
    edit("Create parts", [&] {
        for (auto* excerpt : Excerpt::createExcerptsFromParts(selected, m_masterScore.get())) {
            m_masterScore->initAndAddExcerpt(excerpt, false);
        }
    });
    return true;
}

bool ScoreSession::removePart(size_t index)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size()) {
        return false;
    }
    auto* excerpt = m_masterScore->excerpts()[index];
    if (m_score == excerpt->excerptScore() && !switchPart(std::nullopt)) {
        return false;
    }
    m_closedPartTabs.erase(excerpt);
    edit("Remove part", [&] { m_masterScore->deleteExcerpt(excerpt); });
    return true;
}

bool ScoreSession::canChangeParts() const
{
    return m_masterScore && !m_masterScore->readOnly();
}
}
