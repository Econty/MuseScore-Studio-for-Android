// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>

#include "engraving/compat/scoreaccess.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/instrchange.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/interval.h"
#include "engraving/dom/key.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/scoreorder.h"
#include "engraving/dom/sig.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/addremoveelement.h"
#include "engraving/editing/editbrackets.h"
#include "engraving/editing/editexcerpt.h"
#include "engraving/editing/editpart.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/editing/transpose.h"
#include "engraving/infrastructure/localfileinfoprovider.h"

namespace muse::android {
namespace {
using namespace mu::engraving;

// Instrument names in older scores contain MuseScore's inline formatting.
// Strip tags before decoding so literal escaped angle brackets survive.
String instrumentCaption(const String& markup)
{
    const auto source = markup.toStdU16String();
    std::u16string result;
    for (size_t i = 0; i < source.size(); ++i) {
        if (source[i] == u'<') {
            const auto end = source.find(u'>', i + 1);
            if (end != std::u16string::npos) {
                auto tag = source.substr(i + 1, end - i - 1);
                tag.erase(std::remove_if(tag.begin(), tag.end(), [](char16_t c) { return c == u' ' || c == u'\t' || c == u'/'; }), tag.end());
                for (auto& c : tag) if (c >= u'A' && c <= u'Z') c += u'a' - u'A';
                if (tag == u"br") result.push_back(u'\n');
                i = end;
                continue;
            }
        }
        result.push_back(source[i]);
    }
    String text(result.c_str());
    text.replace(u"&lt;", u"<").replace(u"&gt;", u">").replace(u"&quot;", u"\"");
    text.replace(u"&apos;", u"'").replace(u"&amp;", u"&");
    return text;
}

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

void appendParts(Score& score, const std::vector<const InstrumentTemplate*>& instruments, std::span<const size_t> soloists)
{
    const auto keys = score.keyList();
    const auto firstStaff = score.nstaves();
    for (size_t index = 0; index < instruments.size(); ++index) {
        const auto* instrument = instruments[index];
        auto* part = new Part(&score);
        part->initFromInstrTemplate(instrument);
        part->setSoloist(std::find(soloists.begin(), soloists.end(), index) != soloists.end());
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
                    std::vector<String> filters;
                    for (const auto* genre : instrument->genres) {
                        filters.push_back(genre->name);
                    }
                    // Some generic templates (e.g. recorder) have only an id in instruments.xml.
                    auto name = instrument->trackName;
                    if (name.empty()) {
                        name = instrument->id;
                        name.replace(u"-", u" ");
                        for (size_t i = 0; i < name.size(); ++i) {
                            if ((!i || name[i - 1] == u' ') && name[i] >= u'a' && name[i] <= u'z') {
                                name[i] -= 32;
                            }
                        }
                    }
                    entries.push_back({ group->name, name, instrument->id.toStdString(), std::move(filters) });
                }
            }
        }
        return entries;
    }();
    return catalog;
}

Ret ScoreSession::newScoreFromInstruments(std::span<const size_t> indices, const NewScoreSettings& settings,
                                          const ScoreMetadata& metadata, std::span<const size_t> soloists, std::optional<size_t> order)
{
    const auto instruments = resolveInstruments(indices);
    if (instruments.empty() || !validNewScoreSettings(settings) || (order && *order>instrumentOrders.size())) {
        return make_ret(Ret::Code::UnknownError, "Choose instruments and valid score settings");
    }

    std::unique_ptr<MasterScore> score(compat::ScoreAccess::createMasterScoreWithDefaultStyle(nullptr));
    score->setFileInfoProvider(std::make_shared<LocalFileInfoProvider>("/scores/Untitled score.mscz"));
    score->setMetaTag(u"workTitle", u"Untitled score");
    appendParts(*score, instruments, soloists);

    // Initialize bars before applying the common settings used by both wizard paths.
    const Fraction meter(settings.numerator, settings.denominator);
    score->sigmap()->add(0, meter);
    score->appendMeasures(settings.measures + (settings.pickupBeats > 0));
    replaceScore(std::move(score));
    m_untitledTitleFallback = true;
    applyNewScoreSettings(settings);
    if(order)edit("Set score order",[&]{
        ScoreOrder preset;
        if(*order)preset=instrumentOrders[*order-1];
        else {preset.id=u"custom";preset.name=TranslatableString("engraving/scoreorder","Custom");}
        EditPart::setScoreOrder(m_score,preset);
    });
    markSaved();
    applyNewScoreMetadata(metadata);
    return make_ok();
}

