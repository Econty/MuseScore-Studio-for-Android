// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>

#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/figuredbass.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/part.h"
#include "engraving/dom/system.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textbase.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/editfretboarddiagram.h"
#include "engraving/editing/undo.h"

namespace muse::android {
using namespace mu::engraving;

struct ScoreSession::InlineTextEdit {
    EditData editData;
    TextBase* target = nullptr;
    ScoreTextKind kind = ScoreTextKind::Edit;
    String input;
    size_t previousUndoIndex = 0;
    bool created = false;
};

namespace {
TextStyleType styleForText(ScoreTextKind kind)
{
    switch (kind) {
    case ScoreTextKind::Title: return TextStyleType::TITLE;
    case ScoreTextKind::Subtitle: return TextStyleType::SUBTITLE;
    case ScoreTextKind::Composer: return TextStyleType::COMPOSER;
    case ScoreTextKind::Lyricist: return TextStyleType::LYRICIST;
    case ScoreTextKind::Frame: return TextStyleType::FRAME;
    case ScoreTextKind::System: return TextStyleType::SYSTEM;
    case ScoreTextKind::Staff: return TextStyleType::STAFF;
    case ScoreTextKind::Expression: return TextStyleType::EXPRESSION;
    case ScoreTextKind::Tempo: return TextStyleType::TEMPO;
    case ScoreTextKind::Rehearsal: return TextStyleType::REHEARSAL_MARK;
    case ScoreTextKind::Fingering: return TextStyleType::FINGERING;
    case ScoreTextKind::GuitarLeft: return TextStyleType::LH_GUITAR_FINGERING;
    case ScoreTextKind::GuitarRight: return TextStyleType::RH_GUITAR_FINGERING;
    case ScoreTextKind::StringNumber: return TextStyleType::STRING_NUMBER;
    case ScoreTextKind::Sticking: return TextStyleType::STICKING;
    case ScoreTextKind::Lyrics: return TextStyleType::LYRICS_ODD;
    case ScoreTextKind::Chord: return TextStyleType::HARMONY_A;
    case ScoreTextKind::Roman: return TextStyleType::HARMONY_ROMAN;
    case ScoreTextKind::Nashville: return TextStyleType::HARMONY_NASHVILLE;
    default: return TextStyleType::DEFAULT;
    }
}

ChordRest* selectedChord(Score& score)
{
    auto* item = score.selection().element();
    auto* chord = item && item->isLyrics() ? toLyrics(item)->chordRest() : score.selection().firstChordRest();
    return chord && chord->isGrace() ? toChordRest(chord->explicitParent()) : chord;
}

Lyrics* lyricAt(ChordRest* chord, int verse)
{
    if (chord) {
        for (auto* lyric : chord->lyrics()) {
            if (lyric->verse() == verse) {
                return lyric;
            }
        }
    }
    return nullptr;
}

TextBase* existingText(EngravingItem* item)
{
    // Instrument changes use the instrument chooser and store more than a label.
    return item && item->isTextBase() && item->isEditable() && !item->isInstrumentChange() ? toTextBase(item) : nullptr;
}

ScoreTextKind textKind(const TextBase& text, ScoreTextKind requested)
{
    if (text.isLyrics()) {
        return ScoreTextKind::Lyrics;
    }
    if (text.isFiguredBass()) {
        return ScoreTextKind::FiguredBass;
    }
    if (text.isHarmony()) {
        const auto type = toHarmony(&text)->harmonyType();
        return type == HarmonyType::ROMAN ? ScoreTextKind::Roman
               : type == HarmonyType::NASHVILLE ? ScoreTextKind::Nashville : ScoreTextKind::Chord;
    }
    return requested;
}

// Android selection offsets count UTF-16 code units. TextCursor columns count Unicode characters per line.
std::pair<size_t, size_t> cursorCoords(const TextBase& text, const String& input, size_t offset)
{
    offset = std::min(offset, input.size());
    size_t row = 0, column = 0;
    for (size_t index = 0; index < offset; ++index) {
        if (input[index] == u'\n') {
            ++row;
            column = 0;
        } else if (!Char(input[index]).isHighSurrogate()) {
            ++column;
        }
    }
    const auto& blocks = text.ldata()->blocks;
    if (blocks.empty()) {
        return { 0, 0 };
    }
    row = std::min(row, blocks.size() - 1);
    return { row, std::min(column, blocks[row].columns()) };
}

size_t cursorOffset(const String& input, size_t row, size_t column)
{
    size_t offset = 0;
    while (offset < input.size() && row > 0) {
        if (input[offset++] == u'\n') {
            --row;
        }
    }
    while (offset < input.size() && input[offset] != u'\n' && column > 0) {
        if (!Char(input[offset++]).isHighSurrogate()) {
            --column;
        }
    }
    return offset;
}

void selectTextRange(TextBase& text, const String& input, size_t start, size_t end)
{
    const auto [anchorRow, anchorColumn] = cursorCoords(text, input, start);
    const auto [row, column] = cursorCoords(text, input, end);
    auto* cursor = text.cursor();
    cursor->setRow(row);
    cursor->setColumn(column);
    cursor->setSelectLine(anchorRow);
    cursor->setSelectColumn(anchorColumn);
    cursor->updateCursorFormat();
}

std::pair<size_t, size_t> changedRange(const String& before, const String& after)
{
    size_t prefix = 0;
    while (prefix < std::min(before.size(), after.size()) && before[prefix] == after[prefix]) {
        ++prefix;
    }
    if (prefix && ((prefix < before.size() && Char(before[prefix]).isLowSurrogate())
                   || (prefix < after.size() && Char(after[prefix]).isLowSurrogate()))) {
        --prefix;
    }
    size_t tail = 0;
    while (tail < std::min(before.size(), after.size()) - prefix
           && before[before.size() - tail - 1] == after[after.size() - tail - 1]) {
        ++tail;
    }
    if (tail && (Char(before[before.size() - tail]).isLowSurrogate() || Char(after[after.size() - tail]).isLowSurrogate())) {
        --tail;
    }
    return { prefix, tail };
}
}

bool ScoreSession::canEditScoreText() const
{
    return canChangeLayout() && existingText(m_score->selection().element());
}

bool ScoreSession::canAddScoreText(ScoreTextKind kind) const
{
    if (!canChangeLayout() || !m_score->firstMeasure()) {
        return false;
    }
    auto* item = m_score->selection().element();
    switch (kind) {
    case ScoreTextKind::Edit:
        return canEditScoreText() || (item && item->isFretDiagram() && !toFretDiagram(item)->isInFretBox() && toFretDiagram(item)->harmony());
    case ScoreTextKind::Title: case ScoreTextKind::Subtitle: case ScoreTextKind::Composer: case ScoreTextKind::Lyricist: return true;
    case ScoreTextKind::Frame: return item && item->isBox() && !item->isFBox();
    case ScoreTextKind::Fingering: case ScoreTextKind::GuitarLeft: case ScoreTextKind::GuitarRight: case ScoreTextKind::StringNumber:
        return item && item->isNote() && (!item->staff()->isTabStaff(item->tick()) || item->staff()->staffType(item->tick())->showTabFingering());
    case ScoreTextKind::Chord: case ScoreTextKind::Roman: case ScoreTextKind::Nashville:
        if (item && item->isFretDiagram()) {
            return kind == ScoreTextKind::Chord && !toFretDiagram(item)->isInFretBox();
        }
        break;
    default: break;
    }
    const auto* chord = selectedChord(*m_score);
    return chord && !chord->measure()->isMMRest();
}

bool ScoreSession::beginScoreText(ScoreTextKind kind, int verse)
{
    if (m_inlineText || !canAddScoreText(kind) || verse < 0 || verse >= 32) {
        return false;
    }
    auto* selection = m_score->selection().element();
    auto* chord = selectedChord(*m_score);
    auto* target = kind == ScoreTextKind::Edit ? existingText(selection) : nullptr;
    if ((kind == ScoreTextKind::Edit || kind == ScoreTextKind::Chord) && selection && selection->isFretDiagram()) {
        target = toFretDiagram(selection)->harmony();
    }
    if (kind == ScoreTextKind::Frame && selection && selection->isTBox()) {
        target = toTBox(selection)->text();
    } else if (kind == ScoreTextKind::Lyrics) {
        target = lyricAt(chord, verse);
    } else if (kind >= ScoreTextKind::Title && kind <= ScoreTextKind::Lyricist) {
        target = m_score->getText(styleForText(kind));
    }
    const auto undoIndex = m_score->undoStack()->currentIndex();
    endNoteInput();
    bool created = false;
    if (!target) {
        const bool changed = edit("Add text", [&] {
            if (kind == ScoreTextKind::FiguredBass) {
                auto* figure = FiguredBass::addFiguredBassToSegment(chord->segment(), chord->track(), Fraction(0, 1), &created);
                if (figure && created) {
                    m_score->undoAddElement(figure);
                }
                target = figure;
                return;
            }
            if (kind == ScoreTextKind::Lyrics) {
                auto* lyric = Factory::createLyrics(chord);
                lyric->setParent(chord);
                lyric->setTrack(chord->track());
                lyric->setVerse(verse);
                m_score->undoAddElement(lyric);
                target = lyric;
            } else {
                auto* destination = selection;
                if (!destination || (chord && !destination->isNote() && !destination->isChordRest() && !destination->isFretDiagram()
                                     && !destination->isBox())) {
                    destination = chord;
                }
                target = m_score->addText(styleForText(kind), destination);
                if (target && target->hasVoiceAssignmentProperties() && chord) {
                    target->setInitialTrackAndVoiceAssignment(chord->track(), false);
                }
            }
            created = target != nullptr;
        });
        if (!changed && created) {
            return false;
        }
    }
    if (!target) {
        return false;
    }
    auto session = std::make_shared<InlineTextEdit>();
    session->target = target;
    session->kind = textKind(*target, kind);
    session->created = created;
    session->previousUndoIndex = undoIndex;
    m_score->select(target, SelectType::SINGLE);
    session->editData.element = target;
    target->startEdit(session->editData);
    target->cursor()->moveCursorToEnd();
    session->input = target->plainText();
    m_inlineText = std::move(session);
    ++m_paintRevision;
    return true;
}

std::optional<InlineTextState> ScoreSession::scoreTextState() const
{
    if (!m_inlineText) {
        return {};
    }
    const auto& session = *m_inlineText;
    const auto* cursor = session.target->cursor();
    const auto format = cursor->selectedFragmentsFormat();
    const auto anchor = cursorOffset(session.input, cursor->selectLine(), cursor->selectColumn());
    const auto offset = cursorOffset(session.input, cursor->row(), cursor->column());
    return InlineTextState { session.kind, session.input, std::min(anchor, offset), std::max(anchor, offset),
                             session.target->isLyrics() ? toLyrics(session.target)->verse() : 0,
                             { format.bold(), format.italic(), format.underline(), format.strike(),
                               format.valign() == VerticalAlignment::AlignSuperScript, format.valign() == VerticalAlignment::AlignSubScript } };
}

std::optional<InlineTextPosition> ScoreSession::scoreTextPosition() const
{
    if (!m_inlineText) {
        return {};
    }
    const auto* text = m_inlineText->target;
    if (text->ldata()->blocks.empty()) {
        return {};
    }
    const auto* base = text->findMeasureBase();
    const auto* page = base && base->system() ? base->system()->page() : nullptr;
    const auto& pages = m_score->pages();
    const auto found = std::find(pages.begin(), pages.end(), page);
    if (found == pages.end()) {
        return {};
    }
    const auto rect = text->cursor()->cursorRect().translated(text->pagePos());
    return InlineTextPosition { static_cast<size_t>(found - pages.begin()), rect,
                                text->ldata()->bbox().translated(text->pagePos()).united(rect) };
}

bool ScoreSession::updateScoreText(const String& text, size_t selectionStart, size_t selectionEnd)
{
    if (!m_inlineText || text.size() > 4096 || (!acceptsScoreTextNewlines(m_inlineText->kind) && text.contains(u'\n'))) {
        return false;
    }
    auto& session = *m_inlineText;
    auto& target = *session.target;
    if (text != session.input) {
        const auto [prefix, tail] = changedRange(session.input, text);
        const auto insertion = text.mid(prefix, text.size() - prefix - tail);
        edit("Type score text", [&] {
            if (prefix != session.input.size() - tail) {
                selectTextRange(target, session.input, prefix, session.input.size() - tail);
                target.deleteSelectedText(session.editData);
            } else {
                const auto [row, column] = cursorCoords(target, session.input, prefix);
                auto* cursor = target.cursor();
                if (cursor->row() != row || cursor->column() != column || cursor->hasSelection()) {
                    selectTextRange(target, session.input, prefix, prefix);
                }
            }
            size_t start = 0;
            const auto text = insertion.toStdU16String();
            for (size_t index = 0; index <= text.size(); ++index) {
                if (index == text.size() || text[index] == u'\n') {
                    if (index > start) {
                        target.insertText(session.editData, insertion.mid(start, index - start));
                    }
                    if (index != text.size()) {
                        session.editData.key = Key_Return;
                        target.TextBase::edit(session.editData);
                    }
                    start = index + 1;
                }
            }
        });
        session.input = text;
    }
    const auto state = scoreTextState();
    selectionStart = std::min(selectionStart, text.size());
    selectionEnd = std::min(selectionEnd, text.size());
    if (state->selectionStart != std::min(selectionStart, selectionEnd) || state->selectionEnd != std::max(selectionStart, selectionEnd)) {
        selectTextRange(target, session.input, selectionStart, selectionEnd);
        ++m_paintRevision;
    }
    return true;
}

bool ScoreSession::moveScoreTextCursor(size_t page, const PointF& position, bool extend)
{
    const auto active = scoreTextPosition();
    if (!active || active->page != page || !active->bounds.padded(18.).contains(position)) {
        return false;
    }
    auto* target = m_inlineText->target;
    const auto mode = extend ? TextCursor::MoveMode::KeepAnchor : TextCursor::MoveMode::MoveAnchor;
    const bool moved = target->cursor()->set(position + m_score->pages()[page]->pos(), mode);
    if (moved) {
        ++m_paintRevision;
    }
    return moved;
}

void ScoreSession::changeScoreTextFormat(ScoreTextFormat property)
{
    if (!m_inlineText || property >= ScoreTextFormat::Count) {
        return;
    }
    const auto state = scoreTextState();
    auto* text = m_inlineText->target;
    edit("Format score text", [&] {
        constexpr FontStyle styles[] { FontStyle::Bold, FontStyle::Italic, FontStyle::Underline, FontStyle::Strike };
        const auto index = static_cast<size_t>(property);
        if (index < std::size(styles)) {
            const auto previous = text->getProperty(Pid::FONT_STYLE).toInt();
            text->undoChangeProperty(Pid::FONT_STYLE, previous ^ static_cast<int>(styles[index]), PropertyFlags::UNSTYLED);
        } else {
            const auto align = state->formats[index] ? VerticalAlignment::AlignNormal
                               : property == ScoreTextFormat::Super ? VerticalAlignment::AlignSuperScript : VerticalAlignment::AlignSubScript;
            text->undoChangeProperty(Pid::TEXT_SCRIPT_ALIGN, static_cast<int>(align), PropertyFlags::UNSTYLED);
        }
    });
}

bool ScoreSession::advanceScoreText(ScoreTextAdvance move)
{
    if (!m_inlineText) {
        return false;
    }
    const auto kind = m_inlineText->kind;
    auto* target = m_inlineText->target;
    auto* lyric = target->isLyrics() ? toLyrics(target) : nullptr;
    auto* chord = lyric ? lyric->chordRest() : target->hasParentSegment() ? toSegment(target->explicitParent())->cr(target->track()) : nullptr;
    if (!chord) {
        return false;
    }
    const bool changeVerse = move == ScoreTextAdvance::VerseUp || move == ScoreTextAdvance::VerseDown;
    const int verse = lyric ? lyric->verse() : 0;
    const int nextVerse = verse + (move == ScoreTextAdvance::VerseDown ? 1 : move == ScoreTextAdvance::VerseUp ? -1 : 0);
    if ((changeVerse && !lyric) || nextVerse < 0 || nextVerse >= 32) {
        return false;
    }
    const ChordRestNavigateOptions options { .skipGrace = true, .skipMeasureRepeatRests = true, .disableOverRepeats = true };
    auto* next = changeVerse ? chord : move == ScoreTextAdvance::Previous ? prevChordRest(chord, options) : nextChordRest(chord, options);
    while (next && lyric && !next->isChord() && !changeVerse) {
        next = move == ScoreTextAdvance::Previous ? prevChordRest(next, options) : nextChordRest(next, options);
    }
    if (!next) {
        finishScoreText(true);
        return false;
    }
    auto* source = lyric;
    if (lyric && m_inlineText->input.trimmed().empty()) {
        source = nullptr;
        if (move == ScoreTextAdvance::Melisma || move == ScoreTextAdvance::Hyphen) {
            for (auto* item = prevChordRest(chord, options); item && !source; item = prevChordRest(item, options)) {
                source = lyricAt(item, verse);
            }
        }
    }
    finishScoreText(true);
    if (source && (move == ScoreTextAdvance::Hyphen || move == ScoreTextAdvance::Melisma)) {
        edit(move == ScoreTextAdvance::Hyphen ? "Hyphenate lyrics" : "Extend lyrics", [&] {
            if (move == ScoreTextAdvance::Hyphen) {
                const auto old = source->syllabic();
                source->undoChangeProperty(Pid::SYLLABIC,
                                           static_cast<int>(old == LyricsSyllabic::END || old == LyricsSyllabic::MIDDLE
                                                            ? LyricsSyllabic::MIDDLE : LyricsSyllabic::BEGIN));
                source->undoChangeProperty(Pid::LYRIC_TICKS, Fraction(0, 1));
            } else {
                source->undoChangeProperty(Pid::LYRIC_TICKS, next->tick() - source->tick());
            }
        });
    }
    auto* anchor = next->isChord() ? static_cast<EngravingItem*>(toChord(next)->upNote()) : next;
    m_score->select(anchor, SelectType::SINGLE);
    if (kind == ScoreTextKind::Chord || kind == ScoreTextKind::Roman || kind == ScoreTextKind::Nashville) {
        for (auto* item : next->segment()->annotations()) {
            if (item->isHarmony() && item->track() == next->track() && textKind(*toHarmony(item), kind) == kind) {
                m_score->select(item, SelectType::SINGLE);
                return beginScoreText(ScoreTextKind::Edit);
            }
        }
    }
    if (!beginScoreText(kind, nextVerse)) {
        return false;
    }
    if (source && move == ScoreTextAdvance::Hyphen && m_inlineText->target->isLyrics()) {
        auto* nextLyric = toLyrics(m_inlineText->target);
        if (nextLyric->syllabic() == LyricsSyllabic::SINGLE) {
            edit("Continue lyric syllable", [&] { nextLyric->undoChangeProperty(Pid::SYLLABIC, int(LyricsSyllabic::END)); });
        }
    }
    return true;
}

void ScoreSession::finishScoreText(bool commit)
{
    if (!m_inlineText) {
        return;
    }
    auto session = std::move(m_inlineText);
    auto* text = session->target;
    const auto currentIndex = m_score->undoStack()->currentIndex();
    if (session->created || currentIndex > session->previousUndoIndex) {
        text->endEdit(session->editData);
    } else {
        text->cursor()->endEdit();
        if (text->isHarmony()) {
            toHarmony(text)->setHarmony(session->input);
        } else if (text->isFiguredBass()) {
            toFiguredBass(text)->regenerateText();
        }
        text->triggerLayout();
        m_score->update();
    }
    if (!commit) {
        if (m_score->undoStack()->currentIndex() > session->previousUndoIndex) {
            EditData data;
            while (m_score->undoStack()->currentIndex() > session->previousUndoIndex) {
                m_score->undoRedo(true, &data);
            }
            m_score->undoStack()->cleanRedoStack();
        }
    }
    ++m_paintRevision;
    m_playbackEvents.reset();
}

namespace {
std::vector<DiagramInfo> fretShapes(FretDiagram& diagram)
{
    auto name = diagram.harmonyPlainText();
    if (name.empty() && diagram.segment()) {
        for (const auto* item : diagram.segment()->annotations()) {
            if (item->isHarmony() && item->track() == diagram.track() && toHarmony(item)->harmonyType() == HarmonyType::STANDARD) {
                name = toHarmony(item)->harmonyName();
                break;
            }
        }
    }
    if (name.empty()) {
        return {};
    }
    auto shapes = diagram.patternsFromHarmony(name);
    std::sort(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) {
        return a.diagramPattern < b.diagramPattern;
    });
    shapes.erase(std::unique(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) {
        return a.diagramPattern == b.diagramPattern;
    }), shapes.end());
    return shapes;
}

