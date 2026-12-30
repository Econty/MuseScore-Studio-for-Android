// SPDX-License-Identifier: GPL-3.0-only
#include "../app/mixer_reset_gesture.h"
#include <cassert>
using namespace muse::android;
int main()
{
    MixerResetGesture g;
    constexpr int64_t ms=1000000;
    for (int kind=0;kind<4;kind++) {
        g.cancel(); g.pointerDown();
        assert(!g.arm(3,kind,10,20,10*ms)); assert(!g.release(10,20,40*ms));
        g.pointerDown(); assert(g.arm(3,kind,12,22,150*ms)); assert(g.deferValue());
        assert(g.release(12,22,170*ms));
        assert(mixerResetValue(kind)==(kind==0?1.f:0.f));
    }
    // A drag is not a double tap, including a drag after a candidate tap.
    g.cancel();g.pointerDown();g.arm(0,0,10,10,10*ms);g.move(20,33);
    assert(!g.release(10,10,50*ms));g.pointerDown();
    assert(!g.arm(0,0,10,10,100*ms));assert(!g.release(10,10,120*ms));
    g.pointerDown();assert(g.arm(0,0,10,10,180*ms));assert(g.move(30,10));assert(!g.deferValue());
    assert(!g.release(10,10,190*ms));
    // Different controls, long gaps, cancellation and intervening unrelated down.
    g.cancel();g.pointerDown();g.arm(0,1,1,1,0);g.release(1,1,15*ms);
    g.pointerDown();assert(!g.arm(1,1,1,1,20*ms));g.release(1,1,30*ms);
    g.pointerDown();assert(!g.arm(1,1,1,1,400*ms));g.release(1,1,420*ms);
    g.pointerDown();g.pointerDown();assert(!g.arm(1,1,1,1,430*ms));g.release(1,1,440*ms);
    g.pointerDown();assert(g.arm(1,1,1,1,450*ms));g.cancel();
    assert(!g.release(1,1,460*ms));
}
