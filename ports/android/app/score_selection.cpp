// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"
#include "interface_preferences.h"
#include "score_drag_grid.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "draw/painter.h"
#include "notation/utilities/scorerangeutilities.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/anchors.h"
#include "engraving/dom/bracket.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/rehearsalmark.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/system.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/elementgroup.h"
#include "engraving/dom/notedot.h"
#include "engraving/dom/stafflines.h"
#include "engraving/dom/soundflag.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/tiejumppointlist.h"
#include "engraving/dom/partialtie.h"
#include "engraving/dom/staffvisibilityindicator.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/part.h"
#include "engraving/dom/instrument.h"
#include "engraving/rendering/score/systemlayout.h"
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
    void attachEdit(EngravingItem* item,EditData& edit)
    {
        m_edit=&edit;edit.element=item;edit.grips=item->gripsCount();
        const auto* page=item->findAncestor(ElementType::PAGE);
        const auto offset=page?page->pos():item->pos();
        edit.grip.assign(edit.grips,RectF(offset,SizeF()));
        item->startEdit(edit);if(edit.grips)item->updateGrips(edit);
    }
    void beginGrip(EngravingItem* item, EditData& edit)
    {
        attachEdit(item,edit);startGripDrag();
    }
    void startGripDrag(){m_draggingGrip=true;m_edit->element->startDragGrip(*m_edit);}
    void finishGrip()
    {
        if(!m_edit)return;
        if(m_draggingGrip){m_edit->element->endDragGrip(*m_edit);m_draggingGrip=false;}
        m_edit->element->endEdit(*m_edit);m_edit=nullptr;
    }
    void changeEditElement(EngravingItem* item) override
    {
        if(m_edit&&item&&item!=m_edit->element){
            auto& edit=*m_edit;const bool dragging=m_draggingGrip;
            finishGrip();attachEdit(item,edit);if(dragging)startGripDrag();
        }
    }

    double selectionProximity() const override { return m_score->style().spatium() * .5; }
    void dataChanged(const RectF&) override {}
    void updateAll() override {}
    void drawBackground(draw::Painter*, const RectF&) const override {}

private:
    EditData* m_edit = nullptr;
    bool m_draggingGrip=false;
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

bool ScoreSession::selectPreciseRangeEndpoint(size_t page,const PointF& position,double radius,bool first)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    auto* sheet=m_score->pages().at(page);
    const RectF area(position.x()-radius,position.y()-radius,2.*radius,2.*radius);
    EngravingItem* best=nullptr;
    double bestDistance=std::numeric_limits<double>::infinity(),bestCenter=bestDistance;
    for(auto* item:sheet->items(area)){
        if(!item->visible()||!item->selectable()||(!item->isNote()&&!item->isRest())
            ||(item->isNote()&&toNote(item)->hidden())||item->staffIdx()>=m_score->nstaves())continue;
        const auto bounds=item->pageBoundingRect();
        const double distance=bounds.distanceTo(position);
        const auto offset=bounds.center()-position;
        const double center=std::hypot(offset.x(),offset.y());
        if(distance<=radius&&(distance<bestDistance||(distance==bestDistance&&center<bestCenter))){
            best=item;bestDistance=distance;bestCenter=center;
        }
    }
    if(!best)return false;
    // The engraver sets the first chord/rest's exact duration and extends
    // to the second endpoint, including reverse order and across staves.
    if(first)m_score->deselectAll();
    m_score->select(best,SelectType::RANGE,best->staffIdx());
    ++m_paintRevision;
    return m_score->selection().isRange();
}

