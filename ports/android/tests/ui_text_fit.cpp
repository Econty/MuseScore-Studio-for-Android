// SPDX-License-Identifier: GPL-3.0-only
#include "../app/ui_text_fit_geometry.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    auto measure=[](std::u16string_view s,double size) {
        double units=0.;
        for(auto c:s) {
            if(c>=0xdc00&&c<=0xdfff)continue;
            units+=(c>=0x3000&&c<0xa000)?1.:c==u' '?.34:.61;
        }
        return UiTextFitMetrics{units*size,size*1.2};
    };
    auto check=[&](std::u16string_view text,double w,double h,bool unshortened,UiTextFlow flow=UiTextFlow::Label){
        auto fit=fitUiTextGeometry(text,w,h,12.,measure,flow);
        assert(!fit.lines.empty());
        assert(fit.shortened!=unshortened);
        assert(fit.lines.size()*fit.lineHeight<=h+.001);
        for(auto& line:fit.lines){
            assert(fit.size==12.);
            assert(measure(line,fit.size).width*fit.horizontalScale<=w+.001);
            assert(line.empty()||!(line.front()>=0xdc00&&line.front()<=0xdfff));
            assert(line.empty()||!(line.back()>=0xd800&&line.back()<=0xdbff));
        }
        return fit;
    };
    const auto russian=u"Клавиатура приложения";
    auto full=check(russian,190.,25.,true);
    assert(full.size==12.&&full.lines.front()==russian);
    auto wrapped=check(russian,96.,36.,true,UiTextFlow::Paragraph);
    assert(wrapped.lines.size()==2&&wrapped.size==12.);
    auto scaled=check(russian,132.,20.,true);
    assert(scaled.horizontalScale<1.&&scaled.lines.front()==russian);
    check(u"Anwendungstastatur",95.,22.,true);
    check(u"Clavier de l’application",100.,36.,true);
    check(u"لوحة مفاتيح التطبيق",140.,25.,true);
    check(u"應用程式鍵盤",90.,25.,true);
    check(u"Клавиатура приложения",24.,16.,true);
    check(u"🎵🎶🎻🎺🎸",24.,16.,true);
    assert(fitUiTextGeometry(russian,1.,1.,12.,measure).lines.empty());
    // Exact regression: fractional glyph width plus optical padding is
    // not enough reason to turn "Select" or "Delete" into two lines.
    const auto fractional=[](std::u16string_view s,double size){
        double advance=0.;for(char16_t c:s)advance+=c==u' ' ? 3.1 : 5.92;
        return UiTextFitMetrics{uiTextRequiredWidth(advance,-.4,advance+.2),size*1.15};
    };
    for(auto label:{u"Select",u"Delete",u"Note",u"Edit score",u"Range of measures and staves",u"Клавиатура приложения",u"Anwendungstastatur"}){
        const auto w=fractional(label,12.).width;
        auto natural=fitUiTextGeometry(label,std::ceil(w),34.,12.,fractional);
        assert(natural.lines.size()==1&&natural.lines.front()==label&&natural.horizontalScale==1.&&natural.size==12.);
        auto narrow=fitUiTextGeometry(label,w-.7,34.,12.,fractional);
        assert(narrow.lines.size()==1&&narrow.lines.front()==label&&narrow.horizontalScale<1.&&narrow.size==12.);
        auto compressed=fitUiTextGeometry(label,w*.55,34.,12.,fractional);
        assert(compressed.lines.size()==1&&compressed.lines.front()==label&&compressed.size==12.);
    }
    auto noSplit=check(u"Anwendungstastatur",95.,36.,true,UiTextFlow::Paragraph);
    assert(noSplit.lines.size()==1&&noSplit.lines.front()==u"Anwendungstastatur"&&noSplit.horizontalScale<1.);
    auto hard=fitUiTextGeometry(u"One\n\nTwo",100.,60.,12.,measure,UiTextFlow::Label);
    assert(hard.lines.size()==3&&hard.lines[1].empty()&&hard.lines[0]==u"One"&&hard.lines[2]==u"Two");
    auto prose=fitUiTextGeometry(u"one two three",40.,48.,12.,measure,UiTextFlow::Paragraph);
    assert(prose.lines.size()>=2&&prose.lines[0]==u"one"&&prose.lines.back()==u"three");
    auto noWrap=fitUiTextGeometry(u"one two three",52.,48.,12.,measure);
    assert(noWrap.lines.size()==1&&noWrap.lines.front()==u"one two three");
    auto cjk=fitUiTextGeometry(u"漢字仮名交じり",36.,55.,12.,measure,UiTextFlow::Paragraph);
    assert(cjk.lines.size()>=2&&cjk.horizontalScale==1.);
    std::cout<<"UI_TEXT_FIT PASS unchanged/wrap/horizontal-only compression, Cyrillic German French Arabic CJK surrogate-safe\n";
}