bool ScoreSession::validNewScoreSettings(const NewScoreSettings& settings)
{
    return settings.measures >= 1 && settings.measures <= 256
           && settings.numerator >= 1 && settings.numerator <= 63 && settings.denominator >= 1 && settings.denominator <= 128
           && !(settings.denominator & (settings.denominator - 1))
           && settings.meterType >= 0 && settings.meterType <= 2
           && (settings.meterType == 0 || (settings.meterType == 1 && settings.numerator == 4 && settings.denominator == 4) || (settings.meterType == 2 && settings.numerator == 2 && settings.denominator == 2))
           && settings.pickupBeats >= 0 && settings.pickupDenominator >= 0 && settings.pickupDenominator <= 128
           && (!settings.pickupDenominator || !(settings.pickupDenominator & (settings.pickupDenominator-1)))
           && settings.pickupBeats * settings.denominator < settings.numerator * (settings.pickupDenominator ? settings.pickupDenominator : settings.denominator)
           && settings.keyFifths >= -7 && settings.keyFifths <= 7
           && (settings.bpm == 0 || (settings.bpm >= 20 && settings.bpm <= 400))
           && (settings.tempoBeatUnit == 1 || settings.tempoBeatUnit == 2 || settings.tempoBeatUnit == 4 || settings.tempoBeatUnit == 8 || settings.tempoBeatUnit == 16);
}

void ScoreSession::applyNewScoreSettings(const NewScoreSettings& settings)
{
    if (!m_score || !m_score->firstMeasure()) {
        return;
    }
    const auto requested = static_cast<size_t>(settings.measures + (settings.pickupBeats > 0));
    edit("Set up new score", [&] {
        const Fraction meter(settings.numerator, settings.denominator);
        auto* first = m_score->firstMeasure();
        auto* signature = Factory::createTimeSig(m_score->dummy()->segment());
        signature->setSig(meter, TimeSigType(settings.meterType));
        m_score->cmdAddTimeSig(first, 0, signature, false);
        const size_t existing = measureCount();
        if (requested < existing) {
            auto* after = m_score->firstMeasure();
            for (size_t i = 0; i < requested; ++i) {
                after = after->nextMeasure();
            }
            m_score->deleteMeasures(after, m_score->lastMeasure());
        } else if (requested > existing) {
            m_score->appendMeasures(static_cast<int>(requested - existing));
        }
        first = m_score->firstMeasure();
        const Fraction firstDuration = settings.pickupBeats > 0 ? Fraction(settings.pickupBeats, settings.pickupDenominator ? settings.pickupDenominator : settings.denominator) : meter;
        if (first->ticks() != firstDuration) {
            first->adjustToLen(firstDuration);
        }
        first->undoChangeProperty(Pid::IRREGULAR, settings.pickupBeats > 0);
        for (auto* staff : m_score->staves()) {
            if (!staff->part()->instrument()->useDrumset()) {
                KeySigEvent key;
                if(settings.atonal){key.setCustom(true);key.setMode(KeyMode::NONE);}
                else key.setConcertKey(static_cast<Key>(settings.keyFifths));
                m_score->undoChangeKeySig(staff, first->tick(), key);
            }
        }
        if (auto* segment = first->first(SegmentType::ChordRest)) {
            const auto annotations = segment->annotations();
            for (auto* annotation : annotations) {
                if (annotation->isTempoText()) {
                    m_score->undoRemoveElement(annotation);
                }
            }
            if (settings.bpm > 0) {
                const char16_t* symbol = settings.tempoBeatUnit == 1 ? u"metNoteWhole" : settings.tempoBeatUnit == 2 ? u"metNoteHalfUp" : settings.tempoBeatUnit == 8 ? u"metNote8thUp"
                                         : settings.tempoBeatUnit == 16 ? u"metNote16thUp" : u"metNoteQuarterUp";
                auto* tempo = Factory::createTempoText(segment);
                tempo->setParent(segment);
                tempo->setTrack(0);
                tempo->setXmlText(String(u"<sym>") + symbol + u"</sym>"
                                  + (settings.dottedTempo ? u"<sym>metAugmentationDot</sym>" : u"")
                                  + String(u" = %1").arg(settings.bpm));
                tempo->setTempo(settings.bpm / 60. * (4. / settings.tempoBeatUnit) * (settings.dottedTempo ? 1.5 : 1.));
                tempo->setFollowText(true);
                m_score->undoAddElement(tempo);
            }
        }
        m_score->setUpTempoMapLater();
    });
}

std::vector<ScoreInstrument> ScoreSession::scoreInstruments() const
{
    std::vector<ScoreInstrument> result;
    if (m_score) {
        for (const auto* part : m_score->parts()) {
            result.push_back({ part->partName(), part->show(), part->nstaves(), part->id().toUint64(), part->soloist(), part->instrumentId() });
        }
    }
    return result;
}

bool ScoreSession::canEditInstruments() const
{
    return m_score && m_score == m_masterScore.get() && !m_score->readOnly();
}

bool ScoreSession::addInstruments(std::span<const size_t> indices, std::span<const size_t> soloists)
{
    const auto instruments = resolveInstruments(indices);
    if (!canEditInstruments() || instruments.empty()) {
        return false;
    }
    endNoteInput();
    edit("Add instruments", [&] {
        EditSystemLocks::removeSystemLocksContainingMMRests(m_score);
        appendParts(*m_score, instruments, soloists);
        m_score->setLayoutAll();
    });
    return true;
}

