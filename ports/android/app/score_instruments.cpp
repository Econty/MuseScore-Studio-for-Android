// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>

#include "engraving/compat/scoreaccess.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/key.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/sig.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/timesig.h"
#include "engraving/editing/editpart.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/infrastructure/localfileinfoprovider.h"

namespace muse::android {
namespace {
using namespace mu::engraving;

std::vector<const InstrumentTemplate*> resolveInstruments(std::span<const size_t> indices)
{
    const auto& catalog = instrumentCatalog();
    std::vector<const InstrumentTemplate*> instruments;
    for (size_t index : indices) {
        if (index >= catalog.size()) {
            return {};
        }
        const auto* instrument = searchTemplateIndexForId(String::fromStdString(catalog[index].identifier)).instrTemplate;
        if (!instrument || instrument->staffCount == 0) {
            return {};
        }
        instruments.push_back(instrument);
    }
    return instruments;
}

void appendParts(Score& score, const std::vector<const InstrumentTemplate*>& instruments)
{
    const auto keys = score.keyList();
    const auto firstStaff = score.nstaves();
    for (const auto* instrument : instruments) {
        auto* part = new Part(&score);
        part->initFromInstrTemplate(instrument);
        score.undoInsertPart(part, score.parts().size());
        for (size_t index = 0; index < instrument->staffCount; ++index) {
            Staff* staff = Factory::createStaff(part);
            staff->init(instrument, nullptr, static_cast<int>(index));
            score.undoInsertStaff(staff, index);
        }
    }
    score.adjustKeySigs(firstStaff, score.nstaves(), keys);
    score.setBracketsAndBarlines();
    score.setUpTempoMapLater();
}
}

const std::vector<CatalogEntry>& instrumentCatalog()
{
    static const auto catalog = [] {
        std::vector<CatalogEntry> entries;
        for (const auto* group : instrumentGroups) {
            for (const auto* instrument : group->instrumentTemplates) {
                if (!instrument->id.empty() && instrument->staffCount > 0) {
                    entries.push_back({ group->name, instrument->trackName, instrument->id.toStdString() });
                }
            }
        }
        return entries;
    }();
    return catalog;
}

Ret ScoreSession::newScoreFromInstruments(std::span<const size_t> indices, const NewScoreSettings& settings,
                                          const ScoreMetadata& metadata)
{
    const auto instruments = resolveInstruments(indices);
    if (instruments.empty() || settings.measures < 1 || settings.measures > 256
        || settings.numerator < 1 || settings.numerator > 32 || settings.denominator < 1 || settings.denominator > 32
        || (settings.denominator & (settings.denominator - 1)) != 0 || settings.pickupBeats < 0
        || settings.pickupBeats >= settings.numerator || settings.keyFifths < -7 || settings.keyFifths > 7
        || (settings.bpm != 0 && (settings.bpm < 20 || settings.bpm > 300))) {
        return make_ret(Ret::Code::UnknownError, "Choose instruments and valid score settings");
    }

    std::unique_ptr<MasterScore> score(compat::ScoreAccess::createMasterScoreWithDefaultStyle(nullptr));
    score->setFileInfoProvider(std::make_shared<LocalFileInfoProvider>("/scores/Untitled score.mscz"));
    score->setMetaTag(u"workTitle", u"Untitled score");
    appendParts(*score, instruments);

    const Fraction meter(settings.numerator, settings.denominator);
    score->sigmap()->add(0, meter);
    score->appendMeasures(settings.measures + (settings.pickupBeats > 0));
    Measure* first = score->firstMeasure();
    auto* signature = Factory::createTimeSig(score->dummy()->segment());
    signature->setSig(meter, TimeSigType::NORMAL);
    score->cmdAddTimeSig(first, 0, signature, false);
    first = score->firstMeasure();
    if (settings.pickupBeats > 0) {
        first->adjustToLen(Fraction(settings.pickupBeats, settings.denominator));
        first = score->firstMeasure();
        first->setIrregular(true);
    }
    for (Staff* staff : score->staves()) {
        if (!staff->part()->instrument()->useDrumset()) {
            KeySigEvent key;
            key.setConcertKey(static_cast<Key>(settings.keyFifths));
            score->undoChangeKeySig(staff, first->tick(), key);
        }
    }
    if (settings.bpm > 0) {
        Segment* segment = first->first(SegmentType::ChordRest);
        if (segment) {
            auto* tempo = Factory::createTempoText(segment);
            tempo->setTrack(0);
            tempo->setXmlText(String(u"<sym>metNoteQuarterUp</sym> = %1").arg(settings.bpm));
            tempo->setTempo(settings.bpm / 60.);
            tempo->setFollowText(true);
            segment->add(tempo);
        }
    }
    score->setUpTempoMap();
    replaceScore(std::move(score));
    markSaved();
    applyNewScoreMetadata(metadata);
    return make_ok();
}

std::vector<ScoreInstrument> ScoreSession::scoreInstruments() const
{
    std::vector<ScoreInstrument> result;
    if (m_score) {
        for (const auto* part : m_score->parts()) {
            result.push_back({ part->partName(), part->show(), part->nstaves(), part->id().toUint64() });
        }
    }
    return result;
}

bool ScoreSession::canEditInstruments() const
{
    return m_score && m_score == m_masterScore.get() && !m_score->readOnly();
}

bool ScoreSession::addInstruments(std::span<const size_t> indices)
{
    const auto instruments = resolveInstruments(indices);
    if (!canEditInstruments() || instruments.empty()) {
        return false;
    }
    endNoteInput();
    edit("Add instruments", [&] {
        EditSystemLocks::removeSystemLocksContainingMMRests(m_score);
        appendParts(*m_score, instruments);
        m_score->setLayoutAll();
    });
    return true;
}

bool ScoreSession::editInstrument(size_t index, InstrumentEdit action)
{
    if (!canEditInstruments() || index >= m_score->parts().size()) {
        return false;
    }

    const auto& parts = m_score->parts();
    Part* part = parts[index];
    switch (action) {
    case InstrumentEdit::ShowHide:
        edit(part->show() ? "Hide instrument" : "Show instrument", [&] {
            EditPart::setPartVisible(m_score, part, !part->show());
            if (part->show()) {
                EditSystemLocks::removeSystemLocksContainingMMRests(m_score);
            }
        });
        return true;
    case InstrumentEdit::MoveUp:
    case InstrumentEdit::MoveDown: {
        const bool down = action == InstrumentEdit::MoveDown;
        if ((down && index + 1 == parts.size()) || (!down && index == 0)) {
            return false;
        }
        Part* destination = parts[down ? index + 1 : index - 1];
        endNoteInput();
        edit("Move instrument", [&] {
            EditPart::moveParts(m_score, { part }, destination, down);
            m_score->setLayoutAll();
        });
        return true;
    }
    case InstrumentEdit::Remove:
        if (parts.size() <= 1) {
            return false;
        }
        endNoteInput();
        edit("Remove instrument", [&] {
            m_score->deselectAll();
            const auto id = part->id();
            const auto excerpts = m_masterScore->excerpts();
            EditPart::removeParts(m_score, { part });
            for (auto* excerpt : excerpts) {
                auto* excerptScore = excerpt->excerptScore();
                if (!excerptScore) {
                    continue;
                }
                const auto& excerptParts = excerptScore->parts();
                const auto matchingPart = std::find_if(excerptParts.begin(), excerptParts.end(), [&](const Part* candidate) {
                    return candidate->id() == id;
                });
                if (excerpt->initialPartId() == id || (matchingPart != excerptParts.end() && excerptParts.size() == 1)) {
                    m_masterScore->deleteExcerpt(excerpt);
                } else if (matchingPart != excerptParts.end()) {
                    EditPart::removeParts(excerptScore, { *matchingPart });
                    excerptScore->setLayoutAll();
                }
            }
            m_score->setLayoutAll();
        });
        return true;
    }
    return false;
}
}
