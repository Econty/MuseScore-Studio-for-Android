// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "animation_timeline.h"
namespace muse::android {
// Existing 200ms bidirectional fade shares the same typed timeline as the
// buttons, keeping its approved timing and reduced-motion behavior.
struct ScalePreviewFade {
    static constexpr double duration=200.;
    ScalePreviewFade(){reset();}
    double value(double now) const {return track.value(now);}
    bool active(double now) const {return track.active(now);}
    void begin(double to,double now,bool animate){track.retarget(to,now,duration,animate);}
    void reset(double level=1.) {track.snap(level);}
private:AnimationTimeline<double> track;
};
}
