// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "engraving/dom/articulation.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/key.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/notedot.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/repeatlist.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/sig.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/system.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tremolosinglechord.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/undo.h"
#include "engraving/infrastructure/imimedata.h"

namespace muse::android {
using namespace mu::engraving;

namespace {
EngravingItem* firstPlayableItem(Page* page)
{
    EngravingItem* first = nullptr;
    for (EngravingItem* item : page->items(page->ldata()->bbox())) {
        if ((!item->isNote() && !item->isRest()) || !item->visible() || item->voice() != 0) {
            continue;
        }
        if (!first || std::pair(item->tick(), item->track()) < std::pair(first->tick(), first->track())) {
            first = item;
        }
    }
    return first;
}

NoteVal inputValue(Score& score, int line)
{
    const InputState& input = score.inputState();
    const Position pos { .segment = input.segment(), .staffIdx = input.staffIdx(), .line = line, .pos = {} };
    bool error = false;
    const NoteVal note = score.noteValForPosition(pos, input.accidentalType(), error);
    return error ? NoteVal() : note;
}

void prepareInputPitch(Score& score, InputState& input, const EngravingItem* selected)
{
    if (selected && selected->isNote()) {
        input.setNotes({ toNote(selected)->noteVal() });
        return;
    }
    const auto* staff = input.staff();
    NoteVal value;
    if (staff->isTabStaff(input.tick())) {
        if (const auto* strings = staff->part()->stringData(input.tick(), input.staffIdx())) {
            value.fret = 0;
            value.string = input.string();
            value.pitch = strings->getPitch(value.string, value.fret, staff);
        }
    } else if (const auto* drumset = input.drumset()) {
        const int pitch = drumset->isValid(input.drumNote()) ? input.drumNote() : drumset->nextPitch(input.drumNote());
        if (drumset->isValid(pitch)) {
            value.pitch = pitch;
            value.headGroup = drumset->noteHead(pitch);
            input.setDrumNote(pitch);
        }
    } else {
        value = inputValue(score, staff->middleLine(input.tick()));
    }
    input.setNotes(value.pitch >= 0 ? NoteValList { value } : NoteValList {});
}
}

void ScoreSession::edit(const char* label, const std::function<void()>& operation)
{
    if (!m_score || m_score->readOnly()) {
        return;
    }
    const size_t undoIndex = m_score->undoStack()->currentIndex();
    m_score->startCmd(TranslatableString::untranslatable(label));
    operation();
    m_score->endCmd();
    ++m_paintRevision;
    if (undoIndex != m_score->undoStack()->currentIndex()) {
        m_playbackEvents.reset();
    }
}

bool ScoreSession::canUndo() const
{
    return m_score && m_score->undoStack()->canUndo();
}

bool ScoreSession::canRedo() const
{
    return m_score && m_score->undoStack()->canRedo();
}

bool ScoreSession::hasUnsavedChanges() const
{
    return m_score && !m_score->undoStack()->isClean();
}

void ScoreSession::markSaved(const ByteArray& archive)
{
    if (m_score) {
        m_score->undoStack()->setClean();
        m_savedArchive = archive;
    }
}

bool ScoreSession::hasSelection() const
{
    return m_score && !m_score->selection().isNone();
}

namespace {
class ScoreClipboard final : public IMimeData
{
public:
    ScoreClipboard(const std::string& type, const ByteArray& contents) : m_type(type), m_contents(contents) {}
    std::vector<std::string> formats() const override { return { m_type }; }
    bool hasFormat(const std::string& mimeType) const override { return mimeType == m_type; }
    ByteArray data(const std::string& mimeType) const override { return hasFormat(mimeType) ? m_contents : ByteArray(); }
    bool hasImage() const override { return false; }
    std::shared_ptr<draw::Pixmap> imageData() const override { return {}; }

private:
    const std::string& m_type;
    const ByteArray& m_contents;
};
}

void ScoreSession::selectAll()
{
    if (m_score && !m_score->selection().isLocked()) {
        m_score->cmdSelectAll();
        ++m_paintRevision;
    }
}

bool ScoreSession::canSelectSection() const
{
    return m_score && (m_score->selection().startSegment() || m_score->selection().cr());
}

void ScoreSession::selectSection()
{
    if (canSelectSection() && !m_score->selection().isLocked()) {
        if (!m_score->selection().isRange()) {
            auto* item = m_score->selection().cr();
            if (!item || !item->measure()) {
                return;
            }
            m_score->select(item->measure(), SelectType::SINGLE, item->staffIdx());
        }
        m_score->cmdSelectSection();
        m_score->selection().updateSelectedElements();
        ++m_paintRevision;
    }
}

void ScoreSession::clearSelection()
{
    if (hasSelection() && !m_score->selection().isLocked()) {
        m_score->deselectAll();
        ++m_paintRevision;
    }
}

bool ScoreSession::copySelection()
{
    if (!hasSelection()) {
        return false;
    }
    const auto& selection = m_score->selection();
    if (!selection.canCopy()) {
        return false;
    }
    auto contents = selection.mimeData();
    auto type = selection.mimeType().toStdString();
    if (contents.empty() || type.empty()) {
        return false;
    }
    m_clipboardContents = std::move(contents);
    m_clipboardType = std::move(type);
    return true;
}

bool ScoreSession::setClipboard(std::string mime, ByteArray bytes)
{
    if (bytes.empty() || (mime != mimeSymbolFormat && mime != mimeSymbolListFormat && mime != mimeStaffListFormat)) {
        return false;
    }
    m_clipboardType = std::move(mime);
    m_clipboardContents = std::move(bytes);
    return true;
}

bool ScoreSession::cutSelection()
{
    if (!m_score || m_score->readOnly() || !copySelection()) {
        return false;
    }
    deleteSelection();
    return true;
}

bool ScoreSession::pasteSelection(int durationPower)
{
    if (!m_score || m_score->readOnly() || !hasClipboard() || !hasSelection() || durationPower < -1 || durationPower > 1) {
        return false;
    }
    const ScoreClipboard clipboard(m_clipboardType, m_clipboardContents);
    const Fraction scale(durationPower > 0 ? 2 : 1, durationPower < 0 ? 2 : 1);
    m_score->startCmd(TranslatableString::untranslatable("Paste"));
    const bool pasted = m_score->cmdPaste(&clipboard, nullptr, scale);
    m_score->endCmd(!pasted);
    ++m_paintRevision;
    if (pasted) {
        m_playbackEvents.reset();
    }
    return pasted;
}

bool ScoreSession::colorNotesByPitch()
{
    if (!m_score || m_score->readOnly() || m_score->selection().isLocked()) {
        return false;
    }
    // Native port of the bundled Color Notes extension (share/extensions/colornotes).
    static const std::array<Color, 12> colors {
        Color("#e21c48"), Color("#f26622"), Color("#f99d1c"), Color("#ffcc33"), Color("#fff32b"), Color("#bcd85f"),
        Color("#62bc47"), Color("#009c95"), Color("#0071bb"), Color("#5e50a1"), Color("#8d5ba6"), Color("#cf3e96")
    };
    const bool wholeScore = !hasSelection();
    if (wholeScore) {
        selectAll();
    }
    const auto notes = m_score->selection().uniqueNotes(muse::nidx, false);
    if (!notes.empty()) {
        edit("Color notes by pitch", [&] {
            for (auto* note : notes) {
                const auto pitch = std::clamp(note->pitch(), 0, 127);
                auto color = colors[pitch % colors.size()];
                auto* accidental = note->accidental();
                if ((accidental ? accidental->color() : note->color()) == color) {
                    color = Color::BLACK;
                }
                note->undoChangeProperty(Pid::COLOR, PropertyValue::fromValue(color));
                if (accidental) {
                    accidental->undoChangeProperty(Pid::COLOR, PropertyValue::fromValue(color));
                }
                for (auto* dot : note->dots()) {
                    if (dot) {
                        dot->undoChangeProperty(Pid::COLOR, PropertyValue::fromValue(color));
                    }
                }
            }
        });
    }
    if (wholeScore) {
        clearSelection();
    }
    return !notes.empty();
}

void ScoreSession::runUtility(ScoreUtility command)
{
    switch (command) {
    case ScoreUtility::ResetBeams:
        edit("Reset beams", [&] { m_score->cmdResetBeamMode(); });
        break;
    case ScoreUtility::ResetTextOverrides:
        edit("Reset text style overrides", [&] { m_score->cmdResetTextStyleOverrides(); });
        break;
    case ScoreUtility::RegroupRhythms:
        edit("Regroup rhythms", [&] { m_score->cmdResetNoteAndRestGroupings(); });
        break;
    case ScoreUtility::ResequenceRehearsalMarks:
        edit("Resequence rehearsal marks", [&] { m_score->cmdResequenceRehearsalMarks(); });
        break;
    case ScoreUtility::RemoveEmptyTail:
        edit("Remove empty trailing measures", [&] { m_score->cmdRemoveEmptyTrailingMeasures(); });
        break;
    case ScoreUtility::FillSlashes:
        if (hasSelection()) {
            edit("Fill with slashes", [&] { m_score->cmdSlashFill(); });
        }
        break;
    case ScoreUtility::SlashRhythm:
        if (hasSelection()) {
            edit("Toggle rhythmic slash notation", [&] { m_score->cmdSlashRhythm(); });
        }
        break;
    case ScoreUtility::SpellPitches:
        edit("Optimize enharmonic spelling", [&] { m_score->spell(); });
        break;
    }
}

void ScoreSession::exchangeVoices(int first, int second)
{
    if (canSelectSection() && first >= 0 && second > first && second < static_cast<int>(VOICES)) {
        edit("Swap voices", [&] { m_score->cmdExchangeVoice(static_cast<voice_idx_t>(first), static_cast<voice_idx_t>(second)); });
    }
}

const InputState* ScoreSession::inputState() const
{
    return m_score ? &m_score->inputState() : nullptr;
}

bool ScoreSession::startNoteInput(NoteEntryMethod method, size_t page)
{
    if (!m_score || m_score->readOnly()) {
        return false;
    }

    InputState& input = m_score->inputState();
    EngravingItem* selected = m_score->selection().element();
    if (!input.noteEntryMode()) {
        if (!selected || (!selected->isChordRest() && !selected->isNote())) {
            selected = m_score->selection().firstChordRest();
        }
        if (!selected && page < pageCount()) {
            selected = firstPlayableItem(m_score->pages().at(page));
        }
        if (!selected) {
            selected = m_score->searchNote(Fraction(0, 1), 0);
        }
        if (!selected) {
            return false;
        }
        if (selected->isChord()) {
            selected = toChord(selected)->upNote();
        }
        m_score->select(selected, SelectType::SINGLE);
        ++m_paintRevision;
        if (!input.isValid() || !input.staff()) {
            return false;
        }
        const TDuration duration = input.duration();
        if (!duration.isValid() || duration.isZero() || duration.type() == DurationType::V_MEASURE) {
            input.setDuration(DurationType::V_QUARTER);
        }
        input.setAccidentalType(AccidentalType::NONE);
        input.setRest(false);
        if (input.staff()->isTabStaff(input.tick())) {
            input.setString(selected->isNote() ? toNote(selected)->string() : 0);
        }
        input.setNoteEntryMode(true);
    }
    input.setNoteEntryMethod(method);
    if ((method == NoteEntryMethod::BY_DURATION || method == NoteEntryMethod::RHYTHM) && input.isValid()) {
        prepareInputPitch(*m_score, input, selected);
    }
    return true;
}

void ScoreSession::endNoteInput()
{
    if (!m_score || !m_score->noteEntryMode()) {
        return;
    }
    InputState& input = m_score->inputState();
    if (Slur* slur = input.slur()) {
        if (auto* segment = slur->frontSegment()) {
            segment->setSelected(false);
        }
        input.setSlur(nullptr);
    }
    input.setNoteEntryMode(false);
    input.setNotes({});
    input.update(m_score->selection());
    ++m_paintRevision;
}

std::optional<NoteInputCursor> ScoreSession::noteInputCursor() const
{
    const InputState* input = inputState();
    if (!input || !input->noteEntryMode() || !input->isValid() || !input->staff()) {
        return std::nullopt;
    }
    const Segment* segment = input->segment();
    const System* system = segment->measure()->system();
    if (!system) {
        return std::nullopt;
    }
    const auto& pages = m_score->pages();
    const auto page = std::find(pages.begin(), pages.end(), system->page());
    if (page == pages.end()) {
        return std::nullopt;
    }
    const StaffType* staffType = input->staff()->staffType(input->tick());
    const double spatium = staffType->spatium();
    const double spacing = staffType->lineDistance().val() * spatium;
    double top = system->staffCanvasYpage(input->staffIdx()) + staffType->yoffset().val() * spatium;
    double height = (staffType->lines() - 1) * spacing + 1.5 * spatium;
    top -= .75 * spatium;
    if (staffType->isTabStaff() && input->string() >= 0) {
        height = spacing;
        top = system->staffCanvasYpage(input->staffIdx()) + staffType->physStringToYOffset(input->string()) * spatium - spacing / 2.;
    }
    const double x = segment->pagePos().x() - .5 * spatium;
    const double width = m_score->noteHeadWidth() * spatium / m_score->style().spatium() + spatium;
    return NoteInputCursor { static_cast<size_t>(page - pages.begin()), RectF(x, top, width, height), input->voice() };
}

std::optional<PlaybackCursor> ScoreSession::playbackCursor(double seconds) const
{
    if (!m_score || !m_score->lastMeasure() || !std::isfinite(seconds) || seconds < 0.) {
        return std::nullopt;
    }
    const auto& repeats = m_score->repeatList();
    const auto lastTick = m_score->lastMeasure()->endTick().ticks() - 1;
    const int tick = std::clamp(repeats.utick2tick(repeats.utime2utick(seconds)), 0, std::max(0, lastTick));
    const Fraction position = Fraction::fromTicks(tick);
    const auto* measure = m_score->tick2measureMM(position);
    const auto* system = measure ? measure->system() : nullptr;
    if (!system || !system->page() || system->staves().size() != m_score->nstaves()) {
        return std::nullopt;
    }
    const auto& pages = m_score->pages();
    const auto page = std::find(pages.begin(), pages.end(), system->page());
    const auto firstStaff = system->firstVisibleStaff();
    const auto lastStaff = system->lastVisibleStaff();
    if (page == pages.end() || firstStaff == muse::nidx || lastStaff == muse::nidx) {
        return std::nullopt;
    }

    double startX = measure->pagePos().x();
    double endX = startX + measure->width();
    if (const auto* barline = measure->findSegment(SegmentType::EndBarLine, measure->endTick())) {
        endX = barline->pagePos().x();
    }
    auto startTick = measure->tick();
    auto endTick = measure->endTick();
    for (const Segment* segment = measure->first(SegmentType::ChordRest); segment; segment = segment->next(SegmentType::ChordRest)) {
        if (!segment->visible() || !segment->enabled()) {
            continue;
        }
        if (segment->tick() > position) {
            endX = segment->pagePos().x();
            endTick = segment->tick();
            break;
        }
        startX = segment->pagePos().x();
        startTick = segment->tick();
    }
    const auto span = (endTick - startTick).ticks();
    const double fraction = span > 0 ? std::clamp(double((position - startTick).ticks()) / span, 0., 1.) : 0.;
    const double spatium = m_score->style().spatium();
    const double x = startX + (endX - startX) * fraction - spatium;
    const double top = system->staffYpage(firstStaff) - 3. * spatium;
    const double bottom = system->staffYpage(lastStaff) + system->staff(lastStaff)->bbox().height() + 3. * spatium;
    return PlaybackCursor { static_cast<size_t>(page - pages.begin()), RectF(x, top, .4 * spatium, bottom - top), tick };
}

std::optional<double> ScoreSession::selectionPlaybackSeconds() const
{
    if (const auto selection = timelineSelection()) {
        const auto& repeats = m_score->repeatList();
        const double seconds = repeats.utick2utime(repeats.tick2utick(selection->firstTick));
        if (std::isfinite(seconds) && seconds >= 0.) {
            return seconds;
        }
    }
    return {};
}

String ScoreSession::playbackBeat(int tick) const
{
    const auto* measure = m_score ? m_score->tick2measure(Fraction::fromTicks(tick)) : nullptr;
    if (!measure) {
        return {};
    }
    const TimeSigFrac signature(measure->timesig());
    const int beat = std::max(0, tick - measure->tick().ticks()) / std::max(1, signature.beatTicks());
    return String::number(std::max(0, measure->no() + 1)) + u":" + String::number(beat + 1);
}

Ret ScoreSession::putNote(size_t page, const PointF& position, bool addToChord)
{
    if (page >= pageCount() || m_score->readOnly() || !m_score->noteEntryMode()) {
        return make_ret(Ret::Code::NotSupported);
    }
    const auto previous = m_score->inputState();
    const PointF canvas = position + m_score->pages().at(page)->pos();
    m_score->startCmd(TranslatableString::untranslatable("Enter note"));
    const Ret result = m_score->putNote(canvas, !addToChord, false);
    m_score->endCmd(!result);
    if (!result) {
        m_score->setInputState(previous);
    } else {
        m_playbackEvents.reset();
    }
    ++m_paintRevision;
    return result;
}

void ScoreSession::enterNote(int note, bool addToChord, size_t page)
{
    if (!m_score || m_score->readOnly() || (!m_score->noteEntryMode() && !startNoteInput(NoteEntryMethod::BY_NOTE_NAME, page))) {
        return;
    }
    InputState& input = m_score->inputState();
    NoteInputParams params;
    if (!input.isValid() || !m_score->resolveNoteInputParams(note, addToChord, params)) {
        return;
    }
    if (input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION) && !addToChord) {
        NoteVal value;
        if (const auto* drumset = input.drumset()) {
            if (drumset->isValid(params.drumPitch)) {
                value.pitch = params.drumPitch;
                value.headGroup = drumset->noteHead(value.pitch);
                input.setDrumNote(value.pitch);
                input.setVoice(drumset->voice(value.pitch));
            }
        } else {
            value = inputValue(*m_score, relStep(params.step, input.staff()->clef(input.tick())));
        }
        if (value.pitch >= 0) {
            input.setNotes({ value });
            input.setRest(false);
        }
        return;
    }
    edit(addToChord ? "Add note to chord" : "Enter note", [&] { m_score->cmdAddPitch(params, addToChord, false); });
}

