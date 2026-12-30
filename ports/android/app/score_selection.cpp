// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"
#include "interface_preferences.h"
#include "score_drag_grid.h"

#include <algorithm>
#include <array>
#include <limits>

#include "draw/painter.h"
#include "notation/utilities/scorerangeutilities.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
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

EngravingItem* ScoreSession::itemNear(size_t page, const PointF& position, double radius, bool notesOnly, bool draggableOnly) const
{
    auto* sheet = m_score->pages().at(page);
    const RectF area(position.x() - radius, position.y() - radius, 2. * radius, 2. * radius);
    EngravingItem* nearest = nullptr;
    double nearestDistance = std::numeric_limits<double>::infinity();
    for (EngravingItem* item : sheet->items(area)) {
        // Non-printing marks can have a valid hit shape even when their draw
        // routine suppresses them. Do not select an invisible formatting icon.
        if (!m_score->showUnprintable()
            && (item->isLayoutBreak() || item->isIndicatorIcon() || item->isSpacer()
                || item->isStaffState() || item->isStaffTypeChange())) {
            continue;
        }
        if (item->visible() && item->selectable() && !item->isMeasure() && (!notesOnly || item->isNote())
            && (!draggableOnly || item->isMovable() || item->isNote() || item->gripsCount() > 0)) {
            const double distance = item->pageBoundingRect().distanceTo(position);
            if (distance < nearestDistance || (nearest && distance == nearestDistance && item->isNote() && !nearest->isNote())) {
                nearest = item;
                nearestDistance = distance;
            }
        }
    }
    return nearest;
}

