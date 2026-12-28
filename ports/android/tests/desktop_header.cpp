// SPDX-License-Identifier: GPL-3.0-only
#include "../app/desktop_header_layout.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    for (double width : { 260., 320., 400., 600., 800., 1024., 1280., 1920. }) {
        for (double nav : { 185., 205., 246. }) {
            for (double group : { 152., 184., 230. }) {
                const auto result = desktopHeaderLayout(width, nav, group);
                assert(result.groupLeft >= nav - .001);
                if (result.full) {
                    assert(result.groupLeft + group <= result.playbackLeft);
                    assert(result.playbackLeft + desktopPlaybackWidth <= width - 5.99);
                } else {
                    assert(result.compactCount >= 0 && result.compactCount <= 7);
                    assert(result.groupLeft + result.compactCount * desktopHeaderButtonWidth <= std::max(nav,width-6.)+.001);
                }
            }
        }
    }
    // Main menu uses the same nominal font size as the navigation tabs.
    // Compact screens uniformly scale measured translated labels and leave
    // the settings button's area clear.
    static_assert(desktopMenuFontSize == 14.);
    for (const double nominal : {420., 585., 700.}) {
        for (const double width : {260., 480., 650., 800., 1280.}) {
            const double scale = desktopMenuScale(width, nominal);
            assert(scale > 0. && scale <= 1.);
            assert(nominal * scale <= width - desktopMenuSettingsReserve + .001);
            if (width >= nominal + desktopMenuSettingsReserve) assert(scale == 1.);
        }
    }
    // The grip occupies the same 36-unit slot and 44-unit touch target as
    // the other toolbars. Its extra eight units fit the actual group gap.
    static_assert(panelDockGripWidth == 36. && panelTouchGripSize == 44.);
    const auto header = desktopHeaderLayout(1280, 210, 164);
    assert(header.full && header.playbackLeft - (panelTouchGripSize - panelDockGripWidth) >= header.groupLeft + 164.);
    assert(!startsHeaderPlaybackDrag(0., 13., true));
    assert(!startsHeaderPlaybackDrag(20., 15., true));
    assert(startsHeaderPlaybackDrag(1., 14., true));
    assert(startsHeaderPlaybackDrag(5., 0., false));
    assert(!startsHeaderPlaybackDrag(3., 3., false));
    assert(desktopHeaderLayout(1280, 210, 164).full);
    assert(!desktopHeaderLayout(320, 210, 164).full);
    std::cout << "Desktop header: translated navigation, wide desktop groups and compact non-overlapping slots passed\n";
}
