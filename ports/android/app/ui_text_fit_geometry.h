// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
namespace muse::android {
struct UiTextFitMetrics { double width=0., height=0.; };
struct UiTextFit { double size=0.; double lineHeight=0.; double horizontalScale=1.; std::vector<std::u16string> lines; bool shortened=false; };
inline bool uiFitSpace(char16_t c) { return c==u' '||c==u'\t'||c==u'\n'||c==u'\r'||c==0x3000; }
inline bool uiFitSafeSplit(std::u16string_view s,size_t i) {
    if (!i||i>=s.size()) return true;
    // Do not split surrogate pairs, variation selectors, joining sequences or common combining marks.
    const auto c=s[i],p=s[i-1];
    return !(c>=0xdc00&&c<=0xdfff) && c!=0x200d && p!=0x200d
        && !(c>=0x0300&&c<=0x036f) && !(c>=0x0591&&c<=0x05c7)
        && !(c>=0x0610&&c<=0x061a) && !(c>=0x064b&&c<=0x065f)
        && !(c>=0x0900&&c<=0x0dff) && !(c>=0xfe00&&c<=0xfe0f);
}
enum class UiTextFlow { Label, Paragraph };
// One metric contract for layout and rendering. Reserve enough room for
// both shaped advance and actual ink, including negative side bearings.
inline double uiTextRequiredWidth(double advance,double inkLeft,double inkRight)
{
    return std::max({0.,advance,inkRight})-std::min(0.,inkLeft)+1.5;
}
inline bool uiFitCjk(char16_t c)
{
    return (c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||(c>=0xac00&&c<=0xd7af);
}
inline bool uiFitWordBreak(std::u16string_view s,size_t end)
{
    return end==s.size()||uiFitSpace(s[end-1])||uiFitSpace(s[end])||
        (end>0&&uiFitCjk(s[end-1])&&uiFitCjk(s[end]));
}
template<class Measure>
UiTextFit fitUiTextGeometry(std::u16string_view text,double width,double height,double preferred,
                           Measure measure,UiTextFlow flow=UiTextFlow::Label)
{
    UiTextFit result;
    if(text.empty()||width<=0.||height<=0.||preferred<=0.)return result;
    // Explicit hard breaks are semantic in either mode, including blank
    // paragraphs and CRLF. A control caption never gains automatic breaks.
    std::vector<std::u16string_view> paragraphs;
    for(size_t first=0;;){
        const size_t end=text.find_first_of(u"\r\n",first);
        if(end==text.npos){paragraphs.push_back(text.substr(first));break;}
        paragraphs.push_back(text.substr(first,end-first));first=end+1;
        if(text[end]==u'\r'&&first<text.size()&&text[first]==u'\n')++first;
    }
    const auto base=measure(u"Mg",preferred);
    const auto attempt=[&](double compression,bool wrapWords)->UiTextFit {
        const auto available=width/compression;
        UiTextFit fit;fit.size=preferred;fit.horizontalScale=compression;fit.lineHeight=base.height;
        const auto append=[&](std::u16string_view line){
            const auto m=measure(line,preferred);
            if(m.width>available+1e-7)return false;
            fit.lineHeight=std::max(fit.lineHeight,m.height);
            fit.lines.emplace_back(line);
            return fit.lines.size()*fit.lineHeight<=height+1e-7;
        };
        for(auto paragraph:paragraphs){
            if(!wrapWords||measure(paragraph,preferred).width<=available+1e-7){
                if(!append(paragraph))return {};
                continue;
            }
            size_t start=0;
            while(start<paragraph.size()){
                size_t best=start;
                for(size_t end=start+1;end<=paragraph.size();++end){
                    if(!uiFitSafeSplit(paragraph,end))continue;
                    if(measure(paragraph.substr(start,end-start),preferred).width>available+1e-7)break;
                    if(uiFitWordBreak(paragraph,end))best=end;
                }
                // No artificial mid-word break, even when the next word is
                // wider than the lane. The next compression trial fits it.
                if(best==start)return {};
                auto line=paragraph.substr(start,best-start);
                while(!line.empty()&&uiFitSpace(line.back()))line.remove_suffix(1);
                if(!append(line))return {};
                start=best;
                while(start<paragraph.size()&&uiFitSpace(paragraph[start]))++start;
            }
        }
        return fit;
    };
    if(auto full=attempt(1.,false);!full.lines.empty())return full;
    if(flow==UiTextFlow::Paragraph)
        if(auto wrapped=attempt(1.,true);!wrapped.lines.empty())return wrapped;
    // Preserve font height: controls have one line (or their explicit hard
    // breaks); paragraphs prefer whole-word wrapping, then horizontal fit.
    const auto candidate=[&](double compression){
        if(auto fit=attempt(compression,false);!fit.lines.empty())return fit;
        return flow==UiTextFlow::Paragraph?attempt(compression,true):UiTextFit{};
    };
    double low=.04,high=1.;
    auto best=candidate(low);
    if(!best.lines.empty()){
        for(int i=0;i<18;++i){
            const auto mid=(low+high)/2.;
            auto fit=candidate(mid);
            if(fit.lines.empty())high=mid;
            else{best=std::move(fit);low=mid;}
        }
        return best;
    }
    // Physically impossible: never paint a truncated fragment. The original
    // full text remains in the button's tooltip/accessibility title.
    result.size=preferred;result.shortened=true;result.lineHeight=base.height;
    if(result.lineHeight<=height&&measure(u"…",preferred).width<=width)
        result.lines.emplace_back(u"…");
    return result;
}
// Compatibility for existing explicitly single/multiline call sites.
template<class Measure>
UiTextFit fitUiTextGeometry(std::u16string_view text,double width,double height,double preferred,Measure measure,bool wrap)
{return fitUiTextGeometry(text,width,height,preferred,measure,wrap?UiTextFlow::Paragraph:UiTextFlow::Label);}
}
