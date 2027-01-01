// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>

#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/figuredbass.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/harmony.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/utils.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/symbol.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/part.h"
#include "engraving/dom/system.h"
#include "engraving/dom/text.h"
#include "engraving/dom/textbase.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/editfretboarddiagram.h"
#include "engraving/editing/undo.h"
#include "engraving/iengravingfont.h"
#include "engraving/types/symnames.h"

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
    case ScoreTextKind::Dynamic: return TextStyleType::DYNAMICS;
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
    if (text.isDynamic()) return ScoreTextKind::Dynamic;
    if (text.isFiguredBass()) {
        return ScoreTextKind::FiguredBass;
    }
    if (text.isHarmony()) {
        const auto type = toHarmony(&text)->harmonyType();
        return type == HarmonyType::ROMAN ? ScoreTextKind::Roman
               : type == HarmonyType::NASHVILLE ? ScoreTextKind::Nashville : ScoreTextKind::Chord;
    }
    if(requested==ScoreTextKind::Edit){
        switch(text.textStyleType()){
        case TextStyleType::FINGERING:return ScoreTextKind::Fingering;
        case TextStyleType::LH_GUITAR_FINGERING:return ScoreTextKind::GuitarLeft;
        case TextStyleType::RH_GUITAR_FINGERING:return ScoreTextKind::GuitarRight;
        case TextStyleType::STRING_NUMBER:return ScoreTextKind::StringNumber;
        case TextStyleType::STICKING:return ScoreTextKind::Sticking;
        default:break;
        }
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
    case ScoreTextKind::Dynamic:
        return item&&(item->isDynamic()||item->isNote()||item->isRest());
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
    auto* target = kind == ScoreTextKind::Edit || (kind==ScoreTextKind::Dynamic&&selection&&selection->isDynamic())
        ? existingText(selection) : nullptr;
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
    return startScoreTextEdit(target,kind,created,undoIndex);
}

// Original Ctrl+D on an edited hairpin endpoint: snap/select an existing
// dynamic/expression, otherwise create a real dynamic on the exact end tick.
namespace {
void flipAdjacentHairpins(Dynamic* selected)
{
    if(!selected||selected->dynamicType()==DynamicType::OTHER||selected->dynamicType()>=DynamicType::FP)return;
    selected->findAdjacentHairpins();
    const auto valid=[](const Dynamic* d){return d&&d->dynamicType()!=DynamicType::OTHER&&d->dynamicType()<DynamicType::FP;};
    if(auto* hp=selected->leftHairpin();hp&&!hp->isLineType())if(const auto* start=hp->dynamicSnappedBefore();valid(start))
        hp->undoChangeProperty(Pid::HAIRPIN_TYPE,int(start->dynamicType()>selected->dynamicType()?HairpinType::DIM_HAIRPIN:HairpinType::CRESC_HAIRPIN));
    if(auto* hp=selected->rightHairpin();hp&&!hp->isLineType())if(const auto* end=hp->dynamicSnappedAfter();valid(end))
        hp->undoChangeProperty(Pid::HAIRPIN_TYPE,int(end->dynamicType()>selected->dynamicType()?HairpinType::CRESC_HAIRPIN:HairpinType::DIM_HAIRPIN));
}
}
bool ScoreSession::beginHairpinGripDynamic(int grip)
{
    if(!m_score||m_score->readOnly()||m_inlineText)return false;
    auto* element=m_score->selection().element();if(!element||!element->isHairpinSegment())return false;
    if(grip!=int(Grip::START)&&grip!=int(Grip::END))return true;
    auto* segment=toHairpinSegment(element);auto* hairpin=segment->hairpin();
    const bool start=grip==int(Grip::START);
    if(auto* existing=start?segment->findElementToSnapBefore():segment->findElementToSnapAfter()){
        m_score->select(existing,SelectType::SINGLE);++m_paintRevision;
        if(existing->isDynamic())edit("Change hairpin type",[&]{flipAdjacentHairpins(toDynamic(existing));});
        return true;
    }
    const auto tick=start?hairpin->tick():hairpin->tick2();const auto track=start?hairpin->track():hairpin->track2();
    const auto assignment=hairpin->voiceAssignment();auto* measure=m_score->tick2measure(tick);if(!measure)return true;
    const auto undoIndex=m_score->undoStack()->currentIndex();Dynamic* dynamic=nullptr;
    const bool changed=edit("Add dynamic",[&]{
        auto* dest=measure->undoGetChordRestOrTimeTickSegment(tick);if(!dest)return;
        dynamic=Factory::createDynamic(dest);dynamic->setParent(dest);dynamic->setTrack(track);dynamic->setVoiceAssignment(assignment);m_score->undoAddElement(dynamic);
    });
    if(changed&&dynamic)startScoreTextEdit(dynamic,ScoreTextKind::Dynamic,true,undoIndex);
    return true;
}

