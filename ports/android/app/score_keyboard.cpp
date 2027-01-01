// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <vector>

#include "engraving/dom/chord.h"
#include "engraving/dom/barline.h"
#include "engraving/editing/editdata.h"
#include "engraving/dom/drumset.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/hammeronpulloff.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/linkedobjects.h"
#include "engraving/dom/lyrics.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/navigate.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stringdata.h"
#include "engraving/dom/system.h"
#include "engraving/dom/utils.h"
#include "engraving/dom/box.h"
#include "engraving/editing/editchord.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/editing/undo.h"
#include "engraving/rw/xmlreader.h"

namespace muse::android {
using namespace mu::engraving;
namespace {
ChordRest* selectedCR(Score* score)
{
    if(auto* cr=score->selection().activeCR())return cr;
    if(auto* cr=score->selection().lastChordRest())return cr;
    return score->noteEntryMode()?score->inputState().cr():nullptr;
}
ChordRest* asCR(EngravingItem* element)
{
    if(!element)return nullptr;
    if(element->isNote())return toNote(element)->chord();
    return element->isChordRest()?toChordRest(element):nullptr;
}
}

DesktopScoreKeyState ScoreSession::desktopScoreKeyState() const
{
    DesktopScoreKeyState state;
    if(!m_score)return state;
    const auto& input=m_score->inputState();
    state.noteInput=m_score->noteEntryMode();
    state.tabInput=state.noteInput&&input.isValid()&&input.staffGroup()==StaffGroup::TAB;
    state.byDuration=state.noteInput&&input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION);
    state.rangeSelected=m_score->selection().isRange();
    state.realtime=state.noteInput&&realtimeIntervalMs()>0;
    state.selection=hasSelection();
    if(const auto text=scoreTextState()){
        state.textEditing=true;
        state.lyricsText=text->kind==ScoreTextKind::Lyrics;
        state.harmonyText=text->kind==ScoreTextKind::Chord||text->kind==ScoreTextKind::Roman||text->kind==ScoreTextKind::Nashville;
        state.figuredBassText=text->kind==ScoreTextKind::FiguredBass;
        state.textNavigable=state.lyricsText||state.harmonyText||state.figuredBassText||text->kind==ScoreTextKind::Fingering
            ||text->kind==ScoreTextKind::GuitarLeft||text->kind==ScoreTextKind::GuitarRight||text->kind==ScoreTextKind::StringNumber||text->kind==ScoreTextKind::Sticking;
    }
    return state;
}

