// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>

namespace muse::android::scoreRaster {
// Screen-space error, rather than the endpoint distance, controls cubic
// subdivision. This handles sharp turns, closed curves and high zoom alike.
template<class Point, class Map, class Append>
void flattenCubic(const Point& a, const Point& b, const Point& c, const Point& d,
                  const Map& toScreen, const Append& append, int depth = 0)
{
    const auto p = toScreen(a), q = toScreen(b), r = toScreen(c), s = toScreen(d);
    const auto distance = [&](const Point& value) {
        const auto delta = s - p;
        const double length2 = delta.x()*delta.x() + delta.y()*delta.y();
        const auto off = value-p;
        const double t = length2 > 0. ? std::clamp((off.x()*delta.x()+off.y()*delta.y())/length2,0.,1.) : 0.;
        const auto error = off - delta*t;
        return std::hypot(error.x(),error.y());
    };
    constexpr double tolerance = .20;
    if (depth >= 12 || std::max(distance(q), distance(r)) <= tolerance) {
        append(d);
        return;
    }
    const auto ab=(a+b)*.5, bc=(b+c)*.5, cd=(c+d)*.5;
    const auto abc=(ab+bc)*.5, bcd=(bc+cd)*.5, center=(abc+bcd)*.5;
    flattenCubic(a,ab,abc,center,toScreen,append,depth+1);
    flattenCubic(center,bcd,cd,d,toScreen,append,depth+1);
}

// Width of a square physical pixel projected onto the normal to a line.
// Used for all orientations (axis-aligned lines are an exact special case).
inline double pixelFootprint(double normalX,double normalY) {
    return std::abs(normalX)+std::abs(normalY);
}
inline double lineCoverage(double a,double b) {
    return std::clamp(a+.5,0.,1.)+std::clamp(b+.5,0.,1.)-1.;
}
}