void ScoreSession::enterPanelPitch(int pitch, size_t page, bool percussion)
{
    if (!m_score || m_score->readOnly() || pitch < 0 || pitch > 127
        || (!m_score->noteEntryMode() && !startNoteInput(NoteEntryMethod::BY_NOTE_NAME, page))) {
        return;
    }
    auto& input = m_score->inputState();
    if (!input.isValid()) {
        return;
    }
    const auto* drums = input.drumset();
    if (percussion != (drums != nullptr) || (drums && !drums->isValid(pitch))) {
        return;
    }
    if (drums) {
        input.setDrumNote(pitch);
        input.setVoice(drums->voice(pitch));
    }
    NoteVal value = m_score->noteVal(pitch, input.staffIdx(), !percussion);
    if (drums) {
        value.headGroup = drums->noteHead(pitch);
    }
    if (input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION)) {
        input.setNotes({ value });
        input.setRest(false);
        ++m_paintRevision;
        return;
    }
    edit(percussion ? "Enter percussion note" : "Enter piano note", [&] { m_score->addPitch(value, false); });
}

void ScoreSession::enterRest(size_t page)
{
    if (!m_score || m_score->readOnly() || (!m_score->noteEntryMode() && !startNoteInput(NoteEntryMethod::BY_NOTE_NAME, page))) {
        return;
    }
    InputState& input = m_score->inputState();
    if (input.isValid()) {
        if (input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION) || input.usingNoteEntryMethod(NoteEntryMethod::RHYTHM)) {
            input.setRest(!input.rest());
        } else {
            m_score->cmdEnterRest(input.duration());
            ++m_paintRevision;
            m_playbackEvents.reset();
        }
    }
}