void ScoreSession::removeInstrumentPart(size_t index)
{
    auto* part = m_score->parts()[index];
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
}

std::pair<int, bool> ScoreSession::emptyStaffOptions(size_t index) const
{
    if (!m_score || index >= m_score->parts().size()) {
        return {};
    }
    const auto* part = m_score->parts()[index];
    return { int(part->hideWhenEmpty()), !part->hideStavesWhenIndividuallyEmpty() };
}

bool ScoreSession::setEmptyStaffOptions(size_t index, int mode, bool together)
{
    if (!canChangeLayout() || index >= m_score->parts().size() || mode < 0 || mode > 2) {
        return false;
    }
    auto* part = m_score->parts()[index];
    return edit("Hide empty staves", [&] {
        part->undoChangeProperty(Pid::HIDE_WHEN_EMPTY, PropertyValue(static_cast<AutoOnOff>(mode)));
        part->undoChangeProperty(Pid::HIDE_STAVES_WHEN_INDIVIDUALLY_EMPTY, PropertyValue(!together));
        m_score->setLayoutAll();
    });
}

size_t ScoreSession::instrumentOrderIndex() const
{
    if (m_score) {
        const auto order = m_score->scoreOrder();
        for (size_t i = 0; i < instrumentOrders.size(); ++i) {
            if (instrumentOrders[i].id == order.id && !order.customized) {
                return i + 1;
            }
        }
    }
    return 0;
}

bool ScoreSession::applyInstrumentRows(std::span<const InstrumentRow> rows, std::optional<size_t> orderIndex)
{
    if (!canEditInstruments() || rows.empty() || (orderIndex && *orderIndex > instrumentOrders.size())) {
        return false;
    }
    const auto original = m_score->parts();
    std::vector<Part*> order;
    std::vector<size_t> additions, soloists;
    for (const auto& row : rows) {
        if (row.catalogIndex) {
            if (row.soloist) {
                soloists.push_back(additions.size());
            }
            additions.push_back(*row.catalogIndex);
            order.push_back(nullptr);
            continue;
        }
        const auto part = std::find_if(original.begin(), original.end(), [&](const Part* p) {
            return p->id().toUint64() == row.partId;
        });
        if (part == original.end() || std::find(order.begin(), order.end(), *part) != order.end()) {
            return false;
        }
        order.push_back(*part);
    }
    const auto templates = resolveInstruments(additions);
    if (templates.size() != additions.size()) {
        return false;
    }
    bool changed = order.size() != original.size() || (orderIndex && *orderIndex != instrumentOrderIndex());
    for (size_t i = 0; !changed && i < order.size(); ++i) {
        changed = order[i] != original[i] || order[i]->soloist() != rows[i].soloist;
    }
    if (!changed) {
        return true;
    }
    endNoteInput();
    return edit("Instruments", [&] {
        m_score->deselectAll();
        EditSystemLocks::removeSystemLocksContainingMMRests(m_score);
        if (!templates.empty()) {
            appendParts(*m_score, templates, soloists);
            size_t next = original.size();
            for (auto& part : order) {
                if (!part) {
                    part = m_score->parts()[next++];
                }
            }
        }
        for (size_t i = original.size(); i-- > 0;) {
            if (std::find(order.begin(), order.end(), original[i]) == order.end()) {
                removeInstrumentPart(i);
            }
        }
        for (size_t i = 0; i < order.size(); ++i) {
            if (m_score->parts()[i] != order[i]) {
                EditPart::moveParts(m_score, { order[i] }, m_score->parts()[i], false);
            }
            if (order[i]->soloist() != rows[i].soloist) {
                m_score->undo(new SetSoloist(order[i], rows[i].soloist));
            }
        }
        if (orderIndex) {
            ScoreOrder preset;
            if (*orderIndex) {
                preset = instrumentOrders[*orderIndex - 1];
            } else {
                preset.id = u"custom";
                preset.name = TranslatableString("engraving/scoreorder", "Custom");
            }
            EditPart::setScoreOrder(m_score, preset);
        } else {
            m_score->setBracketsAndBarlines();
        }
        m_score->setLayoutAll();
    });
}

bool ScoreSession::editInstrument(size_t index, InstrumentEdit action)
{
    if (!canEditInstruments() || index >= m_score->parts().size()) {
        return false;
    }

    const auto& parts = m_score->parts();
    Part* part = parts[index];
    switch (action) {
    case InstrumentEdit::Soloist:
        return edit("Set soloist", [&] {
            m_score->undo(new SetSoloist(part, !part->soloist()));
            m_score->setBracketsAndBarlines();
        });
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
            removeInstrumentPart(index);
            m_score->setLayoutAll();
        });
        return true;
    }
    return false;
}

