// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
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
// Use shaped advance and actual ink (rather than tight width alone); leave
// enough room for the same text fitter padding used at paint time.
inline double menuNaturalTextWidth(double advance,double ink)
{
    return std::ceil(std::max({0.,advance,ink})+3.);
}

struct MenuRowTextLayout {
    MenuAccessoryLayout accessory;
    double titleWidth=0.;
    double gap=0.;
};

inline MenuRowTextLayout menuRowTextLayout(double titleNatural,double shortcutNatural,bool submenu,
                                           double available,double preferredGap=16.)
{
    available=std::max(0.,available);
    const bool hasAccessory=shortcutNatural>0.||submenu;
    const double minimumTitle=std::min(std::max(0.,titleNatural),std::min(available,std::max(12.,available*.34)));
    const double gap=hasAccessory&&titleNatural>0.?std::min(preferredGap,available*.12):0.;
    // Never let a long shortcut steal the entire label slot on a narrow
    // screen. If necessary, the shortcut is compressed only horizontally.
    const auto accessory=menuAccessories(shortcutNatural,submenu,std::max(0.,available-minimumTitle-gap));
    const double actualGap=accessory.width()>0.?gap:0.;
    return {accessory,std::max(0.,available-accessory.width()-actualGap),actualGap};
}

}