void ScoreSession::padNote(Pad pad)
{
    if (m_score && (!m_score->noteEntryMode() || m_score->inputState().isValid())) {
        edit("Change note duration", [&] { m_score->padToggle(pad); });
    }
}

void ScoreSession::applyAccidental(AccidentalType accidental)
{
    edit("Change accidental", [&] { m_score->toggleAccidental(accidental); });
}

void ScoreSession::applyArticulation(SymId symbol)
{
    if (!m_score || m_score->readOnly()) {
        return;
    }
    if (m_score->noteEntryMode()) {
        auto& input = m_score->inputState();
        input.setArticulationIds(updateArticulations(input.articulationIds(), symbol, ArticulationsUpdateMode::Remove));
    } else {
        edit("Toggle articulation", [&] { m_score->toggleArticulation(symbol); });
    }
}

void ScoreSession::applySingleTremolo(TremoloType type)
{
    if (!m_score || m_score->readOnly() || type < TremoloType::R8 || type > TremoloType::BUZZ_ROLL) {
        return;
    }
    std::vector<Chord*> chords;
    std::unordered_set<Chord*> visited;
    std::unordered_set<const LinkedObjects*> linked;
    for (auto* item : m_score->selection().elements()) {
        auto* chord = item->isNote() ? toNote(item)->chord() : item->isChord() ? toChord(item) : nullptr;
        if (chord && !chord->tremoloTwoChord() && visited.insert(chord).second && (!chord->links() || linked.insert(chord->links()).second)) {
            chords.push_back(chord);
        }
    }
    if (!chords.empty()) {
        edit("Toggle single-note tremolo", [&] {
            for (auto* chord : chords) {
                auto* tremolo = Factory::createTremoloSingleChord(chord, false);
                tremolo->setTremoloType(type);
                EditData drop;
                drop.dropElement = tremolo;
                chord->drop(drop);
            }
        });
    }
}