bool ScoreSession::canInsertInstrumentChange() const
{
    const auto* chord = canEditInstruments() ? m_score->selection().firstChordRest() : nullptr;
    return chord && !chord->isGrace() && !chord->measure()->isMMRest() && !chord->tick().isZero()
           && !chord->staff()->isTabStaff(chord->tick());
}

bool ScoreSession::replaceInstrument(size_t partIndex, size_t catalog, bool atSelection)
{
    const auto instruments = resolveInstruments(std::span<const size_t>(&catalog, 1));
    if (!canEditInstruments() || instruments.empty() || (atSelection ? !canInsertInstrumentChange() : partIndex >= m_score->parts().size())) {
        return false;
    }
    const auto* entry = instruments.front();
    const Instrument replacement = Instrument::fromTemplate(entry);
    if (atSelection) {
        auto* chord = m_score->selection().firstChordRest();
        auto* segment = chord->segment();
        auto* part = chord->part();
        const auto tick = chord->tick();
        return edit("Change instrument here", [&] {
            if (!EditPart::replaceInstrumentAtTick(m_score, part, tick, replacement)) {
                auto* change = Factory::createInstrumentChange(segment);
                change->setParent(segment);
                change->setTrack(chord->track() - chord->voice());
                m_score->undoAddElement(change);
                change->setInit(true);
                change->setupInstrument(&replacement);
            }
            m_score->setPlaylistDirty();
        });
    }
    auto* part = m_score->parts()[partIndex];
    const auto previous = part->instrument()->transpose();
    return edit("Replace instrument", [&] {
        for (auto* score : m_score->scoreList()) {
            if (auto* linked = score->partById(part->id())) {
                const auto* preset = entry->staffTypePreset ? entry->staffTypePreset : StaffType::getDefaultPreset(StaffGroup::STANDARD);
                EditPart::replacePartInstrument(score, linked, replacement, preset);
                score->setLayoutAll();
            }
        }
        Transpose::transpositionChanged(m_score, part, Part::MAIN_INSTRUMENT_TICK, previous);
        StringList existingNames;
        for (const auto* excerpt : m_masterScore->excerpts()) {
            if (excerpt->initialPartId() != part->id()) {
                existingNames.push_back(excerpt->name().toLower());
            }
        }
        for (auto* excerpt : m_masterScore->excerpts()) {
            if (excerpt->initialPartId() == part->id()) {
                const auto name = formatUniqueExcerptName(part->partName(), existingNames);
                excerpt->excerptScore()->undo(new ChangeExcerptTitle(excerpt, name));
                existingNames.push_back(name.toLower());
            }
        }
        m_masterScore->rebuildMidiMapping();
        m_score->setPlaylistDirty();
    });
}

String ScoreSession::instrumentName(size_t index, bool shortName) const
{
    if (!m_score || index >= m_score->parts().size()) {
        return {};
    }
    const auto* part = m_score->parts()[index];
    return instrumentCaption(shortName ? part->shortName() : part->longName());
}

bool ScoreSession::setInstrumentName(size_t index, bool shortName, const String& name)
{
    if (!canChangeLayout() || index >= m_score->parts().size()) {
        return false;
    }
    const auto id = m_score->parts()[index]->id();
    if (instrumentName(index, shortName) == name) {
        return true;
    }
    return edit(shortName ? "Edit short instrument name" : "Edit long instrument name", [&] {
        const auto scores = canEditInstruments() ? m_score->scoreList() : std::list<Score*>{m_score};
        for (auto* score : scores) {
            if (auto* part = score->partById(id)) {
                if (shortName) {
                    EditPart::setInstrumentAbbreviature(score, part, Fraction(-1, 1), name.toXmlEscaped());
                } else {
                    EditPart::setInstrumentName(score, part, Fraction(-1, 1), name.toXmlEscaped());
                }
            }
        }
    });
}

namespace {
InstrumentPartSettings readInstrumentDetails(const Instrument* instrument,int preference)
{
    InstrumentPartSettings settings;
    settings.instrument=instrumentCaption(instrument->trackName());
    settings.minAmateur=instrument->minPitchA();settings.maxAmateur=instrument->maxPitchA();
    settings.minProfessional=instrument->minPitchP();settings.maxProfessional=instrument->maxPitchP();
    const auto transpose=instrument->transpose();
    settings.up=transpose.chromatic>=0 && transpose.diatonic>=0;
    int chromatic=std::abs(int(transpose.chromatic)),diatonic=std::abs(int(transpose.diatonic));
    settings.octaves=chromatic/12;chromatic%=12;diatonic%=7;
    if(diatonic==0 && chromatic==11) diatonic=7;
    else if(chromatic==0 && diatonic==6) {chromatic=12;--settings.octaves;}
    auto it=std::find(Interval::allIntervals.begin(),Interval::allIntervals.end(),Interval(diatonic,chromatic));
    settings.interval=it==Interval::allIntervals.end()?0:int(it-Interval::allIntervals.begin());
    settings.preferSharpFlat=preference;
    settings.strings=int(instrument->stringData()->strings());
    for(const auto& string:instrument->stringData()->stringList())settings.stringPitches.push_back(string.pitch);
    return settings;
}

}

