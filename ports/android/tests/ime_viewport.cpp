// SPDX-License-Identifier: GPL-3.0-only
#include "ime_viewport.h"
#include <cassert>
#include <cmath>

using namespace muse;
using namespace muse::android;

int main()
{
    auto check=[&](double h,double ime,const RectF& natural){
        const auto fitted=imeFitDialog(natural,h,ime);
        const auto pan=imePanForFocus(h,ime,fitted);
        assert(pan>=0.);
        if(ime>0. && imeVisibleBottom(h,ime)>=12.){
            assert(fitted.top()-pan>=6.-1e-8);
            assert(fitted.bottom()-pan<=imeVisibleBottom(h,ime)-6.+1e-8);
        }
        // Verify a physical tap inversely maps to the original logical field.
        const PointF local=fitted.center();
        const auto p=imeLogicalPoint(local.x()*2.,(local.y()-pan)*2.,2.,pan,2.);
        assert(std::abs(p.x()-local.x())<1e-8&&std::abs(p.y()-local.y())<1e-8);
        // Original workspace geometry is not modified.
        assert(imeFitDialog(natural,h,0.)==natural);
        assert(imePanForFocus(h,0.,natural)==0.);
    };
    check(360,230,RectF(100,130,320,100));
    check(800,280,RectF(100,260,400,280));
    check(360,260,RectF(100,90,320,250)); // compact multiline
    check(360,200,RectF(100,-80,320,160)); // moved window recover ephemerally
    check(360,200,RectF(100,350,320,160));
    check(360,0,RectF(100,130,320,100)); // physical keyboard
    assert(imePanForFocus(400,200,RectF(10,40,120,40))==0.); // already visible
    const RectF caret(240,305,2,24);
    const auto pan=imePanForFocus(360,225,caret,35.);
    assert(caret.top()-pan>=41.&&caret.bottom()-pan<=129.);
    // Shift transforms from workspace density to a separate dialog density.
    const auto p=imeLogicalPoint(45.,30.,1.5,50.,2.);
    assert(p==PointF(30.,130./1.5));
    // Keyboard animation produces monotonic translation, no cumulative pan.
    double previous=0.;
    const RectF panel(70,170,300,100);
    for(double inset=0;inset<=220;inset+=5){
        auto fitted=imeFitDialog(panel,360,inset);
        auto next=imePanForFocus(360,inset,fitted);
        assert(next>=previous-1e-8);previous=next;
    }
    assert(imePanForFocus(360,0.,panel)==0.);
}
