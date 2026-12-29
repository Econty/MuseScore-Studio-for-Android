// SPDX-License-Identifier: GPL-3.0-only
#include "../app/dialog_window.h"
#include "../app/kinetic_scroll.h"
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
    deck.selectSidebar(Panel::Mixer);
    assert(deck.hit({ 450, 680 }) == Panel::Mixer);
    assert(deck.bounds(Panel::Mixer).left() == 300);
    const PointF start(500, 599), end(500, 539);
    deck.begin(Panel::Mixer, start, true, 0);
    deck.update(end, 240);
    deck.finish(end, 250, false);
    assert(deck.bounds(Panel::Mixer).height() == 270);
    assert(deck.bounds(Panel::Mixer).bottom() == stage.bottom());
    deck.begin(Panel::Palettes, { 299, 410 }, false, 300);
    deck.update({ 340, 410 }, 305);
    deck.finish({ 340, 410 }, 310, false);
    deck.advance(320);
    assert(deck.bounds(Panel::Mixer).left() == 341);

    deck.setReducedMotion(false);
    deck.selectSidebar(Panel::Timeline, 400.);
    bool displaced = false, background = false;
    for (const auto& frame : deck.frames(480.)) {
        if (frame.panel == Panel::Timeline) {
            displaced = frame.offset.y() < 0. && frame.interactive;
        } else if (frame.panel == Panel::Mixer) {
            background = !frame.interactive && frame.offset.y() > 0. && frame.opacity < 1.;
        }
    }
    assert(displaced && background && deck.animating(480.));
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
    restored[panelIndex(Panel::Navigator)] = { true, DockEdge::TopRight, 1., 0., 245., 305., 3 };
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
    assert(safe.bounds(Panel::Navigator).top() == 177.);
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
    assert(grip.width() == 36. && fingerGrip.width() == 44. && fingerGrip.height() == 44.);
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