std::optional<InstrumentPartSettings> ScoreSession::instrumentPartSettings(size_t index) const
{
    if (!m_score || index>=m_score->parts().size()) return {};
    const auto* part=m_score->parts()[index];
    const auto* instrument=part->instrument();
    if (!instrument) return {};
    return readInstrumentDetails(instrument,int(part->preferSharpFlat()));
}

std::optional<InstrumentReplacementDraft> ScoreSession::instrumentReplacementDraft(size_t catalog,const StaffSettings& original) const
{
    if(!canEditInstruments())return {};
    const auto instruments=resolveInstruments(std::span<const size_t>(&catalog,1));
    if(instruments.empty())return {};
    const auto* entry=instruments.front();
    const auto instrument=Instrument::fromTemplate(entry);
    const auto* type=entry->staffTypePreset?entry->staffTypePreset:StaffType::getDefaultPreset(StaffGroup::STANDARD);
    if(!type)return {};
    InstrumentReplacementDraft draft;
    draft.instrument=readInstrumentDetails(&instrument,int(PreferSharpFlat::AUTO));
    draft.longName=instrument.nameAsPlainText();draft.shortName=instrument.abbreviatureAsPlainText();
    auto& settings=draft.staff=original;
    settings.scale=type->userMag()*100.;settings.small=type->isSmall();settings.invisible=type->invisible();
    settings.lines=type->lines();settings.lineDistance=type->lineDistance().val();
    settings.showClef=type->genClef();settings.showTime=type->genTimesig();settings.showKey=type->genKeysig();
    settings.showBarlines=type->showBarlines();settings.showLedgerLines=type->showLedgerLines();settings.stemless=type->stemless();
    settings.noteHeadScheme.reset();
    if(type->group()==StaffGroup::STANDARD)settings.noteHeadScheme=int(type->noteHeadScheme());
    const auto* preset=type->xmlName().isEmpty()?nullptr:StaffType::presetFromXmlName(type->xmlName());
    settings.typeName=type->name().isEmpty()&&preset?preset->name():type->name();
    settings.lineColor=String::fromStdString(type->color().toString());
    settings.tablature.reset();
    if(type->isTabStaff()){
        auto& tab=settings.tablature.emplace();
        tab.noteValues=type->genDurations()?TabNoteValues::Symbols:type->stemless()?TabNoteValues::None:TabNoteValues::Stems;
        tab.halfNoteStyle=int(type->minimStyle());tab.repeatSymbols=int(type->symRepeat());
        tab.useNumbers=type->useNumbers();tab.onLines=type->onLines();tab.linesThrough=type->linesThrough();
        tab.upsideDown=type->upsideDown();tab.showRests=type->showRests();tab.showFingerings=type->showTabFingering();
        tab.showTiedNotes=type->showBackTied();tab.stemsDown=type->stemsDown();tab.stemsThrough=type->stemThrough();
        tab.fretTextStyle=type->fretUseTextStyle();tab.fretPreset=type->fretPresetIdx();tab.fretFontSize=type->fretFontSize();
        tab.fretOffset=type->fretFontUserY();tab.durationFont=type->durationFontName();tab.durationFontSize=type->durationFontSize();tab.durationOffset=type->durationFontUserY();
    }
    return draft;
}

