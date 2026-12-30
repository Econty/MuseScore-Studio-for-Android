// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <optional>

namespace muse::android {
// Mirrors desktop VolumeSlider (0 dB) and KnobControl (0) double-click.
inline constexpr float mixerResetValue(int kind) { return kind == 0 ? 1.f : 0.f; }

class MixerResetGesture
{
    struct Tap { size_t track; int kind; double x, y; int64_t time; };
    static constexpr int64_t interval = 350000000;
    static constexpr double slop = 7.;
    std::optional<Tap> previous, candidate, active;
    bool paired = false, dragged = false;
    static bool near(double x, double y, const Tap& tap, double radius)
    { return std::hypot(x-tap.x, y-tap.y) <= radius; }
public:
    // Called on every new pointer press, so unrelated taps cannot pair.
    void pointerDown()
    {
        candidate = previous;
        previous.reset(); active.reset(); paired = dragged = false;
    }
    void cancel() { previous.reset(); candidate.reset(); active.reset(); paired = dragged = false; }
    bool arm(size_t track, int kind, double x, double y, int64_t time)
    {
        active = Tap{track, kind, x, y, time};
        paired = candidate && candidate->track == track && candidate->kind == kind
              && time >= candidate->time && time-candidate->time <= interval
              && near(x,y,*candidate,16.);
        candidate.reset();
        return paired;
    }
    bool move(double x,double y)
    {
        if (active && !near(x,y,*active,slop)) dragged = true;
        return dragged;
    }
    bool deferValue() const { return paired && !dragged; }
    bool release(double x,double y,int64_t time)
    {
        if (!active) return false;
        move(x,y);
        const bool tap = !dragged && time >= active->time && time-active->time <= interval;
        const bool reset = tap && paired;
        if (tap && !reset) previous = Tap{active->track,active->kind,x,y,time};
        active.reset(); paired=dragged=false;
        return reset;
    }
};
}
