// SPDX-License-Identifier: GPL-3.0-only
#include "../app/dialog_window.h"
#include <cassert>

using namespace muse;
using namespace muse::android;

int main()
{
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
}