FBox* selectedFretLegend(Score* score)
{
    auto* item = score && !score->readOnly() ? score->selection().element() : nullptr;
    if (!item) {
        return nullptr;
    }
    auto* frame = item->isFBox() ? item : item->findAncestor(ElementType::FBOX);
    return frame ? toFBox(frame) : nullptr;
}
}

bool ScoreSession::canAddFretDiagram() const
{
    if (!canChangeLayout()) {
        return false;
    }
    const auto* item = m_score->selection().element();
    const auto* chord = selectedChord(*m_score);
    return (item && item->isHarmony() && item->explicitParent() && item->explicitParent()->isSegment())
           || (chord && !chord->measure()->isMMRest());
}

bool ScoreSession::addFretDiagram()
{
    if (!canAddFretDiagram()) {
        return false;
    }
    auto* item = m_score->selection().element();
    auto* chord = selectedChord(*m_score);
    const auto* harmony = item && item->isHarmony() && item->explicitParent() && item->explicitParent()->isSegment() ? toHarmony(item) : nullptr;
    auto* parent = harmony ? toSegment(item->explicitParent()) : chord->segment();
    const auto track = harmony ? harmony->track() : chord->track();
    endNoteInput();
    return edit("Add fretboard diagram", [&] {
        auto* fret = Factory::createFretDiagram(parent);
        fret->setParent(parent);
        fret->setTrack(track);
        if (harmony) {
            fret->updateDiagram(harmony->harmonyName());
        } else if (chord->isChord()) {
            if (const auto* strings = chord->part()->stringData(chord->tick(), chord->staffIdx()); strings && strings->strings()) {
                StringData copy(*strings);
                fret->init(&copy, toChord(chord));
            }
        }
        m_score->undoAddElement(fret);
        m_score->select(fret, SelectType::SINGLE);
    });
}

