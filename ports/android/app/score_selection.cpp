// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <array>
#include <limits>

#include "engraving/dom/chord.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/rehearsalmark.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/system.h"
#include "engraving/editing/mscoreview.h"
#include "engraving/editing/undo.h"

namespace muse::android {
using namespace mu::engraving;

namespace {
using Voice = VoicesSelectionFilterTypes;
using NoteInChord = NotesInChordSelectionFilterTypes;
using Element = ElementsSelectionFilterTypes;

struct FilterEntry {
    const char16_t* label;
    SelectionFilterTypesVariant option;
};

constexpr FilterEntry filters[] {
    { u"Voice 1", Voice::FIRST_VOICE }, { u"Voice 2", Voice::SECOND_VOICE },
    { u"Voice 3", Voice::THIRD_VOICE }, { u"Voice 4", Voice::FOURTH_VOICE },
    { u"Top chord note", NoteInChord::TOP_NOTE }, { u"Bottom chord note", NoteInChord::BOTTOM_NOTE },
    { u"Second chord note", NoteInChord::SECOND_NOTE }, { u"Third chord note", NoteInChord::THIRD_NOTE },
    { u"Fourth chord note", NoteInChord::FOURTH_NOTE }, { u"Fifth chord note", NoteInChord::FIFTH_NOTE },
    { u"Sixth chord note", NoteInChord::SIXTH_NOTE }, { u"Seventh chord note", NoteInChord::SEVENTH_NOTE },
    { u"Dynamics", Element::DYNAMIC }, { u"Hairpins", Element::HAIRPIN }, { u"Fingering", Element::FINGERING },
    { u"Lyrics", Element::LYRICS }, { u"Chord symbols", Element::CHORD_SYMBOL }, { u"Other text", Element::OTHER_TEXT },
    { u"Articulations", Element::ARTICULATION }, { u"Ornaments", Element::ORNAMENT }, { u"Slurs", Element::SLUR },
    { u"Ties", Element::TIE }, { u"Figured bass", Element::FIGURED_BASS }, { u"Ottavas", Element::OTTAVA },
    { u"Pedal lines", Element::PEDAL_LINE }, { u"Other lines", Element::OTHER_LINE }, { u"Arpeggios", Element::ARPEGGIO },
    { u"Glissandos", Element::GLISSANDO }, { u"Fret diagrams", Element::FRET_DIAGRAM }, { u"Breath marks", Element::BREATH },
    { u"Tremolos", Element::TREMOLO }, { u"Grace notes", Element::GRACE_NOTE },
};

class DragView final : public MuseScoreView
{
public:
    explicit DragView(Score* score) { setScore(score); }
    void beginGrip(EngravingItem* item, EditData& edit)
    {
        m_edit = &edit;
        edit.element = item;
        edit.grips = item->gripsCount();
        const auto* page = item->findAncestor(ElementType::PAGE);
        const auto offset = page ? page->pos() : item->pos();
        edit.grip.assign(edit.grips, RectF(offset, SizeF()));
        item->startEdit(edit);
        item->updateGrips(edit);
        item->startDragGrip(edit);
    }

    void finishGrip()
    {
        auto* item = m_edit->element;
        item->endDragGrip(*m_edit);
        item->endEdit(*m_edit);
        m_edit = nullptr;
    }

    void changeEditElement(EngravingItem* item) override
    {
        if (m_edit && item && item != m_edit->element) {
            auto& edit = *m_edit;
            finishGrip();
            beginGrip(item, edit);
        }
    }