bool ScoreSession::selectItem(size_t page, const PointF& position, double radius, bool notesOnly, SelectionMode mode)
{
    if (page >= pageCount() || m_score->selection().isLocked()) {
        return false;
    }
    auto* sheet = m_score->pages().at(page);
    auto* nearest = mode == SelectionMode::Range ? nullptr : itemNear(page, position, radius, notesOnly, false);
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

std::optional<RectF> ScoreSession::itemBoundsAt(size_t page, const PointF& position, double radius) const
{
    if (page >= pageCount() || m_score->selection().isLocked()) {
        return std::nullopt;
    }
    if (const auto* item = itemNear(page, position, radius, false, false)) {
        return item->pageBoundingRect();
    }
    return std::nullopt;
}

std::vector<RectF> ScoreSession::selectionRangeRects(size_t page) const
{
    if (page >= pageCount() || !m_score->selection().isRange()) {
        return {};
    }
    const auto& selection = m_score->selection();
    auto* first = selection.startSegment();
    if (first && !first->enabled()) {
        first = first->next1MMenabled();
    }
    if (first && !first->measure()->system()) {
        const auto* covering = first->measure()->coveringMMRestOrThis();
        first = covering && covering->system() ? covering->first(SegmentType::ChordRest) : nullptr;
    }
    auto* end = selection.endSegment();
    if (end && !end->enabled()) {
        end = end->next1MMenabled();
    }
    auto rects = mu::notation::ScoreRangeUtilities::boundingArea(
        m_score, first, end ? end : m_score->lastSegmentMM(), selection.staffStart(), selection.staffEnd());
    const auto* sheet = m_score->pages()[page];
    for (auto& rect : rects) {
        rect = rect.translated(-sheet->pos());
    }
    std::erase_if(rects, [&](const RectF& rect) { return !RectF(PointF(), pageSize(page)).intersects(rect); });
    return rects;
}

void ScoreSession::drawSelectionRange(draw::Painter& painter, size_t page, double scale) const
{
    const auto areas = selectionRangeRects(page);
    if (areas.empty()) {
        return;
    }
    // Match NotationInteraction::drawSelectionRange, with a constant screen-space minimum.
    using namespace draw;
    Color color("#0065BF");
    painter.save();
    painter.setBrush(BrushStyle::NoBrush);
    painter.setPen(Pen(color, std::max(3. / scale, .20 * m_score->style().spatium())));
    color.setAlpha(10);
    for (const auto& rect : areas) {
        PainterPath path;
        path.addRoundedRect(rect, 4., 4.);
        painter.fillPath(path, color);
        painter.drawPath(path);
    }
    painter.restore();
}

std::optional<PointF> ScoreSession::chordAnchor(size_t page) const
{
    if (page >= pageCount() || !m_score->noteEntryMode()) {
        return {};
    }
    const auto* last = m_score->selection().element();
    if (!last || !last->isNote() || !last->findMeasure() || !last->findMeasure()->system()
        || last->findMeasure()->system()->page() != m_score->pages()[page]) {
        return {};
    }
    return last->pageBoundingRect().center();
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
    // Match the range used by NotesInChordSelectionFilterModel, including
    // chords whose notes were excluded by the current filter.
    const auto& selection = m_score->selection();
    size_t voices = 0;
    if (selection.isRange()) {
        for (auto* segment = selection.startSegment(); segment && segment != selection.endSegment() && voices < 8;
             segment = segment->next1MM()) {
            if (!segment->enabled() || !segment->isChordRestType()) {
                continue;
            }
            for (auto track = staff2track(selection.staffStart()); track < staff2track(selection.staffEnd()); ++track) {
                const auto* item = segment->element(track);
                if (item && item->isChord()) {
                    voices = std::max(voices, toChord(item)->notes().size());
                }
            }
        }
    }
    for (size_t i = 4; i < 12; ++i) {
        result[i].available = voices > 1 && i - 4 < voices;
    }
    result.back().available = voices > 1;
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

bool ScoreSession::canSelectDraggableItem(size_t page, const PointF& position, double radius) const
{
    return page < pageCount() && !m_score->readOnly() && !m_score->selection().isLocked()
           && itemNear(page, position, radius, false, true);
}

bool ScoreSession::selectDraggableItem(size_t page, const PointF& position, double radius)
{
    if (page >= pageCount() || m_score->readOnly() || m_score->selection().isLocked()) {
        return false;
    }
    auto* item = itemNear(page, position, radius, false, true);
    if (!item) {
        return false;
    }
    if (m_score->selection().element() != item) {
        m_score->select(item, SelectType::SINGLE);
        ++m_paintRevision;
    }
    return true;
}

struct ScoreSession::SelectionDrag {
    SelectionDrag(Score* score, const PointF& start, bool handle)
        : view(score), edit(&view), origin(start), grip(handle)
    {
        edit.pos = start;
    }

    DragView view;
    EditData edit;
    PointF origin;
    bool grip;
    std::optional<ScoreDragGrid> grid;
};

bool ScoreSession::beginSelectionDrag(size_t page, const PointF& origin, std::optional<size_t> grip)
{
    auto* item = selectedItemOnPage(page);
    if (!item || m_selectionDrag || m_score->undoStack()->hasActiveCommand()
        || (grip ? *grip >= selectionGrips(page).size() : !(item->isMovable() || item->isNote()))) {
        return false;
    }
    auto drag = std::make_shared<SelectionDrag>(m_score, origin + m_score->pages().at(page)->canvasPos(), grip.has_value());
    m_score->startCmd(TranslatableString::untranslatable(grip ? "Drag handle" : "Drag element"));
    drag->edit.element = item;
    if (m_snapToGrid) {
        // Desktop NotationConfiguration defaults to two grid divisions per spatium.
        if (MScore::hRaster() <= 0.) MScore::setHRaster(2);
        if (MScore::vRaster() <= 0.) MScore::setVRaster(2);
        drag->edit.hRaster = drag->edit.vRaster = true;
        // Note pitch and specialised edit grips keep their engraving-specific
        // movement. Offset-based body drags (notably Rest::drag, which doesn't
        // inspect the raster flags itself) receive grid-adjusted increments.
        if (!grip && !item->isNote()) {
            drag->grid.emplace(item->offset(), item->spatium() / MScore::hRaster(),
                               item->spatium() / MScore::vRaster());
        }
    }
    if (grip) {
        drag->edit.isEditMode = true;
        drag->edit.curGrip = static_cast<Grip>(*grip);
        drag->view.beginGrip(item, drag->edit);
    } else {
        item->startDrag(drag->edit);
    }
    m_selectionDrag = std::move(drag);
    return true;
}

void ScoreSession::updateSelectionDrag(const PointF& delta)
{
    if (!m_selectionDrag) {
        return;
    }
    auto& drag = *m_selectionDrag;
    auto& move = drag.edit;
    const PointF target = drag.origin + delta;
    if (target == move.pos) {
        return;
    }
    move.lastPos = move.pos;
    move.pos = target;
    move.evtDelta = drag.grid ? drag.grid->advance(delta) : target - move.lastPos;
    move.moveDelta = delta;
    // Notes use the total vertical travel for pitch and the latest horizontal step for spacing.
    move.delta = drag.grip ? move.evtDelta : delta;
    if (drag.grip) {
        move.element->dragGrip(move);
    } else {
        m_score->addRefresh(move.element->drag(move));
    }
    m_score->update();
    ++m_paintRevision;
}

bool ScoreSession::finishSelectionDrag(bool commit)
{
    if (!m_selectionDrag) {
        return false;
    }
    auto drag = std::exchange(m_selectionDrag, {});
    const size_t before = historyIndex();
    if (drag->grip) {
        drag->view.finishGrip();
    } else {
        drag->edit.element->endDrag(drag->edit);
    }
    m_score->endCmd(!commit);
    ++m_paintRevision;
    if (historyIndex() != before) {
        m_playbackEvents.reset();
        return true;
    }
    return false;
}

bool ScoreSession::dragSelection(size_t page, const PointF& origin, const PointF& delta, std::optional<size_t> grip)
{
    if (delta.isNull() || !beginSelectionDrag(page, origin, grip)) {
        return false;
    }
    updateSelectionDrag(delta);
    return finishSelectionDrag(true);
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

void ScoreSession::mergeHistoryFrom(size_t index)
{
    if(m_score && index+1<m_score->undoStack()->currentIndex()) m_score->undoStack()->mergeCommands(index);
}

String ScoreSession::historyLabel(size_t index) const
{
    const auto* command = m_score ? m_score->undoStack()->lastAtIndex(index) : nullptr;
    if (!command) return uiText(u"Initial state");
    const auto name = command->actionName();
    // Upstream commands retain their context; the native port's command
    // names are plain source keys and are translated here, on display.
    return name.isTranslatable() ? uiOriginal(name) : uiMessage(name.translated());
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
