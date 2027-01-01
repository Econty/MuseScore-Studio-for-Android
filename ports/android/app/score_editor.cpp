// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <unordered_set>
#include <utility>

#include "engraving/dom/accidental.h"
#include "engraving/dom/anchors.h"
#include "notation/utilities/scorerangeutilities.h"
#include <set>
#include "engraving/dom/articulation.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/hairpin.h"
#include "engraving/iengravingfont.h"
#include "engraving/types/typesconv.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/key.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/notedot.h"
#include "engraving/dom/page.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/part.h"
#include "engraving/dom/partialtie.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/realizedharmony.h"
#include "engraving/dom/rehearsalmark.h"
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
#include "engraving/dom/volta.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/splitjoinmeasure.h"
#include "engraving/editing/undo.h"
#include "engraving/infrastructure/imimedata.h"
#include "engraving/rw/xmlreader.h"
#include "engraving/dom/shadownote.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/stafftype.h"
#include "engraving/rendering/iscorerenderer.h"
#include "draw/painter.h"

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

bool ScoreSession::edit(const char* label, const std::function<void()>& operation)
{
    if (!m_score || m_score->readOnly()) {
        return false;
    }
    const size_t undoIndex = m_score->undoStack()->currentIndex();
    m_score->startCmd(TranslatableString::untranslatable(label));
    operation();
    m_score->endCmd();
    ++m_paintRevision;
    if (undoIndex != m_score->undoStack()->currentIndex()) {
        m_playbackEvents.reset();
        return true;
    }
    return false;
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
        m_legacySource = false;
    }
}

bool ScoreSession::hasSelection() const
{
    return m_score && !m_score->selection().isNone();
}

