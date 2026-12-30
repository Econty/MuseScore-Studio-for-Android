// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
namespace muse::android {
// Bidirectional, interruption-safe fade. Reduced motion jumps to the target.
struct ScalePreviewFade {
    static constexpr double duration=200.;
    double from=1.,target=1.,start=0.;
    double value(double now) const {
        const double t=std::clamp((now-start)/duration,0.,1.);
        const double eased=t*t*(3.-2.*t);
        return from+(target-from)*eased;
    }
    bool active(double now) const {return from!=target&&now<start+duration;}
    void begin(double to,double now,bool animate) {
        from=animate?value(now):to;
        target=to;start=now;
    }
    void reset(double level=1.) {from=target=level;start=0.;}
};
}
