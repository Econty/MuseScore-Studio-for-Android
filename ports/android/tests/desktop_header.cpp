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
                    assert(result.groupLeft + desktopOverviewWidth + group <= result.playbackLeft);
                    assert(result.playbackLeft + desktopPlaybackWidth <= width - 5.99);
                } else {
                    assert(result.compactCount >= 0 && result.compactCount <= desktopCompactButtonCount);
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
    // Only the transport grip disappeared; the shared score-control grip remains.
    static_assert(panelDockGripWidth == 36. && panelTouchGripSize == 44.);
    const auto header = desktopHeaderLayout(1280, 210, 164);
    assert(header.full && header.playbackLeft >= header.groupLeft + desktopOverviewWidth + 164.);
    for (double width : {90.,140.,200.,260.,320.,400.,520.,800.,1280.,1920.}) {
        const double nav = desktopNavigationTabLimit(width, 3) * 3 + 8.;
        const auto layout = desktopHeaderLayout(width, nav, 230.);
        assert(layout.groupLeft >= nav && (layout.full || layout.compactCount >= 1));
    }
    assert(!startsHeaderPlaybackDrag(0., 13., true));
    assert(!startsHeaderPlaybackDrag(20., 15., true));
    assert(startsHeaderPlaybackDrag(1., 14., true));
    assert(startsHeaderPlaybackDrag(5., 0., false));
    assert(!startsHeaderPlaybackDrag(3., 3., false));
    static_assert(desktopCompactButtonCount == 6);
    // At intermediate widths when all compact controls fit, Save has no slot.
    assert(desktopHeaderLayout(470, 230, 164).compactCount == 6);
    assert(desktopHeaderLayout(1280, 210, 164).full);
    assert(!desktopHeaderLayout(320, 210, 164).full);
    std::cout << "Desktop header: translated navigation, wide desktop groups and compact non-overlapping slots passed\n";
}
