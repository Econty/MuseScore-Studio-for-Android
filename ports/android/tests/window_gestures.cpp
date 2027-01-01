// SPDX-License-Identifier: GPL-3.0-only
#include "../app/dialog_window.h"
#include "../app/kinetic_scroll.h"
#include "../app/desktop_header_layout.h"
#include "../app/workspace_dock_cue.h"
#include <cassert>

using namespace muse;
using namespace muse::android;

int main()
{
    auto distance = [](double interval) {
        KineticScroll scroll;
        scroll.wheel({ 0., 38. }, 0.);
        PointF total;
        for (int i = 1; i <= 300 && scroll.active(); ++i) {
            total += scroll.advance(i * interval);
        }
        assert(!scroll.active() && std::abs(total.y() - 38.) < 1e-6);
        scroll.begin(0.);
        scroll.drag({ -32., 0. }, 16.);
        scroll.release(18., false);
        assert(scroll.active());
        for (int i = 1; i <= 300 && scroll.active(); ++i) {
            total += scroll.advance(18. + i * interval);
        }
        assert(!scroll.active() && total.x() < -32.);
        return total.x();
    };
    assert(std::abs(distance(1000. / 60.) - distance(1000. / 120.)) < 1e-6);
    KineticScroll inertia;
    inertia.wheel({ 10., 0. }, 0.);
    inertia.begin(8.);
    assert(!inertia.active());
    inertia.drag({ 30., 0. }, 20.);
    inertia.release(130., false);
    assert(!inertia.active());
    inertia.begin(140.);
    inertia.drag({ 30., 0. }, 155.);
    inertia.release(160., true);
    assert(!inertia.active());

    constexpr auto left = DockEdge::Left;
    constexpr auto bottom = DockEdge::Bottom;
    static_assert(panelDestination(Panel::History, DockEdge::BottomLeft) == left);
    static_assert(panelDestination(Panel::Mixer, DockEdge::BottomLeft) == bottom);
    static_assert(panelDestination(Panel::Properties, bottom) == DockEdge::None);
    static_assert(panelDestination(Panel::Piano, left) == DockEdge::None);
    static_assert(panelDestination(Panel::ScoreControls,DockEdge::Top)==DockEdge::Top);
    static_assert(panelDragDestination(Panel::ScoreControls,DockEdge::Top)==DockEdge::None);
    const RectF stage(0, 0, 1200, 800);
    DialogWindow dialog({ 250, 160 });
    const auto rect = dialog.layout(stage, { 500, 400 }, 0, true);
    const auto corner = rect.bottomRight() - PointF(10, 10);
    dialog.begin(corner, true, 10, true);
    dialog.move(corner + PointF(30, 20), 260);
    assert(dialog.mode() == PanelDeck::Mode::Resize);
    assert(dialog.bounds().width() == 530 && dialog.bounds().height() == 420);
    dialog.finish(corner + PointF(30, 20), 270, false);
    const auto edge = dialog.bounds().bottomRight() - PointF(8, 90);
    dialog.begin(edge, true, 300, true);
    dialog.move(edge - PointF(0, 12), 360);
    dialog.move(edge - PointF(40, 50), 700);
    assert(dialog.mode() == PanelDeck::Mode::Body && dialog.bounds().width() == 530);
    dialog.cancel();
    dialog.begin(edge, true, 800, true);
    dialog.beginPinch(edge, edge - PointF(140, 0));
    dialog.checkEdgeHold(edge, 1100);
    assert(dialog.mode() == PanelDeck::Mode::Pinch);
    dialog.cancel();

    // The renderer advances a completely stationary finger, with no MOVE
    // event. The border only appears once the hold wins, then fades in.
    DialogWindow stationary({ 250., 160. });
    auto stationaryRect = stationary.layout(stage, { 500., 400. }, 0., false);
    auto stationaryCorner = stationaryRect.bottomRight() - PointF(8., 8.);
    stationary.begin(stationaryCorner, true, 10., true);
    assert(stationary.animating(10.));
    stationary.layout(stage, { 500., 400. }, 239., false);
    assert(stationary.mode() == PanelDeck::Mode::Body && stationary.resizeHighlight(239.) == 0.);
    stationary.layout(stage, { 500., 400. }, 240., false);
    assert(stationary.mode() == PanelDeck::Mode::Resize);
    const auto first = stationary.resizeHighlight(240.);
    assert(first > 0. && first < 1. && stationary.bounds() == stationaryRect && stationary.animating(240.));
    stationary.layout(stage, { 500., 400. }, 310., false);
    assert(stationary.resizeHighlight(310.) > first && stationary.resizeHighlight(310.) < 1.);
    stationary.layout(stage, { 500., 400. }, 400., false);
    assert(stationary.resizeHighlight(400.) == 1. && !stationary.animating(400.));
    stationary.move(stationaryCorner + PointF(22., 12.), 410.);
    assert(stationary.bounds().width() == 522. && stationary.bounds().height() == 412.);
    assert(stationary.resizeHighlight(410.) == 1.);
    stationary.finish(stationaryCorner + PointF(22., 12.), 420., false);
    assert(stationary.resizeHighlight(420.) == 0.);
    stationaryRect = stationary.bounds();
    stationaryCorner = stationaryRect.bottomRight() - PointF(8., 8.);
    stationary.begin(stationaryCorner, true, 430., true);
    stationary.layout(stage, { 500., 400. }, 680., true);
    assert(stationary.resizeHighlight(680.) == 1.);
    stationary.cancel();
    assert(stationary.resizeHighlight(680.) == 0.);
    // An early vertical swipe never turns into edge resizing on a later frame.
    stationary.begin(stationaryCorner, true, 700., true);
    stationary.move(stationaryCorner - PointF(0., 12.), 710.);
    stationary.layout(stage, { 500., 400. }, 1000., false);
    assert(stationary.mode() == PanelDeck::Mode::Body && stationary.resizeHighlight(1000.) == 0.);
    stationary.finish(stationaryCorner - PointF(0., 12.), 1010., false);
    // The top edge serves both quick double-tap close and long hold resize.
    const auto stationaryTitle = stationary.bounds().topLeft() + PointF(120., 1.);
    stationary.begin(stationaryTitle, true, 1100., true);
    assert(!stationary.finish(stationaryTitle, 1150., false));
    stationary.begin(stationaryTitle, true, 1280., true);
    stationary.layout(stage, { 500., 400. }, 1510., true);
    assert(stationary.mode() == PanelDeck::Mode::Resize && stationary.resizeHighlight(1510.) == 1.);
    assert(!stationary.finish(stationaryTitle, 1520., false));
    stationary.begin(stationaryTitle, true, 1600., true);
    assert(!stationary.finish(stationaryTitle, 1650., false));
    stationary.begin(stationaryTitle, true, 1720., true);
    assert(stationary.finish(stationaryTitle, 1770., false));

    // Mouse users still resize immediately and may also double-click the
    // uppermost edge (which overlaps the resize hit band).
    const auto mouseRect = stationary.layout(stage, { 500., 400. }, 1800., true);
    const auto mouseTitle = mouseRect.topLeft() + PointF(100., 2.);
    assert(stationary.begin(mouseTitle, false, 1810., true) == PanelDeck::Mode::Resize);
    assert(stationary.resizeHighlight(1810.) == 1.);
    assert(!stationary.finish(mouseTitle, 1850., false));
    assert(stationary.resizeHighlight(1850.) == 0.);
    stationary.begin(mouseTitle, false, 1900., true);
    assert(stationary.finish(mouseTitle, 1940., false));

    PanelDeck deck;
    deck.setStage(stage);
    deck.setReducedMotion(true);
    PanelPlacements layout {};
    layout[panelIndex(Panel::Palettes)] = { true, left, 0., 0., 300., 0., 1 };
    layout[panelIndex(Panel::Mixer)] = { true, bottom, 0., 0., 0., 210., 2 };
    layout[panelIndex(Panel::Timeline)] = { true, bottom, 0., 0., 0., 200., 3 };
    deck.restore(layout);
    assert(deck.sidebar(bottom) == Panel::Timeline);
    const double dockHeight=deck.bounds(Panel::Timeline).height();
    deck.selectSidebar(Panel::Mixer);
    assert(deck.hit({ 450, 680 }) == Panel::Mixer);
    assert(deck.bounds(Panel::Mixer).left() == 300);
    assert(deck.bounds(Panel::Mixer).height()==dockHeight);
    const PointF start(500, deck.bounds(Panel::Mixer).top()), end=start+PointF(0.,-60.);
    deck.begin(Panel::Mixer, start, true, 0);
    deck.update(end, 240);
    deck.finish(end, 250, false);
    assert(deck.bounds(Panel::Mixer).height() == dockHeight+60.);
    assert(deck.bounds(Panel::Mixer).bottom() == stage.bottom());
    deck.begin(Panel::Palettes, { 299, 410 }, false, 300);
    deck.update({ 340, 410 }, 305);
    deck.finish({ 340, 410 }, 310, false);
    deck.advance(320);
    assert(deck.bounds(Panel::Mixer).left() == 341);

    deck.setReducedMotion(false);
    deck.selectSidebar(Panel::Timeline, 400.);
    // A tab is a discrete content replacement, not two window animations.
    // The one shared 215ms selection pill is painted by the active rail.
    bool active = false, background = false;
    for (const auto& frame : deck.frames(480.)) {
        if (frame.panel == Panel::Timeline) {
            active = frame.offset.isNull()&&frame.scale==1.&&frame.opacity==1.&&frame.interactive;
        } else if (frame.panel == Panel::Mixer) {
            background = true;
        }
    }
    assert(active&&!background&&deck.sidebar(bottom)==Panel::Timeline);
    deck.advance(810.);
    deck.setOpen(Panel::Timeline, false, 820.);
    assert(deck.sidebar(bottom) == Panel::Mixer);
    bool closing = false;
    for (const auto& frame : deck.frames(1100.)) {
        if (frame.panel == Panel::Timeline) {
            closing = !frame.interactive && frame.opacity > 0. && frame.opacity < 1.
                      && frame.scale < 1. && frame.blur > 0.;
        }
    }
    assert(closing);
    deck.advance(1400.);
    for (const auto& frame : deck.frames(1400.)) {
        assert(frame.panel != Panel::Timeline);
    }

    // The raw deck starts immediately below the main menu/toolbar, but
    // the note input toolbar and score tabs consume another 42 + 27 dp.
    const RectF scoreDeck(0., 108., 1200., 690.);
    const auto top = DockEdge::Top;
    const auto instruments = Panel::Instruments;
    const auto noteInput = Panel::NoteInput;
    PanelDeck safe;
    safe.setStage(scoreDeck);
    PanelPlacements restored {};
    restored[panelIndex(noteInput)] = { true, top, 0., 0., 0., 0., 1 };
    restored[panelIndex(instruments)] = { true, DockEdge::None, .35, 0., 276., 315., 4 };
    restored[panelIndex(Panel::Layout)] = { true, DockEdge::None, 1., 0., 1800., 1400., 2 };
    restored[panelIndex(Panel::Navigator)] = { true, DockEdge::Bottom, 1., 0., 245., 132., 3 };
    safe.restore(restored);
    assert(safe.floatingStage().top() == 177.);
    const auto contains = [](const RectF& area, const RectF& rect) {
        const double tolerance = 1e-7;
        return rect.isValid() && rect.left() >= area.left() - tolerance && rect.top() >= area.top() - tolerance
               && rect.right() <= area.right() + tolerance && rect.bottom() <= area.bottom() + tolerance;
    };
    const auto verify = [&](PanelDeck& deck, double now) {
        deck.advance(now);
        for (const auto& frame : deck.frames(now)) {
            assert(frame.bounds.isValid());
            assert(std::isfinite(frame.scale) && std::isfinite(frame.offset.x()) && std::isfinite(frame.offset.y()));
        }
    };
    verify(safe, 0.);
    assert(safe.bounds(instruments).top() == 177.);
    assert(safe.bounds(Panel::Layout) == safe.floatingStage()); // legacy default initially fits
    assert(safe.sidebar(DockEdge::Bottom)==Panel::Navigator && safe.dockedSidebar(Panel::Navigator));
    const auto nav=safe.bounds(Panel::Navigator);
    assert(nav.left()==scoreDeck.left() && nav.right()==scoreDeck.right() && nav.bottom()==scoreDeck.bottom());
    const auto splitter=PointF(nav.center().x(),nav.top()+1.);
    assert(safe.begin(Panel::Navigator,splitter,false,1.)==PanelDeck::Mode::Resize);
    safe.update(splitter-PointF(0.,25.),2.);
    safe.finish(splitter-PointF(0.,25.),3.,false);
    assert(safe.bounds(Panel::Navigator).height()>nav.height());
    safe.detach(Panel::Navigator,4.);
    assert(!safe.navigatorDocked());
    safe.setOpen(Panel::Navigator,false,5.);
    // Navigator is a normal dock tab at all four edges, with the same
    // anchored resize, tab selection, and floating movement as other panes.
    for(auto destination:{DockEdge::Left,DockEdge::Right,DockEdge::Top,DockEdge::Bottom}){
        assert(panelDestination(Panel::Navigator,destination)==destination);
        PanelDeck navigatorDeck;navigatorDeck.setStage(scoreDeck);navigatorDeck.setReducedMotion(true);
        PanelPlacements navigatorLayout{};
        navigatorLayout[panelIndex(Panel::Navigator)]={true,DockEdge::None,300.,320.,250.,180.,1,true};
        navigatorDeck.restore(navigatorLayout);
        const auto start=navigatorDeck.bounds(Panel::Navigator);
        const auto area=navigatorDeck.floatingStage();
        const auto grip=start.topLeft()+PointF(90.,16.);
        const PointF delta=destination==DockEdge::Left?PointF(area.left()-start.left()+4.,0.):
            destination==DockEdge::Right?PointF(area.right()-start.right()-4.,0.):
            destination==DockEdge::Top?PointF(0.,area.top()-start.top()+4.):PointF(0.,area.bottom()-start.bottom()-4.);
        assert(navigatorDeck.begin(Panel::Navigator,grip,false,10.)==PanelDeck::Mode::Move);
        navigatorDeck.update(grip+delta,20.);
        assert(navigatorDeck.candidate()==destination);
        navigatorDeck.finish(grip+delta,30.,false);
        const bool horizontal=destination==DockEdge::Top||destination==DockEdge::Bottom;
        assert(navigatorDeck.sidebar(destination)==Panel::Navigator&&navigatorDeck.navigatorDocked());
        assert(navigatorDeck.navigatorHorizontalDocked()==horizontal);
        const auto attached=navigatorDeck.bounds(Panel::Navigator);
        assert(horizontal ? attached.height()==navigatorHorizontalHeight : attached.width()==navigatorSideWidth);
        assert(navigatorDeck.grip(Panel::Navigator).width()==std::min(PanelDeck::dockGripWidth,attached.width()));
        assert(destination==DockEdge::Left?attached.left()==scoreDeck.left():
            destination==DockEdge::Right?attached.right()==scoreDeck.right():
            destination==DockEdge::Top?attached.top()==area.top():attached.bottom()==scoreDeck.bottom());
        const PointF resize=destination==DockEdge::Left?PointF(attached.right()-1.,attached.center().y()):
            destination==DockEdge::Right?PointF(attached.left()+1.,attached.center().y()):
            destination==DockEdge::Top?PointF(attached.center().x(),attached.bottom()-1.):PointF(attached.center().x(),attached.top()+1.);
        const PointF more=destination==DockEdge::Left?PointF(25.,0.):destination==DockEdge::Right?PointF(-25.,0.):
            destination==DockEdge::Top?PointF(0.,25.):PointF(0.,-25.);
        assert(navigatorDeck.begin(Panel::Navigator,resize,false,40.)==PanelDeck::Mode::Resize);
        navigatorDeck.update(resize+more,50.);navigatorDeck.finish(resize+more,60.,false);
        const auto enlarged=navigatorDeck.bounds(Panel::Navigator);
        assert(horizontal?enlarged.height()>attached.height():enlarged.width()>attached.width());
        PanelDeck saved;saved.setStage(scoreDeck);saved.restore(navigatorDeck.layout());
        assert(saved.sidebar(destination)==Panel::Navigator&&saved.bounds(Panel::Navigator)==enlarged);
        auto tabs=saved.layout();const auto other=horizontal?Panel::Mixer:Panel::Properties;
        tabs[panelIndex(other)]={true,destination,0.,0.,enlarged.width(),enlarged.height(),99};
        saved.restore(tabs);saved.setReducedMotion(true);
        assert(saved.sidebar(destination)==other);
        saved.selectSidebar(Panel::Navigator,70.);
        assert(saved.sidebar(destination)==Panel::Navigator);
        size_t activeTabs=0;for(const auto& frame:saved.frames(70.))if(frame.interactive)++activeTabs;
        assert(activeTabs==1);
        saved.selectSidebar(other,80.);assert(saved.sidebar(destination)==other);
        saved.selectSidebar(Panel::Navigator,90.);saved.detach(Panel::Navigator,100.);
        assert(!saved.navigatorDocked());
        const auto detached=saved.bounds(Panel::Navigator);
        const auto drag=detached.topLeft()+PointF(90.,16.);const PointF beyond(-2000.,0.);
        assert(saved.begin(Panel::Navigator,drag,false,110.)==PanelDeck::Mode::Move);
        saved.update(drag+beyond,120.);saved.finish(drag+beyond,130.,false);
        assert(saved.bounds(Panel::Navigator)==detached.translated(beyond));
    }

    assert(safe.hit(PointF(900., 150.)) == noteInput);
    assert(!safe.hit(PointF(900., 165.))); // fixed chrome remains accessible

    // Move beyond viewport without any invisible wall, per-frame scaling,
    // size change, or unexpected snapping even when far outside the edge.
    const auto original = safe.bounds(instruments);
    const auto startTitle = original.topLeft() + PointF(120., 16.);
    const PointF up(0., -500.);
    assert(safe.begin(instruments, startTitle, false, 10.) == PanelDeck::Mode::Move);
    safe.update(startTitle + up, 30.);
    verify(safe, 30.);
    assert(safe.bounds(instruments) == original.translated(up));
    for (const auto& frame : safe.frames(30.)) {
        if (frame.panel == instruments) assert(frame.scale == 1. && frame.offset.isNull() && frame.bounds == original.translated(up));
    }
    safe.finish(startTitle + up, 40., false);
    verify(safe, 400.);
    assert(safe.bounds(instruments) == original.translated(up));
    assert(safe.layout()[panelIndex(instruments)].absolute && safe.layout()[panelIndex(instruments)].y < 0.);
    assert(safe.layout()[panelIndex(instruments)].edge == DockEdge::None);
    safe.setOpen(noteInput, false, 410.);
    assert(safe.bounds(instruments) == original.translated(up));
    safe.setOpen(noteInput, true, 420.);
    assert(safe.bounds(instruments) == original.translated(up));
    safe.setOpen(instruments, false, 430.);
    safe.setOpen(instruments, true, 440.);
    const auto recalled = safe.bounds(instruments);
    assert(contains(safe.floatingStage(), recalled) && recalled.size() == original.size());

    safe.setReducedMotion(true);
    const auto title = recalled.topLeft() + PointF(100., 16.);
    const auto farLeft = PointF(-160., recalled.y()) - recalled.topLeft();
    safe.begin(instruments, title, true, 500.);
    safe.update(title + farLeft, 510.);
    assert(safe.candidate() == DockEdge::None && safe.bounds(instruments) == recalled.translated(farLeft));
    safe.finish(title + farLeft, 520., false);
    assert(safe.bounds(instruments) == recalled.translated(farLeft));
    auto near = safe.bounds(instruments).topLeft() + PointF(220., 16.);
    safe.begin(instruments, near, true, 530.);
    safe.update(near + PointF(210., 0.), 540.);
    safe.finish(near + PointF(210., 0.), 550., false);
    assert(safe.bounds(instruments).left() == 50.);
    near = safe.bounds(instruments).topLeft() + PointF(120., 16.);
    safe.begin(instruments, near, false, 590.);
    safe.update(near + PointF(-58., 0.), 600.);
    assert(safe.candidate() == DockEdge::Left);
    safe.finish(near + PointF(-58., 0.), 610., false);
    assert(safe.dockedSidebar(instruments) && safe.bounds(instruments).left() == scoreDeck.left());
    assert(!safe.layout()[panelIndex(instruments)].absolute);
    safe.detach(instruments, 620.);
    assert(!safe.dockedSidebar(instruments));
    const auto beforeResize = safe.bounds(instruments);
    auto resizeTop = beforeResize.topLeft() + PointF(120., 1.);
    assert(safe.begin(instruments, resizeTop, false, 640.) == PanelDeck::Mode::Resize);
    safe.update(resizeTop + PointF(0., -500.), 650.);
    safe.finish(resizeTop + PointF(0., -500.), 660., false);
    assert(safe.bounds(instruments).top() == beforeResize.top() - 500.);
    assert(safe.bounds(instruments).bottom() == beforeResize.bottom());
    assert(safe.bounds(instruments).width() == beforeResize.width());
    const auto beforePinch = safe.bounds(instruments);
    const auto a = beforePinch.topLeft() + PointF(40., 60.);
    const auto b = a + PointF(100., 80.);
    safe.begin(instruments, a, true, 670.);
    safe.beginPinch(a, b);
    safe.pinch(a + PointF(1700., -100.), b + PointF(1700., -100.));
    safe.finish(a, 690., false);
    assert(safe.bounds(instruments).size() == beforePinch.size());
    assert(std::abs(safe.bounds(instruments).left() - beforePinch.left() - 1700.) < .001);
    const auto saved = safe.layout();
    const auto movedBounds = safe.bounds(instruments);
    PanelDeck rotated;
    rotated.setStage(RectF(0., 108., 800., 170.));
    rotated.restore(saved);
    verify(rotated, 770.);
    assert(rotated.bounds(instruments) == movedBounds);
    rotated.setStage(RectF(0., 108., 400., 620.));
    verify(rotated, 780.);
    assert(rotated.bounds(instruments) == movedBounds);

    DialogWindow freeDialog({250., 160.});
    const auto freeRect = freeDialog.layout(stage, {500.,400.}, 0., true);
    const auto freeTitle = freeRect.topLeft() + PointF(100.,16.);
    freeDialog.begin(freeTitle, true, 10., true);
    const PointF out(-800., 1000.);
    freeDialog.move(freeTitle + out, 20.);
    freeDialog.finish(freeTitle + out, 30., false);
    assert(freeDialog.layout(stage, {500.,400.}, 40., true) == freeRect.translated(out));
    assert(freeDialog.layout(stage, {500.,400.}, 50., true, false, {}, true) == freeRect);

    // Wider, invisible finger capture around each free edge and corner.
    PanelDeck fingers;
    fingers.setStage(stage);
    fingers.setReducedMotion(true);
    PanelPlacements freeLayout {};
    freeLayout[panelIndex(Panel::Layout)] = {true, DockEdge::None,.5,.5,300.,280.,1};
    fingers.restore(freeLayout);
    const auto free = Panel::Layout;
    auto r = fingers.bounds(free);
    const auto outerCorner = r.bottomRight() + PointF(6.,6.);
    assert(!fingers.hit(outerCorner) && fingers.hit(outerCorner,true) == free);
    assert(!fingers.resizeEdges(free,outerCorner,false));
    auto grab = fingers.resizeEdges(free,outerCorner,true);
    assert(grab.right && grab.bottom && !grab.left && !grab.top);
    assert(fingers.resizeEdges(free,r.topLeft()+PointF(18.,18.),true).left);
    assert(!fingers.resizeEdges(free,r.topLeft()+PointF(18.,18.),false));
    fingers.begin(free,outerCorner,true,0.);
    fingers.advance(230.);
    assert(fingers.mode() == PanelDeck::Mode::Resize);
    fingers.update(outerCorner+PointF(25.,10.),240.);
    fingers.finish(outerCorner+PointF(25.,10.),250.,false);
    assert(fingers.bounds(free).width() == r.width()+25. && fingers.bounds(free).height() == r.height()+10.);
    r = fingers.bounds(free);
    const auto leftEdge = PointF(r.left()+19.,r.center().y());
    fingers.begin(free,leftEdge,true,300.,true,false); // actual control, no hold stealing
    fingers.advance(600.);
    assert(fingers.mode() == PanelDeck::Mode::Body);
    fingers.cancel();
    fingers.begin(free,leftEdge,true,610.);
    fingers.update(leftEdge+PointF(0.,20.),620.); // normal list gesture
    fingers.advance(900.);
    assert(fingers.mode() == PanelDeck::Mode::Body);
    fingers.cancel();
    fingers.begin(free,leftEdge,true,910.);
    fingers.advance(1140.);
    assert(fingers.mode() == PanelDeck::Mode::Resize);
    fingers.update(leftEdge+PointF(-60.,0.),1150.);
    fingers.finish(leftEdge+PointF(-60.,0.),1160.,false);
    assert(fingers.bounds(free).left() == r.left()-60. && fingers.bounds(free).right() == r.right());
    // The real body of another pane has priority over the expanded strip.
    freeLayout[panelIndex(Panel::Layout)] = {true,DockEdge::None,100.,200.,300.,280.,2,true};
    freeLayout[panelIndex(Panel::Properties)] = {true,DockEdge::None,400.,200.,200.,280.,1,true};
    fingers.restore(freeLayout);
    assert(fingers.hit(PointF(406.,350.),true) == Panel::Properties);
    // Partially offscreen geometry uses the actual right edge, not the viewport.
    freeLayout[panelIndex(Panel::Layout)] = {true,DockEdge::None,-150.,200.,300.,280.,2,true};
    freeLayout[panelIndex(Panel::Properties)].open = false;
    fingers.restore(freeLayout);
    assert(fingers.hit(PointF(157.,350.),true) == free);
    assert(fingers.resizeEdges(free,PointF(157.,350.),true).right);
    assert(!fingers.resizeEdges(free,PointF(1.,350.),true));

    // The touch target is 44 dp. In the additional strip over adjacent tabs
    // a tap acts as a tap; an inward swipe takes control and undocks.
    PanelDeck gripDeck;
    gripDeck.setStage(scoreDeck);
    gripDeck.setReducedMotion(true);
    PanelPlacements pinned {};
    pinned[panelIndex(noteInput)] = { true, top, 0., 0., 0., 0., 1 };
    pinned[panelIndex(Panel::Palettes)] = { true, left, 0., 0., 300., 0., 2 };
    gripDeck.restore(pinned);
    const auto palette = Panel::Palettes;
    const auto grip = gripDeck.grip(palette);
    const auto fingerGrip = gripDeck.touchGrip(palette);
    assert(grip.width() == panelDockGripWidth && fingerGrip.width() == 44. && fingerGrip.height() == 44.);
    const auto nearGrip = fingerGrip.topLeft() + PointF(40., 10.);
    assert(gripDeck.begin(palette, nearGrip, false, 0.) == PanelDeck::Mode::Body);
    gripDeck.finish(nearGrip, 10., false);
    assert(gripDeck.dockedSidebar(palette)); // mouse stays precise
    assert(gripDeck.begin(palette, nearGrip, true, 20.) == PanelDeck::Mode::Body);
    gripDeck.finish(nearGrip, 30., false);
    assert(gripDeck.dockedSidebar(palette)); // neighboring tab tap remains clickable
    gripDeck.begin(palette, nearGrip, true, 40.);
    gripDeck.update(nearGrip + PointF(0., 25.), 50.);
    gripDeck.finish(nearGrip + PointF(0., 25.), 60., false);
    assert(gripDeck.dockedSidebar(palette)); // vertical list scroll is not undocking
    gripDeck.begin(palette, nearGrip, true, 70.);
    gripDeck.update(nearGrip + PointF(16., 0.), 80.);
    assert(gripDeck.mode() == PanelDeck::Mode::Move && !gripDeck.dockedSidebar(palette));
    gripDeck.finish(nearGrip + PointF(16., 0.), 90., false);
    verify(gripDeck, 100.);
    const auto toolbarTouch = gripDeck.touchGrip(noteInput).topLeft() + PointF(40., 15.);
    assert(gripDeck.begin(noteInput, toolbarTouch, true, 110.) == PanelDeck::Mode::Body);
    gripDeck.update(toolbarTouch + PointF(0., 16.), 120.);
    assert(!gripDeck.dockedToolbar());
    gripDeck.finish(toolbarTouch + PointF(0., 16.), 130., false);
    verify(gripDeck, 140.);

    // The docked title labels are normally body hits, not just the grip;
    // a single tap leaves the panel open and two quick taps close it.
    PanelDeck dockTitle;
    dockTitle.setStage(stage);
    dockTitle.setReducedMotion(true);
    dockTitle.restore(pinned);
    const auto point = dockTitle.bounds(palette).topLeft() + PointF(100., 9.);
    assert(dockTitle.begin(palette, point, true, 0.) == PanelDeck::Mode::Body);
    dockTitle.finish(point, 50., false);
    assert(dockTitle.isOpen(palette));
    dockTitle.begin(palette, point, true, 140.);
    dockTitle.finish(point, 190., false);
    assert(!dockTitle.isOpen(palette));

    // Fixed outer edges are not resize handles; the inner boundary of a
    // docked sidebar highlights on an actual hold, then clears on cancellation.
    dockTitle.restore(pinned);
    const auto innerEdge = dockTitle.bounds(palette).topRight() + PointF(-8., 60.);
    dockTitle.begin(palette, innerEdge, true, 300.);
    dockTitle.advance(530.);
    assert(dockTitle.resizeHighlight(palette, 530.) == 1.);
    dockTitle.cancel();
    assert(dockTitle.resizeHighlight(palette, 531.) == 0.);

    // External drags (used by the score controls grip) start above the
    // workspace. Their bounds must follow the pointer without a barrier.
    PanelDeck playbackDeck;
    playbackDeck.setStage(scoreDeck);
    playbackDeck.setReducedMotion(true);
    playbackDeck.restore(pinned);
    const auto playback = Panel::Playback;
    assert(!playbackDeck.isOpen(playback));
    assert(!playbackDeck.beginExternalDrag(palette, { 830., 58. }, true, 0.));
    assert(playbackDeck.beginExternalDrag(playback, { 830., 58. }, true, 1.));
    assert(playbackDeck.isOpen(playback) && playbackDeck.inputPanel() == playback
           && playbackDeck.mode() == PanelDeck::Mode::Move);
    assert(playbackDeck.layout()[panelIndex(playback)].edge == DockEdge::None);
    assert(playbackDeck.bounds(playback).topLeft() == PointF(817.,43.));
    const auto initially = playbackDeck.bounds(playback);
    playbackDeck.update({ 680., 300. }, 30.);
    assert(playbackDeck.bounds(playback) != initially);
    assert(playbackDeck.bounds(playback).topLeft() == PointF(667., 285.));
    playbackDeck.finish({ 680., 300. }, 40., false);
    const auto playbackLayout = playbackDeck.layout();
    PanelDeck playbackRestored;
    playbackRestored.setStage(scoreDeck);
    playbackRestored.restore(playbackLayout);
    assert(playbackRestored.bounds(playback) == playbackDeck.bounds(playback));
    assert(playbackRestored.isOpen(playback));
    playbackRestored.setOpen(playback, false, 60.);
    assert(!playbackRestored.isOpen(playback));

    // Playback does not magnetically attach to score edges. Its only dock
    // target is the header; the same release policy is used on compact and
    // wide screens, including when drag is outline-only.
    for (bool outline : { false, true }) {
        for (double width : { 320., 1280. }) {
            PanelDeck transport;
            transport.setStage({ 0., 80., width, 640. });
            transport.setReducedMotion(true);
            transport.setOutlineDrag(outline);
            transport.restore(PanelPlacements{});
            const auto bar = desktopHeaderLayout(width, 205., 164.);
            const auto dock = playbackHeaderDockTarget(bar, width, 24., 58.);
            assert(dock.valid());
            assert(transport.beginExternalDrag(playback, { width/2., 200. }, true, 0.));
            const auto initial = transport.bounds(playback);
            transport.update({ width/2., 720. }, 20.);
            assert(transport.candidate() == DockEdge::None);
            transport.finish({ width/2., 720. }, 21., false);
            assert(transport.isOpen(playback));
            assert(transport.layout()[panelIndex(playback)].edge == DockEdge::None);
            assert(transport.bounds(playback).size() == initial.size());
            // Reopen at a reachable position, drag back to the header's
            // highlighted target and apply the actual release predicate.
            transport.setOpen(playback, false, 25.);
            transport.setOpen(playback, true, 26.);
            auto title = transport.grip(playback).center();
            assert(transport.begin(playback, title, false, 30.) == PanelDeck::Mode::Move);
            const PointF destination((dock.left + dock.right)/2., 75.);
            transport.update(destination, 45.);
            assert(transport.moved() && dock.accepts(destination.x(), destination.y()));
            transport.finish(destination, 46., false);
            transport.setOpen(playback, false, 46.);
            assert(!transport.isOpen(playback));
            transport.setOpen(playback, true, 47.);
            assert(transport.isOpen(playback) && transport.bounds(playback).size() == initial.size());
        }
    }

    // Every dock destination uses the same model-driven cue; no cue for
    // disallowed edges, cancelled gestures or stationary contact. Test
    // ordinary, reduced-motion and frozen-outline modes for all 16 panes.
    for (int mode : {0, 1, 2}) {
        for (size_t i = 0; i < panelIndex(Panel::Count); ++i) {
            const Panel panel = Panel(i);
            for (auto edge : {DockEdge::Left,DockEdge::Right,DockEdge::Top,DockEdge::Bottom}) {
                PanelDeck check;
                check.setStage({0.,90.,1280.,720.});
                check.setViewport({0.,0.,1280.,850.});
                check.setReducedMotion(mode != 0);
                check.setOutlineDrag(mode == 2);
                PanelPlacements positions{};
                positions[i] = {true,DockEdge::None,420.,320.,260.,180.,1,true};
                check.restore(positions);
                const auto rect = check.bounds(panel);
                const auto area = check.panelStage(panel);
                const auto grip = check.grip(panel).center();
                assert(check.begin(panel,grip,false,10.) == PanelDeck::Mode::Move);
                assert(!workspaceDockCue(check,{},{}).valid());
                PointF delta;
                switch (edge) {
                case DockEdge::Left: delta = {area.left()-rect.left()+4.,0.}; break;
                case DockEdge::Right: delta = {area.right()-rect.right()-4.,0.}; break;
                case DockEdge::Top: delta = {0.,area.top()-rect.top()+4.}; break;
                case DockEdge::Bottom: delta = {0.,area.bottom()-rect.bottom()-4.}; break;
                default: assert(false);
                }
                check.update(grip+delta,20.);
                const auto expected=panelDragDestination(panel,edge);
                const auto cue=workspaceDockCue(check,{},{});
                assert(check.candidate()==expected);
                assert(cue.valid()==(expected!=DockEdge::None));
                if(cue.valid()) {
                    assert(cue.edge==expected && cue.stage==area);
                    assert(cue.bounds==check.outlineBounds().value_or(check.bounds(panel)));
                }
                check.finish(grip+delta,30.,false);
                assert(!workspaceDockCue(check,{},{}).valid());
                assert(check.layout()[i].edge==expected);
            }
        }

        // Compact (full-row), wide (inline) and wrapped header targets:
        // finger band, mouse, drag from a fixed grip OR floating title,
        // cancellation and leaving the magnetic zone all use the same cue.
        for(double width : {320.,800.,1280.}) {
            const auto layout=desktopHeaderLayout(width,205.,164.,true);
            const std::array<PlaybackHeaderDockTarget,3> targets {{
                {0.,30.,width,66.},
                detachedPlaybackHeaderTarget(layout,width,30.,66.),
                dockedPlaybackHeaderTarget(layout,width,30.,66.,layout.playbackInline?0.:42.)
            }};
            for (const auto& target:targets) {
                assert(target.valid());
                const RectF slot(target.left,target.top,target.right-target.left,target.bottom-target.top);
                for(auto panel:{Panel::Playback,Panel::ScoreControls}) {
                    for(bool external:{false,true}) {
                        PanelDeck check;
                        check.setStage({0.,90.,width,720.});
                        check.setViewport({0.,0.,width,850.});
                        check.setReducedMotion(mode!=0);
                        check.setOutlineDrag(mode==2);
                        PanelPlacements positions{};
                        if(!external) positions[panelIndex(panel)]={true,DockEdge::None,20.,320.,260.,180.,1,true};
                        check.restore(positions);
                        if(external) assert(check.beginExternalDrag(panel,{width/2.,230.},true,10.));
                        else assert(check.begin(panel,check.grip(panel).center(),false,10.)==PanelDeck::Mode::Move);
                        const auto freePoint=PointF(width/2.,400.);
                        check.update(freePoint,20.);
                        assert(!workspaceDockCue(check,target,slot).valid());
                        const auto destination=slot.center();
                        check.update(destination,30.);
                        const auto cue=workspaceDockCue(check,target,slot);
                        assert(cue.valid()&&cue.edge==DockEdge::Top&&cue.stage==slot);
                        assert(headerDockRegion(panel,destination,target,slot)==cue.stage);
                        {
                            const PointF touchBand(slot.center().x(),slot.bottom()+23.);
                            check.update(touchBand,31.);
                            assert(workspaceDockCue(check,target,slot).valid());
                            check.update({touchBand.x(),slot.bottom()+25.},32.);
                            assert(!headerDockRegion(panel,{touchBand.x(),slot.bottom()+25.},target,slot).isValid());
                            assert(!workspaceDockCue(check,target,slot).valid());
                        }
                        check.update(freePoint,40.);
                        assert(!workspaceDockCue(check,target,slot).valid());
                        check.update(destination,50.);
                        assert(workspaceDockCue(check,target,slot).valid());
                        check.finish(destination,60.,true);
                        assert(!workspaceDockCue(check,target,slot).valid());
                    }
                }
            }
        }
    }

    // The score controls are independent of the ordinary note-input toolbar.
    const auto controls = Panel::ScoreControls;
    PanelPlacements controlsLayout = pinned;
    controlsLayout[panelIndex(controls)] = {true, DockEdge::Top, .5, 0., 0., 0., 0};
    PanelDeck controlsDeck;
    controlsDeck.setStage(scoreDeck);
    controlsDeck.restore(controlsLayout);
    controlsDeck.setReducedMotion(true);
    assert(controlsDeck.dockedScoreControls());
    const auto docked = controlsDeck.frames(0.);
    assert(std::none_of(docked.begin(), docked.end(), [&](const auto& f) { return f.panel == controls; }));
    assert(controlsDeck.beginExternalDrag(controls, { 440., 70. }, true, 1.));
    controlsDeck.update({ 500., 350. }, 20.);
    controlsDeck.finish({ 500., 350. }, 30., false);
    assert(controlsDeck.isOpen(controls) && !controlsDeck.dockedScoreControls());
    assert(controlsDeck.floatingStage().contains(controlsDeck.bounds(controls)));
    controlsDeck.dockScoreControls(40.);
    assert(controlsDeck.dockedScoreControls());
    controlsDeck.setOpen(controls, false, 50.);
    assert(!controlsDeck.isOpen(controls) && controlsDeck.isOpen(Panel::NoteInput));
    controlsDeck.setOpen(controls, true, 60.);
    assert(controlsDeck.dockedScoreControls());
    PanelDeck controlsRestored;
    controlsRestored.setStage(scoreDeck);
    controlsRestored.restore(controlsDeck.layout());
    assert(controlsRestored.dockedScoreControls());

    // Turning off animations during open, close and dock transitions must
    // snap immediately, with no stale closing image or delayed hit target.
    PanelDeck motion;
    motion.setStage(stage);
    motion.setOpen(Panel::Properties,true,0.);
    assert(motion.animating(1.));
    motion.setReducedMotion(true);
    auto frames=motion.frames(2.);
    auto prop=std::find_if(frames.begin(),frames.end(),[](const auto& f){return f.panel==Panel::Properties;});
    assert(prop!=frames.end() && prop->interactive && prop->opacity==1. && prop->scale==1. && prop->offset==PointF());
    assert(!motion.animating(2.));
    motion.setReducedMotion(false);
    motion.setOpen(Panel::Properties,false,100.);
    assert(motion.animating(101.));
    motion.setReducedMotion(true);
    frames=motion.frames(102.);
    assert(std::none_of(frames.begin(),frames.end(),[](const auto& f){return f.panel==Panel::Properties;}));
    assert(!motion.animating(102.));
    motion.setOpen(Panel::Properties,true,103.);
    const auto immediate=motion.bounds(Panel::Properties);
    motion.advance(104.);
    assert(motion.bounds(Panel::Properties)==immediate && !motion.animating(104.));
    motion.setReducedMotion(false);
    motion.setOpen(Panel::Properties,false,105.);
    assert(motion.animating(106.));

    // Outline-only is independent of reduced motion: the logical target
    // crosses the viewport during drag; final placement is immediate.
    PanelDeck contour;
    contour.setStage(stage);
    contour.setOutlineDrag(true);
    PanelPlacements cp{};
    cp[panelIndex(Panel::Properties)]={true,DockEdge::None,40.,200.,300.,280.,1,true};
    contour.restore(cp);
    const auto before=contour.bounds(Panel::Properties);
    const auto anchor=contour.grip(Panel::Properties).center();
    contour.begin(Panel::Properties,anchor,true,0.);
    assert(!contour.outlineBounds());
    contour.update(anchor+PointF(-130.,0.),20.);
    const auto preview=contour.outlineBounds();
    assert(preview && preview->left()==before.left()-130. && preview->size()==before.size());
    contour.finish(anchor+PointF(-130.,0.),30.,false);
    assert(!contour.outlineBounds() && contour.bounds(Panel::Properties)==*preview);
    assert(!contour.animating(31.));
    contour.setOutlineDrag(false);
    contour.begin(Panel::Properties,contour.grip(Panel::Properties).center(),true,60.);
    contour.update(contour.grip(Panel::Properties).center()+PointF(40.,0.),70.);
    assert(!contour.outlineBounds());
    contour.cancel();

    // E-Ink outline preview uses exactly the same magnetic candidate as
    // normal dragging. Enter, leave, re-enter, release, and cancel a zone.
    for (const bool reduced : {false,true}) {
        PanelDeck cue;
        cue.setStage(stage);
        cue.setOutlineDrag(true);
        cue.setReducedMotion(reduced);
        PanelPlacements positions{};
        positions[panelIndex(Panel::Palettes)]={true,DockEdge::None,80.,200.,300.,280.,1,true};
        cue.restore(positions);
        const auto start=cue.grip(Panel::Palettes).center();
        const auto target=start+PointF(cue.panelStage(Panel::Palettes).left()
                                         -cue.bounds(Panel::Palettes).left(),0.);
        cue.begin(Panel::Palettes,start,true,0.);
        cue.update(target,20.);
        assert(cue.outlineBounds() && cue.candidate()==DockEdge::Left);
        cue.update(target+PointF(-90.,0.),30.);
        assert(cue.outlineBounds() && cue.candidate()==DockEdge::None);
        cue.update(target,40.);
        assert(cue.candidate()==DockEdge::Left);
        cue.finish(target,50.,false);
        assert(!cue.outlineBounds() && cue.candidate()==DockEdge::None && cue.dockedSidebar(Panel::Palettes));
        cue.restore(positions);
        cue.begin(Panel::Palettes,start,true,60.);
        cue.update(target,80.);
        assert(cue.candidate()==DockEdge::Left);
        cue.finish(target,90.,true);
        assert(!cue.outlineBounds() && cue.candidate()==DockEdge::None && !cue.dockedSidebar(Panel::Palettes));
    }

    // Drumset Tools formerly forced Bottom even for floating saved
    // placements, with a fixed 64 dp body and disabled gesture handlers.
    // It now exercises the same dock, resize, pinch and free-window
    // outline paths as the other horizontal panels.
    static_assert(panelDestination(Panel::Drumset, DockEdge::None) == DockEdge::None);
    static_assert(panelDestination(Panel::Drumset, DockEdge::TopRight) == DockEdge::Top);
    static_assert(panelDestination(Panel::Drumset, DockEdge::BottomLeft) == DockEdge::Bottom);
    static_assert(panelDestination(Panel::Drumset, DockEdge::Left) == DockEdge::None);
    for (const bool outline : { false, true }) {
        constexpr auto tools = Panel::Drumset;
        PanelDeck drums;
        drums.setStage(stage);
        drums.setReducedMotion(!outline);
        drums.setOutlineDrag(outline);
        PanelPlacements toolsLayout {};
        toolsLayout[panelIndex(tools)] = { true, DockEdge::Bottom, .45, .35, 0., 0., 1 };
        drums.restore(toolsLayout);
        assert(drums.dockedSidebar(tools));
        const auto initial = drums.bounds(tools);
        assert(initial.height() >= 3 * 29. + PanelDeck::tabHeight + 5. && initial.bottom() == stage.bottom());

        // The dock's exposed edge resizes vertically after a stationary finger hold.
        const auto dockEdge = PointF(initial.center().x(), initial.top() + 2.);
        assert(drums.resizeEdges(tools, dockEdge, true).top);
        drums.begin(tools, dockEdge, true, 10.);
        drums.advance(241.);
        assert(drums.mode() == PanelDeck::Mode::Resize && drums.resizeHighlight(tools, 241.) > 0.);
        const auto dockResize = dockEdge - PointF(0., 51.);
        drums.update(dockResize, 250.);
        if (outline) assert(drums.outlineBounds());
        drums.finish(dockResize, 260., false);
        assert(drums.bounds(tools).height() == initial.height() + 51. && drums.bounds(tools).bottom() == initial.bottom());

        // The enlarged title grip detaches on the same intentional inward swipe.
        const auto grip = drums.touchGrip(tools).topLeft() + PointF(40., 10.);
        drums.begin(tools, grip, true, 300.);
        drums.update(grip - PointF(0., 24.), 310.);
        assert(!drums.dockedSidebar(tools) && drums.mode() == PanelDeck::Mode::Move);
        drums.finish(grip - PointF(0., 24.), 320., false);
        const auto detached = drums.bounds(tools);
        assert(detached.isValid() && drums.layout()[panelIndex(tools)].edge == DockEdge::None);

        // A held floating corner enlarges both dimensions and persists.
        const auto corner = detached.bottomRight() - PointF(8., 8.);
        drums.begin(tools, corner, true, 340.);
        drums.advance(571.);
        assert(drums.mode() == PanelDeck::Mode::Resize);
        drums.update(corner + PointF(44., 36.), 580.);
        drums.finish(corner + PointF(44., 36.), 590., false);
        const auto resized = drums.bounds(tools);
        assert(resized.width() == detached.width() + 44. && resized.height() == detached.height() + 36.);

        // Pinch resize and free movement are available, even beyond the stage.
        const auto a = resized.topLeft() + PointF(45., 80.);
        const auto b = a + PointF(100., 40.);
        drums.begin(tools, a, true, 600.);
        drums.beginPinch(a, b);
        assert(drums.mode() == PanelDeck::Mode::Pinch);
        drums.pinch(a - PointF(20., 8.), b + PointF(20., 8.));
        drums.finish(a, 630., false);
        drums.advance(1000.);
        const auto pinched = drums.bounds(tools);
        assert(pinched.width() > resized.width() && pinched.height() > resized.height());

        const auto title = drums.grip(tools).center();
        const PointF offscreen(-1400., 120.);
        drums.begin(tools, title, true, 1010.);
        drums.update(title + offscreen, 1020.);
        if (outline) assert(drums.outlineBounds() && drums.outlineBounds()->left() < stage.left());
        drums.finish(title + offscreen, 1030., false);
        const auto moved = drums.bounds(tools);
        assert(moved == pinched.translated(offscreen));
        assert(drums.layout()[panelIndex(tools)].edge == DockEdge::None);
        PanelDeck reloaded;
        reloaded.setStage(stage);
        reloaded.restore(drums.layout());
        assert(reloaded.bounds(tools) == moved && !reloaded.dockedSidebar(tools));

        // Explicit reopening can recover an unreachable title, without
        // silently clamping ordinary free moves.
        reloaded.recoverTitle(tools);
        const auto recovered = reloaded.bounds(tools);
        assert(recovered.isValid() && recovered.size() == moved.size() && recovered.intersects(stage));
        reloaded.setReducedMotion(true);
        reloaded.setOpen(tools, false, 1040.);
        reloaded.setOpen(tools, true, 1050.);
        assert(reloaded.isOpen(tools) && !reloaded.dockedSidebar(tools));
    }

    // Floating windows paint and hit the full framebuffer, not the
    // magnetic workspace rectangle. Docked panels keep their old viewport.
    {
        PanelDeck overflow;
        const RectF viewport(0.,0.,1200.,850.);
        overflow.setStage(RectF(0.,108.,1200.,690.));
        overflow.setViewport(viewport);
        overflow.setReducedMotion(true);
        PanelPlacements placement{};
        placement[panelIndex(Panel::NoteInput)]={true,DockEdge::Top,0.,0.,0.,0.,9};
        placement[panelIndex(Panel::Properties)]={true,DockEdge::None,380.,-6.,320.,300.,1,true};
        overflow.restore(placement);
        const auto free=Panel::Properties;
        const auto dock=Panel::NoteInput;
        const auto initial=overflow.bounds(free);
        assert(initial.top()==-6.);
        assert(overflow.panelViewport(free)==viewport);
        assert(overflow.panelViewport(dock)==overflow.stage());
        assert(overflow.panelStage(free).top()>overflow.stage().top());
        for(bool touch:{false,true}) {
            assert(overflow.hit(PointF(480.,10.),touch)==free);
            assert(overflow.hit(PointF(480.,120.),touch)==free);
            assert(!overflow.hit(PointF(480.,-1.),touch));
        }
        assert(overflow.covered(dock)&&!overflow.covered(free));
        assert(overflow.begin(dock,PointF(850.,132.),false,1.)==PanelDeck::Mode::Body);
        overflow.finish(PointF(850.,132.),2.,false);
        overflow.recoverTitle(free);
        assert(overflow.bounds(free)==initial);
        const PointF title(480.,10.);
        const PointF delta(0.,812.);
        assert(overflow.begin(free,title,false,10.)==PanelDeck::Mode::Move);
        overflow.update(title+delta,20.);
        assert(overflow.candidate()==DockEdge::None);
        overflow.finish(title+delta,30.,false);
        const auto bottom=overflow.bounds(free);
        assert(bottom==initial.translated(delta));
        for(bool touch:{false,true}) {
            assert(overflow.hit(PointF(480.,830.),touch)==free);
            assert(!overflow.hit(PointF(480.,851.),touch));
        }
        overflow.recoverTitle(free);
        assert(overflow.bounds(free)==bottom);
        overflow.nudge(PointF(0.,200.),40.);
        overflow.recoverTitle(free);
        assert(overflow.bounds(free).intersects(overflow.floatingStage()));
        assert(overflow.bounds(free).size()==initial.size());
    }

    // Two fingers can stay on the physical screen while their shared motion
    // carries a floating window beyond y=0. Its dimensions remain unchanged.
    for (const auto mode : {0,1,2}) {
        PanelDeck topDrag;
        topDrag.setStage(RectF(0.,108.,1280.,640.));
        topDrag.setReducedMotion(mode==1);
        topDrag.setOutlineDrag(mode==2);
        PanelPlacements layout{};
        layout[panelIndex(Panel::Properties)]={true,DockEdge::None,380.,180.,320.,360.,1,true};
        topDrag.restore(layout);
        const auto original=topDrag.bounds(Panel::Properties);
        const auto first=original.topLeft()+PointF(70.,220.);
        const auto second=first+PointF(120.,30.);
        const PointF delta(0.,-280.);
        assert(first.y()+delta.y()>0. && second.y()+delta.y()>0.);
        topDrag.begin(Panel::Properties,first,true,0.);
        topDrag.beginPinch(first,second);
        for(int i=1;i<=20;++i) {
            const auto d=delta*(i/20.);
            topDrag.pinch(first+d,second+d);
            topDrag.advance(i*16.);
        }
        if(mode==2) assert(topDrag.outlineBounds()&&topDrag.outlineBounds()->top()<0.);
        topDrag.finish(first+delta,340.,false);
        for(int i=1;i<=80;++i) topDrag.advance(340.+i*16.);
        const auto result=topDrag.bounds(Panel::Properties);
        assert(result.size()==original.size()&&std::abs(result.top()-original.top()-delta.y())<.001);
        assert(result.top()<0. && topDrag.layout()[panelIndex(Panel::Properties)].edge==DockEdge::None);
    }

}
