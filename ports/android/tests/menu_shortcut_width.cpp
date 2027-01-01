// SPDX-License-Identifier: GPL-3.0-only
#include "../app/menu_accessory_layout.h"
#include "../app/ui_text_fit_geometry.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main(){
    const auto measure=[](std::u16string_view s,double){return UiTextFitMetrics{7.*s.size()+.75,14.};};
    int cases=0;
    for(auto key:{u"Ctrl+Z",u"Ctrl+X",u"Ctrl+C",u"Ctrl+Shift+Q",u"Ctrl+Shift+W",u"Del / Backspace",u"Ctrl+Tab"}){
        const std::u16string_view shortcut(key);
        const auto exact=menuNaturalTextWidth(7.*shortcut.size(),7.*shortcut.size()-.5);
        for(bool submenu:{false,true}){
            for(double available:{75.,110.,170.,240.,350.,600.}){
                const auto layout=menuRowTextLayout(160.,exact,submenu,available);
                assert(layout.titleWidth>0.&&layout.accessory.shortcutWidth>0.);
                assert(layout.titleWidth+layout.gap+layout.accessory.width()<=available+.001);
                const auto fit=fitUiTextGeometry(shortcut,layout.accessory.shortcutWidth,36.,12.,measure,false);
                assert(fit.lines.size()==1&&fit.lines[0]==shortcut&&fit.size==12.&&!fit.shortened);
                if(available>=160.+exact+16.+(submenu?17.:0.))assert(fit.horizontalScale==1.);
                ++cases;
            }
        }
    }
    std::cout<<"MENU_SHORTCUT PASS "<<cases<<" cases: no split, no overlap, full font height\n";
}