bool ScoreSession::startScoreTextEdit(TextBase* target,ScoreTextKind kind,bool created,size_t undoIndex)
{
    if(!target||m_inlineText)return false;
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

bool ScoreSession::keyboardScoreTextSpecial(int key,DesktopElementModifiers modifiers,bool keypad)
{
    if(!m_inlineText||!canChangeLayout())return false;
    auto& session=*m_inlineText;
    auto& ed=session.editData;
    ed.key=key;
    ed.modifiers=NoModifier;
    if(modifiers.shift)ed.modifiers|=ShiftModifier;
    if(modifiers.ctrl)ed.modifiers|=ControlModifier;
    if(modifiers.alt)ed.modifiers|=AltModifier;
    if(modifiers.meta)ed.modifiers|=MetaModifier;
    if(keypad)ed.modifiers|=KeypadModifier;
    ed.s.clear();
    if(!session.target->isEditAllowed(ed))return false;
    // Preserve the original engraver's musical symbol and hex-input code,
    // including Ctrl+Shift+Z as dynamic-z instead of global redo.
    bool consumed=false;
    edit("Type score text",[&]{consumed=session.target->edit(ed);});
    session.input=session.target->plainText();
    return consumed;
}

bool ScoreSession::finishScoreTextHex()
{
    if(!m_inlineText||!m_inlineText->target->inHexState())return false;
    auto& session=*m_inlineText;
    edit("Type score text",[&]{session.target->endHexState(session.editData);});
    session.input=session.target->plainText();
    ++m_paintRevision;return true;
}

bool ScoreSession::undoRedoScoreText(bool undo)
{
    if(!m_inlineText||!m_score||m_score->readOnly())return false;
    auto& session=*m_inlineText;
    auto* stack=m_score->undoStack();
    if(undo?stack->canUndo():stack->canRedo()){
        // Original NotationInteraction passes the live EditData. UndoStack
        // prevents undoing earlier actions across the text editing boundary.
        m_score->undoRedo(undo,&session.editData);
        if(session.editData.element==session.target){
            session.input=session.target->plainText();
        }else{
            // The edited target was removed/replaced; never dereference a
            // stale pointer or continue a disconnected edit transaction.
            m_inlineText.reset();
        }
        ++m_paintRevision;m_playbackEvents.reset();
    }
    return true; // even at the boundary, never fall through to score undo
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

bool ScoreSession::mouseSelectTextUnit(bool all)
{
    if(!m_inlineText)return false;
    auto& session=*m_inlineText;
    if(all)selectTextRange(*session.target,session.input,0,session.input.size());
    else session.target->cursor()->selectWord();
    ++m_paintRevision;return true;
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

draw::Font ScoreSession::scoreTextPreviewFont() const
{
    return m_inlineText?m_inlineText->target->font():draw::Font(u"Studio UI",draw::Font::Type::Text);
}

String ScoreSession::scoreTextSymbolGlyph(int code) const
{
    if(!m_score||code<0||code>=int(SymId::lastSym))return {};
    const auto font=m_score->engravingFont();const auto symbol=SymId(code);
    return font&&font->isValid(symbol)?font->toString(symbol):String();
}

bool ScoreSession::insertScoreTextSpecialCharacter(int code,bool scoreSymbol)
{
    if(!m_inlineText||code<0||m_inlineText->input.size()>=4094)return false;
    auto& session=*m_inlineText;
    if(scoreSymbol&&scoreTextSymbolGlyph(code).empty())return false;
    if(!scoreSymbol&&(code<0x20||code>0x10ffff||(code>=0xd800&&code<=0xdfff)))return false;
    const bool changed=edit("Type score text",[&]{
        if(scoreSymbol){
            auto* symbol=Factory::createSymbol(m_score->dummy());symbol->setSym(SymId(code),m_score->engravingFont());
            session.editData.dropElement=symbol;
        }else{
            auto* symbol=Factory::createFSymbol(m_score->dummy());symbol->setCode(char32_t(code));symbol->setFont(session.target->font());
            session.editData.dropElement=symbol;
        }
        // Original special-character palette drop dispatch inserts a ScoreText
        // font fragment for SMuFL, and an ordinary Unicode text fragment otherwise.
        session.target->TextBase::drop(session.editData);
        session.editData.dropElement=nullptr;
    });
    session.input=session.target->plainText();
    return changed;
}

bool ScoreSession::moveScoreTextCursor(ScoreTextCursorMove move,bool extend)
{
    if(!m_inlineText)return false;
    using Op=TextCursor::MoveOperation;
    const Op operations[]{Op::Left,Op::Right,Op::Up,Op::Down,Op::StartOfLine,Op::EndOfLine,Op::Start,Op::End,Op::WordLeft,Op::NextWord};
    const auto index=static_cast<size_t>(move);
    if(index>=std::size(operations))return false;
    const bool moved=m_inlineText->target->cursor()->movePosition(operations[index],extend?TextCursor::MoveMode::KeepAnchor:TextCursor::MoveMode::MoveAnchor);
    if(moved)++m_paintRevision;
    return moved;
}

// Original NotationInteraction::navigateToNearHarmony/navigateToHarmony and
// figured-bass navigation. Timed text may live at an empty ChordRest segment:
// do not substitute the nearest existing note or silently round duration.
bool ScoreSession::advanceTimedScoreText(ScoreTextAdvance move)
{
    if(!m_inlineText)return false;
    auto* old=m_inlineText->target;
    const bool harmony=old->isHarmony(),figured=old->isFiguredBass();
    if(!harmony&&!figured)return false;
    auto* parent=old->explicitParent();
    Segment* segment=parent&&parent->isSegment()?toSegment(parent):parent&&parent->isFretDiagram()?toFretDiagram(parent)->segment():nullptr;
    if(!segment)return false;
    auto* measure=segment->measure();if(!measure)return false;
    const auto tick=segment->tick();
    const auto track=old->track();
    const auto kind=m_inlineText->kind;
    const auto style=old->textStyleType();
    const auto htype=harmony?toHarmony(old)->harmonyType():HarmonyType::STANDARD;
    Fraction targetTick=tick, duration(0,1);
    const bool previous=move==ScoreTextAdvance::Previous||move==ScoreTextAdvance::BeatPrevious;
    const bool near=move==ScoreTextAdvance::Previous||move==ScoreTextAdvance::Next||move==ScoreTextAdvance::NextWord;
    const bool beat=move==ScoreTextAdvance::BeatPrevious||move==ScoreTextAdvance::BeatNext;
    if(move>=ScoreTextAdvance::DurationLonga&&move<=ScoreTextAdvance::Duration64){
        constexpr int fractions[][2]{{4,1},{2,1},{1,1},{1,2},{1,4},{1,8},{1,16},{1,32},{1,64}};
        const auto& f=fractions[int(move)-int(ScoreTextAdvance::DurationLonga)];duration=Fraction(f[0],f[1]);
        targetTick=tick+duration;
        while(measure&&targetTick>=measure->endTick())measure=measure->nextMeasure();
        if(!measure)return false;
    }else if(harmony&&(near||beat)){
        if(previous&&tick==measure->tick()){measure=measure->prevMeasure();if(!measure)return false;}
        const Fraction f=measure->ticks();
        const int divisor=f.numerator()>3&&f.numerator()%3==0&&f.denominator()>4?f.numerator()/3:f.numerator();
        const int perBeat=divisor>0?f.ticks()/divisor:0;if(perBeat<=0)return false;
        const int offset=(tick-measure->tick()).ticks();
        targetTick=measure->tick()+Fraction::fromTicks(((offset+(previous?-1:perBeat))/perBeat)*perBeat);
        auto* candidate=previous?segment->prev1(SegmentType::ChordRest):segment->next1(SegmentType::ChordRest);
        for(;candidate;candidate=previous?candidate->prev1(SegmentType::ChordRest):candidate->next1(SegmentType::ChordRest)){
            if((previous&&candidate->tick()<targetTick)||(!previous&&candidate->tick()>targetTick))break;
            if(candidate->tick()==targetTick)break;
            if(near&&candidate->hasAnnotationOrElement(ElementType::HARMONY,trackZeroVoice(track),trackZeroVoice(track)+VOICES-1)){
                targetTick=candidate->tick();measure=candidate->measure();break;
            }
        }
        if(!previous&&targetTick>=measure->endTick()){measure=measure->nextMeasure();if(!measure)return false;}
    }else if(figured&&near){
        auto* candidate=previous?segment->prev1(SegmentType::ChordRest):segment->next1(SegmentType::ChordRest);
        for(;candidate;candidate=previous?candidate->prev1(SegmentType::ChordRest):candidate->next1(SegmentType::ChordRest)){
            if(candidate->hasAnnotationOrElement(ElementType::FIGURED_BASS,trackZeroVoice(track),trackZeroVoice(track)+VOICES-1))break;
        }
        if(!candidate)return false;
        targetTick=candidate->tick();measure=candidate->measure();
    }else return false;
    // Current empty text may disappear during commit; reacquire the exact
    // destination segment only after that transaction completes.
    finishScoreText(true);
    const auto undoIndex=m_score->undoStack()->currentIndex();
    TextBase* target=nullptr;bool created=false;
    const bool changed=edit(harmony?"Navigate to chord symbol":"Navigate to figured bass",[&]{
        auto* dest=measure->findSegment(SegmentType::ChordRest,targetTick);
        const bool newSegment=!dest;if(!dest)dest=measure->undoGetSegment(SegmentType::ChordRest,targetTick);
        if(!dest)return;
        if(harmony){
            for(auto* item:dest->annotations()){
                auto* candidate=item->isHarmony()?toHarmony(item):item->isFretDiagram()?toFretDiagram(item)->harmony():nullptr;
                if(candidate&&candidate->track()==track&&candidate->textStyleType()==style){target=candidate;break;}
            }
            if(!target){
                auto* h=Factory::createHarmony(m_score->dummy()->segment());h->setScore(m_score);h->setParent(dest);h->setTrack(track);h->setHarmonyType(htype);
                m_score->undoAddElement(h);target=h;created=true;
            }
        }else{
            bool newFigure=false;auto* fb=FiguredBass::addFiguredBassToSegment(dest,track,duration,&newFigure);
            if(fb&&newFigure)m_score->undoAddElement(fb);
            target=fb;created=newFigure;
        }
        created=created||newSegment;
    });
    if(!target||(created&&!changed))return false;
    return startScoreTextEdit(target,kind,created,undoIndex);
}

// Original note-linked fingering/sticking navigation visits every note in
// the chord, grace groups and all voices on the same staff before changing tick.
bool ScoreSession::advanceNearScoreText(bool previous)
{
    if(!m_inlineText)return false;
    auto* old=m_inlineText->target;auto* parent=old->explicitParent();
    if(!parent||!(parent->isNote()||parent->isSegment()))return false;
    const auto kind=m_inlineText->kind;const auto type=old->type();const auto style=old->textStyleType();const auto staff=old->staffIdx();
    const int minTrack=int(trackZeroVoice(old->track())),maxTrack=minTrack+VOICES-1,inc=previous?-1:1;
    EngravingItem* anchor=nullptr;TextBase* existing=nullptr;
    if(parent->isNote()){
        auto* orig=toNote(parent);auto* chord=orig->chord();const auto& notes=chord->notes();
        const auto it=std::find(notes.begin(),notes.end(),orig);
        if(it!=notes.end()){
            if(previous&&std::next(it)!=notes.end())anchor=*std::next(it);
            else if(!previous&&it!=notes.begin())anchor=*std::prev(it);
        }
        const auto group=chord->allGraceChordsOfMainChord();const auto g=std::find(group.begin(),group.end(),chord);
        if(!anchor&&g!=group.end()){
            if(previous&&g!=group.begin())anchor=(*std::prev(g))->notes().front();
            else if(!previous&&std::next(g)!=group.end())anchor=(*std::next(g))->notes().back();
        }
        auto* seg=chord->segment();
        auto* inspect=seg;
        for(int track=int(old->track())+inc;!anchor&&inspect&&(previous?track>=minTrack:track<=maxTrack);track+=inc){
            auto* item=inspect->element(track);if(item&&item->isChord()){
                const auto chords=toChord(item)->allGraceChordsOfMainChord();if(!chords.empty())
                    anchor=previous?chords.back()->notes().front():chords.front()->notes().back();
            }
        }
        while(!anchor&&seg){
            seg=previous?seg->prev1(SegmentType::ChordRest):seg->next1(SegmentType::ChordRest);
            if(!seg)break;
            for(int track=previous?maxTrack:minTrack;previous?track>=minTrack:track<=maxTrack;track+=inc){
                auto* item=seg->element(track);if(item&&item->isChord()){
                    const auto chords=toChord(item)->allGraceChordsOfMainChord();if(!chords.empty())
                        anchor=previous?chords.back()->notes().front():chords.front()->notes().back();
                    if(anchor)break;
                }
            }
        }
        if(anchor&&anchor->isNote())for(auto* item:toNote(anchor)->el()){
            if(item->type()==type&&item->isTextBase()&&toTextBase(item)->textStyleType()==style){existing=toTextBase(item);break;}
        }
    }else{
        auto* seg=toSegment(parent);
        while(!anchor&&seg){
            seg=previous?seg->prev1(SegmentType::ChordRest):seg->next1(SegmentType::ChordRest);if(!seg)break;
            for(int track=minTrack;track<=maxTrack;track++)if(auto* item=seg->element(track);item&&item->isChord()){anchor=item;break;}
            if(!anchor)for(auto* item:seg->annotations())if(item->staffIdx()==staff&&item->type()==type&&item->isTextBase()&&toTextBase(item)->textStyleType()==style){anchor=seg->firstElement(staff);break;}
        }
        if(anchor&&anchor->isChordRest())for(auto* item:toChordRest(anchor)->segment()->annotations())
            if(item->staffIdx()==staff&&item->type()==type&&item->isTextBase()&&toTextBase(item)->textStyleType()==style){existing=toTextBase(item);break;}
    }
    if(!anchor)return false;
    finishScoreText(true);
    if(existing){
        if(!startScoreTextEdit(existing,kind,false,m_score->undoStack()->currentIndex()))return false;
        existing->selectAll(existing->cursor());++m_paintRevision;return true;
    }
    m_score->select(anchor,SelectType::SINGLE);
    return beginScoreText(kind);
}

// Higher-value original lyric navigation semantics. Ordinary same-voice
// syllables/melismas continue through the existing verified text transaction;
// these branches cover cross-voice destinations and actual repeat partial lines.
std::optional<bool> ScoreSession::advanceAdvancedLyrics(ScoreTextAdvance move)
{
    if(!m_inlineText||!m_inlineText->target->isLyrics())return {};
    const bool hyphen=move==ScoreTextAdvance::Hyphen,melisma=move==ScoreTextAdvance::Melisma;
    const bool addVerse=move==ScoreTextAdvance::AddVerse,verseUp=move==ScoreTextAdvance::VerseUp,verseDown=move==ScoreTextAdvance::VerseDown;
    if(!hyphen&&!melisma&&!addVerse&&!verseUp&&!verseDown)return {};
    auto* lyric=toLyrics(m_inlineText->target);
    auto* initial=lyric->chordRest();if(!initial||!initial->segment())return false;
    const auto track=lyric->track();const int verse=lyric->verse();
    const auto placement=lyric->placement();const auto pFlags=lyric->propertyFlags(Pid::PLACEMENT);
    const auto font=lyric->fontStyle();const auto fFlags=lyric->propertyFlags(Pid::FONT_STYLE);
    const auto style=lyric->textStyleType();
    const bool empty=m_inlineText->input.trimmed().empty();
    auto* segment=initial->segment();
    const auto makeLyric=[&](ChordRest* target,int targetVerse,LyricsSyllabic syllabic,TextStyleType targetStyle){
        auto* item=Factory::createLyrics(target);item->setTrack(target->track());item->setParent(target);
        item->setVerse(targetVerse);item->setTextStyleType(targetStyle);
        item->setPlacement(placement);item->setPropertyFlags(Pid::PLACEMENT,pFlags);
        item->setFontStyle(font);item->setPropertyFlags(Pid::FONT_STYLE,fFlags);
        item->setSyllabic(syllabic);m_score->undoAddElement(item);return item;
    };
    if(addVerse||verseUp||verseDown){
        const int dest=verse+(verseUp?-1:1);
        // Original Down moves only to an existing verse range; Return adds
        // a new verse, preserving source placement and font property flags.
        if(dest<0||dest>=32||(verseDown&&dest>initial->lastVerse(placement)))return false;
        finishScoreText(true);
        auto* item=addVerse?nullptr:initial->lyrics(dest,placement);
        const auto undoIndex=m_score->undoStack()->currentIndex();const bool created=!item;
        if(created){
            const auto destStyle=addVerse?(dest%2?TextStyleType::LYRICS_EVEN:TextStyleType::LYRICS_ODD):style;
            if(!edit("Add lyrics verse",[&]{item=makeLyric(initial,dest,LyricsSyllabic::SINGLE,destStyle);}))return false;
        }
        if(!startScoreTextEdit(item,ScoreTextKind::Lyrics,created,undoIndex))return false;
        // The empty new text cursor initializes from its style on entry.
        // Reapply the source font to the actual editing cursor after that
        // initialization, preserving the original custom-property flags.
        if(created){item->setFontStyle(font);item->setPropertyFlags(Pid::FONT_STYLE,fFlags);}
        return true;
    }
    const bool preceding=initial->hasPrecedingJumpItem(),following=initial->hasFollowingJumpItem();
    Segment* nextSeg=segment;ChordRest* next=nullptr;Lyrics* nextExisting=nullptr;
    for(;(nextSeg=nextSeg->next1(SegmentType::ChordRest));){
        auto* e=nextSeg->element(track);
        if(e&&e->isChord()){next=toChordRest(e);nextExisting=next->lyrics(verse,placement);break;}
        if(hyphen){
            // Original allows a syllable to continue into an existing lyric
            // on another voice of this staff, not into an unrelated voice.
            for(track_idx_t t=trackZeroVoice(track);t<trackZeroVoice(track)+VOICES;++t){
                auto* candidate=nextSeg->element(t);
                if(candidate&&candidate->isChord()){
                    auto* cr=toChordRest(candidate);
                    if(auto* text=cr->lyrics(verse,placement)){next=cr;nextExisting=text;break;}
                }
            }
            if(next)break;
        }
    }
    if(!segmentsAreAdjacent(segment,nextSeg)){nextSeg=nullptr;next=nullptr;nextExisting=nullptr;}
    // At a same-track chord an already-present same-verse lyric in another
    // voice may be the intended destination according to desktop selection.
    if(hyphen&&nextSeg&&!nextExisting){
        for(track_idx_t t=trackZeroVoice(track);t<trackZeroVoice(track)+VOICES;++t){
            if(t==track)continue;
            auto* candidate=nextSeg->element(t);
            if(candidate&&candidate->isChordRest())
                if(auto* text=toChordRest(candidate)->lyrics(verse,placement)){next=toChordRest(candidate);nextExisting=text;break;}
        }
    }
    PartialLyricsLine* partial=hyphen?findPrevPartialLyricsLineDash(lyric):nullptr;
    if(melisma){
        for(auto* prev=segment;prev&&segmentsAreAdjacent(prev,segment)&&!partial;prev=prev->prev1(SegmentType::ChordRest)){
            auto* e=prev->element(track);if(e&&!e->isChord())break;
            if(!e)continue;
            auto* cr=toChordRest(e);
            for(const auto& overlap:m_score->spannerMap().findOverlapping(cr->tick().ticks(),cr->endTick().ticks())){
                auto* spanner=overlap.value;
                if(!spanner->isPartialLyricsLine()||spanner->staffIdx()!=initial->staffIdx())continue;
                auto* line=toPartialLyricsLine(spanner);
                if(line->verse()==verse&&line->placement()==placement&&line->isEndMelisma()){partial=line;break;}
            }
        }
    }
    // No repeat boundary or crossing another voice: preserve the existing
    // ordinary text behavior already verified through real native keys.
    if(!preceding&&!following&&!partial&&next&&next->track()==track)return {};
    if(!preceding&&!following&&!partial&&!next)return {};
    // Commit current input before locating source; empty newly-created text
    // may be removed by endEdit, so never dereference that old Lyrics pointer.
    finishScoreText(true);
    Lyrics* source=nullptr;
    if(!empty)source=initial->lyrics(verse,placement);
    if(!source){
        for(auto* prev=segment->prev1(SegmentType::ChordRest);prev&&segmentsAreAdjacent(prev,segment);prev=prev->prev1(SegmentType::ChordRest)){
            auto* e=prev->element(track);if(!e)continue;
            if(melisma&&!e->isChord())break;
            if(e->isChordRest())if(auto* text=toChordRest(e)->lyrics(verse,placement)){source=text;break;}
        }
    }
    if(source&&next&&source->measure()!=next->measure()){
        const auto* last=source->measure()->lastChordRest(track);
        if(last&&last->hasFollowingJumpItem()){
            const auto previousRepeats=findPreviousRepeatMeasures(next->measure());
            if(!previousRepeats.empty()&&std::find(previousRepeats.begin(),previousRepeats.end(),source->measure())==previousRepeats.end())source=nullptr;
        }
    }
    auto clearSyllable=[&](Lyrics* text){
        if(text->syllabic()==LyricsSyllabic::BEGIN||text->syllabic()==LyricsSyllabic::MIDDLE)
            text->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::END));
    };
    auto extendDash=[&](Lyrics* text){
        if(text->syllabic()==LyricsSyllabic::SINGLE)text->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::BEGIN));
        else if(text->syllabic()==LyricsSyllabic::END)text->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::MIDDLE));
        text->undoChangeProperty(Pid::LYRIC_TICKS,Fraction(0,1));
    };
    auto createPartial=[&]{
        auto* line=Factory::createPartialLyricsLine(m_score->dummy());
        line->setIsEndMelisma(melisma);line->setVerse(verse);line->setPlacement(placement);
        line->setTick(initial->tick());line->setTicks(melisma?initial->ticks():Fraction(0,1));
        line->setTrack(track);line->setTrack2(track);m_score->undoAddElement(line);
    };
    const bool incoming=preceding&&!source&&!partial;
    if(!next&&source){
        // Original outgoing repeat dash is the source's syllabic BEGIN/MIDDLE,
        // not a fabricated extra glyph. Melisma uses genuine lyric duration.
        const bool changed=edit(hyphen?"Hyphenate lyrics":"Extend lyrics",[&]{
            if(hyphen&&following)extendDash(source);
            if(melisma){clearSyllable(source);const auto duration=initial->tick()-source->tick();
                if(duration>Fraction(0,1)||following)source->undoChangeProperty(Pid::LYRIC_TICKS,std::max(duration,Lyrics::TEMP_MELISMA_TICKS));}
        });
        return changed;
    }
    if(!next&&!incoming&&!partial)return false;
    // Incoming repeat dash remains on the initial chord while the user
    // enters the ending syllable; melisma advances to the next real chord.
    ChordRest* destination=incoming&&hyphen?initial:next;
    if(destination)nextExisting=destination->lyrics(verse,placement);else nextExisting=nullptr;
    auto* target=nextExisting;const bool created=destination&&!target;
    const auto undoIndex=m_score->undoStack()->currentIndex();
    const bool changed=edit(hyphen?"Hyphenate lyrics":"Extend lyrics",[&]{
        if(source){
            if(hyphen)extendDash(source);
            else{clearSyllable(source);const auto duration=initial->tick()-source->tick();
                if(duration>Fraction(0,1))source->undoChangeProperty(Pid::LYRIC_TICKS,duration);
                else if(next)source->undoChangeProperty(Pid::LYRIC_TICKS,Lyrics::TEMP_MELISMA_TICKS);}
        }else if(incoming)createPartial();
        else if(partial){
            const auto end=melisma?initial->endTick():(destination?destination->tick():initial->tick());
            if(end>partial->tick2()){partial->undoMoveEnd(end-partial->tick2());partial->triggerLayout();}
        }
        if(created){
            const auto targetStyle=melisma?(verse%2?TextStyleType::LYRICS_EVEN:TextStyleType::LYRICS_ODD):style;
            target=makeLyric(destination,verse,hyphen?LyricsSyllabic::END:LyricsSyllabic::SINGLE,targetStyle);
        }else if(target){
            const auto syll=target->syllabic();
            if(hyphen&&syll==LyricsSyllabic::SINGLE)target->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::END));
            else if(hyphen&&syll==LyricsSyllabic::BEGIN)target->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::MIDDLE));
            else if(melisma&&syll==LyricsSyllabic::END)target->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::SINGLE));
            else if(melisma&&syll==LyricsSyllabic::MIDDLE)target->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::BEGIN));
        }
    });
    if(!target)return changed;
    // Keep repeat line/previous syllable edits on commit. A newly-created
    // target still follows native text cancellation and exact owning chord.
    if(!startScoreTextEdit(target,ScoreTextKind::Lyrics,created,undoIndex))return false;
    target->selectAll(target->cursor());
    if(created){target->setFontStyle(font);target->setPropertyFlags(Pid::FONT_STYLE,fFlags);}
    ++m_paintRevision;return true;
}

