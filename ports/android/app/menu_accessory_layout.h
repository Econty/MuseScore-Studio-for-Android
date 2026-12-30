// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
namespace muse::android {
inline constexpr double menuSubmenuArrowWidth = 9.;
inline constexpr double menuShortcutArrowGap = 8.;
struct MenuAccessoryLayout {
    double shortcutWidth = 0.;
    double arrowWidth = 0.;
    double gap = 0.;
    double width() const { return shortcutWidth + arrowWidth + gap; }
    double shortcutRight(double rowRight) const { return rowRight - arrowWidth - gap; }
};
inline MenuAccessoryLayout menuAccessories(double shortcutWidth, bool submenu, double available)
{
    available = std::max(0., available);
    const double arrow = submenu ? std::min(menuSubmenuArrowWidth, available) : 0.;
    const double gap = submenu && shortcutWidth > 0. && available > arrow + menuShortcutArrowGap
        ? menuShortcutArrowGap : 0.;
    return { std::min(std::max(0., shortcutWidth), std::max(0., available - arrow - gap)),
             arrow, gap };
}
}