bool ScoreSession::hasRangeSelection() const
{
    return m_score && m_score->selection().isRange() && m_score->selection().startSegment();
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

bool ScoreSession::swapWithClipboard()
{
    if (!hasSelection() || !m_score->selection().canCopy()) {
        return false;
    }
    const auto& selection = m_score->selection();
    auto bytes = selection.mimeData();
    auto mime = selection.mimeType().toStdString();
    if (bytes.empty() || mime.empty() || !pasteSelection()) {
        return false;
    }
    m_clipboardContents = std::move(bytes);
    m_clipboardType = std::move(mime);
    return true;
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

// Native implementation of the Add action from the bundled Courtesy Accidentals
// extension (share/extensions/courtesy_accidentals/add.js, Jörn Eichler, GPL-3.0-or-later).
bool ScoreSession::addCourtesyAccidentals()
{
    if (!canChangeLayout() || m_score->selection().isLocked()) {
        return false;
    }
    const bool wholeScore = !hasSelection();
    const auto notes = m_score->selection().uniqueNotes(muse::nidx, false);
    const std::unordered_set<Note*> selected(notes.begin(), notes.end());
    if (!wholeScore && selected.empty()) {
        return false;
    }
    using NoteClass = std::pair<int, int>; // diatonic step and sounding octave
    struct PartState {
        std::map<NoteClass, int> previous;
        std::map<NoteClass, int> current;
    };
    std::map<const Part*, PartState> states;
    return edit("Add courtesy accidentals", [&] {
        for (auto* measure = m_score->firstMeasure(); measure; measure = measure->nextMeasure()) {
            for (auto& [part, state] : states) {
                state.previous = std::move(state.current);
                state.current.clear();
            }
            for (auto* segment = measure->first(); segment; segment = segment->next()) {
                for (track_idx_t track = 0; track < m_score->nstaves() * VOICES; ++track) {
                    auto* item = segment->element(track);
                    if (!item || !item->part()) {
                        continue;
                    }
                    auto& state = states[item->part()];
                    if (item->isKeySig() && !item->generated()) {
                        state.previous.clear();
                    }
                    if (!item->isChord() || !item->staff()->isPitchedStaff(segment->tick())) {
                        continue;
                    }
                    const auto process = [&](Note* note) {
                        const int tpc = note->tpc();
                        if (!tpcIsValid(tpc) || !tpcIsValid(note->tpc1())) {
                            return;
                        }
                        const NoteClass key { tpc2step(tpc), playingOctave(note->pitch(), note->tpc1()) };
                        state.current[key] = tpc;
                        const auto previous = state.previous.find(key);
                        if (previous == state.previous.end()) {
                            return;
                        }
                        const bool needs = previous->second != tpc;
                        state.previous.erase(previous);
                        if (!needs || note->accidental() || note->tieBack()
                            || (!wholeScore && !selected.contains(note))) {
                            return;
                        }
                        const auto alter = tpc2alter(tpc);
                        const auto type = alter == AccidentalVal::NATURAL ? AccidentalType::NATURAL : Accidental::value2subtype(alter);
                        if (type == AccidentalType::NONE) {
                            return;
                        }
                        // Add a display-only accidental; do not call changeAccidental(), which
                        // can change pitch. Replicate the user accidental on linked same-pitch notes.
                        for (auto* linked : note->linkList()) {
                            auto* n = toNote(linked);
                            if (n->accidental() || n->tieBack() || n->tpc() != tpc
                                || n->concertPitch() != note->concertPitch()) {
                                continue;
                            }
                            auto* accidental = Factory::createAccidental(n);
                            accidental->setParent(n);
                            accidental->setAccidentalType(type);
                            accidental->setRole(AccidentalRole::USER);
                            n->score()->undoAddElement(accidental);
                        }
                    };
                    auto* chord = toChord(item);
                    for (auto* grace : chord->graceNotes()) {
                        for (auto* note : grace->notes()) {
                            process(note);
                        }
                    }
                    for (auto* note : chord->notes()) {
                        process(note);
                    }
                }
            }
        }
    });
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
        if (hasRangeSelection()) {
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
    case ScoreUtility::SpellWithSharps: case ScoreUtility::SpellWithFlats:
        if (hasSelectedNote()) {
            const bool sharps = command == ScoreUtility::SpellWithSharps;
            edit(sharps ? "Respell pitches with sharps" : "Respell pitches with flats", [&] {
                m_score->spellWithSharpsOrFlats(sharps ? Prefer::SHARPS : Prefer::FLATS);
            });
        }
        break;
    case ScoreUtility::Explode: case ScoreUtility::Implode:
        if (canChangeLayout() && hasRangeSelection()) {
            const bool explode = command == ScoreUtility::Explode;
            m_score->startCmd(TranslatableString::untranslatable(explode ? "Explode notes" : "Implode notes"));
            const bool changed = explode ? m_score->cmdExplode() : m_score->cmdImplode();
            m_score->endCmd(!changed);
            ++m_paintRevision;
            m_playbackEvents.reset();
        }
        break;
    case ScoreUtility::RealizeHarmony:
        realizeHarmony(true, Voicing::INVALID, HDuration::INVALID);
        break;
    case ScoreUtility::Enharmonic: case ScoreUtility::EnharmonicCurrent:
        if (hasSelectedNote()) {
            edit("Change enharmonic spelling", [&] {
                m_score->changeEnharmonicSpelling(command == ScoreUtility::Enharmonic);
            });
        }
        break;
    case ScoreUtility::ToggleConcertPitch:
        edit("Toggle concert pitch", [&] { m_score->cmdConcertPitchChanged(!concertPitch()); });
        break;
    }
}

bool ScoreSession::canRealizeHarmony() const
{
    if (!canChangeLayout() || !hasSelection()) {
        return false;
    }
    const auto& selected = m_score->selection().elements();
    return std::any_of(selected.begin(), selected.end(), [](const EngravingItem* item) {
        return item->isHarmony() && !toHarmony(item)->isInFretBox() && toHarmony(item)->isRealizable();
    });
}

bool ScoreSession::realizeHarmony(bool literal, Voicing voicing, HDuration duration)
{
    return canRealizeHarmony() && edit("Realize chord symbols", [&] { m_score->cmdRealizeChordSymbols(literal, voicing, duration); });
}

bool ScoreSession::concertPitch() const
{
    return m_score && m_score->style().styleB(Sid::concertPitch);
}

bool ScoreSession::canExchangeVoices() const
{
    return canChangeLayout() && hasRangeSelection() && !m_score->selection().isLocked() && !m_score->excerpt();
}

void ScoreSession::exchangeVoices(int first, int second)
{
    if (canExchangeVoices() && first >= 0 && second > first && second < static_cast<int>(VOICES)) {
        edit("Swap voices", [&] { m_score->cmdExchangeVoice(static_cast<voice_idx_t>(first), static_cast<voice_idx_t>(second)); });
    }
}

const InputState* ScoreSession::inputState() const
{
    return m_score ? &m_score->inputState() : nullptr;
}

bool ScoreSession::startNoteInput(NoteEntryMethod method, size_t page)
{
    if (!m_score || m_score->readOnly() || method <= NoteEntryMethod::UNKNOWN || method > NoteEntryMethod::TIMEWISE) {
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
    clearMidiNotes();
    input.setNoteEntryMethod(method);
    if (method == NoteEntryMethod::REPITCH && input.cr() && !input.cr()->isChord()) {
        auto* next = input.cr();
        while ((next = nextChordRest(next)) && !next->isChord()) {
        }
        if (next) {
            input.moveInputPos(next->segment());
        }
    }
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
    clearMidiNotes();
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
    const double scoreSeconds = seconds * (m_playbackTempo / 100.);
    const int tick = std::clamp(repeats.utick2tick(repeats.utime2utick(scoreSeconds)), 0, std::max(0, lastTick));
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

std::optional<double> ScoreSession::notePlaybackSecondsAt(size_t page, const PointF& position, double radius,
                                                           std::optional<PlaybackLoop> loop) const
{
    if (!m_score || page >= pageCount() || !std::isfinite(radius) || radius <= 0.) {
        return {};
    }
    const auto* note = itemNear(page, position, radius, true, false);
    if (!note) {
        return {};
    }
    const int tick = note->tick().ticks();
    const auto& repeats = m_score->repeatList();
    // Desktop seeks to the first performed occurrence of the printed tick.
    // With an active loop, use a matching repeat occurrence inside that loop.
    for (const auto* segment : repeats) {
        if (tick < segment->tick || tick >= segment->endTick()) {
            continue;
        }
        const double seconds = repeats.utick2utime(segment->utick + tick - segment->tick) * (100. / m_playbackTempo);
        if (std::isfinite(seconds) && seconds >= 0.
            && (!loop || (seconds >= loop->startSeconds && seconds < loop->endSeconds - .001))) {
            return seconds;
        }
    }
    return {};
}

std::optional<double> ScoreSession::selectionPlaybackSeconds() const
{
    if (const auto selection = timelineSelection()) {
        const auto& repeats = m_score->repeatList();
        const double seconds = repeats.utick2utime(repeats.tick2utick(selection->firstTick)) * (100. / m_playbackTempo);
        if (std::isfinite(seconds) && seconds >= 0.) {
            return seconds;
        }
    }
    return {};
}

std::optional<PlaybackLoop> ScoreSession::selectionPlaybackLoop() const
{
    if (!hasRangeSelection() || !playbackEvents()) {
        return std::nullopt;
    }
    const auto& selection = m_score->selection();
    const int first = selection.tickStart().ticks();
    const int end = selection.tickEnd().ticks();
    const auto& repeats = m_score->repeatList();
    std::optional<int> startTick;
    for (const auto* segment : repeats) {
        const int segmentEnd = segment->endTick();
        const int offset = segment->utick - segment->tick;
        if (!startTick && first >= segment->tick && first < segmentEnd) {
            startTick = first + offset;
        }
        if (startTick && end > segment->tick && end <= segmentEnd && end + offset > *startTick) {
            const double scale = 100. / m_playbackTempo;
            const PlaybackLoop loop { repeats.utick2utime(*startTick) * scale, repeats.utick2utime(end + offset) * scale };
            return loop.isValid() ? std::optional(loop) : std::nullopt;
        }
    }
    return std::nullopt;
}

int ScoreSession::playbackBpm(int tick) const
{
    if (!m_score) return 0;
    return int(std::lround(m_score->tempo(Fraction::fromTicks(std::max(0, tick))).val * 60. * m_playbackTempo / 100.));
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
    // A chord inherits the existing rhythmic value even if the last pad was different.
    if (addToChord && !previous.rest()) {
        Position hit;
        if (m_score->getPosition(&hit, canvas, previous.voice()) && hit.segment) {
            auto* element = hit.segment->element(hit.staffIdx * VOICES + previous.voice());
            if (element && element->isChord()) {
                m_score->inputState().setDuration(toChord(element)->durationType());
            }
        }
    }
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

// Desktop NotationNoteInput::putNote/removeNote uses the engraving engine
// directly with Shift=replace, Ctrl=insert and right-button rest inversion.
Ret ScoreSession::mousePutNote(size_t page,const PointF& position,bool replace,bool insert,bool remove)
{
    if(page>=pageCount()||m_score->readOnly()||!m_score->noteEntryMode())return make_ret(Ret::Code::NotSupported);
    const auto previous=m_score->inputState();
    const auto canvas=position+m_score->pages().at(page)->pos();
    m_score->startCmd(TranslatableString::untranslatable(remove?"Delete note":"Enter note"));
    if(remove)m_score->inputState().setRest(!previous.rest());
    const Ret result=m_score->putNote(canvas,remove?false:replace,remove?false:insert);
    if(remove)m_score->inputState().setRest(previous.rest());
    m_score->endCmd(!result);
    if(!result)m_score->setInputState(previous);
    else m_playbackEvents.reset();
    ++m_paintRevision;
    return result;
}

namespace {
struct MouseRangeTarget { Segment* segment; Segment* end; staff_idx_t staff; };
std::optional<MouseRangeTarget> mouseRangeTarget(Score* score,size_t page,const PointF& position,bool aligned)
{
    if(!score||page>=score->pages().size()||!score->selection().isRange())return {};
    const auto& range=score->selection();
    if(!range.canCopy())return {};
    const auto sourceTick=range.tickStart(),length=range.tickEnd()-sourceTick;
    const auto canvas=position+score->pages()[page]->pos();
    staff_idx_t staff=muse::nidx;Segment* segment=nullptr;Measure* measure=nullptr;
    if(!dragPositionToMeasure(canvas,score,&measure,&staff)||!measure||staff>=score->nstaves())return {};
    const auto staves=range.staffEnd()-range.staffStart();
    if(staves==0||staff+staves>score->nstaves())return {};
    const auto stretch=score->staff(range.staffStart())->timeStretch(sourceTick);
    auto endMeasure=[&](const Fraction& end)->Measure*{
        auto* m=score->tick2measure(end);
        if(m&&m->tick()==end)return m->prevMeasure();
        return m;
    };
    Fraction startTick=measure->tick(),endTick;
    if(aligned){
        auto* sourceMeasure=score->tick2measure(sourceTick);
        if(!sourceMeasure)return {};
        startTick=measure->tick()+sourceTick-sourceMeasure->tick();
        if(startTick>=measure->endTick())aligned=false;
    }
    if(aligned)endTick=startTick+length;
    else {startTick=measure->tick();endTick=measure->endTick()-Fraction::fromTicks(1)+length;}
    auto* last=endMeasure(endTick);if(!last)return {};
    // Same rhythmic anchor generation as original dropRangePosition.
    for(auto* m=measure;m&&m->tick()<=last->tick();m=m->nextMeasure()){
        std::set<Fraction> additional;
        if(aligned){
            if(m==measure)additional.insert(startTick-m->tick());
            if(m==last)additional.insert(endTick-m->tick());
        }
        for(staff_idx_t i=staff;i<staff+staves;++i)EditTimeTickAnchors::updateAnchors(m,i,additional);
    }
    if(aligned)segment=segmentOrChordRestSegmentAtSameTick(measure->findSegment(Segment::CHORD_REST_OR_TIME_TICK_TYPE,startTick));
    else {
        if(!dragPositionToSegment(canvas,measure,staff,&segment,.5,true)||!segment)return {};
        startTick=segment->tick();endTick=startTick+length;last=endMeasure(endTick);if(!last)return {};
    }
    if(!segment||segment->isTupletSubdivisionOnStaff(staff)||segment->isInsideTupletOnStaff(staff))return {};
    for(auto* m=measure;m&&m->tick()<=last->tick();m=m->nextMeasure())
        for(staff_idx_t i=staff;i<staff+staves;++i)if(score->staff(i)->timeStretch(m->tick())!=stretch)return {};
    auto* end=score->tick2rightSegment(endTick,true,Segment::CHORD_REST_OR_TIME_TICK_TYPE);
    if(end&&!end->enabled())end=end->next1MMenabled();
    if(!end)end=score->lastSegmentMM();
    if(!end)return {};
    return MouseRangeTarget{segment,end,staff};
}
}

std::vector<std::pair<size_t,RectF>> ScoreSession::mouseRangePreview(size_t page,const PointF& position,bool aligned)
{
    const auto target=mouseRangeTarget(m_score,page,position,aligned);
    if(!target)return {};
    const auto& range=m_score->selection();
    auto rects=mu::notation::ScoreRangeUtilities::boundingArea(m_score,target->segment,target->end,target->staff,target->staff+range.staffEnd()-range.staffStart());
    std::vector<std::pair<size_t,RectF>> result;
    for(size_t p=0;p<pageCount();++p)for(auto rect:rects){
        rect=rect.translated(-m_score->pages()[p]->pos()).intersected(RectF(PointF(),pageSize(p)));
        if(rect.isValid())result.emplace_back(p,rect);
    }
    return result;
}

bool ScoreSession::paintMouseOutgoing(draw::Painter& painter,const PointF& point,double scale) const
{
    const auto* item=m_score?m_score->selection().element():nullptr;if(!item)return false;
    const auto box=item->ldata()->bbox();
    painter.save();painter.translate(point);painter.scale(scale,scale);painter.translate(-box.center());
    m_score->renderer()->drawItem(item,&painter,{});painter.restore();return true;
}

// Native counterpart of the original Alt+click range drop. Work directly
// from selection mime data, preserving both app and OS clipboards.
bool ScoreSession::mouseCopyRangeAt(size_t page,const PointF& position,bool aligned,bool move)
{
    if(page>=pageCount()||m_score->readOnly()||!hasRangeSelection())return false;
    const auto& range=m_score->selection();if(!range.canCopy())return false;
    auto bytes=range.mimeData();if(bytes.empty())return false;
    const auto sourceTick=range.tickStart();
    const auto target=mouseRangeTarget(m_score,page,position,aligned);
    if(!target)return false;
    auto* segment=target->segment;const auto staff=target->staff;
    // Preserve one atomic undo action for a drag move. Target/source
    // overlaps are handled by the same engraving deleteRange + pasteStaff
    // operation as desktop, with a rollback if paste rejects the target.
    auto* sourceStart=m_score->tick2leftSegmentMM(sourceTick);
    if(sourceStart&&!sourceStart->enabled())sourceStart=sourceStart->next1MMenabled();
    auto* sourceEnd=m_score->tick2rightSegment(range.tickEnd(),true,Segment::CHORD_REST_OR_TIME_TICK_TYPE);
    if(sourceEnd&&!sourceEnd->enabled())sourceEnd=sourceEnd->next1MMenabled();
    if(!sourceEnd)sourceEnd=m_score->lastSegmentMM();
    if(move&&(!sourceStart||!sourceEnd))return false;
    const auto startStaff=range.staffStart(),endStaff=range.staffEnd();
    const auto multi=range.rangeContainsMultiNoteChords();
    XmlReader reader(bytes);
    m_score->startCmd(TranslatableString::untranslatable(move?"Move range":"Copy range"));
    if(move)m_score->deleteRange(sourceStart,sourceEnd,staff2track(startStaff),staff2track(endStaff),m_score->selectionFilter(),multi);
    const bool pasted=m_score->pasteStaff(reader,segment,staff);
    m_score->endCmd(!pasted);if(pasted)m_playbackEvents.reset();++m_paintRevision;return pasted;
}

// Desktop NotationInteraction::doShowShadowNote, with the original
// engraving ShadowNote layout/drawing. Paint the transient overlay directly
// after the cached score page; never add it to a score or undo history.
std::optional<ScoreSession::MouseDrumPopup> ScoreSession::mouseDrumPopupAt(size_t page,const PointF& local) const
{
    if(page>=pageCount()||!m_score->noteEntryMode())return {};
    const auto& input=m_score->inputState();Position pos;
    if(!m_score->getPosition(&pos,local+m_score->pages()[page]->pos(),input.voice())||!pos.segment||pos.staffIdx>=m_score->nstaves())return {};
    const auto* staff=m_score->staff(pos.staffIdx);
    const auto tick=pos.segment->tick();
    if(!staff->isDrumStaff(tick))return {};
    const auto* kit=staff->part()->instrument(tick)->drumset();
    if(!kit)return {};
    int pitch=input.drumNote();
    if(!kit->isValid(pitch)||kit->line(pitch)!=pos.line)pitch=kit->defaultPitchForLine(pos.line);
    if(!kit->isValid(pitch))return {};
    bool multiple=false;
    for(int i=0;i<DRUM_INSTRUMENTS;++i)if(i!=pitch&&kit->isValid(i)&&kit->line(i)==pos.line){multiple=true;break;}
    return MouseDrumPopup{kit->name(pitch),kit->shortcut(pitch),pitch,multiple};
}

bool ScoreSession::cycleMouseDrum(size_t page,const PointF& local,int direction)
{
    const auto current=mouseDrumPopupAt(page,local);
    if(!current||!current->multiple||!direction)return false;
    auto& input=m_score->inputState();Position pos;
    if(!m_score->getPosition(&pos,local+m_score->pages()[page]->pos(),input.voice())||!pos.segment)return false;
    const auto* kit=m_score->staff(pos.staffIdx)->part()->instrument(pos.segment->tick())->drumset();
    if(!kit)return false;
    for(int i=1;i<DRUM_INSTRUMENTS;++i){
        const int pitch=(current->pitch+DRUM_INSTRUMENTS+(direction>0?i:-i))%DRUM_INSTRUMENTS;
        if(kit->isValid(pitch)&&kit->line(pitch)==pos.line){
            // Only change the selected input drum, never enter a note.
            input.setDrumNote(pitch);++m_paintRevision;return true;
        }
    }
    return false;
}

bool ScoreSession::paintMouseShadow(draw::Painter& painter,size_t page,const PointF& local)
{
    if(page>=pageCount()||!m_score->noteEntryMode())return false;
    const auto& input=m_score->inputState();Position pos;
    const auto pageOrigin=m_score->pages()[page]->pos();
    if(!m_score->getPosition(&pos,local+pageOrigin,input.voice())||!pos.segment||pos.staffIdx>=m_score->nstaves())return false;
    auto& shadow=*m_score->shadowNote();
    const auto* staff=m_score->staff(pos.staffIdx);
    auto* segment=pos.segment;
    double skylineTop=0.,skylineBottom=0.;
    if(auto* previous=segment->prev1enabled()){
        segment=previous;
        skylineTop=segment->elementsTopOffsetFromSkyline(pos.staffIdx);
        skylineBottom=segment->elementsBottomOffsetFromSkyline(pos.staffIdx);
    }
    const auto tick=segment->tick();const double mag=staff->staffMag(tick);
    const auto* instrument=staff->part()->instrument(tick);
    const auto relX=pos.pos.x()-pos.segment->measure()->canvasPos().x();
    pos.pos.setX(pos.pos.x()-std::min(relX-m_score->style().styleMM(Sid::barNoteDistance)*mag,0.));
    auto group=NoteHeadGroup::HEAD_NORMAL;auto voice=input.voice();int drumPitch=-1;
    const auto head=input.duration().headType();
    if(instrument->useDrumset()){
        const auto* drums=instrument->drumset();
        drumPitch=input.drumNote();
        if(!drums->isValid(drumPitch)||drums->line(drumPitch)!=pos.line)drumPitch=drums->defaultPitchForLine(pos.line);
        if(!drums->isValid(drumPitch))return false;
        group=drums->noteHead(drumPitch);voice=drums->voice(drumPitch);
    }
    shadow.setVisible(true);shadow.mutldata()->setMag(mag);shadow.setTick(tick);
    shadow.setStaffIdx(pos.staffIdx);shadow.setVoice(voice);shadow.setLineIndex(pos.line);
    const draw::Color colors[]={draw::Color(0,101,191,150),draw::Color(0,127,0,150),draw::Color(197,63,0,150),draw::Color(195,25,137,150)};
    shadow.setColor(colors[std::min<size_t>(voice,3)]);
    if(input.rest()){
        auto* rest=Factory::createRest(m_score->dummy()->segment(),input.duration().type());
        rest->setTicks(input.duration().fraction());
        const auto sym=rest->getSymbol(input.duration().type(),0,staff->lines(pos.segment->tick()));
        shadow.setState(sym,input.duration(),true,skylineTop,skylineBottom);delete rest;
    }else{
        const auto symbol=group==NoteHeadGroup::HEAD_CUSTOM?instrument->drumset()->noteHeads(drumPitch,head):Note::noteHead(0,group,head);
        shadow.setState(symbol,input.duration(),false,skylineTop,skylineBottom,input.accidentalType(),input.articulationIds());
    }
    m_score->renderer()->layoutItem(&shadow);
    shadow.setPos(pos.pos-pageOrigin);
    painter.save();m_score->renderer()->drawItem(&shadow,&painter,{});painter.restore();
    shadow.setVisible(false);return true;
}

void ScoreSession::enterNote(int note, bool addToChord, size_t page)
{
    if (!m_score || m_score->readOnly() || (!m_score->noteEntryMode() && !startNoteInput(NoteEntryMethod::BY_NOTE_NAME, page))) {
        return;
    }
    InputState& input = m_score->inputState();
    NoteInputParams params;
    if (input.usingNoteEntryMethod(NoteEntryMethod::RHYTHM) || !input.isValid() || !m_score->resolveNoteInputParams(note, addToChord, params)) {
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

// Touch fret input shares the desktop engraving engine's physical-string
// cursor and undo command, instead of guessing a position from MIDI pitch.
std::optional<TabInputState> ScoreSession::tabInput() const
{
    const auto* input = inputState();
    if (!m_score || m_score->readOnly() || !input || !input->noteEntryMode()
        || !input->isValid() || !input->staff() || !input->staff()->isTabStaff(input->tick())
        || !input->usingNoteEntryMethod(NoteEntryMethod::BY_NOTE_NAME)) {
        return std::nullopt;
    }
    const auto* data = input->staff()->part()->stringData(input->tick(), input->staffIdx());
    if (!data || !data->strings()) {
        return std::nullopt;
    }
    const int count = static_cast<int>(data->strings());
    const int string = std::clamp(input->string(), 0, count - 1);
    const auto& spec = data->stringList().at(count - string - 1);
    TabInputState result { string, count, spec.open ? 0 : data->frets(), -1 };
    if (const auto* cr = input->cr(); cr && cr->isChord()) {
        for (const auto* note : toChord(cr)->notes()) {
            if (note->string() == string) {
                result.currentFret = note->fret();
                break;
            }
        }
    }
    return result;
}

void ScoreSession::moveTabString(int delta)
{
    if (const auto tab = tabInput()) {
        m_score->inputState().setString(std::clamp(tab->string + delta, 0, tab->strings - 1));
        ++m_paintRevision;
    }
}

bool ScoreSession::enterTabFret(int fret)
{
    const auto tab = tabInput();
    if (!tab || fret < 0 || fret > tab->maxFret) {
        return false;
    }
    auto& input = m_score->inputState();
    const auto* staff = input.staff();
    const auto* data = staff->part()->stringData(input.tick(), input.staffIdx());
    const int pitch = data->getPitch(tab->string, fret, staff, input.tick());
    if (pitch < 0 || pitch > 127) {
        return false;
    }
    return edit("Enter note", [&] {
        input.setRest(false);
        input.setString(tab->string);
        // Desktop digit entry concatenates digits on existing frets. A touch
        // picker supplies the entire fret at once, so update an occupied
        // string directly (including all linked notation notes).
        if (auto* cr = input.cr(); cr && cr->isChord()) {
            for (auto* note : toChord(cr)->notes()) {
                if (note->string() == tab->string) {
                    if (note->fret() != fret) {
                        m_score->undoChangeFretting(note, pitch, tab->string, fret,
                                                   note->tpc1default(pitch), note->tpc2default(pitch));
                    }
                    m_score->select(note, SelectType::SINGLE);
                    return;
                }
            }
        }
        m_score->cmdAddFret(fret);
    });
}

void ScoreSession::advanceTabInput()
{
    if (const auto tab = tabInput()) {
        auto& input = m_score->inputState();
        input.moveToNextInputPos();
        input.setString(tab->string);
        ++m_paintRevision;
    }
}

void ScoreSession::enterPanelPitch(int pitch, size_t page, bool percussion)
{
    if (!m_score || m_score->readOnly() || pitch < 0 || pitch > 127
        || (!m_score->noteEntryMode() && !startNoteInput(NoteEntryMethod::BY_NOTE_NAME, page))) {
        return;
    }
    auto& input = m_score->inputState();
    if (!input.isValid() || input.usingNoteEntryMethod(NoteEntryMethod::RHYTHM)) {
        return;
    }
    const auto* drums = input.drumset();
    if (percussion != (drums != nullptr) || (drums && !drums->isValid(pitch))) {
        return;
    }
    enterPitchAtCursor(pitch, !percussion, false);
}

void ScoreSession::enterPitchAtCursor(int pitch, bool writtenPitch, bool chord)
{
    auto& input = m_score->inputState();
    const auto* drums = input.drumset();
    if (drums) {
        if (!drums->isValid(pitch)) {
            return;
        }
        input.setDrumNote(pitch);
        input.setVoice(drums->voice(pitch));
    }
    auto value = m_score->noteVal(pitch, input.staffIdx(), writtenPitch);
    if (drums) {
        value.headGroup = drums->noteHead(pitch);
    }
    if (input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION)) {
        auto notes = chord ? input.notes() : NoteValList {};
        if (std::none_of(notes.begin(), notes.end(), [&](const NoteVal& note) { return note.pitch == value.pitch; })) {
            notes.push_back(value);
        }
        input.setNotes(notes);
        input.setRest(false);
        ++m_paintRevision;
        return;
    }
    edit(drums ? "Enter percussion note" : "Enter note at keyboard", [&] {
        if (!input.usingNoteEntryMethod(NoteEntryMethod::TIMEWISE) || chord) {
            m_score->addPitch(value, chord);
            return;
        }
        input.setRest(false);
        if (input.staff()->isTabStaff(input.tick())) {
            auto* staff = input.staff();
            const auto* strings = staff->part()->stringData(input.tick(), input.staffIdx());
            int string = -1, fret = -1;
            if (strings && strings->convertPitch(value.pitch, staff, input.tick(), &string, &fret)) {
                const int line = staff->staffType(input.tick())->physStringToVisual(string);
                const Position position { .segment = input.segment(), .staffIdx = input.staffIdx(), .line = line, .fret = fret, .pos = {} };
                m_score->insertChordByInsertingTime(position);
            }
            return;
        }
        int staffPitch = pitch;
        if (!drums && !writtenPitch && !m_score->style().styleB(Sid::concertPitch)) {
            staffPitch -= input.staff()->part()->instrument(input.tick())->transpose().chromatic;
        }
        const int tpc = pitch2tpc(staffPitch, input.staff()->key(input.tick()), Prefer::NEAREST);
        const int line = drums ? drums->line(pitch) : relStep(staffPitch, tpc, input.staff()->clef(input.tick()));
        const auto accidental = input.accidentalType();
        if (!drums) {
            input.setAccidentalType(Accidental::value2subtype(tpc2alter(tpc)));
        }
        const Position position { .segment = input.segment(), .staffIdx = input.staffIdx(), .line = line, .pos = {} };
        m_score->insertChordByInsertingTime(position);
        input.setAccidentalType(accidental);
    });
}

void ScoreSession::midiNote(int pitch, int velocity)
{
    if (!m_score || m_score->readOnly() || pitch < 0 || pitch > 127) {
        return;
    }
    auto& held = m_score->activeMidiPitches();
    if (!velocity) {
        held.remove_if([pitch](const MidiInputEvent& event) { return event.pitch == pitch; });
        return;
    }
    const auto& input = m_score->inputState();
    if (!input.noteEntryMode() || !input.isValid() || input.usingNoteEntryMethod(NoteEntryMethod::RHYTHM)
        || (input.drumset() && !input.drumset()->isValid(pitch))) {
        return;
    }
    held.remove_if([pitch](const MidiInputEvent& event) { return event.pitch == pitch; });
    const bool chord = !held.empty();
    enterPitchAtCursor(pitch, false, chord);
    held.push_back({ pitch, chord, velocity });
}

void ScoreSession::clearMidiNotes()
{
    if (m_score) {
        m_score->activeMidiPitches().clear();
    }
}

bool ScoreSession::holdsMidiNotes() const
{
    return m_score && !m_score->activeMidiPitches().empty();
}

std::shared_ptr<const ScorePlayback> ScoreSession::auditionNotes(std::optional<int> pitch, int velocity, int durationMs) const
{
    if (!m_score || !m_score->nstaves()) {
        return {};
    }
    const auto& input = m_score->inputState();
    const auto* selected = m_score->selection().element();
    const auto* note = selected && selected->isNote() ? toNote(selected) : nullptr;
    const auto* staff = pitch && input.isValid() ? input.staff() : note ? note->staff()
                        : input.isValid() ? input.staff() : selected ? selected->staff() : nullptr;
    const auto tick = pitch && input.isValid() ? input.tick() : note ? note->tick() : input.isValid() ? input.tick() : Fraction(0, 1);
    const auto* instrument = (staff ? staff : m_score->staff(0))->part()->instrument(tick);
    const auto* channel = instrument ? instrument->channel(0) : nullptr;
    if (!channel) {
        return {};
    }
    std::vector<int> pitches;
    if (pitch) {
        pitches.push_back(*pitch);
    } else if (input.noteEntryMode() && input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION)) {
        for (const auto& value : input.notes()) {
            pitches.push_back(value.pitch);
        }
    } else if (note) {
        pitches.push_back(note->ppitch());
    }
    if (pitches.empty()) {
        return {};
    }
    auto playback = std::make_shared<ScorePlayback>();
    playback->trackNames.push_back("Preview");
    playback->trackIds.push_back((staff ? staff : m_score->staff(0))->part()->id().toUint64());
    playback->channels.push_back({ channel->bank(), channel->program(), 100, 64, 0, 0, 0 });
    for (int value : pitches) {
        if (value >= 0 && value <= 127) {
            playback->events.push_back({ 0., 0, PlaybackEvent::Type::Note, value, std::clamp(velocity, 1, 127) });
        }
    }
    if (playback->events.empty()) {
        return {};
    }
    const double duration = std::clamp(durationMs, 50, 2000) / 1000.;
    const size_t count = playback->events.size();
    for (size_t i = 0; i < count; ++i) {
        playback->events.push_back({ duration, 0, PlaybackEvent::Type::Note, playback->events[i].dataA, 0 });
    }
    playback->durationSeconds = duration + .03;
    return playback;
}

std::vector<int> ScoreSession::mouseSelectionPitches() const
{
    std::vector<int> pitches;
    if(m_score)for(const auto* e:m_score->selection().elements())if(e->isNote())pitches.push_back(toNote(e)->ppitch());
    return pitches;
}

// Preview each actual selected/dragged note with its instrument channel,
// unlike the old single-note-only audition path. Duplicate sounding pitches
// on the same channel share one note-on/off to avoid stuck preview notes.
std::shared_ptr<const ScorePlayback> ScoreSession::auditionMouseSelection(int durationMs) const
{
    if(!m_score)return {};
    auto playback=std::make_shared<ScorePlayback>();
    std::map<uint64_t,size_t> tracks;
    std::map<std::tuple<uint64_t,int,int>,size_t> channels;
    std::set<std::pair<size_t,int>> played;
    for(const auto* item:m_score->selection().elements()){
        if(!item->isNote())continue;
        const auto* note=toNote(item);const auto* staff=note->staff();if(!staff)continue;
        const auto* instrument=staff->part()->instrument(note->tick());const auto* channel=instrument?instrument->channel(0):nullptr;
        const int pitch=note->ppitch();if(!channel||pitch<0||pitch>127)continue;
        const auto id=staff->part()->id().toUint64();
        auto [trackIt,newTrack]=tracks.emplace(id,playback->trackIds.size());
        if(newTrack){playback->trackNames.push_back("Preview");playback->trackIds.push_back(id);}
        const auto key=std::make_tuple(id,channel->bank(),channel->program());
        auto [channelIt,newChannel]=channels.emplace(key,playback->channels.size());
        const auto index=channelIt->second;
        if(newChannel)playback->channels.push_back({channel->bank(),channel->program(),100,64,0,0,trackIt->second});
        if(played.emplace(index,pitch).second)playback->events.push_back({0.,index,PlaybackEvent::Type::Note,pitch,90});
    }
    if(playback->events.empty())return {};
    const double duration=std::clamp(durationMs,50,2000)/1000.;
    const size_t count=playback->events.size();
    for(size_t i=0;i<count;++i)playback->events.push_back({duration,playback->events[i].channel,PlaybackEvent::Type::Note,playback->events[i].dataA,0});
    playback->durationSeconds=duration+.03;return playback;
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
        if (m_score->noteEntryMode()) {
            m_score->cmdAddTie();
        } else {
            m_score->cmdToggleTie();
        }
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
    auto* last = m_score->selection().lastChordRest();
    if (input.noteEntryMode() || last == first || (last && last->tick() <= first->tick())) {
        last = nullptr;
    }
    edit("Add slur", [&] {
        Slur* slur = first->slur(last);
        if (!slur || slur->slurDirection() != DirectionV::AUTO) {
            slur = m_score->addSlur(first, last, nullptr);
        }
        if (input.noteEntryMode()) {
            input.setSlur(slur);
        }
    });
}

bool ScoreSession::canAddTuplet() const
{
    const auto* input = inputState();
    return canChangeLayout() && ((input && input->noteEntryMode() && input->isValid()) || m_score->selection().firstChordRest());
}

bool ScoreSession::addTuplet(int numerator, int denominator)
{
    if (!canAddTuplet() || numerator < 2 || numerator > 99 || denominator < 0 || denominator > 99
        || numerator == denominator) {
        return false;
    }
    InputState& input = m_score->inputState();
    if (!input.noteEntryMode() && m_score->getSelectedChordRests().empty()) {
        return false;
    }
    bool created = false;
    edit("Add tuplet", [&] {
        const auto add = [&](ChordRest* chord) {
            if (!chord || chord->isGrace() || chord->measure()->isMMRest()
                || (chord->isChord() && toChord(chord)->isTrillCueNote())) {
                return;
            }
            const auto duration = chord->ticks().reduced();
            if ((!duration.positive() || duration.isZero()) || (duration.denominator() & (duration.denominator() - 1))) {
                return;
            }
            const int divisor = denominator ? denominator : Tuplet::computeTupletDenominator(numerator, duration);
            if (divisor > 0 && TDuration::isValid(duration / divisor)) {
                created |= m_score->addTuplet(chord, Fraction(numerator, divisor),
                                             TupletNumberType::SHOW_NUMBER, TupletBracketType::AUTO_BRACKET) != nullptr;
            }
        };
        if (input.noteEntryMode()) {
            const auto duration = input.ticks().reduced();
            if ((!duration.positive() || duration.isZero()) || (duration.denominator() & (duration.denominator() - 1))) {
                return;
            }
            const int divisor = denominator ? denominator : Tuplet::computeTupletDenominator(numerator, duration);
            if (divisor <= 0 || !TDuration::isValid(duration / divisor)) {
                return;
            }
            m_score->expandVoice();
            if (auto* chord = input.cr(); chord && !chord->isGrace() && !chord->measure()->isMMRest()) {
                m_score->changeCRlen(chord, input.duration());
                add(input.cr());
            }
        } else {
            for (auto* chord : m_score->getSelectedChordRests()) {
                add(chord);
            }
        }
    });
    return created;
}

void ScoreSession::addGraceNote(NoteType type)
{
    int denominator;
    switch (type) {
    case NoteType::GRACE4: denominator = 1; break;
    case NoteType::ACCIACCATURA: case NoteType::APPOGGIATURA: case NoteType::GRACE8_AFTER: denominator = 2; break;
    case NoteType::GRACE16: case NoteType::GRACE16_AFTER: denominator = 4; break;
    case NoteType::GRACE32: case NoteType::GRACE32_AFTER: denominator = 8; break;
    default: return;
    }
    edit("Add grace note", [&] { m_score->cmdAddGrace(type, Constants::DIVISION / denominator); });
}

void ScoreSession::setBeamMode(BeamMode mode)
{
    if (mode >= BeamMode::AUTO && mode <= BeamMode::END) {
        edit("Set beam type", [&] { m_score->cmdSetBeamMode(mode); });
    }
}

void ScoreSession::toggleLaissezVibrer()
{
    if (canChangeLayout() && hasSelectedNote()) {
        m_score->cmdToggleLaissezVib();
        ++m_paintRevision;
        m_playbackEvents.reset();
    }
}

void ScoreSession::togglePartialTie(bool outgoing)
{
    if (!canChangeLayout() || !hasSelectedNote()) {
        return;
    }
    const auto notes = Score::cmdTieNoteList(m_score->selection(), m_score->noteEntryMode());
    edit(outgoing ? "Toggle outgoing partial tie" : "Toggle incoming partial tie", [&] {
        for (auto* note : notes) {
            auto* existing = outgoing ? note->tieFor() : note->tieBack();
            if (existing) {
                if (existing->isPartialTie()) {
                    m_score->undoRemoveElement(existing);
                }
                continue;
            }
            auto* tie = Factory::createPartialTie(note);
            tie->setParent(note);
            tie->setTick(note->tick());
            tie->setTicks(note->chord()->ticks());
            if (outgoing) {
                tie->setStartNote(note);
            } else {
                tie->setEndNote(note);
            }
            m_score->undoAddElement(tie);
        }
    });
}

std::optional<double> ScoreSession::realtimeIntervalMs() const
{
    const auto* input = inputState();
    if (!canChangeLayout() || !input || !input->noteEntryMode() || !input->isValid()
        || (!input->usingNoteEntryMethod(NoteEntryMethod::REALTIME_AUTO) && !input->usingNoteEntryMethod(NoteEntryMethod::REALTIME_MANUAL))) {
        return {};
    }
    const double beatsPerSecond = m_score->tempo(input->tick()).val;
    if (beatsPerSecond <= 0. || !std::isfinite(beatsPerSecond)) {
        return {};
    }
    return std::clamp(1000. * input->ticks().ticks() / (Constants::DIVISION * beatsPerSecond), 30., 12000.);
}

void ScoreSession::advanceRealtime()
{
    if (realtimeIntervalMs()) {
        edit("Advance real-time input", [&] { m_score->realtimeAdvance(false); });
    }
}

namespace {
std::pair<Measure*, Measure*> selectedMeasures(Score& score)
{
    const auto& selection = score.selection();
    auto* start = selection.startMeasureBase();
    auto* end = selection.endMeasureBase();
    if (!start || !end || !start->isMeasure() || !end->isMeasure()) {
        return {};
    }
    auto* first = toMeasure(start);
    auto* last = toMeasure(end);
    return { first->isMMRest() ? first->mmRestFirst() : first, last->isMMRest() ? last->mmRestLast() : last };
}
}

bool ScoreSession::canEditMeasures(MeasureEdit command) const
{
    if (!canChangeLayout() || !m_score->firstMeasure()) {
        return false;
    }
    const auto& selection = m_score->selection();
    const auto* element = selection.element();
    const auto [first, last] = selectedMeasures(*m_score);
    switch (command) {
    case MeasureEdit::Append: case MeasureEdit::InsertAtStart: return true;
    case MeasureEdit::InsertBefore: case MeasureEdit::InsertAfter: return first && last;
    case MeasureEdit::Delete: return first && last && (first != m_score->firstMeasure() || last != m_score->lastMeasure());
    case MeasureEdit::DeleteTime: {
        if (element && element->isBarLine()) {
            const auto* segment = toBarLine(element)->segment();
            return segment && segment->isEndBarLineType() && segment->measure()->nextMeasure();
        }
        const auto start = m_score->firstMeasure()->tick();
        const auto end = m_score->lastMeasure()->endTick();
        if (selection.isRange()) {
            return selection.tickStart() > start || selection.tickEnd() < end;
        }
        const ChordRest* chord = element && element->isNote() ? toNote(element)->chord()
                                 : element && element->isChordRest() ? toChordRest(element) : nullptr;
        return chord && !chord->isGrace() && (chord->tick() > start || chord->endTick() < end);
    }
    case MeasureEdit::Split: {
        const ChordRest* chord = element && element->isNote() ? toNote(element)->chord()
                            : element && element->isChordRest() ? toChordRest(element) : nullptr;
        return first && chord && !chord->isGrace() && chord->tick() > first->tick() && chord->tick() < first->endTick();
    }
    case MeasureEdit::Join: return selection.isRange() && first && last && first != last;
    }
    return false;
}

bool ScoreSession::editMeasures(MeasureEdit command, int count)
{
    if (!canEditMeasures(command) || count < 1 || count > 256) {
        return false;
    }
    const auto [first, last] = selectedMeasures(*m_score);
    const auto* chord = m_score->selection().firstChordRest();
    endNoteInput();
    switch (command) {
    case MeasureEdit::Append: case MeasureEdit::InsertBefore: case MeasureEdit::InsertAfter: case MeasureEdit::InsertAtStart: {
        Measure* before = nullptr;
        if (command == MeasureEdit::InsertAtStart) {
            before = m_score->firstMeasure();
        } else if (command == MeasureEdit::InsertBefore) {
            before = first;
        } else if (command == MeasureEdit::InsertAfter) {
            before = last->nextMeasure();
        }
        Score::InsertMeasureOptions options;
        options.moveSignaturesClef = command != MeasureEdit::InsertAfter;
        return edit(command == MeasureEdit::Append ? "Append measures" : "Insert measures", [&] {
            for (int i = 0; i < count; ++i) {
                if (!m_score->insertMeasure(ElementType::MEASURE, before, options)) {
                    break;
                }
            }
        });
    }
    case MeasureEdit::Delete:
        return edit("Delete measures", [&] {
            m_score->select(first, SelectType::SINGLE);
            m_score->select(last, SelectType::RANGE);
            m_score->cmdTimeDelete();
        });
    case MeasureEdit::DeleteTime:
        return edit("Delete time", [&] { m_score->cmdTimeDelete(); });
    case MeasureEdit::Split:
        return chord && edit("Split measure", [&] { SplitJoinMeasure::splitMeasure(m_masterScore.get(), chord->tick()); });
    case MeasureEdit::Join:
        return edit("Join measures", [&] { SplitJoinMeasure::joinMeasures(m_masterScore.get(), first->tick(), last->tick()); });
    }
    return false;
}

bool ScoreSession::toggleRepeatBarline(bool start)
{
    if (!canChangeLayout()) {
        return false;
    }
    const auto [first, last] = selectedMeasures(*m_score);
    auto* measure = start ? first : last;
    if (!measure) {
        return false;
    }
    const auto type = start ? BarLineType::START_REPEAT : BarLineType::END_REPEAT;
    const auto property = start ? Pid::REPEAT_START : Pid::REPEAT_END;
    const bool removing = start ? measure->repeatStart() : measure->repeatEnd();
    if (!removing) {
        for (staff_idx_t staff = 0; staff < m_score->nstaves(); ++staff) {
            if (start ? measure->isMeasureRepeatGroupWithPrevM(staff) : measure->isMeasureRepeatGroupWithNextM(staff)) {
                return false;
            }
        }
    }
    return edit(removing ? "Remove repeat barline" : "Add repeat barline", [&] {
        if (removing) {
            for (auto* score : m_score->scoreList()) {
                if (auto* linked = score->tick2measure(measure->tick())) {
                    linked->undoChangeProperty(property, false);
                }
            }
        } else {
            auto* line = Factory::createBarLine(m_score->dummy()->segment());
            line->setBarLineType(type);
            EditData data;
            data.track = 0;
            data.dropElement = line;
            measure->drop(data);
        }
    });
}

bool ScoreSession::addEnding(int pass, bool open)
{
    if (!canChangeLayout() || pass < 1 || pass > 99) {
        return false;
    }
    const auto [first, last] = selectedMeasures(*m_score);
    if (!first || !last || last->endTick() <= first->tick()) {
        return false;
    }
    return edit("Add volta", [&] {
        auto* volta = Factory::createVolta(m_score->dummy());
        volta->setVoltaType(open ? Volta::Type::OPEN : Volta::Type::CLOSED);
        volta->setText(String::number(pass) + u".");
        volta->setEndings({ pass });
        volta->setTick(first->tick());
        volta->setTick2(last->endTick());
        volta->setTrack(0);
        volta->setTrack2(0);
        m_score->undoAddElement(volta, true);
    });
}

bool ScoreSession::addMarker(MarkerType type)
{
    if (!canChangeLayout() || type >= MarkerType::USER) {
        return false;
    }
    const auto [first, last] = selectedMeasures(*m_score);
    if (!first) {
        return false;
    }
    return edit("Add repeat marker", [&] {
        auto* marker = Factory::createMarker(first);
        marker->setParent(first);
        marker->setMarkerType(type);
        marker->styleChanged();
        marker->setTrack(0);
        m_score->undoAddElement(marker);
    });
}

bool ScoreSession::addJump(JumpType type)
{
    if (!canChangeLayout() || type >= JumpType::USER) {
        return false;
    }
    const auto [first, last] = selectedMeasures(*m_score);
    if (!last) {
        return false;
    }
    return edit("Add repeat jump", [&] {
        auto* jump = Factory::createJump(last);
        jump->setParent(last);
        jump->setJumpType(type);
        jump->setTrack(0);
        m_score->undoAddElement(jump);
    });
}

std::optional<String> ScoreSession::selectedRehearsalMark() const
{
    auto* item = m_score ? m_score->selection().element() : nullptr;
    return item && item->isRehearsalMark() ? std::optional(toRehearsalMark(item)->plainText()) : std::nullopt;
}

bool ScoreSession::setRehearsalMark(const String& text, bool changeSelected)
{
    if (!canChangeLayout() || text.empty()) {
        return false;
    }
    if (changeSelected) {
        if (!selectedRehearsalMark()) {
            return false;
        }
        auto* mark = toRehearsalMark(m_score->selection().element());
        if (mark->plainText() == text) {
            return true;
        }
        return edit("Edit rehearsal mark", [&] {
            mark->undoChangeProperty(Pid::TEXT, TextBase::plainToXmlText(text));
        });
    }
    const auto [first, last] = selectedMeasures(*m_score);
    auto* segment = first ? first->first(SegmentType::ChordRest) : nullptr;
    if (!segment) {
        return false;
    }
    return edit("Add rehearsal mark", [&] {
        auto* mark = Factory::createRehearsalMark(segment);
        mark->setParent(segment);
        mark->setTrack(0);
        mark->setPlainText(text);
        m_score->undoAddElement(mark);
    });
}

namespace {
std::pair<EngravingItem*, Pid> selectedRepeatField(Score* score, RepeatField field)
{
    auto* item = score ? score->selection().element() : nullptr;
    if (!item) {
        return { nullptr, Pid::END };
    }
    if (item->isVoltaSegment()) {
        item = toVoltaSegment(item)->volta();
    }
    switch (field) {
    case RepeatField::Text:
        return { item->isMarker() || item->isJump() || item->isVolta() ? item : nullptr,
                 item->isVolta() ? Pid::BEGIN_TEXT : Pid::TEXT };
    case RepeatField::Label: return { item->isMarker() ? item : nullptr, Pid::LABEL };
    case RepeatField::JumpTo: return { item->isJump() ? item : nullptr, Pid::JUMP_TO };
    case RepeatField::PlayUntil: return { item->isJump() ? item : nullptr, Pid::PLAY_UNTIL };
    case RepeatField::ContinueAt: return { item->isJump() ? item : nullptr, Pid::CONTINUE_AT };
    case RepeatField::Endings: return { item->isVolta() ? item : nullptr, Pid::VOLTA_ENDING };
    }
    return { nullptr, Pid::END };
}
}

std::optional<String> ScoreSession::repeatField(RepeatField field) const
{
    const auto [item, property] = selectedRepeatField(m_score, field);
    if (!canChangeLayout() || !item) {
        return {};
    }
    if (property == Pid::TEXT) {
        return toTextBase(item)->plainText();
    }
    if (property != Pid::VOLTA_ENDING) {
        return item->getProperty(property).value<String>();
    }
    String text;
    for (int ending : toVolta(item)->endings()) {
        if (!text.empty()) {
            text += u",";
        }
        text += String::number(ending);
    }
    return text;
}

bool ScoreSession::setRepeatField(RepeatField field, const String& value)
{
    const auto original = repeatField(field);
    if (!original) {
        return false;
    }
    if (*original == value) {
        return true;
    }
    const auto [item, property] = selectedRepeatField(m_score, field);
    if (property == Pid::VOLTA_ENDING) {
        std::vector<int> endings;
        for (const auto& part : value.split(u',')) {
            bool valid = false;
            const auto number = part.toInt(&valid);
            if (!valid || number < 1 || number > 99 || std::find(endings.begin(), endings.end(), number) != endings.end()) {
                return false;
            }
            endings.push_back(number);
        }
        if (endings.empty()) {
            return false;
        }
        std::sort(endings.begin(), endings.end());
        return edit("Edit volta endings", [&] { item->undoChangeProperty(property, PropertyValue(endings)); });
    }
    if ((field == RepeatField::Label || field == RepeatField::JumpTo) && value.empty()) {
        return false;
    }
    const auto text = property == Pid::TEXT ? TextBase::plainToXmlText(value) : value;
    return edit("Edit repeat marking", [&] {
        item->undoChangeProperty(property, text);
        m_score->setPlaylistDirty();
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
    editMeasures(MeasureEdit::Append);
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

bool ScoreSession::paintMouseDynamicSymbol(draw::Painter& painter,const RectF& bounds,int type) const
{
    if(!m_score||type<=int(DynamicType::OTHER)||type>int(DynamicType::FZ)||!bounds.isValid())return false;
    const auto font=m_score->engravingFont();if(!font)return false;
    const auto sym=TConv::symId(static_cast<DynamicType>(type));
    const auto box=font->bbox(sym,1.);if(!box.isValid()||box.width()<=0.||box.height()<=0.)return false;
    const double mag=std::min((bounds.width()-6.)/box.width(),(bounds.height()-8.)/box.height());
    if(mag<=0.)return false;
    font->draw(sym,&painter,mag,bounds.center()-box.center()*mag);
    return true;
}

std::optional<int> ScoreSession::mouseDynamicType() const
{
    const auto* item=m_score?m_score->selection().element():nullptr;
    if(!item||!item->isDynamic())return {};
    return int(toDynamic(item)->dynamicType());
}
bool ScoreSession::mouseChangeDynamic(int type)
{
    if(!canChangeLayout()||!mouseDynamicType()||type<=int(DynamicType::OTHER)||type>int(DynamicType::FZ))return false;
    auto* dynamic=toDynamic(m_score->selection().element());const auto dynType=static_cast<DynamicType>(type);
    edit("Change dynamic",[&]{
        dynamic->undoChangeProperty(Pid::TEXT,Dynamic::dynamicText(dynType));
        dynamic->undoChangeProperty(Pid::DYNAMIC_TYPE,dynType);
        if(dynType>=DynamicType::FP)return;
        dynamic->findAdjacentHairpins();
        if(auto* hp=dynamic->leftHairpin()){
            const auto* other=hp->dynamicSnappedBefore();
            if(other&&other->dynamicType()!=DynamicType::OTHER&&other->dynamicType()<DynamicType::FP&&!hp->isLineType())
                hp->undoChangeProperty(Pid::HAIRPIN_TYPE,int(other->dynamicType()>dynType?HairpinType::DIM_HAIRPIN:HairpinType::CRESC_HAIRPIN));
        }
        if(auto* hp=dynamic->rightHairpin()){
            const auto* other=hp->dynamicSnappedAfter();
            if(other&&other->dynamicType()!=DynamicType::OTHER&&other->dynamicType()<DynamicType::FP&&!hp->isLineType())
                hp->undoChangeProperty(Pid::HAIRPIN_TYPE,int(other->dynamicType()>dynType?HairpinType::CRESC_HAIRPIN:HairpinType::DIM_HAIRPIN));
        }
    });
    return true;
}
bool ScoreSession::mouseToggleDynamicHairpin(bool crescendo)
{
    if(!canChangeLayout()||!mouseDynamicType())return false;
    auto* dynamic=toDynamic(m_score->selection().element());
    dynamic->findAdjacentHairpins();
    const auto type=crescendo?HairpinType::CRESC_HAIRPIN:HairpinType::DIM_HAIRPIN;
    edit("Change hairpin",[&]{
        if(auto* hp=dynamic->rightHairpin()){
            if(hp->hairpinType()==type)m_score->undoRemoveElement(hp);
            else hp->undoChangeProperty(Pid::HAIRPIN_TYPE,int(type));
        }else{
            auto* added=Factory::createHairpin(m_score->dummy()->segment());
            added->setHairpinType(type);m_score->addHairpinToDynamic(added,dynamic);
        }
    });
    return true;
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
