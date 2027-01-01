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
    // Both horizontal page groups and vertical reading are centered at
    // distant zoom. Different page widths retain their common center.
    const double distant = .17;
    const auto verticalOrigin = readerOrigin(portrait, vertical.document, distant, ReaderAxis::Vertical);
    assert(std::abs(verticalOrigin.x() + vertical.document.width() * distant / 2. - portrait.center().x()) < 1e-6);
    assert(verticalOrigin.y() == portrait.top() + readerMargin); // natural vertical scroll
    const auto horizontalOrigin = readerOrigin(landscape, horizontal.document, distant, ReaderAxis::Horizontal);
    assert(std::abs(horizontalOrigin.x() + horizontal.document.width() * distant / 2. - landscape.center().x()) < 1e-6);
    assert(std::abs(horizontalOrigin.y() + horizontal.document.height() * distant / 2. - landscape.center().y()) < 1e-6);
    assert(std::abs(verticalOrigin.x() + vertical.pages[0].center().x() * distant - portrait.center().x()) < 1e-6);
    // Editor viewport starts after a docked left pane and excludes right and bottom docks.
    const RectF editor(270.,170.,980.,500.);
    const RectF twoPages(12.,14.,1620.,1120.); // also exercise a non-zero document origin
    const auto center = scoreViewportOrigin(editor,twoPages,distant,42.,12.,true,true);
    const auto renderedCenter = center + twoPages.center() * distant;
    assert(std::abs(renderedCenter.x()-editor.center().x()) < 1e-6);
    assert(std::abs(renderedCenter.y()-editor.center().y()) < 1e-6);
    const auto minDistant = scoreMinimumPan(editor,twoPages,distant,42.,12.);
    assert(minDistant.isNull() && clampScorePan(PointF(-150.,-100.),minDistant).isNull());
    // Publish preview uses the same renderer, but its canvas spans the
    // whole width below the header, with no editor dock reservations.
    const RectF published(0.,142.,1280.,720.);
    const auto publishOrigin = scoreViewportOrigin(published,twoPages,distant,42.,12.,true,true);
    const auto publishCenter = publishOrigin + twoPages.center()*distant;
    assert(std::abs(publishCenter.x()-published.center().x()) < 1e-6);
    assert(std::abs(publishCenter.y()-published.center().y()) < 1e-6);
    // Zoomed in: same margin and negative pan range as the pre-fix editor,
    // both on an ordinary page and over a seekable note in the reader.
    const double large = 1.2;
    const auto oldOrigin = scoreViewportOrigin(editor,twoPages,large,42.,12.,true,true);
    assert(oldOrigin + twoPages.topLeft() * large == editor.topLeft()+PointF(42.,12.));
    const auto minLarge = scoreMinimumPan(editor,twoPages,large,42.,12.);
    const auto pan = clampScorePan(PointF(-250.,-220.),minLarge);
    assert(pan == PointF(-250.,-220.));
    const PointF pointer(680.,360.);
    const auto note = scoreDocumentPoint(pointer,oldOrigin,pan,large);
    const double newScale = 1.8;
    const auto newOrigin = scoreViewportOrigin(editor,twoPages,newScale,42.,12.,true,true);
    const auto anchoredPan = clampScorePan(scorePanForAnchor(pointer,newOrigin,note,newScale),
                                          scoreMinimumPan(editor,twoPages,newScale,42.,12.));
    assert(std::abs(scoreDocumentPoint(pointer,newOrigin,anchoredPan,newScale).x()-note.x()) < 1e-6);
    assert(std::abs(scoreDocumentPoint(pointer,newOrigin,anchoredPan,newScale).y()-note.y()) < 1e-6);
    // Native keyboard visible: center in the smaller usable area.
    const RectF withKeyboard(editor.topLeft(),SizeF(editor.width(),editor.height()*.44));
    const auto keyboardOrigin = scoreViewportOrigin(withKeyboard,twoPages,distant,42.,12.,true,true);
    assert(std::abs((keyboardOrigin + twoPages.center()*distant).y() - withKeyboard.center().y()) < 1e-6);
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
    // Dock shrink is symmetric in width and height. Bottom-only docking
    // used to leave the zoom unchanged and just clip the paper.
    const RectF full(0,100,1200,650),doc(0,0,1800,1800);
    const RectF bottom(0,100,1200,425),top(0,325,1200,425),left(225,100,975,650),right(0,100,975,650);
    const auto ratio=[&](const RectF& r){return scoreDockFitRatio(r,full,20,20,20);};
    assert(std::abs(ratio(bottom)-ratio(top))<1e-10&&ratio(bottom)<1.);
    assert(std::abs(ratio(left)-ratio(right))<1e-10&&ratio(left)<1.);
    assert(ratio(full)==1.);
    ScoreViewportReflow reflow;const PointF initialPan(-620,-620);const double natural=1.5;
    const auto origin=scoreViewportOrigin(full,doc,natural,20,20,true,true);
    auto current=reflow.update(full,doc,origin,natural,2.,initialPan,scoreMinimumPan(full,doc,natural,20,20));
    const auto anchor=scoreDocumentPoint(full.center(),origin,current,natural);
    for(const auto& rect:{bottom,top,left,right,full}){
        const auto scale=natural*ratio(rect);
        const auto offset=scoreViewportOrigin(rect,doc,scale,20,20,true,true);
        current=reflow.update(rect,doc,offset,scale,2.,current,scoreMinimumPan(rect,doc,scale,20,20));
        const auto actual=scoreDocumentPoint(rect.center(),offset,current,scale);
        assert(std::hypot(anchor.x()-actual.x(),anchor.y()-actual.y())<1e-7);
    }
    assert(std::hypot(current.x()-initialPan.x(),current.y()-initialPan.y())<1e-7);
}