// See original NotationActionController::move / movePitchDiatonic,
// NotationInteraction::addToSelection / expandSelection / moveElementSelection.
std::optional<MeasureLocation> ScoreSession::keyboardNavigate(ScoreKeyboardNav command)
{
    if(!m_score||m_score->selection().isLocked())return {};
    auto& selection=m_score->selection();
    const bool entering=m_score->noteEntryMode();
    EngravingItem* target=nullptr;
    bool extend=false, alreadySelected=false;
    const auto selectEnd=[&](bool first,bool frame) {
        return first?m_score->firstElement(frame):m_score->lastElement(frame);
    };
    auto* cr=selectedCR(m_score);
    switch(command){
    case ScoreKeyboardNav::GetLocation:
        // Original get-location restores the previous score selection or
        // first element, makes it visible and requests note playback.
        target=selection.element();
        if(!target)if(auto* current=selection.currentCR())
            target=current->isChord()?static_cast<EngravingItem*>(toChord(current)->upNote()):current;
        if(!target)target=m_score->firstElement(false);
        if(target&&(target->isNote()||target->isHarmony()))m_score->setPlayNote(true);
        break;
    case ScoreKeyboardNav::FirstElement: target=selectEnd(true,false);break;
    case ScoreKeyboardNav::LastElement: target=selectEnd(false,true);break;
    case ScoreKeyboardNav::PreviousChord:case ScoreKeyboardNav::NextChord:
    case ScoreKeyboardNav::PreviousMeasure:case ScoreKeyboardNav::NextMeasure:{
        const bool next=command==ScoreKeyboardNav::NextChord||command==ScoreKeyboardNav::NextMeasure;
        const bool measure=command==ScoreKeyboardNav::PreviousMeasure||command==ScoreKeyboardNav::NextMeasure;
        // In normal score context selection is the cursor; the original
        // Score::move also handles the independent note-input cursor.
        if(auto* e=selection.element();e&&e->isTextBase()&&!entering&&!m_score->readOnly()){
            const double step=(measure?MScore::nudgeStep10:MScore::nudgeStep)*e->spatium()*(next?1.:-1.);
            edit("Nudge element",[&]{e->undoChangeProperty(Pid::OFFSET,e->offset()+PointF(step,0.),PropertyFlags::UNSTYLED);});
            target=e;alreadySelected=true;break;
        }
        if(selection.isNone()){
            if(auto* previous=selection.currentCR())target=previous->isChord()?static_cast<EngravingItem*>(toChord(previous)->upNote()):previous;
            else target=m_score->firstElement(false);
            break;
        }
        target=m_score->move(measure?(next?u"next-measure":u"prev-measure"):(next?u"next-chord":u"prev-chord"));
        alreadySelected=true;
        break;
    }
    case ScoreKeyboardNav::ExtendPreviousChord:case ScoreKeyboardNav::ExtendNextChord:{
        if(entering||!cr)return {};
        ChordRestNavigateOptions options;options.skipGrace=true;
        target=command==ScoreKeyboardNav::ExtendNextChord?nextChordRest(cr,options):prevChordRest(cr,options);
        extend=true;break;
    }
    case ScoreKeyboardNav::ExtendPreviousMeasure:case ScoreKeyboardNav::ExtendNextMeasure:
        if(entering||!cr)return {};
        target=command==ScoreKeyboardNav::ExtendNextMeasure?m_score->nextMeasure(cr,true,true):m_score->prevMeasure(cr,true);
        extend=true;break;
    case ScoreKeyboardNav::ExtendStaffAbove:case ScoreKeyboardNav::ExtendStaffBelow:
        if(entering||!cr)return {};
        target=command==ScoreKeyboardNav::ExtendStaffAbove?m_score->upStaff(cr):m_score->downStaff(cr);
        extend=true;break;
    case ScoreKeyboardNav::ExtendBeginSystem:case ScoreKeyboardNav::ExtendEndSystem:
    case ScoreKeyboardNav::ExtendBeginScore:case ScoreKeyboardNav::ExtendEndScore:{
        if(entering||!cr||!cr->measure())return {};
        const bool begin=command==ScoreKeyboardNav::ExtendBeginSystem||command==ScoreKeyboardNav::ExtendBeginScore;
        const bool whole=command==ScoreKeyboardNav::ExtendBeginScore||command==ScoreKeyboardNav::ExtendEndScore;
        const auto* system=cr->measure()->system();
        auto* measure=whole?(begin?m_score->firstMeasureMM():m_score->lastMeasureMM()):
                          (system?(begin?system->firstMeasure():system->lastMeasure()):nullptr);
        if(measure)if(auto* segment=begin?measure->first():measure->last())
            target=begin?segment->nextChordRest(cr->track()):segment->nextChordRest(cr->track(),true);
        extend=true;break;
    }
    case ScoreKeyboardNav::PreviousElement:case ScoreKeyboardNav::NextElement:{
        const bool next=command==ScoreKeyboardNav::NextElement;
        if(!selection.isNone())target=next?m_score->nextElement():m_score->prevElement();
        else if(auto* previous=selection.currentCR())
            target=previous->isChord()?static_cast<EngravingItem*>(toChord(previous)->upNote()):previous;
        else target=selectEnd(next,true);
        // Vertical frame contents aren't visible in continuous/horizontal layout.
        if(m_score->isLayoutMode(LayoutMode::LINE)||m_score->isLayoutMode(LayoutMode::HORIZONTAL_FIXED)){
            while(target){
                const auto* frame=target->findAncestor(ElementType::VBOX);
                if(!frame)break;
                const auto* box=toVBox(frame);
                auto* nextBase=next?box->nextMM():box->prevMM();
                if(!nextBase||!nextBase->isMeasure()){target=nullptr;break;}
                const auto* active=selection.currentCR();
                auto* measure=toMeasure(nextBase);
                target=next?measure->nextElementStaff(active?active->staffIdx():0,nextBase):
                            measure->prevElementStaff(active?active->staffIdx():0,nextBase);
            }
        }
        break;
    }
    case ScoreKeyboardNav::PreviousSegmentElement:case ScoreKeyboardNav::NextSegmentElement:{
        const bool next=command==ScoreKeyboardNav::NextSegmentElement;
        target=selection.element();
        if(!target&&!selection.elements().empty())target=next?selection.elements().back():selection.elements().front();
        if(target)target=next?target->nextSegmentElement():target->prevSegmentElement();
        if(!target)target=selectEnd(next,true);
        break;
    }
    case ScoreKeyboardNav::ChordAbove:case ScoreKeyboardNav::ChordBelow:{
        auto* e=selection.element();if(!e||!(e->isNote()||e->isRest()))return {};
        target=command==ScoreKeyboardNav::ChordAbove?m_score->upAlt(e):m_score->downAlt(e);
        break;
    }
    case ScoreKeyboardNav::ChordTop:case ScoreKeyboardNav::ChordBottom:{
        auto* e=selection.element();if(!e||!e->isNote())return {};
        target=command==ScoreKeyboardNav::ChordTop?m_score->upAltCtrl(toNote(e)):m_score->downAltCtrl(toNote(e));
        break;
    }
    }
    if(!target)return {};
    if(!alreadySelected)m_score->select(target,extend?SelectType::RANGE:SelectType::SINGLE,target->staffIdx());
    ++m_paintRevision;
    const auto& pages=m_score->pages();
    const Page* page=nullptr;
    if(const auto* p=target->findAncestor(ElementType::PAGE))page=toPage(p);
    if(!page)if(const auto* current=asCR(target);current&&current->measure()&&current->measure()->system())
        page=current->measure()->system()->page();
    const auto it=std::find(pages.begin(),pages.end(),page);
    if(it==pages.end())return {};
    return MeasureLocation{size_t(it-pages.begin()),target->pageBoundingRect().center()};
}