void ScoreSession::changeVoice(size_t voice)
{
    if (!m_score || m_score->readOnly() || voice >= VOICES) {
        return;
    }
    if (m_score->noteEntryMode()) {
        m_score->inputState().setVoice(voice);
    } else {
        edit("Change voice", [&] { m_score->changeSelectedElementsVoice(voice); });
    }
}

void ScoreSession::addTie()
{
    if (m_score && !m_score->readOnly() && (hasSelectedNote() || (m_score->noteEntryMode() && m_score->inputState().isValid()))) {
        m_score->cmdAddTie();
        ++m_paintRevision;
        m_playbackEvents.reset();
    }
}

void ScoreSession::addSlur()
{
    if (!m_score || m_score->readOnly()) {
        return;
    }
    InputState& input = m_score->inputState();
    if (input.noteEntryMode() && input.slur()) {
        if (auto* segment = input.slur()->frontSegment()) {
            segment->setSelected(false);
        }
        input.setSlur(nullptr);
        ++m_paintRevision;
        return;
    }
    ChordRest* first = m_score->selection().firstChordRest();
    if (!first || !first->isChord() || toChord(first)->isTrillCueNote()) {
        return;
    }
    edit("Add slur", [&] {
        Slur* slur = first->slur(nullptr);
        if (!slur || slur->slurDirection() != DirectionV::AUTO) {
            slur = m_score->addSlur(first, nullptr, nullptr);
        }
        if (input.noteEntryMode()) {
            input.setSlur(slur);
        }
    });
}