bool ScoreSession::applyInstrumentPartSettings(size_t index,const InstrumentPartSettings& values)
{
    const auto previous=instrumentPartSettings(index);
    if(!canChangeLayout() || !previous || values.octaves<0 || values.octaves>7 || values.interval<0
       || size_t(values.interval)>=Interval::allIntervals.size() || values.preferSharpFlat<0 || values.preferSharpFlat>3
       || values.minAmateur<0 || values.maxAmateur>127 || values.minAmateur>values.maxAmateur
       || values.minProfessional<0 || values.maxProfessional>127 || values.minProfessional>values.maxProfessional) return false;
    if(values.stringPitches.size()!=previous->stringPitches.size() ||
       std::any_of(values.stringPitches.begin(),values.stringPitches.end(),[](int pitch){return pitch<0||pitch>127;}))return false;
    if(values==*previous) return true;
    const auto id=m_score->parts()[index]->id();
    auto interval=Interval::allIntervals[values.interval];
    interval.diatonic+=int8_t(values.octaves*7);
    interval.chromatic+=int8_t(values.octaves*12);
    if(!values.up) interval.flip();
    const auto preference=static_cast<PreferSharpFlat>(values.interval==0||values.interval==25?0:values.preferSharpFlat);
    const auto oldMainTranspose=m_score->parts()[index]->instrument()->transpose();
    bool changed=false;
    const bool edited=edit("Change instrument properties",[&] {
        const auto scores=canEditInstruments()?m_score->scoreList():std::list<Score*>{m_score};
        for(auto* score:scores) {
            auto* part=score->partById(id);
            if(!part) continue;
            Instrument instrument(*part->instrument());
            instrument.setMinPitchA(values.minAmateur);instrument.setMaxPitchA(values.maxAmateur);
            instrument.setMinPitchP(values.minProfessional);instrument.setMaxPitchP(values.maxProfessional);
            instrument.setTranspose(interval);
            if(values.stringPitches!=previous->stringPitches){
                auto strings=instrument.stringData()->stringList();
                if(strings.size()==values.stringPitches.size()){
                    for(size_t i=0;i<strings.size();++i)strings[i].pitch=values.stringPitches[i];
                    instrument.setStringData(StringData(instrument.stringData()->frets(),strings));
                }
            }
            bool instrumentChanged=*part->instrument()!=instrument;
            if(instrumentChanged) EditPart::replacePartInstrument(score,part,instrument,nullptr,part->partName());
            const bool preferenceChanged=part->preferSharpFlat()!=preference;
            if(preferenceChanged) part->undoChangeProperty(Pid::PREFER_SHARP_FLAT,int(preference));
            changed|=instrumentChanged||preferenceChanged;
            score->setLayoutAll();
        }
        // The native transposition operation itself walks linked staves and
        // harmonies. Call it once after updating every linked Instrument, so
        // chord symbols are not transposed a second time in an excerpt.
        if(changed) Transpose::transpositionChanged(m_score,m_score->parts()[index],Part::MAIN_INSTRUMENT_TICK,oldMainTranspose);
        m_masterScore->rebuildMidiMapping();
        m_score->setPlaylistDirty();
    });
    return edited||!changed;
}

std::vector<StaffSummary> ScoreSession::instrumentStaves(size_t index) const
{
    std::vector<StaffSummary> result;
    if (m_score && index < m_score->parts().size()) {
        for (const auto* staff : m_score->parts()[index]->staves()) {
            const auto* type = staff->staffType(Fraction(0, 1));
            StaffSummary summary { type->name(), staff->visible(), staff->barLineSpan(), staff->id().toUint64(),
                                   static_cast<int>(type->type()), static_cast<int>(staff->bracketType(0)), {} };
            for (size_t voice = 0; voice < summary.voices.size(); ++voice) {
                summary.voices[voice] = staff->isVoiceVisible(voice);
            }
            result.push_back(std::move(summary));
        }
    }
    return result;
}

std::vector<std::pair<int, String>> ScoreSession::instrumentStaffTypes(size_t index) const
{
    std::vector<std::pair<int, String>> result;
    if (!m_score || index >= m_score->parts().size()) {
        return result;
    }
    const auto* instrument = m_score->parts()[index]->instrument();
    const auto count = instrument->stringData()->frettedStrings();
    for (int i = 0; i < int(StaffTypes::STAFF_TYPES); ++i) {
        const auto* type = StaffType::preset(static_cast<StaffTypes>(i));
        if (!type) continue;
        const bool allowed = type->group() == StaffGroup::STANDARD
            || (type->group() == StaffGroup::PERCUSSION && instrument->useDrumset())
            || (type->group() == StaffGroup::TAB && type->lines() > 0 && type->lines() <= count);
        if (allowed) result.emplace_back(i, type->name());
    }
    return result;
}