bool ScoreSession::selectItem(size_t page, const PointF& position, double radius, bool notesOnly, SelectionMode mode)
{
    if (page >= pageCount() || m_score->selection().isLocked()) {
        return false;
    }
    auto* sheet = m_score->pages().at(page);
    auto* nearest = mode == SelectionMode::Range ? nullptr : itemNear(page, position, radius, notesOnly, false);
    // Physical Shift+touch keeps desktop range semantics: first try the
    // actual note/rest endpoint, and only on blank staff extend a measure.
    if (mode==SelectionMode::NoteRange&&selectPreciseRangeEndpoint(page,position,radius,false))return true;
    if (mode == SelectionMode::Range || mode == SelectionMode::NoteRange) {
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
    return nearest || mode == SelectionMode::Range || mode == SelectionMode::NoteRange;
}

bool ScoreSession::mouseSelectChord(size_t page,const PointF& position,double radius,bool add)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    auto* item=itemNear(page,position,radius,true,false);
    if(!item||!item->isNote())return false;
    const auto& notes=toNote(item)->chord()->notes();
    if(add&&std::all_of(notes.begin(),notes.end(),[](auto* note){return note->selected();})){
        for(auto* note:notes)m_score->deselect(note);
    }else{
        if(!add)m_score->deselectAll();
        for(auto* note:notes)if(!note->selected())m_score->select(note,SelectType::ADD);
    }
    ++m_paintRevision;return true;
}

