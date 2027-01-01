// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ui_text_fit_geometry.h"
#include <map>
#include "draw/fontmetrics.h"
#include "draw/painter.h"
#include "draw/types/fontstypes.h"

namespace muse::android {
inline double uiTextRequiredWidth(const draw::FontMetrics& metrics,const String& text)
{
    const auto ink=metrics.tightBoundingRect(text);
    return uiTextRequiredWidth(metrics.horizontalAdvance(text),ink.left(),ink.right());
}
// Measures the actual shaped font used by the painter. Score notation, editable
// cursor positions and icons deliberately do not pass through this UI-only helper.
inline void drawFittedUiText(draw::Painter& painter,const RectF& bounds,int alignment,const String& value,
                             const draw::Font& preferred,UiTextFlow flow=UiTextFlow::Label,bool optical=false)
{
    using namespace draw;
    if(!bounds.isValid()||value.empty())return;
    const auto px=preferred.pointSizeF()*draw::DPI/72.;
    const FontMetrics initial(preferred);
    // Most UI labels fit unchanged. Avoid wrapping/allocation for those.
    const auto initialInk=initial.tightBoundingRect(value);
    const auto advance=initial.horizontalAdvance(value);
    if(!optical&&initialInk.left()>=0.&&initialInk.right()<=advance
        &&uiTextRequiredWidth(advance,initialInk.left(),initialInk.right())<=bounds.width() && initial.height()<=bounds.height()
        && value.toStdU16String().find_first_of(u"\r\n")==std::u16string::npos){
        painter.setFont(preferred);painter.drawText(bounds,alignment,value);return;
    }
    std::map<std::u16string,UiTextFitMetrics,std::less<>> measured;
    const auto measure=[&](std::u16string_view s,double) {
        if(const auto found=measured.find(s);found!=measured.end())return found->second;
        const String str(std::u16string(s).c_str());
        const auto ink=initial.tightBoundingRect(str);
        const UiTextFitMetrics result{uiTextRequiredWidth(initial.horizontalAdvance(str),ink.left(),ink.right()),
                                     std::max(std::min(initial.height(),bounds.height()),ink.height()+.5)};
        measured.emplace(s,result);return result;
    };
    const auto fit=fitUiTextGeometry(value.toStdU16String(),bounds.width(),bounds.height(),px,measure,flow);
    if(fit.lines.empty())return;
    // Keep baseline, cap height, point size, and row height unchanged.
    // Only X coordinates are compressed, inside the allocated cell.
    painter.save();
    painter.setClipRect(bounds);
    painter.setFont(preferred);
    painter.translate(bounds.left(),0.);
    painter.scale(fit.horizontalScale,1.);
    painter.translate(-bounds.left(),0.);
    const auto total=fit.lineHeight*fit.lines.size();
    const auto offset=alignment&AlignVCenter?std::max(0.,(bounds.height()-total)/2.):
        alignment&AlignBottom?std::max(0.,bounds.height()-total):0.;
    for(size_t i=0;i<fit.lines.size();++i){
        const RectF row(bounds.left(),bounds.top()+offset+i*fit.lineHeight,bounds.width()/fit.horizontalScale,fit.lineHeight);
        const String line(fit.lines[i].c_str());
        const auto ink=initial.tightBoundingRect(line);
        // Fit to the actual ink envelope so diacritics and negative side
        // bearings are visible even when the em box is larger than the row.
        const auto x=alignment&AlignHCenter?row.center().x()-ink.center().x():
                     alignment&AlignRight?row.right()-ink.right():row.left()-ink.left();
        painter.drawText(PointF(x,row.center().y()-ink.center().y()),line);
    }
    painter.restore();

}
// Explicit legacy bool calls stay source-compatible. Controls default to
// Label; only intentional prose opts into paragraph wrapping.
inline void drawFittedUiText(draw::Painter& painter,const RectF& bounds,int alignment,const String& value,
                             const draw::Font& preferred,bool wrap,bool optical=false)
{
    drawFittedUiText(painter,bounds,alignment,value,preferred,wrap?UiTextFlow::Paragraph:UiTextFlow::Label,optical);
}
inline void drawFittedCurrentUiText(draw::Painter& painter,const RectF& bounds,int alignment,const String& value,UiTextFlow flow=UiTextFlow::Label)
{
    const auto font=painter.font();
    drawFittedUiText(painter,bounds,alignment,value,font,flow);
}
}