bool ScoreSession::advanceScoreText(ScoreTextAdvance move)
{
    if (!m_inlineText) {
        return false;
    }
    const auto kind = m_inlineText->kind;
    auto* target = m_inlineText->target;
    if(target->isHarmony()||target->isFiguredBass())return advanceTimedScoreText(move);
    auto* lyric = target->isLyrics() ? toLyrics(target) : nullptr;
    if(lyric)if(const auto advanced=advanceAdvancedLyrics(move))return *advanced;
    if(!lyric&&(kind==ScoreTextKind::Fingering||kind==ScoreTextKind::GuitarLeft||kind==ScoreTextKind::GuitarRight
        ||kind==ScoreTextKind::StringNumber||kind==ScoreTextKind::Sticking)){
        if(move!=ScoreTextAdvance::Previous&&move!=ScoreTextAdvance::Next&&move!=ScoreTextAdvance::NextWord)return false;
        return advanceNearScoreText(move==ScoreTextAdvance::Previous);
    }
    auto* chord = lyric ? lyric->chordRest() : target->hasParentSegment() ? toSegment(target->explicitParent())->cr(target->track()) : nullptr;
    if (!chord) {
        return false;
    }
    const bool changeVerse = move == ScoreTextAdvance::VerseUp || move == ScoreTextAdvance::VerseDown || move==ScoreTextAdvance::AddVerse;
    const int verse = lyric ? lyric->verse() : 0;
    const int nextVerse = verse + ((move == ScoreTextAdvance::VerseDown||move==ScoreTextAdvance::AddVerse) ? 1 : move == ScoreTextAdvance::VerseUp ? -1 : 0);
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
        if (move == ScoreTextAdvance::Melisma || move == ScoreTextAdvance::Hyphen || move==ScoreTextAdvance::NextWord) {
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
    if(source&&move==ScoreTextAdvance::NextWord){
        edit("Navigate to lyrics",[&]{
            auto* nextLyric=lyricAt(next,verse);
            if(nextLyric&&nextLyric->syllabic()==LyricsSyllabic::END)nextLyric->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::SINGLE));
            else if(nextLyric&&nextLyric->syllabic()==LyricsSyllabic::MIDDLE)nextLyric->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::BEGIN));
            if(source->syllabic()==LyricsSyllabic::BEGIN)source->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::SINGLE));
            else if(source->syllabic()==LyricsSyllabic::MIDDLE)source->undoChangeProperty(Pid::SYLLABIC,int(LyricsSyllabic::END));
            source->undoChangeProperty(Pid::LYRIC_TICKS,Fraction(0,1));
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
    // Use the same Dynamic parser/symbol mapping as desktop's popup: typed
    // dynamic abbreviations become real glyph XML and playback dynamic type.
    if(commit&&text->isDynamic()&&!session->input.trimmed().empty()){
        auto* dynamic=toDynamic(text);
        std::unique_ptr<Dynamic> parsed(dynamic->clone());
        parsed->setDynamicType(dynamic->xmlText());
        if(parsed->dynamicType()!=dynamic->dynamicType()||parsed->xmlText()!=dynamic->xmlText()){
            edit("Add dynamic",[&]{
                dynamic->undoChangeProperty(Pid::DYNAMIC_TYPE,parsed->dynamicType());
                dynamic->undoChangeProperty(Pid::TEXT,parsed->xmlText());
                flipAdjacentHairpins(dynamic);
            });
        }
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