namespace {
// MuseScore 4.7.8 NotationInteraction::elementIsLess: the visual stacking
// order includes explicit note/stem/hook and frame/content precedence.
bool mouseItemLess(const EngravingItem* a,const EngravingItem* b)
{
    if(a->selectable()!=b->selectable())return !a->selectable();
    if(a->isNote()&&(b->isStem()||b->isHook()))return false;
    if(b->isNote()&&(a->isStem()||a->isHook()))return true;
    if(a->isStem()&&b->isHook())return false;
    if(b->isStem()&&a->isHook())return true;
    if(a->isText()&&b->isBox())return false;
    if(a->isBox()&&b->isText())return true;
    if(a->isImage()&&b->isBox())return false;
    if(a->isBox()&&b->isImage())return true;
    if((a->isHarmony()||a->isFretDiagram())&&b->isFBox())return false;
    if(a->isFBox()&&(b->isHarmony()||b->isFretDiagram()))return true;
    if(a->z()==b->z()){
        if(a->type()==b->type()){
            if(a->isNoteDot()){
                const auto* n1=toNoteDot(a)->note();const auto* n2=toNoteDot(b)->note();
                if(n1&&n1->hidden())return false;
                if(n2&&n2->hidden())return true;
            }else if(a->isNote()){
                if(toNote(a)->hidden())return false;
                if(toNote(b)->hidden())return true;
            }
        }
        return a->track()<b->track();
    }
    return a->z()<b->z();
}
std::vector<EngravingItem*> mouseHitElements(Score* score,size_t page,const PointF& local,double radius,staff_idx_t* staff)
{
    auto* sheet=score->pages().at(page);const auto canvas=local+sheet->pos();
    auto* measure=score->pos2measure(canvas,staff,nullptr,nullptr,nullptr);
    if(!measure||*staff>=score->nstaves()||!measure->staffLines(*staff)||!measure->staffLines(*staff)->canvasHitShape().contains(canvas)){
        measure=nullptr;*staff=muse::nidx;
    }
    const RectF hitRect(local.x()-radius,local.y()-radius,3.*radius,3.*radius);
    auto items=sheet->items(hitRect);std::vector<EngravingItem*> hit;
    const auto allowed=[score](const EngravingItem* e){
        if(!e->selectable()||e->isPage())return false;
        if(!score->showUnprintable()&&(e->isLayoutBreak()||e->isIndicatorIcon()||e->isSpacer()||e->isStaffState()||e->isStaffTypeChange()))return false;
        return e->isSoundFlag()?!toSoundFlag(e)->shouldHide():e->isInteractionAvailable();
    };
    for(auto* e:items)if(allowed(e)&&e->hitShapeContains(local))hit.push_back(e);
    if(hit.empty()||(hit.size()==1&&hit.front()->isMeasure()))
        for(auto* e:items)if(allowed(e)&&e->hitShapeIntersects(hitRect)&&std::find(hit.begin(),hit.end(),e)==hit.end())hit.push_back(e);
    if(hit.empty()&&measure)hit.push_back(measure);
    else std::sort(hit.begin(),hit.end(),mouseItemLess);
    return hit;
}
}
bool ScoreSession::mouseCycleOverlap(size_t page,const PointF& position,double radius)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    staff_idx_t staff=muse::nidx;auto hit=mouseHitElements(m_score,page,position,radius,&staff);
    if(hit.size()<2)return false;
    // Original cycle skips a measure and preserves all selections outside
    // the pointer location. Start with the topmost then wrap exactly.
    const auto n=hit.size();auto current=n-1;auto* target=hit[current];
    std::vector<EngravingItem*> selected;bool found=false;
    for(size_t i=0;i<=n;++i){
        if(found){target=hit[current];if(!target->isMeasure())break;}
        else if(hit[current]->selected()){found=true;selected.push_back(hit[current]);target=nullptr;}
        current=(current+1)%n;
    }
    if(target&&!target->selected()){
        for(auto* e:selected)m_score->deselect(e);
        m_score->select(target,SelectType::ADD,staff==muse::nidx?target->staffIdx():staff);
    }
    ++m_paintRevision;return true;
}
ScoreSession::MouseRepeatEditor ScoreSession::mouseRepeatEditorAt(size_t page,const PointF& local,double radius) const
{
    if(page>=pageCount()||!canChangeLayout())return MouseRepeatEditor::None;
    staff_idx_t staff=muse::nidx;
    const auto hit=mouseHitElements(m_score,page,local,radius,&staff);
    const auto* selected=m_score->selection().element();
    if(hit.empty()||!selected||selected!=hit.back())return MouseRepeatEditor::None;
    switch(selected->type()){
    case ElementType::HARP_DIAGRAM:return harpPedals()?MouseRepeatEditor::Harp:MouseRepeatEditor::None;
    case ElementType::CAPO:return capoSettings()?MouseRepeatEditor::Capo:MouseRepeatEditor::None;
    case ElementType::DYNAMIC:return MouseRepeatEditor::Dynamic;
    case ElementType::STAFF_VISIBILITY_INDICATOR:return mouseStaffVisibility()?MouseRepeatEditor::StaffVisibility:MouseRepeatEditor::None;
    case ElementType::TIE_SEGMENT:case ElementType::PARTIAL_TIE_SEGMENT:
        return mouseTieChoices().empty()?MouseRepeatEditor::None:MouseRepeatEditor::PartialTie;
    case ElementType::STRING_TUNINGS:return stringTuningSettings()?MouseRepeatEditor::Strings:MouseRepeatEditor::None;
    // Native text editor has the real engraving text cursor; don't invoke
    // the fret diagram's special chord-label editor on ordinary repeat click.
    case ElementType::FRET_DIAGRAM: return MouseRepeatEditor::None;
    default:return canEditScoreText()?MouseRepeatEditor::Text:MouseRepeatEditor::None;
    }
}
std::vector<ScoreSession::MouseTieChoice> ScoreSession::mouseTieChoices() const
{
    const auto* item=m_score?m_score->selection().element():nullptr;
    auto* tie=item&&item->isTieSegment()?toTieSegment(item)->tie():nullptr;
    if(!tie||!canChangeLayout()||(tie->isPartialTie()&&!toPartialTie(tie)->isOutgoing()))return {};
    tie->updatePossibleJumpPoints();
    const auto* list=tie->tieJumpPoints();
    if(!list||list->size()<2)return {};
    std::vector<MouseTieChoice> result;
    std::set<Note*> found;
    for(const auto* jump:*list)if(jump&&jump->note()&&found.insert(jump->note()).second)
        result.push_back({jump->id(),uiOriginal(jump->menuTitle()),jump->active()});
    return result;
}
bool ScoreSession::mouseToggleTieChoice(const String& id)
{
    auto* item=m_score?m_score->selection().element():nullptr;
    auto* tie=item&&item->isTieSegment()?toTieSegment(item)->tie():nullptr;
    if(!tie||!canChangeLayout()||(tie->isPartialTie()&&!toPartialTie(tie)->isOutgoing()))return false;
    tie->updatePossibleJumpPoints();
    auto* list=tie->tieJumpPoints();
    if(!list||list->size()<2||!list->findJumpPoint(id))return false;
    const auto old=historyIndex();
    // This original method owns its undo transaction and may replace the
    // outgoing tie with a full or partial tie. Do not nest another command.
    list->toggleJumpPoint(id);
    if(auto* replacement=list->startTie();replacement&&replacement!=tie&&!replacement->segmentsEmpty())
        m_score->select(replacement->frontSegment(),SelectType::SINGLE);
    ++m_paintRevision;
    const bool changed=historyIndex()!=old;
    if(changed)m_playbackEvents.reset();
    return changed;
}
void ScoreSession::mouseCloseTieChoices(size_t lastToggleHistory)
{
    auto* item=m_score?m_score->selection().element():nullptr;
    auto* tie=item&&item->isTieSegment()?toTieSegment(item)->tie():nullptr;
    if(!tie||!canChangeLayout()||!tie->allJumpPointsInactive()||!tie->startNote()||tie->startNote()->tieFor()!=tie)return;
    const auto old=historyIndex();
    if(edit("Remove partial tie",[&]{m_score->undoRemoveElement(tie);})&&old==lastToggleHistory&&historyIndex()>=2)
        m_score->undoStack()->mergeCommands(historyIndex()-2);
}
std::optional<ScoreSession::MouseStaffVisibility> ScoreSession::mouseStaffVisibility() const
{
    const auto* item=m_score?m_score->selection().element():nullptr;
    const auto* system=item&&item->isStaffVisibilityIndicator()?toStaffVisibilityIndicator(item)->system():nullptr;
    if(!system||!canChangeLayout()||system->staves().size()!=m_score->nstaves())return {};
    const auto it=std::find(m_score->systems().begin(),m_score->systems().end(),system);
    if(it==m_score->systems().end())return {};
    MouseStaffVisibility result;result.system=size_t(it-m_score->systems().begin());
    staff_idx_t idx=0;
    using mu::engraving::rendering::score::SystemLayout;
    for(const auto* part:m_score->parts()){
        MouseStaffChoice parent{part->instrument(system->tick())->nameAsPlainText().simplified(),idx,part->staves().size()};
        std::vector<MouseStaffChoice> children;
        for(const auto* staff:part->staves()){
            if(idx>=m_score->nstaves())return {};
            MouseStaffChoice child{staff->staffName(),idx,1,system->staff(idx)->show(),SystemLayout::canChangeSysStaffVisibility(system,idx),false,true};
            for(const auto* mb:system->measures())if(mb->isMeasure()&&toMeasure(mb)->hideStaffIfEmpty(idx)!=AutoOnOff::AUTO){child.canReset=true;break;}
            parent.visible|=child.visible;parent.canChange|=child.canChange;parent.canReset|=child.canReset;
            children.push_back(std::move(child));++idx;
        }
        if(parent.staffCount==0)continue;
        result.rows.push_back(std::move(parent));
        if(children.size()>1)result.rows.insert(result.rows.end(),children.begin(),children.end());
    }
    return result;
}
bool ScoreSession::mouseSetStaffVisibility(size_t first,size_t count,int value)
{
    const auto data=mouseStaffVisibility();
    if(!data||value<0||value>2||first>=m_score->nstaves()||!count||count>m_score->nstaves()-first)return false;
    auto* item=m_score->selection().element();
    auto* system=toStaffVisibilityIndicator(item)->system();
    const auto desired=value==0?AutoOnOff::AUTO:value==1?AutoOnOff::ON:AutoOnOff::OFF;
    // Original part and reset-all apply to every staff in the chosen range.
    // For a single staff visibility toggle, reject disabled controls.
    if(count==1&&value!=0&&!mu::engraving::rendering::score::SystemLayout::canChangeSysStaffVisibility(system,first))return false;
    return edit("Change staff visibility",[&]{
        for(size_t idx=first;idx<first+count;++idx)m_score->cmdSetHideStaffIfEmptyOverride(idx,system,desired);
    });
}

