// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_touch_drag.h"
#include <cassert>

using muse::android::ScoreTouchDragGate;

int main()
{
    using Decision = ScoreTouchDragGate::Decision;
    constexpr int64_t ms = 1000000;
    ScoreTouchDragGate touch;
    assert(!touch.pending());

    // A tap and tiny movement never enter edit/pan.
    touch.begin(100 * ms);
    assert(touch.pending());
    assert(touch.move(0., 110 * ms) == Decision::Waiting);
    assert(touch.move(4.99, 440 * ms) == Decision::Waiting);
    touch.cancel();
    assert(!touch.pending());

    // A fast swipe across a note pans; a later pause cannot switch ownership.
    touch.begin(500 * ms);
    assert(touch.move(3., 520 * ms) == Decision::Waiting);
    assert(touch.move(5., 849 * ms) == Decision::Pan);
    assert(touch.move(1., 900 * ms) == Decision::Pan);
    assert(touch.move(40., 1100 * ms) == Decision::Pan);
    touch.cancel();

    // A deliberate stationary hold with jitter, then movement, moves the item.
    touch.begin(1200 * ms);
    assert(touch.move(2., 1300 * ms) == Decision::Waiting);
    assert(touch.move(4., 1500 * ms) == Decision::Waiting);
    assert(touch.move(5., 1550 * ms) == Decision::Element);
    assert(touch.move(0., 1560 * ms) == Decision::Element);
    touch.cancel();

    // A batched MOVE with early crossing, late return remains a pan.
    touch.begin(2000 * ms);
    assert(touch.move(9., 2030 * ms) == Decision::Pan);
    assert(touch.move(2., 2380 * ms) == Decision::Pan);
    touch.cancel();

    // Cancel/pinch interrupts pending or resolved gestures; the next touch starts fresh.
    touch.begin(3000 * ms);
    touch.cancel();
    assert(!touch.pending());
    assert(touch.move(20., 4000 * ms) == Decision::Waiting);
    touch.begin(5000 * ms);
    assert(touch.move(10., 5010 * ms) == Decision::Pan);
    touch.cancel();
    touch.begin(6000 * ms);
    assert(touch.move(10., 6350 * ms) == Decision::Element);
    touch.cancel();
}
