// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include "draw/types/geometry.h"

namespace muse::android {
// Logical pixels and monotonic milliseconds. Integrate exponential friction
// analytically so a 60 Hz and a 120 Hz display travel the same distance.
class KineticScroll
{
public:
    void stop() { *this = {}; }
    bool active() const { return m_running; }

    void begin(double now)
    {
        stop();
        m_last = now;
    }

    void drag(PointF delta, double now)
    {
        const double elapsed = std::clamp(now - m_last, 4., 80.);
        const double weight = 1. - std::exp(-elapsed / 32.);
        m_speed = m_speed * (1. - weight) + delta * (weight / elapsed);
        m_last = now;
    }

    void release(double now, bool reduced)
    {
        if (reduced || now - m_last > 90. || speed() < .06) {
            stop();
            return;
        }
        m_speed = m_speed * std::min(1., 2.8 / speed());
        m_decay = 225.;
        m_running = true;
        m_last = now;
    }

    void wheel(PointF distance, double now)
    {
        if (!m_running || m_decay != wheelDecay || now - m_last > 150.) {
            stop();
            m_last = now;
        }
        m_decay = wheelDecay;
        if (distance.x() * m_speed.x() < 0. || distance.y() * m_speed.y() < 0.) {
            m_speed = {};
        }
        m_speed += distance * (1. / wheelDecay);
        m_running = true;
    }

    PointF advance(double now)
    {
        if (!m_running) {
            return {};
        }
        const double elapsed = std::max(0., now - m_last);
        const double factor = std::exp(-elapsed / m_decay);
        m_last = now;
        const auto delta = m_speed * (m_decay * (1. - factor));
        m_speed = m_speed * factor;
        if (speed() < .012) {
            const auto tail = m_speed * m_decay;
            stop();
            return delta + tail;
        }
        return delta;
    }

private:
    double speed() const { return std::hypot(m_speed.x(), m_speed.y()); }
    static constexpr double wheelDecay = 64.;
    PointF m_speed;
    double m_last = 0.;
    double m_decay = 0.;
    bool m_running = false;
};
}