bool ScoreSession::mouseHasHit(size_t page,const PointF& local,double radius) const
{
    if(page>=pageCount())return false;
    staff_idx_t staff=muse::nidx;
    return !mouseHitElements(m_score,page,local,radius,&staff).empty();
}

bool ScoreSession::mouseDeferSelection(size_t page,const PointF& local,double radius) const
{
    if(page>=pageCount())return false;
    staff_idx_t staff=muse::nidx;
    const auto hits=mouseHitElements(m_score,page,local,radius,&staff);
    if(hits.empty())return false;
    const auto* item=hits.back();
    const auto& selection=m_score->selection();
    // Match desktop: don't collapse an existing multi/range selection
    // on press, since the user may intend to drag the entire selection.
    if(selection.isRange()){
        const auto rects=selectionRangeRects(page);
        return item->selected()||std::any_of(rects.begin(),rects.end(),[&](const auto& r){return r.contains(local);});
    }
    return item->selected()&&selection.elements().size()>1;
}

bool ScoreSession::mouseSelectAt(size_t page,const PointF& local,double radius,SelectionMode mode)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    staff_idx_t staff=muse::nidx;
    const auto hits=mouseHitElements(m_score,page,local,radius,&staff);auto* e=hits.empty()?nullptr:hits.back();
    if(!e){
        if(mode==SelectionMode::Single)m_score->deselectAll();
        ++m_paintRevision;return false;
    }
    if(staff==muse::nidx)staff=e->staffIdx();
    if(mode==SelectionMode::Context&&e->selected())return true;
    if(mode==SelectionMode::Add&&mouseCycleOverlap(page,local,radius))return true;
    if(mode==SelectionMode::Add){if(e->selected())m_score->deselect(e);else m_score->select(e,SelectType::ADD,staff);}
    else m_score->select(e,(mode==SelectionMode::NoteRange||mode==SelectionMode::Range)?SelectType::RANGE:SelectType::SINGLE,staff);
    ++m_paintRevision;return true;
}