void ScoreSession::addTriplet()
{
    if (!m_score) {
        return;
    }
    InputState& input = m_score->inputState();
    if (input.noteEntryMode() && !input.isValid()) {
        return;
    }
    edit("Add triplet", [&] {
        ChordRest* chord = m_score->selection().firstChordRest();
        if (input.noteEntryMode()) {
            m_score->expandVoice();
            chord = input.cr();
        }
        if (!chord) {
            return;
        }
        const auto duration = input.noteEntryMode() ? input.ticks() : chord->ticks();
        const int denominator = Tuplet::computeTupletDenominator(3, duration);
        if (input.noteEntryMode()) {
            m_score->changeCRlen(chord, input.duration());
            chord = input.cr();
        }
        if (chord && denominator > 0) {
            m_score->addTuplet(chord, Fraction(3, denominator), TupletNumberType::SHOW_NUMBER, TupletBracketType::AUTO_BRACKET);
        }
    });
}

void ScoreSession::flipSelection()
{
    if (hasSelection()) {
        edit("Flip direction", [&] { m_score->cmdFlip(); });
    }
}

void ScoreSession::deleteSelection()
{
    if (hasSelection()) {
        edit("Delete", [&] { m_score->cmdDeleteSelection(); });
    }
}

void ScoreSession::appendMeasure()
{
    edit("Append measure", [&] { m_score->insertMeasure(ElementType::MEASURE); });
}

