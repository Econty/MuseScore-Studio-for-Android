// SPDX-License-Identifier: GPL-3.0-only
#include "../app/reader_page_layout.h"
#include <cassert>
#include <iostream>
using namespace muse;
using namespace muse::android;
int main()
{
    const std::vector<SizeF> sizes {{ 800., 1120. }, { 820., 1160. }, { 780., 1100. }};
    const auto vertical = layoutReaderPages(sizes, ReaderAxis::Vertical);
    assert(vertical.pages.size() == 3 && vertical.pages[0].left() == 10.);
    assert(vertical.pages[1].top() == vertical.pages[0].bottom() + readerPageGap);
    assert(vertical.pages[2].top() == vertical.pages[1].bottom() + readerPageGap);
    assert(vertical.document.width() == 820.);
    assert(vertical.firstAt({40., 30.}) == 0);
    assert(vertical.firstAt({40., vertical.pages[0].bottom()+2.}) == 1); // gap: next viewport candidate, no note hit
    assert(vertical.firstAt({40., vertical.pages[2].bottom()+2.}) == 3);
    const auto horizontal = layoutReaderPages(sizes, ReaderAxis::Horizontal);
    assert(horizontal.pages[0].top() == 20.);
    assert(horizontal.pages[1].left() == 800.+readerPageGap);
    assert(horizontal.firstAt({horizontal.pages[1].left()+20., 10.}) == 1);
    const RectF portrait(0.,0.,420.,740.);
    const double vFit = readerFitScale(portrait,sizes[0],ReaderAxis::Vertical);
    assert(std::abs(vFit * sizes[0].width() - (portrait.width()-2.*readerMargin)) < 1e-6);
    const double hFit = readerFitScale(portrait,sizes[0],ReaderAxis::Horizontal);
    assert(hFit <= vFit && hFit*sizes[0].height() <= portrait.height()-2.*readerMargin);
    const RectF landscape(0.,0.,1280.,720.);
    assert(readerFitScale(landscape,sizes[0],ReaderAxis::Horizontal)*sizes[0].height() <= landscape.height()-2.*readerMargin);
    assert(readerOrigin(portrait, horizontal.document, hFit, ReaderAxis::Horizontal).x() == readerMargin);
    assert(readerWheel(ReaderAxis::Horizontal,0.,-20.) == PointF(-20.,0.));
    assert(readerWheel(ReaderAxis::Vertical,10.,-20.) == PointF(0.,-20.));
    assert(readerWheel(ReaderAxis::Horizontal,-12.,0.) == PointF(-12.,0.));
    // No moving, resizing or rescaling the notes when tools appear/disappear.
    const RectF toolbar = readerControlsBounds(portrait);
    assert(portrait.contains(toolbar) && toolbar.bottom() <= portrait.bottom()-10.);
    assert(toolbar.width() <= 390.);
    assert(readerControlsBounds(RectF(0.,0.,320.,640.)).width() == 304.);
    ReaderOverlay controls;
    assert(!controls.visible(0.));
    controls.show(100.);
    assert(controls.visible(100.) && controls.visible(3599.) && !controls.visible(3600.));
    controls.begin(3500.);
    assert(controls.visible(8000.)); // a held slider/finger is never hidden
    controls.end(8000.);
    assert(controls.visible(11499.) && !controls.visible(11500.));
    controls.show(11500.);
    assert(controls.visible(11500.) && controls.remaining(11500.) == readerControlsTimeout);
    const RectF tempo(20.,40.,175.,6.);
    assert(readerTempoAt(tempo,19.) == 25 && readerTempoAt(tempo,196.) == 200);
    assert(readerTempoAt(tempo,95.) == 100 && readerTempoAt(tempo,69.) == 75);
    assert(readerRetimedSeconds(30.,100,50) == 60.);
    assert(readerRetimedSeconds(60.,50,150) == 20.);
    std::cout << "Reader overlay and tempo: inactivity, held input, tap/drag scale and musical position passed\n";
    std::cout << "Reader page geometry: portrait fit, horizontal/vertical order, gap hits and axis wheel passed\n";
}