bool ScoreSession::mouseSelectRectangle(size_t page,const RectF& area)
{
    return mouseSelectRectangles({{page,area}});
}

bool ScoreSession::mouseSelectRectangles(const std::vector<std::pair<size_t,RectF>>& areas)
{
    if(m_score->selection().isLocked())return false;
    // Original Score::lassoSelect selects items fully inside its canvas
    // rectangle, and lassoSelectEnd computes the exact staff/time range.
    // The port can display pages in a different screen arrangement, so map
    // each intersecting screen page separately before the same finalization.
    std::vector<EngravingItem*> selected;
    for(const auto& [page,area]:areas)if(page<pageCount()&&area.isValid()){
        for(auto* e:m_score->pages().at(page)->items(area))
            if(!e->isMeasure()&&e->selectable()&&area.contains(e->pageBoundingRect()))selected.push_back(e);
    }
    m_score->deselectAll();
    m_score->select(selected,SelectType::ADD,0);
    m_score->lassoSelectEnd();
    ++m_paintRevision;return !selected.empty();
}

// Original NotationInteraction::isOutgoingDragElementAllowed excludes
// notes, frames, guitar bend and note-line families. Use the real
// engraving clone as the prototype, and the existing native drop engine.
bool ScoreSession::mouseArmOutgoingElement(size_t page,const PointF& position,double radius)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    auto* e=itemNear(page,position,radius,false,false);
    if(!e)return false;
    switch(e->type()){
    case ElementType::MEASURE:case ElementType::NOTE:case ElementType::VBOX:case ElementType::HBOX:case ElementType::TBOX:case ElementType::FBOX:
    case ElementType::GUITAR_BEND:case ElementType::GUITAR_BEND_SEGMENT:case ElementType::GUITAR_BEND_HOLD:case ElementType::GUITAR_BEND_HOLD_SEGMENT:
    case ElementType::GUITAR_BEND_TEXT:case ElementType::NOTELINE:case ElementType::NOTELINE_SEGMENT:return false;
    default:break;
    }
    m_score->select(e,SelectType::SINGLE);++m_paintRevision;return true;
}
bool ScoreSession::mouseDropOutgoingElement(size_t page,const PointF& position,double radius)
{
    if(page>=pageCount()||m_score->selection().isLocked())return false;
    auto* source=m_score->selection().element();if(!source)return false;
    auto* target=itemNear(page,position,radius,false,false);if(!target||target==source)return false;
    std::unique_ptr<EngravingItem> prototype(source->isSpannerSegment()?toSpannerSegment(source)->spanner()->clone():source->clone());
    if(!prototype)return false;
    m_score->select(target,SelectType::SINGLE);
    return applyPaletteElement(*prototype);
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

void ScoreSession::drawSelectionRange(draw::Painter& painter, size_t page, double scale, draw::Color color) const
{
    const auto areas = selectionRangeRects(page);
    if (areas.empty()) {
        return;
    }
    // Match NotationInteraction::drawSelectionRange, with a constant screen-space minimum.
    using namespace draw;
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
    ChordRestNavigateOptions options { .disableOverRepeats = true };
    if (extend) options.skipGrace = true;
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
    EngravingItem* target = !extend && next->isChord() ? static_cast<EngravingItem*>(toChord(next)->upNote()) : next;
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

bool ScoreSession::mouseHitsSelectedDraggable(size_t page,const PointF& origin,double radius) const
{
    if(page>=pageCount()||m_score->readOnly()||m_score->selection().isLocked())return false;
    auto* e=itemNear(page,origin,radius,false,true);
    return e&&e->selected();
}

std::optional<DesktopElementEditInfo> ScoreSession::desktopElementEditInfo() const
{
    if(!m_score||m_score->readOnly()||m_score->selection().isLocked())return {};
    const auto* item=m_score->selection().element();
    if(!item||!item->isEditable()||item->isTextBase())return {};
    const int count=item->hasGrips()&&!item->isImage()?item->gripsCount():0;
    if(!count&&!item->isMovable())return {};
    return DesktopElementEditInfo{count?std::clamp(int(item->defaultGrip()),0,count-1):-1,count};
}

std::optional<DesktopElementEditInfo> ScoreSession::desktopAutoEditInfo() const
{
    const auto info=desktopElementEditInfo();
    const auto* item=m_score?m_score->selection().element():nullptr;
    return info&&item&&item->needStartEditingAfterSelecting()?info:std::nullopt;
}

bool ScoreSession::keyboardEditSelectedElement(DesktopElementKey key,DesktopElementModifiers mods,int& grip)
{
    const auto info=desktopElementEditInfo();if(!info||m_selectionDrag||m_score->undoStack()->hasActiveCommand())return false;
    auto* item=m_score->selection().element();
    // Original notation interaction restores generated brackets by system
    // and bracket indices after layout has recreated their graphics. The
    // persistent BracketItem is preferred if column ordering changes.
    size_t systemIndex=muse::nidx,bracketIndex=muse::nidx;
    const BracketItem* persistentBracket=nullptr;
    if(item->isBracket()){
        const auto* bracket=toBracket(item);
        if(const auto* system=bracket->system()){
            const auto& systems=m_score->systems();
            const auto systemIt=std::find(systems.begin(),systems.end(),system);
            const auto& brackets=system->brackets();
            const auto bracketIt=std::find(brackets.begin(),brackets.end(),bracket);
            if(systemIt!=systems.end()&&bracketIt!=brackets.end()){
                systemIndex=size_t(systemIt-systems.begin());bracketIndex=size_t(bracketIt-brackets.begin());
                persistentBracket=bracket->bi();
            }
        }
    }
    const auto restoreBracket=[&](){
        if(systemIndex==muse::nidx||bracketIndex==muse::nidx)return;
        const auto& systems=m_score->systems();
        if(systemIndex>=systems.size())return;
        const auto& brackets=systems[systemIndex]->brackets();
        auto found=std::find_if(brackets.begin(),brackets.end(),[&](const Bracket* b){return b->bi()==persistentBracket;});
        auto* restored=found!=brackets.end()?*found:bracketIndex<brackets.size()?brackets[bracketIndex]:nullptr;
        if(restored)m_score->select(restored,SelectType::SINGLE);
    };
    if(info->count&&(grip<0||grip>=info->count))grip=info->grip;
    if(!info->count)grip=-1;
    DragView view(m_score);EditData data(&view);data.isEditMode=true;data.curGrip=Grip(grip);
    const int keys[]{Key_Left,Key_Right,Key_Up,Key_Down,Key_Tab,Key_Backtab,Key_Home,Key_End,Key_Delete,Key_Backspace,Key_Return,' '};
    data.key=keys[size_t(key)];
    if(mods.shift)data.modifiers|=ShiftModifier;if(mods.ctrl)data.modifiers|=ControlModifier;
    if(mods.alt)data.modifiers|=AltModifier;if(mods.meta)data.modifiers|=MetaModifier;
    view.attachEdit(item,data);
    const auto before=historyIndex();
    m_score->startCmd(TranslatableString::untranslatable("Keystroke edit"));
    // Specialized engraver handlers (e.g. spanner endpoint changes with
    // Shift+arrows) get the same opportunity as original MuseScore first.
    if(data.element->edit(data)){
        grip=int(data.curGrip);view.finishGrip();m_score->endCmd();restoreBracket();++m_paintRevision;
        if(historyIndex()!=before)m_playbackEvents.reset();return true;
    }
    view.finishGrip();m_score->endCmd(true);restoreBracket();
    // Reacquire selection after command rollback. Never retain an item pointer
    // across layout, score switching, Undo or another physical key event.
    item=m_score->selection().element();if(!item||!desktopElementEditInfo())return false;
    if(mods.alt)return false;
    if((key==DesktopElementKey::Tab||key==DesktopElementKey::Backtab)&&info->count){
        EditData nav;nav.grips=info->count;nav.curGrip=Grip(grip);
        if(key==DesktopElementKey::Tab)item->nextGrip(nav);else item->prevGrip(nav);
        grip=int(nav.curGrip);++m_paintRevision;return true;
    }
    if(key!=DesktopElementKey::Left&&key!=DesktopElementKey::Right&&key!=DesktopElementKey::Up&&key!=DesktopElementKey::Down)return false;
    // Original nudge increments and grid minimum, with beam-specific steps.
    const double spatium=item->spatium();
    const double distance=item->isBeam()?spatium*(mods.ctrl?1.:.25):spatium*(mods.ctrl?MScore::nudgeStep10:MScore::nudgeStep);
    const double hRaster=item->isBeam()?4.:MScore::hRaster(),vRaster=item->isBeam()?4.:MScore::vRaster();
    const auto step=[&](double raster){return raster>0?std::max(distance,spatium/raster):distance;};
    EditData move(&view);move.curGrip=Grip(grip);move.isEditMode=true;move.modifiers=data.modifiers;
    move.hRaster=hRaster>0;move.vRaster=vRaster>0;
    if(key==DesktopElementKey::Left)move.delta=PointF(-step(hRaster),0.);
    if(key==DesktopElementKey::Right)move.delta=PointF(step(hRaster),0.);
    if(key==DesktopElementKey::Up)move.delta=PointF(0.,-step(vRaster));
    if(key==DesktopElementKey::Down)move.delta=PointF(0.,step(vRaster));
    move.evtDelta=move.moveDelta=move.delta;
    view.attachEdit(item,move);m_score->startCmd(TranslatableString::untranslatable("Keystroke edit"));
    if(grip>=0&&grip<move.grips){move.pos=move.grip[grip].center()+move.delta;view.startGripDrag();move.element->dragGrip(move);}
    else{move.element->startDrag(move);m_score->addRefresh(move.element->drag(move));move.element->endDrag(move);}
    grip=int(move.curGrip);view.finishGrip();m_score->endCmd();restoreBracket();++m_paintRevision;
    if(historyIndex()!=before)m_playbackEvents.reset();return true;
}

bool ScoreSession::keyboardTimeAnchors(bool show)
{
    if(!m_score)return false;
    const auto before=m_score->showAnchors();
    const auto* item=m_score->selection().element();
    if(show&&!m_inlineText&&item&&item->allowTimeAnchor()&&item->staffIdx()!=muse::nidx)
        EditTimeTickAnchors::updateAnchors(item);
    else m_score->hideAnchors();
    if(before==m_score->showAnchors())return false;
    ++m_paintRevision;return true;
}

bool ScoreSession::keyboardMoveTimeAnchor(bool forward,DesktopElementModifiers mods)
{
    if(!canChangeLayout()||m_inlineText||m_score->selection().isLocked())return false;
    auto* item=m_score->selection().element();
    if(!item||!item->allowTimeAnchor())return false;
    // Original ShortcutOverride consumes anchor editing on the selected
    // object; a spanner with no segment parent is handled by its own grip
    // editor rather than falling through into a note-range operation.
    if(!item->parentItem()||!item->parentItem()->isSegment()||item->staffIdx()==muse::nidx
       ||m_score->undoStack()->hasActiveCommand())return true;
    keyboardTimeAnchors(true);
    const auto before=historyIndex();
    auto flags=KeyboardModifier((mods.shift?ShiftModifier:0)|(mods.ctrl?ControlModifier:0)
        |(mods.alt?AltModifier:0)|(mods.meta?MetaModifier:0));
    m_score->startCmd(TranslatableString("undoableAction","Move element anchors"));
    MoveElementAnchors::moveElementAnchors(item,forward?Key_Right:Key_Left,flags);
    m_score->endCmd();
    ++m_paintRevision;
    if(historyIndex()!=before)m_playbackEvents.reset();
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
    std::vector<std::unique_ptr<ElementGroup>> groups;
};

bool ScoreSession::beginSelectionDrag(size_t page, const PointF& origin, std::optional<size_t> grip,bool desktop)
{
    auto* item = selectedItemOnPage(page);
    if(desktop&&!grip&&page<pageCount()&&m_score->selection().elements().size()>1){
        auto* hit=itemNear(page,origin,m_score->style().spatium()*.5,false,true);
        if(hit&&hit->selected())item=hit;
    }
    if (!item || m_selectionDrag || m_score->undoStack()->hasActiveCommand()
        || (grip ? *grip >= selectionGrips(page).size() : !(item->isMovable() || item->isNote()))) {
        return false;
    }
    auto drag = std::make_shared<SelectionDrag>(m_score, origin + m_score->pages().at(page)->canvasPos(), grip.has_value());
    // Original desktop NotationInteraction::startDrag builds engraving
    // ElementGroups, which preserve paired dynamics/hairpins and avoid
    // double moving linked selected items.
    if(desktop&&!grip&&m_score->selection().elements().size()>1){
        const auto range=m_score->selection().isRange();const auto type=item->type();
        const auto draggable=[range,type](const EngravingItem* e){return e&&e->selected()&&(!range||e->type()==type);};
        for(auto* e:m_score->selection().elements()){
            bool allowed=draggable(e);
            if(!allowed&&e->isSpanner()){auto* sp=toSpanner(e);allowed=!sp->segmentsEmpty()&&draggable(sp->frontSegment());}
            if(allowed){auto group=e->getDragGroup(draggable);if(group&&group->enabled())drag->groups.push_back(std::move(group));}
        }
        if(drag->groups.empty())return false;
    }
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
        if (!grip && !item->isNote() && drag->groups.empty()) {
            drag->grid.emplace(item->offset(), item->spatium() / MScore::hRaster(),
                               item->spatium() / MScore::vRaster());
        }
    }
    if (grip) {
        drag->edit.isEditMode = true;
        drag->edit.curGrip = static_cast<Grip>(*grip);
        drag->view.beginGrip(item, drag->edit);
    } else if(!drag->groups.empty()){
        for(auto& group:drag->groups)group->startDrag(drag->edit);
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
    } else if(!drag.groups.empty()){
        for(auto& group:drag.groups)m_score->addRefresh(group->drag(move));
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
    } else if(!drag->groups.empty()){
        for(auto& group:drag->groups)group->endDrag(drag->edit);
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