bool ScoreSession::editInstrumentStaff(size_t index, size_t staffIndex, StaffEdit action, int value)
{
    if (action == StaffEdit::AppendLinked) return addLinkedInstrumentStaff(index, staffIndex);
    if (!canChangeLayout() || (action != StaffEdit::SetType && action != StaffEdit::ToggleVisible && !canEditInstruments()) || index >= m_score->parts().size()) {
        return false;
    }
    auto* part = m_score->parts()[index];
    if (staffIndex >= part->nstaves()) {
        return false;
    }
    auto* staff = part->staff(staffIndex);
    const auto id = staff->id();
    switch (action) {
    case StaffEdit::Append: case StaffEdit::AppendLinked: {
        endNoteInput();
        return edit(action == StaffEdit::Append ? "Add staff" : "Add linked staff", [&] {
            const auto oldStaves = m_score->nstaves();
            auto* added = action == StaffEdit::Append ? EditPart::appendStaff(m_score, part)
                          : EditPart::appendLinkedStaff(m_score, staff, part);
            if (!added) {
                return;
            }
            for (auto* score : m_score->scoreList()) {
                if (score == m_score) {
                    continue;
                }
                if (auto* linked = score->partById(part->id())) {
                    auto* copy = Factory::createStaff(linked);
                    copy->setScore(score);
                    copy->setId(added->id());
                    copy->init(added);
                    score->undoInsertStaff(copy, linked->nstaves(), false);
                    score->undo(new Link(copy, added));
                    Excerpt::cloneStaff2(added, copy, Fraction(0, 1), score->endTick());
                    score->remapBracketsAndBarlines();
                    score->setLayoutAll();
                }
            }
            if (m_score->nstaves() != oldStaves) {
                m_score->setLayoutAll();
            }
        });
    }
    case StaffEdit::Remove:
        if (part->nstaves() <= 1) {
            return false;
        }
        endNoteInput();
        m_score->deselectAll();
        return edit("Remove staff", [&] {
            const auto scores = m_score->scoreList();
            for (auto it = scores.rbegin(); it != scores.rend(); ++it) {
                if (auto* linked = (*it)->staffById(id)) {
                    EditPart::removeStaves(*it, { linked });
                    (*it)->setLayoutAll();
                }
            }
        });
    case StaffEdit::ToggleVisible:
        if (staff->visible() && std::none_of(m_score->staves().begin(), m_score->staves().end(), [&](const auto* other) {
            return other != staff && other->visible();
        })) return false;
        return edit("Toggle staff visibility", [&] { EditPart::setStaffVisible(m_score, staff, !staff->visible()); });
    case StaffEdit::ToggleBarline:
        if (staff->idx() + 1 >= m_score->nstaves()) {
            return false;
        }
        return edit("Toggle connected barlines", [&] { staff->undoChangeProperty(Pid::STAFF_BARLINE_SPAN, !staff->barLineSpan()); });
    case StaffEdit::SetType: {
        const auto types = instrumentStaffTypes(index);
        if (std::none_of(types.begin(), types.end(), [&](const auto& type) { return type.first == value; })) {
            return false;
        }
        endNoteInput();
        return edit("Change staff type", [&] {
            EditPart::setStaffType(m_score, staff, static_cast<StaffTypes>(value));
        });
    }
    case StaffEdit::SetBracket: {
        const auto type = static_cast<BracketType>(value);
        if (type < BracketType::NO_BRACKET || type > BracketType::LINE || (type != BracketType::NO_BRACKET && part->nstaves() < 2)) {
            return false;
        }
        return edit("Change staff bracket", [&] {
            auto* first = part->staff(0);
            if (first->bracketType(0) != BracketType::NO_BRACKET) {
                m_score->undo(new RemoveBracket(first, 0, first->bracketType(0), first->bracketSpan(0)));
            }
            if (type != BracketType::NO_BRACKET) {
                m_score->undoAddBracket(first, 0, type, part->nstaves());
            }
        });
    }
    }
    return false;
}

std::optional<StaffPopupSettings> ScoreSession::instrumentStaffPopup(size_t index, size_t staffIndex) const
{
    if (!m_score || index >= m_score->parts().size() || staffIndex >= m_score->parts()[index]->nstaves()) return {};
    const auto* staff = m_score->parts()[index]->staff(staffIndex);
    StaffPopupSettings settings;
    settings.small = staff->staffType(Fraction(0,1))->isSmall();
    settings.cutaway = staff->cutaway();
    settings.hideEmpty = int(staff->hideWhenEmpty());
    settings.showWhenSystemEmpty = staff->showIfEntireSystemEmpty();
    for (size_t i = 0; i < settings.voices.size(); ++i) settings.voices[i] = staff->isVoiceVisible(i);
    return settings;
}

bool ScoreSession::setInstrumentStaffPopup(size_t index, size_t staffIndex, StaffPopupOption option, int value)
{
    if (!canChangeLayout() || !instrumentStaffPopup(index, staffIndex)) return false;
    auto* staff = m_score->parts()[index]->staff(staffIndex);
    if (option == StaffPopupOption::VoiceVisible) {
        if (!m_score->excerpt() || value < 0 || size_t(value) >= VOICES
            || (staff->isVoiceVisible(value) && !staff->canDisableVoice())) return false;
        return edit("Change staff voice visibility", [&] { EditPart::setVoiceVisible(m_score, staff, value, !staff->isVoiceVisible(value)); });
    }
    Pid pid;
    PropertyValue after;
    switch (option) {
    case StaffPopupOption::Small: pid = Pid::SMALL; after = !staff->staffType(Fraction(0,1))->isSmall(); break;
    case StaffPopupOption::Cutaway: pid = Pid::STAFF_CUTAWAY; after = !staff->cutaway(); break;
    case StaffPopupOption::HideEmpty:
        if (value < 0 || value > 2) return false;
        pid = Pid::HIDE_WHEN_EMPTY; after = static_cast<AutoOnOff>(value); break;
    case StaffPopupOption::ShowWhenSystemEmpty: pid = Pid::SHOW_IF_ENTIRE_SYSTEM_EMPTY; after = !staff->showIfEntireSystemEmpty(); break;
    default: return false;
    }
    if (staff->getProperty(pid) == after) return true;
    return edit("Change staff settings", [&] { staff->undoChangeProperty(pid, after); m_score->setLayoutAll(); });
}

