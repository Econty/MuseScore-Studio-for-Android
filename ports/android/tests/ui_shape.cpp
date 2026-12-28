// SPDX-License-Identifier: GPL-3.0-only
#include "../app/ui_shape.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace muse;
using namespace muse::android::windowTheme;

int main()
{
    const RectF panel(10., 20., 420., 240.);
    assert(radius(panel, Shape::Control) == controlRadius);
    assert(radius(panel, Shape::Menu) == menuRadius);
    assert(radius(panel, Shape::Window) == windowRadius);
    assert(radius(RectF(0., 0., 6., 20.), Shape::Control) == 3.);
    assert(outerRadius(panel, Shape::Window, true) == 0.);
    assert(outerRadius(panel, Shape::Window, false) == windowRadius);
    assert(roundedContour({}, 14.).size == 0);
    auto square = roundedContour(panel, outerRadius(panel, Shape::Window, true));
    assert(square.size == 4);
    assert(square.points[0] == panel.topRight() && square.points[1] == panel.bottomRight()
           && square.points[2] == panel.bottomLeft() && square.points[3] == panel.topLeft());
    const auto rounded = roundedContour(panel, windowRadius);
    assert(rounded.size == 36);
    for (size_t i = 0; i < rounded.size; ++i) {
        assert(rounded.points[i].x() >= panel.left() - 1e-7 && rounded.points[i].x() <= panel.right() + 1e-7);
        assert(rounded.points[i].y() >= panel.top() - 1e-7 && rounded.points[i].y() <= panel.bottom() + 1e-7);
        assert(rounded.points[i] != panel.topLeft() && rounded.points[i] != panel.topRight());
        const auto a = rounded.points[(i + 1) % rounded.size] - rounded.points[i];
        const auto b = rounded.points[(i + 2) % rounded.size] - rounded.points[(i + 1) % rounded.size];
        assert(a.x() * b.y() - a.y() * b.x() >= -1e-7);
    }
    // Segmented surfaces retain independent full rectangular hit cells,
    // but every visible tab/status item has four rounded corners and a gap.
    const RectF cell(20., 7., 90., 27.);
    const RectF visible = segmentedSurfaceBounds(cell);
    assert(visible == RectF(22.,9.,86.,23.));
    assert(roundedContour(visible, radius(visible, Shape::Control)).size == 36);
    const auto next = segmentedSurfaceBounds(cell.translated(90.,0.));
    assert(next.left() - visible.right() == 4.);
    assert(segmentedSurfaceBounds(RectF(0.,0.,3.,2.)).isValid());
    assert(!segmentedSurfaceBounds({}).isValid());
    // A floating title strip rounds only its top, retaining the straight
    // joint to its contents, unlike an entirely docked window.
    const auto cap = roundedContour(panel, windowRadius, TopCorners);
    assert(cap.size == 20);
    assert(cap.points[9] == panel.bottomRight() && cap.points[10] == panel.bottomLeft());
    const auto pill = roundedContour(RectF(0, 0, 4, 20), 100);
    assert(pill.size == 36);
    std::cout << "Unified UI radii, clamping, convex contours, floating title and square docked windows passed\n";
}