bool ScoreSession::canResetMeasureStretch() const
{
    return m_score && !m_score->readOnly() && layoutMode() != LayoutMode::FLOAT;
}

bool ScoreSession::canStretchMeasure() const
{
    if (!canResetMeasureStretch()) {
        return false;
    }
    const auto& selection = m_score->selection();
    const auto* item = selection.element();
    return selection.isRange() || (item && item->findMeasure());
}

void ScoreSession::changeMeasureStretch(int steps)
{
    if (steps == 0 ? !canResetMeasureStretch() : !canStretchMeasure()) {
        return;
    }
    constexpr double stretchStep = 0.1;
    const auto& selection = m_score->selection();
    auto* item = selection.element();
    const auto label = steps == 0 ? "Reset layout stretch" : steps > 0 ? "Increase layout stretch" : "Decrease layout stretch";
    edit(label, [&] {
        if (auto* measure = item ? item->findMeasure() : nullptr) {
            const double stretch = steps == 0 ? 1.0 : std::max(0., measure->userStretch() + steps * stretchStep);
            measure->undoChangeProperty(Pid::USER_STRETCH, stretch);
        } else if (steps == 0) {
            m_score->resetUserStretch();
        } else {
            m_score->cmdAddStretch(steps * stretchStep);
        }
    });
}