bool ScoreSession::addLinkedInstrumentStaff(size_t index, size_t staffIndex)
{
    if (!canChangeLayout() || !instrumentStaffPopup(index, staffIndex)) return false;
    auto* master = m_masterScore.get();
    auto* source = master->staffById(m_score->parts()[index]->staff(staffIndex)->id());
    if (!source) return false;
    auto* part = source->part();
    endNoteInput();
    return edit("Add linked staff", [&] {
        auto* added = EditPart::appendLinkedStaff(master, source, part);
        if (!added) return;
        for (auto* score : master->scoreList()) {
            if (score == master) continue;
            if (auto* linked = score->partById(part->id())) {
                auto* copy = Factory::createStaff(linked);
                copy->setScore(score);
                copy->setId(added->id());
                copy->init(added);
                score->undoInsertStaff(copy, linked->nstaves(), false);
                score->undo(new Link(copy, added));
                Excerpt::cloneStaff2(added, copy, Fraction(0, 1), score->endTick());
                score->remapBracketsAndBarlines();
                score->setLayoutAll();
            }
        }
        master->setLayoutAll();
    });
}

bool ScoreSession::resetInstrumentFormatting(size_t index)
{
    if (!canChangeLayout() || !m_score->excerpt() || index >= m_score->parts().size() || !m_score->firstMeasure()) return false;
    auto* oldPart=m_score->parts()[index];
    auto* source=m_masterScore->partById(oldPart->id());
    if (!source) return false;
    endNoteInput();
    return edit("Reset instrument formatting", [&] {
        m_score->deselectAll();
        // The original NotationParts::replacePart clones the master instrument,
        // not the entire excerpt. Other instruments and their formatting remain intact.
        m_score->cmdRemovePart(oldPart);
        auto* part=new Part(m_score);
        part->setId(source->id());
        part->setPartName(source->partName());
        part->setPreferSharpFlat(source->preferSharpFlat());
        for (const auto& [tick,instrument]:source->instruments()) part->setInstrument(new Instrument(*instrument),tick);
        m_score->undo(new AddPartToExcerpt(m_score->excerpt(),part,index));
        const auto first=m_score->firstMeasure()->tick(), last=m_score->lastMeasure()->endTick();
        for (auto* from:source->staves()) {
            auto* staff=Factory::createStaff(part);
            staff->setScore(m_score);staff->setId(from->id());staff->init(from);
            m_score->undoInsertStaff(staff,part->nstaves(),false);
            m_score->undo(new Link(staff,from));
            Excerpt::cloneStaff2(from,staff,first,last);
        }
        m_score->remapBracketsAndBarlines();
        m_masterScore->rebuildMidiMapping();
        m_score->setLayoutAll();
    });
}

bool ScoreSession::selectInstrumentStaff(size_t index, size_t staffIndex)
{
    if (!m_score || index >= m_score->parts().size() || staffIndex >= m_score->parts()[index]->nstaves()) {
        return false;
    }
    const auto* staff = m_score->parts()[index]->staff(staffIndex);
    auto* element = m_score->searchNote(Fraction(0, 1), staff->idx() * VOICES);
    if (!element) {
        return false;
    }
    endNoteInput();
    m_score->select(element, SelectType::SINGLE);
    ++m_paintRevision;
    return true;
}

std::optional<String> ScoreSession::instrumentTuning(size_t index) const
{
    if (!m_score || index >= m_score->parts().size()) {
        return {};
    }
    const auto* strings = m_score->parts()[index]->instrument()->stringData();
    if (!strings->strings()) {
        return {};
    }
    String text;
    for (const auto& string : strings->stringList()) {
        if (!text.empty()) {
            text += u",";
        }
        text += String::number(string.pitch);
    }
    return text;
}

bool ScoreSession::setInstrumentTuning(size_t index, const String& tuning)
{
    if (!canEditInstruments() || !instrumentTuning(index)) {
        return false;
    }
    auto* part = m_score->parts()[index];
    const auto* old = part->instrument()->stringData();
    auto strings = old->stringList();
    const auto pitches = tuning.split(u',');
    if (pitches.size() != strings.size()) {
        return false;
    }
    for (size_t i = 0; i < pitches.size(); ++i) {
        bool ok = false;
        const int pitch = pitches[i].trimmed().toInt(&ok);
        if (!ok || pitch < 0 || pitch > 127) {
            return false;
        }
        strings[i].pitch = pitch;
    }
    if (strings == old->stringList()) {
        return true;
    }
    const StringData replacement(old->frets(), strings);
    return edit("Edit instrument string tuning", [&] {
        for (auto* score : m_score->scoreList()) {
            if (auto* linked = score->partById(part->id())) {
                score->undo(new ChangeStringData(linked->instrument(), replacement));
                score->setLayoutAll();
            }
        }
    });
}
}
