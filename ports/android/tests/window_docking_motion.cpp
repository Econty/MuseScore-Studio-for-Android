// SPDX-License-Identifier: GPL-3.0-only
#include "../app/panel_deck.h"
#include "../app/workspace_dock_cue.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
using namespace muse;
using namespace muse::android;
static PanelFrame frameFor(const PanelDeck& deck,Panel p,double now)
{
    const auto frames=deck.frames(now);
    const auto i=std::find_if(frames.begin(),frames.end(),[&](const auto& f){return f.panel==p;});
    assert(i!=frames.end());return *i;
}
static bool near(double a,double b){return std::abs(a-b)<.001;}
int main()
{
    const RectF stage(0.,108.,1200.,690.);
    size_t cases=0;
    for(size_t i=0;i<panelIndex(Panel::Count);++i){
        const auto p=Panel(i);
        for(auto edge:{DockEdge::Left,DockEdge::Right,DockEdge::Top,DockEdge::Bottom}){
            if(panelDragDestination(p,edge)!=edge)continue;
            PanelDeck deck;deck.setStage(stage);deck.setViewport(RectF(0,0,1200,850));
            PanelPlacements layout{};layout[i]={true,DockEdge::None,420.,380.,270.,207.,1,true};deck.restore(layout);
            const auto orig=deck.bounds(p),area=deck.floatingStage();
            const auto grip=orig.topLeft()+PointF(95.,16.);
            const auto delta=edge==DockEdge::Left?PointF(area.left()-orig.left()+4.,0.):
                edge==DockEdge::Right?PointF(area.right()-orig.right()-4.,0.):
                edge==DockEdge::Top?PointF(0.,area.top()-orig.top()+4.):PointF(0.,area.bottom()-orig.bottom()-4.);
            assert(deck.begin(p,grip,false,100.)==PanelDeck::Mode::Move);
            deck.update(grip+delta,120.);
            assert(deck.candidate()==edge);
            auto cue=workspaceDockCue(deck,{},{});
            assert(cue.valid()&&cue.edge==edge&&cue.stage==deck.panelStage(p)&&cue.bounds==deck.bounds(p));
            deck.advance(125.);
            const auto pre=frameFor(deck,p,125.);
            deck.finish(grip+delta,130.,false);
            const auto at=frameFor(deck,p,130.);
            assert(at.morphing&&near(at.dockBlend,0.)&&at.bounds==pre.bounds);
            assert(deck.layout()[i].edge==edge);
            assert(!workspaceDockCue(deck,{},{}).valid()); // No ghost target after release.
            double previous=0.;
            for(double t:{150.,180.,230.,300.,410.}){
                deck.advance(t);const auto f=frameFor(deck,p,t);
                assert(f.dockBlend>=previous&&f.dockBlend<1.&&f.bounds.isValid());
                previous=f.dockBlend;
            }
            deck.advance(490.);const auto settled=frameFor(deck,p,490.);
            assert(!settled.morphing&&near(settled.dockBlend,1.)&&settled.bounds==deck.bounds(p));
            const auto dockGrip=deck.grip(p).center();
            const auto inward=edge==DockEdge::Left?PointF(1.,0.):edge==DockEdge::Right?PointF(-1.,0.):
                edge==DockEdge::Top?PointF(0.,1.):PointF(0.,-1.);
            assert(deck.begin(p,dockGrip,true,500.)==PanelDeck::Mode::Move);
            deck.update(dockGrip+inward*8.,510.);
            assert(deck.layout()[i].edge==edge);
            deck.update(dockGrip+inward*60.,520.);
            assert(deck.layout()[i].edge==DockEdge::None);
            const auto transition=frameFor(deck,p,520.);
            if(deck.dockedSidebar(p)||p==Panel::NoteInput)assert(transition.bounds.isValid());
            deck.update(dockGrip+inward*110.,550.);
            const auto after=frameFor(deck,p,550.);
            assert(after.bounds.isValid());
            deck.finish(dockGrip+inward*110.,560.,false);
            deck.advance(1000.);const auto floated=frameFor(deck,p,1000.);
            assert(!floated.morphing&&near(floated.dockBlend,0.)&&deck.layout()[i].edge==DockEdge::None);
            if(verticalPanel(p)||horizontalPanel(p)||p==Panel::Navigator||p==Panel::NoteInput)
                assert(deck.bounds(p).size()==orig.size());
            ++cases;
        }
    }
    // A workspace accepted by the legacy reader may retain an old positive
    // floating width on Top. It is still an integrated note toolbar, never a
    // titled floating rectangle with square corners over the score.
    for (bool reduced:{false,true}) for(auto oldEdge:{DockEdge::Top,DockEdge::TopLeft,DockEdge::TopRight}) {
        PanelDeck deck;deck.setStage(stage);deck.setViewport(RectF(0,0,1200,850));deck.setReducedMotion(reduced);
        PanelPlacements layout{};const auto index=panelIndex(Panel::NoteInput);
        layout[index]={true,oldEdge,.4,.2,800.,101.,1,false};deck.restore(layout);
        assert(deck.dockedToolbar());assert(deck.layout()[index].edge==DockEdge::Top&&deck.layout()[index].width==0.&&!deck.layout()[index].absolute);
        const RectF integrated(stage.left(),stage.top(),stage.width(),PanelDeck::toolbarHeight);assert(deck.bounds(Panel::NoteInput)==integrated);
        assert(frameFor(deck,Panel::NoteInput,0.).dockBlend==1.);
        const auto grip=deck.grip(Panel::NoteInput).center();assert(deck.begin(Panel::NoteInput,grip,true,10.)==PanelDeck::Mode::Move);
        const auto away=grip+PointF(90.,140.);deck.update(away,30.);deck.finish(away,40.,false);deck.advance(500.);
        assert(!deck.dockedToolbar()&&deck.layout()[index].edge==DockEdge::None&&deck.layout()[index].width>0.);
        assert(frameFor(deck,Panel::NoteInput,500.).dockBlend==0.);
        const auto detached=deck.bounds(Panel::NoteInput);const auto header=deck.grip(Panel::NoteInput).center();
        const auto target=header+PointF(0.,stage.top()-detached.top()+4.);
        assert(deck.begin(Panel::NoteInput,header,true,600.)==PanelDeck::Mode::Move);deck.update(target,620.);assert(deck.candidate()==DockEdge::Top);
        deck.finish(target,630.,false);deck.advance(1100.);assert(deck.dockedToolbar()&&deck.layout()[index].width==0.&&deck.bounds(Panel::NoteInput)==integrated);
        // Round-trip to a new deck (same persisted workspace semantics).
        PanelDeck restored;restored.setStage(stage);restored.restore(deck.layout());assert(restored.dockedToolbar()&&restored.bounds(Panel::NoteInput)==integrated);
        ++cases;
    }
    for(auto p:{Panel::Playback,Panel::ScoreControls}){
        PanelDeck deck;deck.setStage(stage);deck.setViewport(RectF(0,0,1200,850));
        const RectF slot(720.,42.,360.,40.);
        assert(deck.beginExternalDrag(p,slot.topLeft()+PointF(13.,15.),true,10.,slot));
        const auto from=frameFor(deck,p,10.);
        assert(from.morphing&&from.bounds==slot&&near(from.dockBlend,1.));
        deck.update(PointF(650.,250.),100.);
        deck.finish(PointF(650.,250.),140.,false);
        deck.returnToFixedHeader(p,slot,150.);
        auto returning=frameFor(deck,p,150.);
        assert(returning.headerReturn&&returning.morphing&&!returning.interactive&&returning.opacity==1.);
        const RectF actualSlot(375.,40.,320.,36.);deck.retargetHeaderReturn(p,actualSlot);
        assert(deck.headerReturning(p));
        // Actual header row visibility changes the workspace on return.
        deck.setStage(RectF(0.,145.,1200.,653.));
        deck.advance(300.);returning=frameFor(deck,p,300.);
        assert(returning.headerReturn&&returning.bounds.isValid()&&returning.opacity==1.);
        deck.advance(520.);
        const auto frames=deck.frames(520.);
        assert(std::none_of(frames.begin(),frames.end(),[&](const auto& f){return f.panel==p;}));
        deck.setReducedMotion(true);
        assert(deck.beginExternalDrag(p,slot.topLeft()+PointF(13.,15.),true,530.,slot));
        assert(!frameFor(deck,p,530.).morphing);
        deck.finish(slot.center(),540.,false);deck.returnToFixedHeader(p,slot,550.);
        assert(!deck.animating(560.));
        ++cases;
    }
    // A split tracks the pointer before release, including perpendicular
    // panels and the logical reserved score viewport. Test both orientations
    // and both directions, preserving reduced-motion semantics.
    for(bool reduced:{false,true})for(auto p:{Panel::Palettes,Panel::Properties,Panel::Mixer,Panel::Extensions}){
        PanelDeck deck;deck.setStage(stage);deck.setViewport(RectF(0,0,1200,850));deck.setReducedMotion(reduced);
        PanelPlacements layout{};
        layout[panelIndex(Panel::Palettes)]={true,DockEdge::Left,.5,.5,220.,0.,4,false};
        layout[panelIndex(Panel::Properties)]={true,DockEdge::Right,.5,.5,220.,0.,3,false};
        layout[panelIndex(Panel::Mixer)]={true,DockEdge::Top,.5,.5,0.,155.,2,false};
        layout[panelIndex(Panel::Extensions)]={true,DockEdge::Bottom,.5,.5,0.,145.,1,false};
        deck.restore(layout);deck.advance(0.);
        const auto edge=layout[panelIndex(p)].edge;const bool side=horizontalDock(edge)!=DockEdge::None;
        const auto before=deck.bounds(p),perpendicular=deck.bounds(Panel::Mixer);
        const PointF start=edge==DockEdge::Left?PointF(before.right()-1.,before.center().y()):
            edge==DockEdge::Right?PointF(before.left()+1.,before.center().y()):
            edge==DockEdge::Top?PointF(before.center().x(),before.bottom()-1.):PointF(before.center().x(),before.top()+1.);
        const PointF direction=edge==DockEdge::Left?PointF(1.,0.):edge==DockEdge::Right?PointF(-1.,0.):
            edge==DockEdge::Top?PointF(0.,1.):PointF(0.,-1.);
        const auto size=side?before.width():before.height();
        assert(deck.begin(p,start,false,10.)==PanelDeck::Mode::Resize);
        for(double amount:{8.,32.,64.,30.,12.}){
            deck.update(start+direction*amount,20.+amount);deck.advance(20.+amount);
            const auto current=deck.bounds(p);assert(near(side?current.width():current.height(),size+amount));
            assert(near(deck.reservedDockExtent(edge,20.+amount),size+amount));
            if(side)assert(near(deck.bounds(Panel::Mixer).width(),perpendicular.width()-amount));
        }
        const auto beforeRelease=deck.bounds(p);
        deck.finish(start+direction*12.,110.,false);deck.advance(110.);
        assert(deck.bounds(p)==beforeRelease&&deck.layout()[panelIndex(p)].edge==edge);
        ++cases;
    }
    std::cout<<"DOCK_MORPH PASS "<<cases<<" allowed panel destinations incl both fixed header targets\n";
}