    double selectionProximity() const override { return m_score->style().spatium() * .5; }
    void dataChanged(const RectF&) override {}
    void updateAll() override {}
    void drawBackground(draw::Painter*, const RectF&) const override {}

private:
    EditData* m_edit = nullptr;
};
}

bool ScoreSession::selectItem(size_t page, const PointF& position, double radius, bool notesOnly, SelectionMode mode)
{
    if (page >= pageCount() || m_score->selection().isLocked()) {
        return false;
    }
    auto* sheet = m_score->pages().at(page);
    const RectF area(position.x() - radius, position.y() - radius, 2. * radius, 2. * radius);
    EngravingItem* nearest = nullptr;
    double nearestDistance = std::numeric_limits<double>::infinity();
    for (EngravingItem* item : sheet->items(area)) {
        if (item->visible() && item->selectable() && !item->isMeasure() && (!notesOnly || item->isNote())) {
            const double distance = item->pageBoundingRect().distanceTo(position);
            if (distance < nearestDistance || (nearest && distance == nearestDistance && item->isNote() && !nearest->isNote())) {
                nearest = item;
                nearestDistance = distance;
            }
        }
    }
    if (mode == SelectionMode::Range) {
        staff_idx_t staff = muse::nidx;
        if (auto* measure = m_score->pos2measure(position + sheet->canvasPos(), &staff, nullptr, nullptr, nullptr);
            measure && staff < m_score->nstaves()) {
            m_score->select(measure, SelectType::RANGE, staff);
        } else {
            return false;
        }
    } else if (mode == SelectionMode::Add) {
        if (!nearest) {
            return false;
        }
        if (nearest->selected()) {
            m_score->deselect(nearest);
        } else {
            m_score->select(nearest, SelectType::ADD);
        }
    } else if (mode == SelectionMode::Context) {
        if (!nearest || nearest->selected()) {
            return nearest != nullptr;
        }
        m_score->select(nearest, SelectType::SINGLE);
    } else {
        m_score->select(nearest, SelectType::SINGLE);
    }
    ++m_paintRevision;
    return nearest || mode == SelectionMode::Range;
}

bool ScoreSession::selectContextMeasure(size_t page, const PointF& position)
{
    if (page >= pageCount() || m_score->selection().isLocked()) {
        return false;
    }
    const auto* sheet = m_score->pages().at(page);
    staff_idx_t staff = muse::nidx;
    auto* measure = m_score->pos2measure(position + sheet->canvasPos(), &staff, nullptr, nullptr, nullptr);
    if (!measure || staff >= m_score->nstaves()) {
        return false;
    }
    const auto& selection = m_score->selection();
    if (!selection.isRange() || staff < selection.staffStart() || staff >= selection.staffEnd()
        || measure->endTick() <= selection.tickStart() || measure->tick() >= selection.tickEnd()) {
        m_score->deselectAll();
        m_score->select(measure, SelectType::RANGE, staff);
        ++m_paintRevision;
    }
    return true;
}

bool ScoreSession::selectSimilar(bool sameStaff)
{
    auto* item = hasSelection() ? m_score->selection().element() : nullptr;
    if (!item || m_score->selection().isLocked() || (sameStaff && item->staffIdx() >= m_score->nstaves())) {
        return false;
    }
    m_score->selectSimilar(item, sameStaff);
    ++m_paintRevision;
    return true;
}

std::vector<SelectionFilterOption> ScoreSession::selectionFilters() const
{
    if (!m_score) {
        return {};
    }
    const auto& filter = m_score->selectionFilter();
    std::vector<SelectionFilterOption> result;
    for (const auto& entry : filters) {
        result.push_back({ entry.label, filter.isFiltered(entry.option) });
    }
    result.push_back({ u"Single notes in mixed chords", filter.includeSingleNotes() });
    return result;
}

void ScoreSession::toggleSelectionFilter(size_t index)
{
    if (!m_score || index > std::size(filters) || m_score->selection().isLocked()) {
        return;
    }
    auto& filter = m_score->selectionFilter();
    if (index == std::size(filters)) {
        filter.setIncludeSingleNotes(!filter.includeSingleNotes());
    } else {
        const auto& option = filters[index].option;
        filter.setFiltered(option, !filter.isFiltered(option));
    }
    if (m_score->selection().isRange()) {
        m_score->selection().updateSelectedElements();
    }
    ++m_paintRevision;
}

void ScoreSession::resetSelectionFilters()
{
    if (m_score && !m_score->selection().isLocked()) {
        m_score->selectionFilter() = SelectionFilter();
        if (m_score->selection().isRange()) {
            m_score->selection().updateSelectedElements();
        }
        ++m_paintRevision;
    }
}

std::vector<RehearsalLocation> ScoreSession::rehearsalLocations() const
{
    std::vector<RehearsalLocation> result;
    size_t index = 0;
    for (auto* measure = m_score ? m_score->firstMeasure() : nullptr; measure; measure = measure->nextMeasure(), ++index) {
        const size_t firstMark = result.size();
        for (auto* segment = measure->first(); segment; segment = segment->next()) {
            for (const auto* entry : segment->annotations()) {
                if (entry->isRehearsalMark()) {
                    const String text = toRehearsalMark(entry)->plainText();
                    if (!text.empty() && std::none_of(result.begin() + firstMark, result.end(), [&](const auto& row) {
                        return row.label == text;
                    })) {
                        result.push_back({ text, index, measure->no() + 1 });
                    }
                }
            }
        }
    }
    return result;
}

std::optional<MeasureLocation> ScoreSession::moveSelection(int direction, bool extend)
{
    if (!m_score || m_score->selection().isLocked()) {
        return {};
    }
    const auto& selection = m_score->selection();
    const auto* current = selection.activeCR();
    if (!current) {
        current = selection.cr();
    }
    const ChordRestNavigateOptions options { .disableOverRepeats = true };
    auto* first = m_score->firstMeasureMM();
    auto* next = current ? (direction < 0 ? prevChordRest(current, options) : nextChordRest(current, options))
                         : (first ? first->firstChordRest(0) : nullptr);
    if (!next || !next->measure() || !next->measure()->system()) {
        return {};
    }
    const auto& pages = m_score->pages();
    const auto page = std::find(pages.begin(), pages.end(), next->measure()->system()->page());
    if (page == pages.end()) {
        return {};
    }
    EngravingItem* target = next->isChord() ? static_cast<EngravingItem*>(toChord(next)->upNote()) : next;
    m_score->select(target, extend ? SelectType::RANGE : SelectType::SINGLE, next->staffIdx());
    ++m_paintRevision;
    return MeasureLocation { static_cast<size_t>(page - pages.begin()), next->pageBoundingRect().center() };
}

EngravingItem* ScoreSession::selectedItemOnPage(size_t page) const
{
    if (page >= pageCount() || m_score->readOnly() || m_score->selection().isLocked()) {
        return nullptr;
    }
    auto* item = m_score->selection().element();
    for (const auto* ancestor = item; ancestor; ancestor = ancestor->parentItem()) {
        if (ancestor->isPage()) {
            return ancestor == m_score->pages().at(page) ? item : nullptr;
        }
    }
    return nullptr;
}

std::vector<PointF> ScoreSession::selectionGrips(size_t page) const
{
    if (auto* item = selectedItemOnPage(page); item && item->gripsCount() > 0) {
        EditData edit;
        if (item->isBarLine() || item->isBeam()) {
            edit.element = item;
            item->startEdit(edit);
        }
        return item->gripsPositions(edit);
    }
    return {};
}

RectF ScoreSession::draggableSelection(size_t page) const
{
    const auto* item = selectedItemOnPage(page);
    return item && (item->isMovable() || item->isNote()) ? item->pageBoundingRect() : RectF();
}

bool ScoreSession::dragSelection(size_t page, const PointF& origin, const PointF& delta, std::optional<size_t> grip)
{
    auto* item = selectedItemOnPage(page);
    if (!item || (grip ? *grip >= selectionGrips(page).size() : !(item->isMovable() || item->isNote()))) {
        return false;
    }
    DragView view(m_score);
    EditData move(&view);
    move.element = item;
    move.pos = origin + m_score->pages().at(page)->canvasPos() + delta;
    move.lastPos = move.pos - delta;
    move.moveDelta = move.delta = move.evtDelta = delta;
    const auto before = historyIndex();
    edit(grip ? "Drag handle" : "Drag element", [&]() {
        if (grip) {
            move.isEditMode = true;
            move.curGrip = static_cast<Grip>(*grip);
            view.beginGrip(item, move);
            item->dragGrip(move);
            view.finishGrip();
        } else {
            item->startDrag(move);
            m_score->addRefresh(item->drag(move));
            item->endDrag(move);
        }
    });
    return before != historyIndex();
}

String ScoreSession::lyricsText() const
{
    return m_score ? m_score->extractLyrics() : String();
}

size_t ScoreSession::historySize() const
{
    return m_score ? m_score->undoStack()->size() : 0;
}

size_t ScoreSession::historyIndex() const
{
    return m_score ? m_score->undoStack()->currentIndex() : 0;
}

String ScoreSession::historyLabel(size_t index) const
{
    const auto* command = m_score ? m_score->undoStack()->lastAtIndex(index) : nullptr;
    return command ? command->actionName().translated() : String(u"Initial state");
}

void ScoreSession::goToHistory(size_t index)
{
    if (!m_score || index > historySize() || m_score->selection().isLocked()) {
        return;
    }
    while (historyIndex() != index) {
        const size_t before = historyIndex();
        undoRedo(before > index);
        if (before == historyIndex()) {
            break;
        }
    }
}
}
