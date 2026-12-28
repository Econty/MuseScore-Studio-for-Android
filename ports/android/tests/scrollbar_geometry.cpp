// SPDX-License-Identifier: GPL-3.0-only
#include "../app/scrollbar_geometry.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
using namespace muse;
using namespace muse::android;
int main()
{
    const RectF view(50., 20., 280., 400.);
    assert(!listScrollGeometry(view, 400., 0.).valid());
    assert(!listScrollGeometry(view, 390., 0.).valid());
    assert(!listScrollGeometry({}, 800., 0.).valid());
    assert(!listScrollGeometry(view, std::numeric_limits<double>::infinity(), 0.).valid());
    auto first = listScrollGeometry(view, 2000., 0.);
    auto end = listScrollGeometry(view, 2000., 1600.);
    auto middle = listScrollGeometry(view, 2000., 800.);
    assert(first.valid() && middle.valid() && end.valid());
    assert(first.thumb.width() == scrollRailWidth);
    assert(first.thumb.right() == view.right() - scrollRailEdge);
    assert(first.thumb.top() == view.top() + scrollRailEnd);
    assert(std::abs(end.thumb.bottom() - (view.bottom() - scrollRailEnd)) < 1e-6);
    assert(std::abs(middle.thumb.top() - ((first.thumb.top() + end.thumb.top()) / 2.)) < 1e-6);
    assert(listScrollGeometry(view, 2000., -10.).thumb == first.thumb);
    assert(listScrollGeometry(view, 2000., 1.e9).thumb == end.thumb);
    assert(std::abs(first.contentDelta(first.travel) - 1600.) < 1e-6);
    assert(std::abs(first.contentDelta(-first.travel / 2.) + 800.) < 1e-6);
    assert(first.hit.contains(first.thumb.center()));
    assert(!first.hit.contains({view.right() + 1., view.center().y()}));
    assert(listScrollContent(view, 2000.).right() < first.thumb.left());
    assert(listScrollContent(view, 400.) == view);
    const auto tiny = listScrollGeometry(RectF(0.,0.,30.,18.),5000.,0.);
    assert(tiny.valid() && tiny.thumb.height() < tiny.rail.height());
    const auto big = listScrollGeometry(view, 100000., 100.);
    assert(big.thumb.height() == scrollMinThumb);
    std::cout << "Scrollbar pill, inset, overflow, hit area, tiny viewport and proportional drag verified\n";
}