// Original NotationInteraction::findAndSelectChordRest on pause-and-select:
// use the last selected staff/voice and search backwards from the played tick.
bool ScoreSession::keyboardSelectPlaybackTick(int tick)
{
    if(!m_score||m_score->selection().isLocked()||tick<0)return false;
    auto& selection=m_score->selection();
    staff_idx_t staff=0;voice_idx_t voice=0;
    if(selection.isRange())staff=selection.staffStart();
    else if(!selection.elements().empty()){
        const auto* item=selection.elements().back();if(item&&item->staffIdx()<m_score->nstaves()){staff=item->staffIdx();voice=item->voice();}
    }
    auto* segment=m_score->tick2leftSegment(Fraction::fromTicks(tick),false,SegmentType::ChordRest);
    for(;segment;segment=segment->prev(SegmentType::ChordRest)){
        auto* e=segment->element(staff2track(staff,voice));
        if(!e||!e->isChordRest()){
            e=nullptr;
            for(voice_idx_t v=0;v<VOICES;v++){
                auto* candidate=segment->element(staff2track(staff,v));
                if(candidate&&candidate->isChordRest()){e=candidate;break;}
            }
        }
        if(!e)continue;
        std::vector<EngravingItem*> items;
        if(e->isChord())for(auto* note:toChord(e)->notes())items.push_back(note);
        else items.push_back(e);
        if(items.empty())return false;
        m_score->select(items.front(),SelectType::SINGLE);
        for(size_t i=1;i<items.size();++i)m_score->select(items[i],SelectType::ADD);
        ++m_paintRevision;return true;
    }
    return false;
}

