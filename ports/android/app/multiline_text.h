// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "draw/fontmetrics.h"
#include "ui_text_fit.h"
#include "draw/painter.h"
#include "draw/types/fontstypes.h"

namespace muse::android {

// Store visual lines as UTF-16 offsets, so hard breaks and wrapped lines share
// the same source text as the platform input connection. Never split a surrogate pair.
struct MultilineTextLine {
    size_t start = 0;
    size_t end = 0;
};

inline size_t nextTextOffset(const String& text, size_t i)
{
    if (i >= text.size()) return text.size();
    const auto c = text[i];
    return i + ((c >= 0xd800 && c <= 0xdbff && i + 1 < text.size()
                 && text[i + 1] >= 0xdc00 && text[i + 1] <= 0xdfff) ? 2 : 1);
}

inline size_t previousTextOffset(const String& text, size_t i)
{
    if (i == 0) return 0;
    const auto c = text[i - 1];
    return i - ((c >= 0xdc00 && c <= 0xdfff && i >= 2
                 && text[i - 2] >= 0xd800 && text[i - 2] <= 0xdbff) ? 2 : 1);
}

inline draw::Font multilineTextFont(int fontSize)
{
    draw::Font font(u"Studio UI", draw::Font::Type::Text);
    font.setPointSizeF((fontSize == 13 ? 12 : fontSize) * 72. / draw::DPI);
    return font;
}

inline double multilineLineHeight(const draw::FontMetrics& metrics, int fontSize)
{
    return std::ceil(std::max({metrics.lineSpacing(), metrics.height(), double(fontSize) * 1.25}));
}

inline std::vector<MultilineTextLine> multilineTextLines(const String& text, double width, const draw::FontMetrics& metrics, bool wrap = true, bool breakLongWords = true)
{
    std::vector<MultilineTextLine> result;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = start, breakable = start;
        while (end < text.size() && text[end] != u'\n' && text[end] != u'\r') {
            const size_t next = nextTextOffset(text, end);
            if (wrap && end > start && metrics.horizontalAdvance(text.mid(start, next - start)) > std::max(1., width)) {
                if (breakable > start) end = breakable;
                else if(!breakLongWords){
                    // Read-only prose must not break a word into letters.
                    // Leave a whole long word for the common horizontal fit.
                    while(end<text.size()&&text[end]!=u'\r'&&text[end]!=u'\n'&&!text.at(end).isSpace())
                        end=nextTextOffset(text,end);
                }
                break;
            }
            if (text.at(end).isSpace()||(!breakLongWords&&next<text.size()&&uiFitCjk(text[end])&&uiFitCjk(text[next]))) breakable = next;
            end = next;
        }
        result.push_back({start, end});
        if (end == text.size()) break;
        if (text[end] == u'\r' || text[end] == u'\n') {
            start = end + 1;
            if (text[end] == u'\r' && start < text.size() && text[start] == u'\n') ++start;
        } else {
            start = end;
        }
    }
    return result;
}

inline double multilineTextHeight(const String& value, double availableWidth, int fontSize = 13)
{
    const draw::FontMetrics metrics(multilineTextFont(fontSize));
    return multilineTextLines(value, availableWidth, metrics,true,false).size() * multilineLineHeight(metrics, fontSize);
}

inline void multilineLabel(draw::Painter& painter, const RectF& bounds, const String& value, int fontSize,
                           draw::Color color, int alignment = draw::AlignVCenter)
{
    using namespace draw;
    if (!bounds.isValid() || value.empty()) return;
    const auto font = multilineTextFont(fontSize);
    const FontMetrics metrics(font);
    const auto lines = multilineTextLines(value, bounds.width(), metrics,true,false);
    const double lineHeight = multilineLineHeight(metrics, fontSize);
    const double contentHeight = lines.size() * lineHeight;
    if(contentHeight>bounds.height()||std::any_of(lines.begin(),lines.end(),[&](const auto& line){
        return uiTextRequiredWidth(metrics,value.mid(line.start,line.end-line.start))>bounds.width();
    })){
        painter.setPen(Pen(color));
        drawFittedUiText(painter,bounds,alignment,value,font,UiTextFlow::Paragraph);
        return;
    }
    const double offset = alignment & AlignVCenter ? std::max(0., (bounds.height() - contentHeight) / 2.)
                          : alignment & AlignBottom ? std::max(0., bounds.height() - contentHeight) : 0.;
    painter.save();
    painter.setClipRect(bounds);
    painter.setFont(font);
    painter.setPen(Pen(color));
    const int horizontal = alignment & (AlignLeft | AlignRight | AlignHCenter);
    for (size_t row = 0; row < lines.size(); ++row) {
        const auto& line = lines[row];
        const RectF r(bounds.left(), bounds.top() + offset + row * lineHeight, bounds.width(), lineHeight);
        if (line.end > line.start && r.intersects(bounds)) {
            painter.drawText(r, AlignVCenter | horizontal, value.mid(line.start, line.end - line.start));
        }
    }
    painter.restore();
}

} // namespace muse::android
