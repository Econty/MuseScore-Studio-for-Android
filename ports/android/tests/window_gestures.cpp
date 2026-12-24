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
}
