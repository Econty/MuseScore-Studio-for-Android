// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

namespace muse::android {

// Classifies the first touch movement outside the logical-coordinate slop.
// The result is sticky: waiting near the finger after a swipe starts must
// never turn that swipe into an element drag.
class ScoreTouchDragGate
{
public:
    enum class Decision { Waiting, Pan, Element };
    static constexpr double slop = 5.;
    static constexpr int64_t holdMilliseconds = 350;

    void begin(int64_t time)
    {
        m_pending = true;
        m_started = time;
        m_decision = Decision::Waiting;
    }

    bool pending() const { return m_pending; }

    // Android's motion event timestamps are nanoseconds (not frame time).
    Decision move(double travel, int64_t time)
    {
        if (m_pending && m_decision == Decision::Waiting && travel >= slop) {
            m_decision = time - m_started >= holdMilliseconds * 1000000
                         ? Decision::Element : Decision::Pan;
        }
        return m_decision;
    }

    void cancel()
    {
        m_pending = false;
        m_decision = Decision::Waiting;
    }

private:
    bool m_pending = false;
    int64_t m_started = 0;
    Decision m_decision = Decision::Waiting;
};

}
