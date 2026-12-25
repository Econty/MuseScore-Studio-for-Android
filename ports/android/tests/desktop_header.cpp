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
    assert(desktopHeaderLayout(1280, 210, 164).full);
    assert(!desktopHeaderLayout(320, 210, 164).full);
    std::cout << "Desktop header: translated navigation, wide desktop groups and compact non-overlapping slots passed\n";
}