void ScoreSession::toggleVisibility()
{
    if (hasSelection()) {
        edit("Toggle visibility", [&] { m_score->cmdToggleVisible(); });
    }
}

String ScoreSession::selectedItemName() const
{
    const EngravingItem* item = m_score ? m_score->selection().element() : nullptr;
    return item ? item->translatedSubtypeUserName() : String();
}

void ScoreSession::applyClef(ClefType type)
{
    ChordRest* target = m_score ? m_score->selection().firstChordRest() : nullptr;
    if (target) {
        edit("Insert clef", [&] {
            Clef* clef = Factory::createClef(target->segment(), false);
            clef->setClefType(type);
            m_score->cmdInsertClef(clef, target);
        });
    }
}

void ScoreSession::applyKeySignature(int fifths)
{
    ChordRest* target = m_score ? m_score->selection().firstChordRest() : nullptr;
    if (!target || fifths < -7 || fifths > 7) {
        return;
    }
    const auto tick = target->measure()->tick();
    KeySigEvent key;
    key.setConcertKey(static_cast<Key>(fifths));
    edit("Add key signature", [&] {
        for (Staff* staff : m_score->staves()) {
            m_score->undoChangeKeySig(staff, tick, key);
        }
    });
}

void ScoreSession::applyTimeSignature(int numerator, int denominator)
{
    ChordRest* target = m_score ? m_score->selection().firstChordRest() : nullptr;
    if (!target || numerator <= 0 || denominator <= 0) {
        return;
    }
    edit("Add time signature", [&] {
        TimeSig* time = Factory::createTimeSig(target->segment(), false);
        time->setSig(Fraction(numerator, denominator));
        m_score->cmdAddTimeSig(target->measure(), target->staffIdx(), time, false);
    });
}

void ScoreSession::applyDynamic(DynamicType type)
{
    ChordRest* target = m_score ? m_score->selection().firstChordRest() : nullptr;
    if (target) {
        edit("Add dynamic", [&] {
            Dynamic* dynamic = Factory::createDynamic(target->segment(), false);
            dynamic->setDynamicType(type);
            EditData drop;
            drop.dropElement = dynamic;
            target->drop(drop);
        });
    }
}

}
