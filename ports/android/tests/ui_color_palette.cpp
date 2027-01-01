// SPDX-License-Identifier: GPL-3.0-only
#include "../app/ui_color_palette.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    int combinations=0;
    for(auto theme:{InterfaceTheme::Light,InterfaceTheme::Dark,InterfaceTheme::HighContrast})
        for(int accent=0;accent<int(accentRgb.size());++accent){
            const auto p=makeUiPalette(theme,accent);
            const auto c=[&](UiColorRole r){return p[size_t(r)];};
            const auto t=c(UiColorRole::Title);
            for(auto role:{UiColorRole::Background,UiColorRole::Secondary,UiColorRole::Field,UiColorRole::Track,
                UiColorRole::Raised,UiColorRole::TileEven,UiColorRole::TileOdd,UiColorRole::Learning,UiColorRole::Selected,
                UiColorRole::Active,UiColorRole::Hover,UiColorRole::Danger,UiColorRole::Master,UiColorRole::Check})
                assert(uiContrast(t,c(role))>=4.5);
            assert(uiContrast(c(UiColorRole::OnCheck),c(UiColorRole::Check))>=4.5);
            assert(uiContrast(c(UiColorRole::Accent),c(UiColorRole::Track))>=3.);
            assert(uiContrast(c(UiColorRole::Link),c(UiColorRole::Track))>=4.5);
            assert(uiContrast(c(UiColorRole::OnAccent),c(UiColorRole::Link))>=4.5);
            assert(c(UiColorRole::TileEven)!=c(UiColorRole::TileOdd));
            assert(uiContrast(c(UiColorRole::Muted),c(UiColorRole::Background))>=4.5);
            assert(uiContrast(c(UiColorRole::Error),c(UiColorRole::Background))>=4.5);
            for(auto role:{UiColorRole::Accent,UiColorRole::Link,UiColorRole::Selected,UiColorRole::Active}){
                for(int other=0;other<int(accentRgb.size());++other)
                    if(other!=accent)assert(c(role)!=uiRoleRgb(role,theme,other));
            }
            for(auto paper:{0xFFFFFFu,0x000000u,0xFFF4DBu,0x7289ACu,0x244B24u})
                assert(uiContrast(scoreOverlayRgb(paper,accent),paper)>=4.5);
            ++combinations;
        }
    assert(makeUiPalette(InterfaceTheme::Light,-1)==makeUiPalette(InterfaceTheme::Light,0));
    assert(makeUiPalette(InterfaceTheme::Dark,99)==makeUiPalette(InterfaceTheme::Dark,6));
    std::cout<<"UI_PALETTE PASS "<<combinations<<" theme/accent combinations, readable labels, distinct tiles and all seven accents\n";
}
