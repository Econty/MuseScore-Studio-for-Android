// SPDX-License-Identifier: GPL-3.0-only
#include "../app/playback_follow_geometry.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace muse;
using namespace muse::android;
int main()
{
    static_assert(followPlaybackCamera(true,true,true,false));
    // An active note, pause cue, or explicit seek does not move a disabled camera.
    static_assert(!followPlaybackCamera(false,true,true,false));
    static_assert(!followPlaybackCamera(false,true,false,false));
    // Enabled preference still respects a manual pan, modal, and reader suspension.
    static_assert(!followPlaybackCamera(true,true,true,true));
    static_assert(!followPlaybackCamera(true,true,false,false));
    static_assert(!followPlaybackCamera(true,false,true,false));
    for (double width : {192., 202., 244., 279., 280., 320., 344., 345., 419., 420., 494., 495., 547., 548., 682., 683., 747., 748., 1024.}) {
        for (double height : {47.,78.,110.}) {
            const RectF bounds(12.,25.,width,height);
            const auto l = layoutPlaybackToolbar(bounds);
            assert(l.follow.isValid() && l.play.isValid() && l.stop.isValid() && l.track.isValid() && l.status.isValid());
            const std::array rects{l.play,l.stop,l.follow,l.repeats,l.tempo,l.metronome,l.countIn,l.loop,l.rewind,l.back,l.forward,l.mixer,l.status,l.track};
            for (size_t i=0;i<rects.size();++i) {
                if (!rects[i].isValid()) continue;
                assert(bounds.contains(rects[i]));
                for (size_t j=0;j<i;++j) if (rects[j].isValid()) assert(!rects[i].intersects(rects[j]));
            }
        }
    }
    std::cout << "Playback camera preference and responsive player controls passed\n";
}
