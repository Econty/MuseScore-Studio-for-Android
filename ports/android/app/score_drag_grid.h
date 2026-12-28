// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include "draw/types/geometry.h"

namespace muse::android {

// Quantize the entire pointer displacement, not each incoming event. Rounding
// each small touch MOVE independently makes a slowly dragged item stay still.
// The engine's offset-based drag methods consume evtDelta; give them the
// difference between the new snapped destination and the previous one.
class ScoreDragGrid
{
public:
    ScoreDragGrid(PointF offset, double horizontalStep, double verticalStep)
        : m_offset(offset), m_steps(horizontalStep, verticalStep) {}

    PointF advance(const PointF& total)
    {
        const PointF snapped(snap(total.x(), m_offset.x(), m_steps.x()),
                             snap(total.y(), m_offset.y(), m_steps.y()));
        const auto incremental = snapped - m_applied;
        m_applied = snapped;
        return incremental;
    }

private:
    static double snap(double travel, double offset, double step)
    {
        if (step <= 0. || !std::isfinite(step)) return travel;
        return std::nearbyint((offset + travel) / step) * step - offset;
    }

    PointF m_offset;
    PointF m_steps;
    PointF m_applied;
};
}
