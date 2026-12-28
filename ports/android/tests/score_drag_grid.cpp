// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_drag_grid.h"
#include <cassert>
#include <cmath>
using namespace muse;
using namespace muse::android;

int main()
{
    auto equal = [](double x, double y) { assert(std::abs(x - y) < 1.e-9); };
    // Ten tiny MOVE samples, each below half a grid interval, still accumulate.
    ScoreDragGrid slow({}, 5., 2.5);
    PointF sum;
    for (int i = 1; i <= 10; ++i) {
        sum += slow.advance({ i * .8, i * -.4 });
    }
    equal(sum.x(), 10.);
    equal(sum.y(), -5.);
    // Reverse direction and return to the start; no rounding drift.
    sum += slow.advance({ -3., 4. });
    equal(sum.x(), -5.);
    equal(sum.y(), 5.);
    sum += slow.advance({});
    assert(sum.isNull());
    // Non-grid starting offsets land on absolute grid coordinates.
    const PointF offset(1.5, -3.2);
    ScoreDragGrid absolute(offset, 5., 2.5);
    const auto moved = offset + absolute.advance({ 6., 4.8 });
    // Avoid exact ties in checking platform floating-point rounding.
    equal(moved.x(), std::nearbyint((offset.x() + 6.) / 5.) * 5.);
    equal(moved.y(), 2.5);
    // If an invalid/disabled axis is passed, keep its continuous displacement.
    ScoreDragGrid oneAxis({}, 0., 5.);
    const auto continuous = oneAxis.advance({ 2.6, 6.4 });
    equal(continuous.x(), 2.6);
    equal(continuous.y(), 5.);
}