std::optional<FretDiagramState> ScoreSession::fretDiagramState() const
{
    auto* item = m_score ? m_score->selection().element() : nullptr;
    if (!item || !item->isFretDiagram() || m_score->readOnly()) {
        return {};
    }
    auto* diagram = toFretDiagram(item);
    FretDiagramState state {};
    state.strings = diagram->strings();
    state.frets = diagram->frets();
    state.offset = diagram->fretOffset();
    state.chord = diagram->harmonyPlainText();
    const auto shapes = fretShapes(*diagram);
    if (!shapes.empty()) {
        state.shapeCount = shapes.size();
        const auto pattern = diagram->patternFromDiagram();
        const auto index = std::find_if(shapes.begin(), shapes.end(), [&](const auto& shape) { return shape.diagramPattern == pattern; });
        if (index != shapes.end()) {
            state.shapeIndex = static_cast<size_t>(index - shapes.begin());
        }
    }
    for (int i = 0; i < state.strings; ++i) {
        state.markers.push_back(static_cast<int>(diagram->marker(i).mtype));
    }
    for (const auto& [string, dots] : diagram->dots()) {
        for (const auto& dot : dots) {
            state.dots.push_back({ string, dot.fret, dot.dtype });
        }
    }
    for (const auto& [fret, barre] : diagram->barres()) {
        if (barre.exists()) {
            state.barres.push_back({ barre.startString, barre.endString < 0 ? state.strings - 1 : barre.endString, fret });
        }
    }
    return state;
}

