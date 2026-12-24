// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <unordered_set>

#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/editing/addremoveelement.h"
#include "engraving/editing/editexcerpt.h"
#include "engraving/editing/editpart.h"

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
    if (!next || (index && !next->nstaves())) {
        return false;
    }
    if (index) {
        m_closedPartTabs.erase(m_masterScore->excerpts()[*index]);
    }
    if (next != m_score) {
        finishScoreText(false);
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

std::vector<ScoreInstrument> ScoreSession::masterInstruments() const
{
    std::vector<ScoreInstrument> result;
    if (m_masterScore) {
        for (const auto* part : m_masterScore->parts()) {
            result.push_back({ part->partName(), part->show(), part->nstaves(), part->id().toUint64(), part->soloist(), part->instrumentId() });
        }
    }
    return result;
}

std::vector<uint64_t> ScoreSession::partInstrumentIds(size_t index) const
{
    std::vector<uint64_t> ids;
    if (m_masterScore && index < m_masterScore->excerpts().size()) {
        for (const auto* part : m_masterScore->excerpts()[index]->excerptScore()->parts()) {
            ids.push_back(part->id().toUint64());
        }
    }
    return ids;
}

bool ScoreSession::createCustomPart(const String& name, std::span<const uint64_t> instruments)
{
    if (!canChangeParts() || name.trimmed().empty()) {
        return false;
    }
    std::vector<Part*> parts;
    for (const auto* part : m_masterScore->parts()) {
        if (std::find(instruments.begin(), instruments.end(), part->id().toUint64()) != instruments.end()) {
            parts.push_back(m_masterScore->partById(part->id()));
        }
    }
    if (parts.size() != instruments.size()) {
        return false;
    }
    return edit("Create custom part", [&] {
        auto* excerpt = new Excerpt(m_masterScore.get());
        excerpt->setName(name.trimmed());
        excerpt->setParts(parts);
        m_masterScore->initAndAddExcerpt(excerpt, false);
    });
}

bool ScoreSession::renamePart(size_t index, const String& name)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size() || name.trimmed().empty()) {
        return false;
    }
    auto* excerpt = m_masterScore->excerpts()[index];
    if (excerpt->name() == name.trimmed()) {
        return true;
    }
    return edit("Rename part", [&] { m_score->undo(new ChangeExcerptTitle(excerpt, name.trimmed())); });
}

bool ScoreSession::copyPart(size_t index, const String& name)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size() || name.trimmed().empty()) {
        return false;
    }
    const auto* original = m_masterScore->excerpts()[index];
    const auto ids = partInstrumentIds(index);
    const auto staves = partStaves(index);
    return edit("Copy part", [&] {
        auto* copy = new Excerpt(m_masterScore.get());
        copy->setName(name.trimmed());
        for (auto id : ids) {
            if (auto* part = m_masterScore->partById(ID(id))) {
                copy->parts().push_back(part);
            }
        }
        m_masterScore->initAndAddExcerpt(copy, false);
        auto* result = copy->excerptScore();
        result->setStyle(original->excerptScore()->style(), false);
        for (const auto& settings : staves) {
            for (size_t voice = 0; voice < settings.voices.size(); ++voice) {
                if (!settings.voices[voice]) {
                    if (auto* staff = result->staffById(ID(settings.id))) {
                        EditPart::setVoiceVisible(result, staff, static_cast<int>(voice), false);
                    }
                }
            }
            if (auto* staff = result->staffById(ID(settings.id))) {
                EditPart::setStaffVisible(result, staff, settings.visible);
            }
        }
        result->setLayoutAll();
    });
}

bool ScoreSession::resetPart(size_t index)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size()) {
        return false;
    }
    auto* original = m_masterScore->excerpts()[index];
    const bool active = activePart() == index;
    const bool open = isPartTabOpen(index);
    const auto ids = partInstrumentIds(index);
    if (active && !switchPart(std::nullopt)) {
        return false;
    }
    auto* replacement = new Excerpt(m_masterScore.get());
    replacement->setName(original->name());
    replacement->setInitialPartId(original->initialPartId());
    for (auto id : ids) {
        if (auto* part = m_masterScore->partById(ID(id))) {
            replacement->parts().push_back(part);
        }
    }
    const bool replaced = edit("Reset part layout", [&] {
        m_masterScore->deleteExcerpt(original);
        m_masterScore->initAndAddExcerpt(replacement, false);
    });
    m_closedPartTabs.erase(original);
    if (replaced) {
        const auto next = m_masterScore->excerpts().size() - 1;
        if (active) {
            switchPart(next);
        } else if (!open) {
            m_closedPartTabs.insert(replacement);
        }
    }
    return replaced;
}

