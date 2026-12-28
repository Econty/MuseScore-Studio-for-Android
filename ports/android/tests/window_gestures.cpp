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
    const auto frameContained = [&](const PanelDeck& deck, const PanelFrame& frame) {
        if ((frame.panel == Panel::NoteInput && deck.dockedToolbar()) || deck.dockedSidebar(frame.panel)) {
            return true;
        }
        const auto pivot = PointF(frame.bounds.center().x(), frame.bounds.top() + PanelDeck::header / 2.);
        const auto origin = frame.bounds.topLeft() * frame.scale + pivot * (1. - frame.scale) + frame.offset;
        const RectF drawn(origin, SizeF(frame.bounds.width() * frame.scale, frame.bounds.height() * frame.scale));
        return contains(deck.floatingStage(), frame.bounds) && contains(deck.floatingStage(), drawn);
    };
    const auto verify = [&](PanelDeck& deck, double now) {
        deck.advance(now);
        for (const auto& frame : deck.frames(now)) {
            assert(frameContained(deck, frame));
        }
    };
    verify(safe, 0.);
    assert(safe.bounds(instruments).top() == 177.);
    assert(safe.bounds(Panel::Layout) == safe.floatingStage()); // oversized saved window gets contained
    assert(safe.bounds(Panel::Navigator).top() == 177.);
    assert(safe.hit(PointF(900., 150.)) == noteInput);
    assert(!safe.hit(PointF(900., 165.))); // score tab strip cannot be stolen by a floating window

    auto startTitle = safe.bounds(instruments).topLeft() + PointF(120., 16.);
    assert(safe.begin(instruments, startTitle, false, 10.) == PanelDeck::Mode::Move);
    safe.update(startTitle + PointF(0., -500.), 30.);
    verify(safe, 30.); // live raised/animated frame, not merely final drag
    safe.finish(startTitle + PointF(0., -500.), 40., false);
    verify(safe, 400.);
    assert(safe.bounds(instruments).top() == 177.);
    // Resize the top edge upward; it stops at the score tabs.
    auto resizeTop = safe.bounds(instruments).topLeft() + PointF(120., 1.);
    assert(safe.begin(instruments, resizeTop, false, 420.) == PanelDeck::Mode::Resize);
    safe.update(resizeTop + PointF(0., -250.), 430.);
    safe.finish(resizeTop + PointF(0., -250.), 440., false);
    verify(safe, 440.);
    assert(safe.bounds(instruments).top() == 177.);
    // Touch pinch / translation must respect the same limits.
    auto a = safe.bounds(instruments).topLeft() + PointF(40., 60.);
    auto b = a + PointF(100., 80.);
    safe.begin(instruments, a, true, 500.);
    safe.beginPinch(a, b);
    safe.pinch(a + PointF(-400., -300.), b + PointF(200., -100.));
    verify(safe, 520.);
    safe.finish(a, 530., false);
    assert(safe.nudge(PointF(0., -500.), 540.));
    verify(safe, 560.);

    safe.setOpen(noteInput, false, 600.);
    assert(safe.floatingStage().top() == 135.);
    verify(safe, 610.);
    safe.setOpen(noteInput, true, 650.);
    assert(safe.floatingStage().top() == 177.);
    verify(safe, 660.);
    safe.detach(noteInput, 700.);
    assert(!safe.dockedToolbar() && safe.floatingStage().top() == 135.);
    verify(safe, 710.);
    auto noteTitle = safe.bounds(noteInput).topLeft() + PointF(100., 16.);
    safe.begin(noteInput, noteTitle, false, 720.);
    safe.update(noteTitle + PointF(0., -600.), 740.);
    safe.finish(noteTitle + PointF(0., -600.), 750., false);
    assert(safe.dockedToolbar() && safe.floatingStage().top() == 177.);
    verify(safe, 760.);
    const auto saved = safe.layout();
    PanelDeck rotated;
    rotated.setStage(RectF(0., 108., 800., 170.)); // short phone landscape
    rotated.restore(saved);
    verify(rotated, 770.);
    assert(rotated.bounds(instruments).height() <= rotated.floatingStage().height());
    rotated.setStage(RectF(0., 108., 400., 620.)); // portrait
    verify(rotated, 780.);
    rotated.setStage(RectF(0., 108., 400., 45.)); // no score workspace left
    verify(rotated, 790.);
    assert(!rotated.bounds(instruments).isValid());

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

    // Playback grip begins above the deck's workspace; a real floating
    // panel must follow that gesture without placing it under fixed chrome.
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
    assert(playbackDeck.floatingStage().contains(playbackDeck.bounds(playback)));
    const auto initially = playbackDeck.bounds(playback);
    playbackDeck.update({ 680., 300. }, 30.);
    assert(playbackDeck.bounds(playback) != initially);
    assert(playbackDeck.bounds(playback).topLeft() == PointF(667., 285.));
    assert(playbackDeck.floatingStage().contains(playbackDeck.bounds(playback)));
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

}