bool ScoreSession::editFretDiagram(FretEdit command, int string, int fret, FretDotType type)
{
    const auto state = fretDiagramState();
    if (!state) {
        return false;
    }
    auto* diagram = toFretDiagram(m_score->selection().element());
    if ((command == FretEdit::Dot || command == FretEdit::Marker || command == FretEdit::Barre)
        && (string < 0 || string >= state->strings || fret < 0 || fret > state->frets)) {
        return false;
    }
    return edit("Edit fretboard diagram", [&] {
        switch (command) {
        case FretEdit::Dot: {
            const bool placed = std::any_of(state->dots.begin(), state->dots.end(), [&](const auto& dot) {
                return dot.string == string && dot.fret == fret && dot.type == type;
            });
            diagram->undoSetFretDot(string, fret, placed, type);
            break;
        }
        case FretEdit::Marker:
            diagram->undoSetFretMarker(string, static_cast<FretMarkerType>((state->markers[string] + 1) % 3));
            break;
        case FretEdit::Barre: diagram->undoSetFretBarre(string, fret); break;
        case FretEdit::Clear: diagram->undoFretClear(); break;
        case FretEdit::Offset: diagram->undoChangeProperty(Pid::FRET_OFFSET, std::clamp(state->offset + string, 0, 24)); break;
        case FretEdit::Strings: diagram->undoChangeProperty(Pid::FRET_STRINGS, std::clamp(state->strings + string, 3, 12)); break;
        case FretEdit::Frets: diagram->undoChangeProperty(Pid::FRET_FRETS, std::clamp(state->frets + string, 3, 8)); break;
        }
    });
}
bool ScoreSession::cycleFretShape()
{
    const auto state = fretDiagramState();
    if (!state || !state->shapeCount) {
        return false;
    }
    auto* diagram = toFretDiagram(m_score->selection().element());
    const auto shapes = fretShapes(*diagram);
    const auto next = state->shapeIndex ? (*state->shapeIndex + 1) % shapes.size() : 0;
    return edit("Change fretboard shape", [&] {
        for (auto* item : diagram->linkList()) {
            auto* linked = toFretDiagram(item);
            linked->score()->undo(new FretDataChange(linked, shapes[next]));
        }
    });
}

StringList ScoreSession::fretLegendOrder() const
{
    const auto* legend = selectedFretLegend(m_score);
    return legend ? legend->diagramsOrder() : StringList();
}

bool ScoreSession::reorderFretLegend(const StringList& order)
{
    auto* legend = selectedFretLegend(m_score);
    if (!legend) {
        return false;
    }
    const auto previous = legend->diagramsOrder();
    if (!std::is_permutation(previous.begin(), previous.end(), order.begin(), order.end())) {
        return false;
    }
    if (previous != order) {
        return edit("Reorder fretboard legend", [&] { legend->undoReorderElements(order); });
    }
    return true;
}

}