bool ScoreSession::changePartInstrument(size_t index, uint64_t instrument, bool included)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size()) {
        return false;
    }
    auto* excerpt = m_masterScore->excerpts()[index];
    auto* score = excerpt->excerptScore();
    auto* source = m_masterScore->partById(ID(instrument));
    auto* current = score->partById(ID(instrument));
    if (!source || included == (current != nullptr)) {
        return false;
    }
    if (!included) {
        if (score == m_score && score->parts().size() == 1) {
            switchPart(std::nullopt);
        }
        return edit("Remove instrument from part", [&] {
            score->deselectAll();
            EditPart::removeParts(score, { current });
            score->setLayoutAll();
        });
    }
    if (!score->firstMeasure()) {
        return false;
    }
    return edit("Add instrument to part", [&] {
        auto* part = new Part(score);
        part->setId(source->id());
        part->setPartName(source->partName());
        part->setPreferSharpFlat(source->preferSharpFlat());
        for (const auto& [tick, instrument] : source->instruments()) {
            part->setInstrument(new Instrument(*instrument), tick);
        }
        score->undo(new AddPartToExcerpt(excerpt, part, score->parts().size()));
        const auto first = score->firstMeasure()->tick();
        const auto last = score->lastMeasure()->endTick();
        for (auto* from : source->staves()) {
            auto* staff = Factory::createStaff(part);
            staff->setScore(score);
            staff->setId(from->id());
            staff->init(from);
            score->undoInsertStaff(staff, part->nstaves(), false);
            score->undo(new Link(staff, from));
            Excerpt::cloneStaff2(from, staff, first, last);
        }
        score->remapBracketsAndBarlines();
        m_masterScore->rebuildMidiMapping();
        score->setLayoutAll();
    });
}

std::vector<StaffSummary> ScoreSession::partStaves(size_t index) const
{
    std::vector<StaffSummary> result;
    if (m_masterScore && index < m_masterScore->excerpts().size()) {
        for (const auto* staff : m_masterScore->excerpts()[index]->excerptScore()->staves()) {
            const auto* type = staff->staffType(Fraction(0, 1));
            StaffSummary summary { staff->part()->partName(), staff->visible(), staff->barLineSpan(), staff->id().toUint64(),
                                   static_cast<int>(type->type()), static_cast<int>(staff->bracketType(0)), {} };
            for (size_t voice = 0; voice < summary.voices.size(); ++voice) {
                summary.voices[voice] = staff->isVoiceVisible(voice);
            }
            result.push_back(std::move(summary));
        }
    }
    return result;
}

bool ScoreSession::setPartStaffVisible(size_t index, uint64_t staffId, std::optional<size_t> voice)
{
    if (!canChangeParts() || index >= m_masterScore->excerpts().size() || (voice && *voice >= VOICES)) {
        return false;
    }
    auto* score = m_masterScore->excerpts()[index]->excerptScore();
    auto* staff = score->staffById(ID(staffId));
    if (!staff || (!voice && staff->visible() && std::none_of(score->staves().begin(), score->staves().end(), [&](const auto* other) {
        return other != staff && other->visible();
    }))) {
        return false;
    }
    return edit(voice ? "Toggle part voice" : "Toggle part staff", [&] {
        if (voice) {
            EditPart::setVoiceVisible(score, staff, static_cast<int>(*voice), !staff->isVoiceVisible(*voice));
        } else {
            EditPart::setStaffVisible(score, staff, !staff->visible());
        }
    });
}

bool ScoreSession::openPartTab(size_t index)
{
    if (!m_masterScore || index >= m_masterScore->excerpts().size()) {
        return false;
    }
    auto* excerpt = m_masterScore->excerpts()[index];
    if (!excerpt->excerptScore()->nstaves()) {
        return false;
    }
    m_closedPartTabs.erase(excerpt);
    return true;
}

void ScoreSession::openAllParts()
{
    if (m_masterScore) {
        for (size_t index = 0; index < m_masterScore->excerpts().size(); ++index) {
            openPartTab(index);
        }
    }
}
}