bool ScoreSession::keyboardEdit(ScoreKeyboardEdit command,int value,size_t page,int* requestedGrip)
{
    if(!m_score||m_score->readOnly()||m_score->selection().isLocked())return false;
    auto& input=m_score->inputState();
    auto& selection=m_score->selection();
    const bool entering=m_score->noteEntryMode();
    switch(command){
    case ScoreKeyboardEdit::ExtendToNextNote:
        if(selection.isNone())return false;
        return edit("Extend to next note",[&]{m_score->cmdExtendToNextNote();});
    case ScoreKeyboardEdit::Slur:
    case ScoreKeyboardEdit::HammerOnPullOff:{
        if(selection.isNone())return false;
        const bool hopo=command==ScoreKeyboardEdit::HammerOnPullOff;
        // Preserve original note-entry S toggle, independent of touch tool.
        if(!hopo&&entering&&input.slur()){
            if(auto* segment=input.slur()->frontSegment())segment->setSelected(false);
            input.setSlur(nullptr);++m_paintRevision;return true;
        }
        // Original NotationInteraction::doAddSlur selects chord-only endpoints
        // per voice for a range, a single note followed by an implicit next
        // chord, or first/last selected chord/barline/header in a list.
        const auto elements=selection.uniqueElements();
        std::vector<std::pair<EngravingItem*,EngravingItem*>> endpoints;
        const auto valid=[](EngravingItem* e){return e&&(!e->isChord()||!toChord(e)->isTrillCueNote());};
        if(selection.isRange()){
            for(track_idx_t track=staff2track(selection.staffStart());track<staff2track(selection.staffEnd());++track){
                ChordRest* first=nullptr;ChordRest* last=nullptr;
                for(auto* element:elements){
                    auto* cr=asCR(element);if(!cr||!cr->isChord()||cr->track()!=track)continue;
                    if(!first||cr->tick()<first->tick())first=cr;
                    if(!last||cr->tick()>last->tick())last=cr;
                }
                if(first&&last&&first!=last&&valid(first)&&valid(last))endpoints.emplace_back(first,last);
            }
        }else if(selection.isSingle()){
            auto* element=selection.element();
            if(element&&element->isNote()&&valid(toNote(element)->chord()))endpoints.emplace_back(toNote(element)->chord(),nullptr);
            else if(hopo&&element&&element->isSlurSegment()){
                auto* slur=toSlurSegment(element)->slur();
                if(valid(slur->startElement())&&valid(slur->endElement()))endpoints.emplace_back(slur->startElement(),slur->endElement());
            }
        }else{
            EngravingItem* first=nullptr;EngravingItem* last=nullptr;
            for(auto* element:elements){
                if(element->isNote())element=toNote(element)->chord();
                const auto* measure=element->findMeasure();
                const bool header=measure&&measure->header()&&element->tick()==measure->tick();
                if(!element->isChord()&&!element->isBarLine()&&!header)continue;
                if(!first||element->isBefore(first))first=element;
                if(!last||last->isBefore(element))last=element;
            }
            if(first==last&&first&&first->isChordRest()){
                ChordRestNavigateOptions options;options.disableOverRepeats=true;
                last=nextChordRest(toChordRest(first),options);
            }
            if(first&&last&&(first->isChordRest()||last->isChordRest())&&valid(first)&&valid(last))
                endpoints.emplace_back(first,last);
        }
        if(endpoints.empty())return false;
        // The temporary templates are not score elements; flags become real
        // editable properties only on the actual clone inserted by addSlur.
        std::shared_ptr<Slur> prototype=hopo?std::static_pointer_cast<Slur>(Factory::makeHammerOnPullOff(m_score->dummy())):nullptr;
        Slur* focus=nullptr;
        const bool changed=edit("Add slur",[&]{
            for(const auto& [firstItem,lastItem]:endpoints){
                ChordRest* first=asCR(firstItem);ChordRest* last=asCR(lastItem);
                auto partial=prototype;
                const auto* measure=firstItem->findMeasure();
                const bool header=measure&&measure->header()&&firstItem->tick()==measure->tick()&&!firstItem->isChordRest();
                if(lastItem&&((firstItem->isBarLine()!=lastItem->isBarLine())||(header&&lastItem->isChordRest()))){
                    const bool outgoing=firstItem->isChordRest();
                    const auto* other=outgoing?lastItem:firstItem;
                    auto* cr=outgoing?first:last;
                    const auto* seg1=firstItem->findAncestor(ElementType::SEGMENT);
                    const auto* seg2=lastItem->findAncestor(ElementType::SEGMENT);
                    if(!cr||!seg1||!seg2||!other->findMeasure())continue;
                    const auto* a=toSegment(seg1);const auto* b=toSegment(seg2);
                    if(!header&&segmentsAreInDifferentRepeatSegments(a,b)&&!isValidBarLineForRepeatSection(a,b))continue;
                    partial=hopo?std::static_pointer_cast<Slur>(Factory::makeHammerOnPullOff(m_score->dummy())):Factory::makeSlur(m_score->dummy());
                    if(outgoing){
                        partial->setOutgoing(true);first=cr;last=other->findMeasure()->lastChordRest(other->track());
                    }else{
                        partial->setIncoming(true);last=cr;
                        auto* start=other->findMeasure();
                        if(other->isBarLine()&&toBarLine(other)->barLineType()==BarLineType::END_REPEAT)start=start->nextMeasure();
                        first=start?start->firstChordRest(other->track()):nullptr;
                    }
                    if(!first||!last)continue;
                }else if(!first||(lastItem&&!last))continue;
                auto* slur=first->slur(last);
                const bool replace=slur&&slur->slurDirection()==DirectionV::AUTO&&hopo;
                if(replace){m_score->undoRemoveElement(slur);slur=nullptr;}
                if(!slur||slur->slurDirection()!=DirectionV::AUTO)slur=m_score->addSlur(first,last,partial.get());
                if(!slur)continue;
                if(entering)input.setSlur(slur);
                else if(!lastItem||replace)focus=slur;
            }
        });
        if(focus&&!focus->segmentsEmpty()){
            if(auto* segment=focus->frontSegment()){
                m_score->select(segment,SelectType::SINGLE);++m_paintRevision;
                if(requestedGrip)*requestedGrip=int(Grip::END);
                return true;
            }
        }
        return changed;
    }
    case ScoreKeyboardEdit::GuitarBend:{
        // Original NotationInteraction::addGuitarBend: two selected notes on
        // different ticks form a note-to-note bend; otherwise bend each note.
        const auto notes=selection.noteList();
        if(notes.empty())return false;
        GuitarBend* bend=nullptr;
        const auto type=value==0?GuitarBendType::BEND:GuitarBendType::GRACE_NOTE_BEND;
        const bool pair=selection.isList()&&notes.size()==2&&notes.back()->tick()>notes.front()->tick();
        const bool changed=edit("Enter guitar bend",[&]{
            if(pair)bend=m_score->addGuitarBend(type,notes.front(),notes.back());
            else for(auto* note:notes)bend=m_score->addGuitarBend(type,note,nullptr);
        });
        if(bend){m_score->select(bend,SelectType::SINGLE);++m_paintRevision;}
        return changed&&bend;
    }
    case ScoreKeyboardEdit::EnterNote:case ScoreKeyboardEdit::ChordNote:
        enterNote(value,command==ScoreKeyboardEdit::ChordNote,page);return true;
    case ScoreKeyboardEdit::Rest:enterRest(page);return true;
    case ScoreKeyboardEdit::InsertNote:{
        if(!entering&&!startNoteInput(NoteEntryMethod::BY_NOTE_NAME,page))return false;
        NoteInputParams params;
        if(!input.isValid()||!m_score->resolveNoteInputParams(value,false,params))return false;
        return edit("Insert note",[&]{m_score->cmdAddPitch(params,false,true);});
    }
    case ScoreKeyboardEdit::TabDigit:
        // Physical digit input uses the real desktop digit concatenation; the
        // touch full-fret picker intentionally remains unchanged.
        if(!entering||!input.isValid()||input.staffGroup()!=StaffGroup::TAB||value<0||value>24)return false;
        return edit("Enter note at fret",[&]{m_score->cmdAddFret(value);});
    case ScoreKeyboardEdit::TabString:{
        if(!entering||!input.isValid()||input.staffGroup()!=StaffGroup::TAB||!input.staff())return false;
        const auto* staff=input.staff();
        const auto* data=staff->part()->stringData(input.tick(),input.staffIdx());
        if(!data)return false;
        int step=value*(staff->staffType(input.tick())->upsideDown()?-1:1);
        const int string=input.string()+step;
        if(string<0||string>=int(data->strings()))return false;
        input.setString(string);
        if(const auto* cr=input.cr();cr&&cr->isChord())
            for(auto* note:toChord(cr)->notes())if(note->string()==string){m_score->select(note,SelectType::SINGLE);break;}
        ++m_paintRevision;return true;
    }
    case ScoreKeyboardEdit::Pitch:{
        const bool up=value>0;const int mode=std::abs(value);
        auto* e=selection.element();
        if(entering&&input.isValid()&&input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION)){
            // Original notation note input: arrows change the pending input
            // pitches rather than transpose music already committed.
            input.setRest(false);input.setAccidentalType(AccidentalType::NONE);
            NoteValList notes;
            for(const auto& old:input.notes()){
                NoteVal note=old;
                if(const auto* drums=input.drumset()){
                    note.pitch=up?drums->nextPitch(old.pitch):drums->prevPitch(old.pitch);
                    if(!drums->isValid(note.pitch))continue;
                    note.headGroup=drums->noteHead(note.pitch);
                }else if(mode==2)note.pitch=std::clamp(note.pitch+(up?12:-12),0,127);
                else{
                    Position pos{.segment=input.segment(),.staffIdx=input.staffIdx(),.line=noteValToLine(old,input.staff(),input.tick())+(up?-1:1),.pos={}};
                    bool error=false;note=m_score->noteValForPosition(pos,input.accidentalType(),error);
                    if(error)continue;
                }
                notes.push_back(note);
            }
            if(const auto* drums=input.drumset();drums&&!notes.empty()){
                input.setDrumNote(notes.front().pitch);input.setVoice(drums->voice(notes.front().pitch));
            }
            input.setNotes(notes);++m_paintRevision;return true;
        }
        if(entering&&input.isValid()&&input.staffGroup()==StaffGroup::TAB&&mode!=3){
            if(mode==2)edit("Change pitch",[&]{m_score->upDown(up,UpDownMode::OCTAVE);});
            return keyboardEdit(ScoreKeyboardEdit::TabString,up?-1:1,page);
        }
        if(e&&e->isLyrics()&&mode==1)return edit("Move lyrics",[&]{m_score->cmdMoveLyrics(toLyrics(e),up?DirectionV::UP:DirectionV::DOWN);});
        if(e&&(e->isTextBase()||e->isArticulationFamily())&&mode!=3){
            const double step=(mode==2?MScore::nudgeStep10:MScore::nudgeStep)*e->spatium()*(up?-1:1);
            return edit("Nudge element",[&]{e->undoChangeProperty(Pid::OFFSET,e->offset()+PointF(0.,step),PropertyFlags::UNSTYLED);});
        }
        if(e&&e->isRest())return edit("Change vertical position",[&]{m_score->cmdMoveRest(toRest(e),up?DirectionV::UP:DirectionV::DOWN);});
        if(selection.isNone()){
            if(auto* first=m_score->firstElement(false)){m_score->select(first,SelectType::SINGLE);++m_paintRevision;return true;}
            return false;
        }
        return edit("Change pitch",[&]{m_score->upDown(up,mode==2?UpDownMode::OCTAVE:mode==3?UpDownMode::DIATONIC:UpDownMode::CHROMATIC);});
    }
    case ScoreKeyboardEdit::Interval:{
        std::vector<Note*> notes;
        if(selection.isRange()){
            const bool multi=selection.rangeContainsMultiNoteChords();
            for(auto* cr:m_score->getSelectedChordRests()){
                if(!cr||!cr->isChord())continue;
                const auto& chord=toChord(cr)->notes();
                for(size_t i=0;i<chord.size();i++){
                    size_t index=value>0?chord.size()-i-1:i;
                    if(m_score->selectionFilter().canSelectNoteIdx(index,chord.size(),multi)){notes.push_back(chord[index]);break;}
                }
            }
        }else notes=selection.noteList();
        if(notes.empty())return false;
        return edit("Add interval",[&]{m_score->addInterval(value,notes);});
    }
    case ScoreKeyboardEdit::Duration:
        if(entering)return edit(value<0?"Double note input duration":"Halve note input duration",[&]{
            if(value<0)m_score->cmdPadNoteIncreaseTAB();else m_score->cmdPadNoteDecreaseTAB();});
        [[fallthrough]];
    case ScoreKeyboardEdit::DottedDuration:
        if(selection.isNone())return false;
        return edit(value<0?"Increase duration":"Decrease duration",[&]{m_score->cmdIncDecDuration(value,command==ScoreKeyboardEdit::DottedDuration);});
    case ScoreKeyboardEdit::ChordTie:
        if(entering){addTie();return true;}
        if(!hasSelectedNote())return false;
        m_score->cmdAddTie(true);++m_paintRevision;m_playbackEvents.reset();return true;
    case ScoreKeyboardEdit::FlipHorizontal:return edit("Flip horizontally",[&]{m_score->cmdFlipHorizontally();});
    case ScoreKeyboardEdit::FullMeasureRest:return edit("Full measure rest",[&]{m_score->cmdFullMeasureRest();});
    case ScoreKeyboardEdit::InsertMeasure:return editMeasures(MeasureEdit::InsertBefore,1);
    case ScoreKeyboardEdit::Parentheses:return edit("Add parentheses",[&]{m_score->cmdToggleParentheses();});
    case ScoreKeyboardEdit::MirrorNote:return edit("Mirror notehead",[&]{m_score->cmdMirrorNoteHead();});
    case ScoreKeyboardEdit::ResetShapes:return edit("Reset shapes and positions",[&]{
        for(auto* item:selection.elements()){
            item->reset();
            if(item->isSpanner())for(auto* segment:toSpanner(item)->spannerSegments())segment->reset();
        }});
    case ScoreKeyboardEdit::ToggleMmrest:return edit("Toggle multimeasure rests",[&]{m_score->cmdToggleMmrest();});
    case ScoreKeyboardEdit::VoiceAssignment:return edit("Change voice assignment",[&]{
        m_score->changeSelectedElementsVoiceAssignment(value==0?VoiceAssignment::ALL_VOICE_IN_INSTRUMENT:VoiceAssignment::ALL_VOICE_IN_STAFF);});
    case ScoreKeyboardEdit::Hairpin:{
        std::vector<Hairpin*> hairpins;
        const bool changed=edit("Add hairpin",[&]{
            hairpins=m_score->addHairpins(value>0?HairpinType::CRESC_HAIRPIN:HairpinType::DIM_HAIRPIN);
        });
        // Original selects the actual segment only after command/layout.
        if(!entering&&hairpins.size()==1&&!hairpins.front()->segmentsEmpty()){
            m_score->select(hairpins.front()->frontSegment(),SelectType::SINGLE);++m_paintRevision;
            if(requestedGrip)*requestedGrip=int(Grip::END);
        }
        return changed;
    }
    case ScoreKeyboardEdit::ApplySystemLock:return edit("Apply system lock to selection",[&]{EditSystemLocks::applyLockToSelection(m_score);});
    case ScoreKeyboardEdit::MoveStaff:return edit("Move chord/rest to staff",[&]{
        for(auto* e:selection.uniqueElements())if(auto* cr=asCR(e)){
            if(value<0)m_score->moveUp(cr);else m_score->moveDown(cr);
        }});
    case ScoreKeyboardEdit::SwapChord:{
        if(!entering)return false;
        auto* cr=asCR(m_score->getSelectedElement());if(!cr)return false;
        std::vector<ChordRest*> links;
        if(cr->links())for(auto* link:*cr->links())links.push_back(toChordRest(link));else links.push_back(cr);
        return edit("Move chord/rest",[&]{
            for(auto* first:links){
                if(first->isRest()&&first->measure()&&first->measure()->isMMRest())break;
                ChordRest* second;
                if(value<0){second=first;first=prevChordRest(second);}else second=nextChordRest(first);
                if(first&&second&&first->measure()==second->measure()&&!first->tuplet()&&!second->tuplet()
                    &&first->durationType()==second->durationType()&&first->ticks()==second->ticks()
                    &&!(first->isChord()&&second->isChord()&&toChord(first)->tremoloTwoChord()&&toChord(second)->tremoloTwoChord()
                      &&toChord(first)->tremoloTwoChord()!=toChord(second)->tremoloTwoChord()))
                    m_score->undo(new SwapCR(first,second));
            }});
    }
    case ScoreKeyboardEdit::RepeatSelection:{
        if(entering&&selection.isSingle()){
            auto* e=selection.element();if(!e||input.endOfScore())return false;
            Chord* chord=e->isNote()?toNote(e)->chord():nullptr;
            if(e->isRest())for(auto* seg=toRest(e)->segment()->prev1WithElemsOnTrack(e->track());seg;seg=seg->prev1WithElemsOnTrack(e->track())){
                if(seg->element(e->track())->isChord()){chord=toChord(seg->element(e->track()));break;}
            }
            if(!chord)return false;
            return edit("Repeat selection",[&]{for(auto* note:chord->notes()){auto val=note->noteVal();m_score->addPitch(val,note!=chord->notes().front());}});
        }
        if(selection.isList()&&!selection.noteList().empty()){
            if(selection.tickStart()!=selection.tickEnd())return false;
            m_score->startCmd(TranslatableString::untranslatable("Repeat selection"));
            const bool ok=m_score->cmdRepeatListSelection();
            m_score->endCmd(!ok);if(ok){++m_paintRevision;m_playbackEvents.reset();}return ok;
        }
        if(selection.isList()){
            auto* cr=m_score->getSelectedChordRest();if(!cr)return false;
            m_score->select(cr,SelectType::RANGE);
        }
        if(!selection.isRange()||!selection.canCopy())return false;
        XmlReader xml(selection.mimeData());
        auto* end=selection.endSegment();if(end&&!end->isChordRest())end=end->next1(SegmentType::ChordRest);
        if(!end)return false;
        for(track_idx_t track=staff2track(selection.staffStart());track<staff2track(selection.staffStart()+1);track++)
            if(auto* e=end->element(track)){
                m_score->startCmd(TranslatableString::untranslatable("Repeat selection"));
                auto* cr=toChordRest(e);
                const bool ok=m_score->pasteStaff(xml,cr->segment(),cr->staffIdx());
                m_score->endCmd(!ok);if(ok){++m_paintRevision;m_playbackEvents.reset();}return ok;
            }
        return false;
    }
    case ScoreKeyboardEdit::ToggleInsertMode:
        return startNoteInput(entering&&input.usingNoteEntryMethod(NoteEntryMethod::TIMEWISE)?
                              NoteEntryMethod::BY_NOTE_NAME:NoteEntryMethod::TIMEWISE,page);
    }
    return false;
}
}
