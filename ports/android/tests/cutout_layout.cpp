// SPDX-License-Identifier: GPL-3.0-only
#include "../app/cutout_layout.h"
#include <cassert>
using namespace muse;
using namespace muse::android;
int main()
{
    const RectF portrait(0,0,1080,2400), safe(0,80,1080,2320);
    const RectF central(480,0,120,80);
    assert(cutoutWorkspace(portrait,safe,{central},true)==safe);
    assert(cutoutWorkspace(portrait,safe,{central},false)==safe);
    const RectF corner(0,0,30,120),cornerSafe(0,120,1080,2280);
    const auto adaptive=cutoutWorkspace(portrait,cornerSafe,{corner},true);
    assert(adaptive==RectF(30,0,1050,2400));
    assert(cutoutWorkspace(portrait,cornerSafe,{corner},false)==cornerSafe);
    const RectF landscape(0,0,2400,1080),leftSafe(80,0,2320,1080),rightSafe(0,0,2320,1080);
    assert(cutoutWorkspace(landscape,leftSafe,{{0,480,80,120}},true)==leftSafe);
    assert(cutoutWorkspace(landscape,rightSafe,{{2320,480,80,120}},true)==rightSafe);
    assert(cutoutWorkspace(landscape,landscape,{},true)==landscape);
    // A real touch-sized action relocates outside the core only if a
    // free contiguous strip exists, never under the physical camera.
    auto slot=adaptiveCutoutControl(portrait,safe,{central},1.5);
    assert(slot.isValid()&&slot.bottom()<=safe.top()&&slot.left()>=central.right());
    slot=adaptiveCutoutControl(landscape,leftSafe,{{0,480,80,120}},1.5);
    assert(slot.isValid()&&slot.right()<=leftSafe.left()&&slot.bottom()<=480.);
    assert(!adaptiveCutoutControl(portrait,safe,{central},3.).isValid());
    assert(!adaptiveCutoutControl(portrait,portrait,{},1.).isValid());
    const PointF local(100,200);
    for(const auto& workspace:{adaptive,leftSafe,rightSafe})for(double density:{1.,1.5,3.})
        assert(cutoutLogicalPoint(workspace.topLeft()+local*density,workspace,density)==local);
}
