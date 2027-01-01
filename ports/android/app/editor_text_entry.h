// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <string_view>

#include "window_theme.h"
#include "form_controls.h"
#include "editor_controls.h"
#include "interface_preferences.h"
#include "multiline_text.h"
#include "list_scrollbar.h"

namespace muse::android {
class EditorTextEntry
{
public:
    void open(const String& initial, size_t limit = 48, bool multiline = false)
    {
        m_value = initial;
        m_limit = std::max(limit, initial.size());
        m_uppercase = false;
        m_multiline = multiline;
        m_anchor = m_cursor = m_value.size();
        m_scroll = 0.;
        m_revealCaret = true;
        m_field = {};
    }

    const String& value() const { return m_value; }
    size_t limit() const { return m_limit; }
    bool multiline() const { return m_multiline; }
    size_t selectionStart() const { return std::min(m_anchor, m_cursor); }
    size_t selectionEnd() const { return std::max(m_anchor, m_cursor); }
    String selectedText() const { return m_value.mid(selectionStart(), selectionEnd() - selectionStart()); }
    void replace(const String& value, size_t start, size_t end)
    {
        m_value = value;
        if (m_value.size() > m_limit) {
            size_t cut = m_limit;
            if (cut && m_value[cut] >= 0xdc00 && m_value[cut] <= 0xdfff) --cut;
            m_value.truncate(cut);
        }
        m_anchor = safeOffset(start);
        m_cursor = safeOffset(end);
        m_revealCaret = true;
    }
    void replace(const String& value) { replace(value, value.size(), value.size()); }

    void insert(const String& text)
    {
        String accepted;
        const size_t remaining = m_limit - (m_value.size() - (selectionEnd() - selectionStart()));
        bool previousCR = false;
        for (char32_t character : text.toStdU32String()) {
            if (character == U'\n' && previousCR) { previousCR = false; continue; }
            previousCR = character == U'\r';
            if (previousCR) character = U'\n';
            if (character == U'\n' && !m_multiline) character = U' ';
            if ((character == U'\n' || (character >= U' ' && character <= 0x10ffff
                                        && !(character >= 0xd800 && character <= 0xdfff)
                                        && !(character >= 0x7f && character <= 0x9f)))) {
                if (accepted.size() + (character > 0xffff ? 2 : 1) > remaining) break;
                accepted += String::fromUcs4(character);
            }
        }
        if (!accepted.empty()) {
            const auto start = selectionStart();
            eraseSelection();
            m_value.insert(start, accepted);
            m_cursor = m_anchor = start + accepted.size();
            m_revealCaret = true;
        }
    }

    void append(char32_t character)
    {
        if (character == U'\n' && !m_multiline) return;
        if (character == U'\n' || (character >= U' ' && character <= 0x10ffff
                                    && !(character >= 0xd800 && character <= 0xdfff)
                                    && !(character >= 0x7f && character <= 0x9f))) insert(String::fromUcs4(character));
    }

    void backspace()
    {
        if (eraseSelection() || m_cursor == 0) return;
        m_anchor = previousTextOffset(m_value, m_cursor);
        eraseSelection();
    }

    void deleteForward()
    {
        if (eraseSelection() || m_cursor == m_value.size()) return;
        m_anchor = nextTextOffset(m_value, m_cursor);
        eraseSelection();
    }

    void selectAll() { m_anchor = 0; m_cursor = m_value.size(); m_revealCaret = true; }
    bool eraseSelection()
    {
        const auto start = selectionStart(), end = selectionEnd();
        if (start == end) return false;
        m_value.remove(start, end - start);
        m_anchor = m_cursor = start;
        m_revealCaret = true;
        return true;
    }

    void moveHorizontal(int direction, bool extend)
    {
        const size_t next = !extend && m_anchor != m_cursor ? (direction < 0 ? selectionStart() : selectionEnd())
                            : direction < 0 ? previousTextOffset(m_value, m_cursor) : nextTextOffset(m_value, m_cursor);
        setCursor(next, extend);
    }

    void moveVertical(int direction, bool extend)
    {
        refreshLines();
        const auto row = cursorLine();
        const auto& line = m_lines[row];
        const draw::FontMetrics metrics(multilineTextFont(15));
        const double x = metrics.horizontalAdvance(m_value.mid(line.start, m_cursor - line.start));
        const auto target = static_cast<size_t>(std::clamp(int(row) + direction, 0, int(m_lines.size()) - 1));
        if (target != row) setCursor(offsetAt(m_lines[target], x, metrics), extend);
    }

    void moveLineBoundary(bool end, bool extend, bool document = false)
    {
        refreshLines();
        const auto& line = m_lines[cursorLine()];
        setCursor(document ? (end ? m_value.size() : 0) : (end ? line.end : line.start), extend);
    }

    void clear() { m_value.clear(); m_cursor = m_anchor = 0; m_revealCaret = true; }
    void toggleCase() { m_uppercase = !m_uppercase; }
    void toggleLanguage() { m_cyrillic = !m_cyrillic; }

    // Measured natural width. The window manager clamps this to the actual
    // workspace before the shared text fitter needs horizontal compression.
    double preferredDialogWidth(bool androidKeyboard,const String& title,const String& confirmation) const
    {
        using namespace draw;
        const FontMetrics titleMetrics(multilineTextFont(15));
        const FontMetrics buttons(multilineTextFont(13));
        const auto w=[&](const String& source,const String& text,double minimum) {
            return std::max({minimum,buttons.horizontalAdvance(source)+18.,buttons.horizontalAdvance(text)+18.});
        };
        const double control=androidKeyboard?w(u"Cancel",uiText(u"Cancel"),62.)+w(confirmation,uiMessage(confirmation),63.)+4.
                                           :w(u"Android keyboard",uiText(u"Android keyboard"),128.);
        const double header=titleMetrics.horizontalAdvance(uiMessage(title))+control+28.;
        const double footer=w(u"App keyboard",uiText(u"App keyboard"),89.)+28.;
        return std::max({532.,header,footer});
    }

    double preferredFieldHeight(double width) const
    {
        return std::max(30., multilineTextHeight(m_value, std::max(1., width - 12.), 15) + 10.);
    }

    bool containsField(const PointF& point) const { return m_field.isValid() && m_field.contains(point); }
    bool scrollbarAt(const PointF& point) const { const auto bar = scrollbarGeometry(); return bar.valid() && bar.hit.contains(point); }
    ListScrollGeometry scrollbarGeometry() const
    {
        return listScrollGeometry(m_field.adjusted(0., 4., 0., -4.), m_lines.size() * m_lineHeight, m_scroll);
    }
    void dragScrollbar(double delta)
    {
        scroll(scrollbarGeometry().contentDelta(delta));
    }
    bool scroll(double delta)
    {
        const double previous = m_scroll;
        m_scroll = std::clamp(m_scroll + delta, 0., maxScroll());
        m_revealCaret = false;
        return previous != m_scroll;
    }

    void placeCaret(const PointF& point, bool extend)
    {
        if (!m_field.isValid()) return;
        refreshLines();
        if (extend && point.y() < m_textBounds.top()) scroll(-m_lineHeight);
        if (extend && point.y() > m_textBounds.bottom()) scroll(m_lineHeight);
        const size_t row = static_cast<size_t>(std::clamp(int(std::floor((point.y() - m_textBounds.top() + m_scroll - m_textCenterOffset) / m_lineHeight)),
                                                         0, int(m_lines.size()) - 1));
        const draw::FontMetrics metrics(multilineTextFont(15));
        setCursor(offsetAt(m_lines[row], point.x() - m_textBounds.left(), metrics), extend);
    }

    // Compact desktop-style Find bar uses the same native field, selection,
    // cursor and touch hit-testing as dialogs, without a modal keyboard panel.
    void paintCompactField(draw::Painter& painter,std::vector<EditorButton>& buttons,const RectF& field)
    {
        using namespace draw;
        if(m_field!=field)m_revealCaret=true;
        m_field=field;drawFormFieldSurface(painter,field);painter.save();painter.setClipRect(field);
        m_textBounds=field.adjusted(6.,3.,-6.,-3.);refreshLines();
        const auto font=multilineTextFont(15);const FontMetrics metrics(font);painter.setFont(font);painter.setPen(Pen(windowTheme::title));
        m_textCenterOffset=std::max(0.,(m_textBounds.height()-m_lines.size()*m_lineHeight)/2.);
        const auto rowIndex=cursorLine();
        if(m_revealCaret){m_scroll=std::clamp(double(rowIndex)*m_lineHeight,0.,maxScroll());m_revealCaret=false;}
        for(size_t i=0;i<m_lines.size();i++){
            const auto& line=m_lines[i];const RectF row(m_textBounds.left(),m_textBounds.top()+m_textCenterOffset+i*m_lineHeight-m_scroll,m_textBounds.width(),m_lineHeight);
            if(!row.intersects(m_textBounds))continue;
            const size_t from=std::max(line.start,selectionStart()),to=std::min(line.end,selectionEnd());
            if(from<to){const double a=metrics.horizontalAdvance(m_value.mid(line.start,from-line.start)),b=metrics.horizontalAdvance(m_value.mid(line.start,to-line.start));painter.fillRect(RectF(row.left()+a,row.top(),b-a,row.height()),windowTheme::selected);}
            if(line.end>line.start)painter.drawText(row,AlignVCenter|AlignLeft,m_value.mid(line.start,line.end-line.start));
            if(i==rowIndex){const double x=metrics.horizontalAdvance(m_value.mid(line.start,m_cursor-line.start));painter.fillRect(RectF(std::min(row.right()-1.,row.left()+x),row.top()+2.,1.2,row.height()-4.),windowTheme::link);}
        }
        painter.restore();buttons.push_back({field,Action::TextAndroidKeyboard});
    }

    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel,
               const String& title, const String& confirmation, const String& error, bool androidKeyboard,
               std::u16string_view numericRow = {})
    {
        using namespace draw;
        painter.fillRect(screen, windowTheme::scrim(85));
        buttons.clear();
        buttons.push_back({ screen, Action::BlockInput });
        const double width = panel.width(), height = panel.height();
        windowTheme::frame(painter, panel);
        const bool compactIme = androidKeyboard && height < 87.;
        const bool tinyIme = compactIme && height < 48.;
        const double headerHeight=compactIme?std::max(16.,std::min(27.,height*.38)):27.;
        const auto buttonFont=multilineTextFont(13);
        const auto buttonWidth=[&](const String& source,const String& text,double minimum) {
            const FontMetrics m(buttonFont);
            return std::min(std::max({minimum,m.horizontalAdvance(source)+18.,m.horizontalAdvance(text)+18.}),
                            std::max(minimum,width-24.));
        };
        const auto appKeyboardTitle=uiText(u"App keyboard");
        const auto androidKeyboardTitle=uiText(u"Android keyboard");
        const auto confirmTitle=uiMessage(confirmation);
        const auto cancelTitle=uiText(u"Cancel");
        const double appKeyboardWidth=std::min(std::max(1.,width-20.),buttonWidth(u"App keyboard",appKeyboardTitle,89.));
        const double androidKeyboardWidth=std::min(std::max(1.,width-20.),buttonWidth(u"Android keyboard",androidKeyboardTitle,128.));
        double cancelWidth=buttonWidth(u"Cancel",cancelTitle,62.),confirmWidth=buttonWidth(confirmation,confirmTitle,63.);
        const auto available=std::max(1.,width-32.);
        const auto factor=std::min(1.,available/(cancelWidth+confirmWidth+4.));
        cancelWidth*=factor;confirmWidth*=factor;
        const double controlsWidth=androidKeyboard?cancelWidth+confirmWidth+4.:androidKeyboardWidth;
        const double titleWidth=std::max(1.,width-controlsWidth-24.);
        if(!tinyIme)label(painter, RectF(panel.left() + 10., panel.top() + 1., titleWidth, headerHeight-1.), uiMessage(title), 15, windowTheme::title);
        if (!androidKeyboard) {
            textButton(painter, buttons, RectF(panel.right()-8.-androidKeyboardWidth,panel.top()+1.,androidKeyboardWidth,25.), androidKeyboardTitle,
                       Action::TextAndroidKeyboard);
        }
        // Keep the fallback keyboard comfortably tappable when a very long value
        // reaches the screen height; use field scrolling rather than crushing keys.
        const double fieldTop=tinyIme?0.:compactIme?headerHeight+3.:30.;
        const double reservedHeight=tinyIme?0.:compactIme?fieldTop+2.:androidKeyboard?61.:std::clamp(height*.65,153.,230.);
        const double fieldHeight=std::min(preferredFieldHeight(width-20.),std::max(tinyIme?1.:compactIme?2.:26.,height-reservedHeight));
        const auto field=uiFitOrOriginal(painter,RectF(panel.left()+10.,panel.top()+fieldTop,width-20.,fieldHeight),
                                        std::min(48.,width-20.),std::min(24.,fieldHeight));
        if(m_field!=field)m_revealCaret=true;
        m_field = field;
        drawFormFieldSurface(painter,field);
        painter.save();
        painter.setClipRect(field);
        const double verticalPadding=std::min(4.,std::max(0.,field.height()/2.-1.));
        m_textBounds = field.adjusted(6., verticalPadding, -6., -verticalPadding);
        refreshLines();
        if (maxScroll() > 0.) {
            m_textBounds = m_textBounds.adjusted(0., 0., -scrollRailInset + 6., 0.);
            refreshLines();
        }
        m_textCenterOffset = std::max(0., (m_textBounds.height() - m_lines.size() * m_lineHeight) / 2.);
        const auto cursorRow = cursorLine();
        if (m_revealCaret) {
            const double cursorY = cursorRow * m_lineHeight;
            if (cursorY < m_scroll) m_scroll = cursorY;
            else if (cursorY + m_lineHeight > m_scroll + m_textBounds.height()) m_scroll = cursorY + m_lineHeight - m_textBounds.height();
            m_revealCaret = false;
        }
        m_scroll = std::clamp(m_scroll, 0., maxScroll());
        const auto font = multilineTextFont(15);
        const FontMetrics metrics(font);
        painter.setFont(font);
        painter.setPen(Pen(windowTheme::title));
        for (size_t i = 0; i < m_lines.size(); ++i) {
            const auto& line = m_lines[i];
            const RectF row(m_textBounds.left(), m_textBounds.top() + m_textCenterOffset + i * m_lineHeight - m_scroll,
                            m_textBounds.width(), m_lineHeight);
            if (!row.intersects(m_textBounds)) continue;
            const size_t from = std::max(line.start, selectionStart()), to = std::min(line.end, selectionEnd());
            if (from < to) {
                const double a = metrics.horizontalAdvance(m_value.mid(line.start, from - line.start));
                const double b = metrics.horizontalAdvance(m_value.mid(line.start, to - line.start));
                painter.fillRect(RectF(row.left() + a, row.top(), b - a, row.height()), windowTheme::selected);
            }
            if (line.end > line.start) painter.drawText(row, AlignVCenter | AlignLeft, m_value.mid(line.start, line.end - line.start));
            if (i == cursorRow) {
                const double x = metrics.horizontalAdvance(m_value.mid(line.start, m_cursor - line.start));
                painter.fillRect(RectF(std::min(row.right() - 1., row.left() + x), row.top() + 2., 1.2, row.height() - 4.), windowTheme::link);
            }
        }
        if (maxScroll() > 0.) drawListScrollBar(painter, field.adjusted(0., 4., 0., -4.), m_lines.size() * m_lineHeight, m_scroll);
        painter.restore();
        if(!compactIme)label(painter, RectF(field.left(), field.bottom(), std::max(0.,field.width() - (androidKeyboard ? appKeyboardWidth+4. : 0.)), 16.), uiMessage(error), 11,
              windowTheme::error);
        if (androidKeyboard) {
            buttons.push_back({ field, Action::TextAndroidKeyboard });
            if(!tinyIme){
                textButton(painter, buttons, RectF(panel.right()-12.-confirmWidth-cancelWidth,panel.top()+1.,cancelWidth,headerHeight), cancelTitle, Action::TextCancel);
                textButton(painter, buttons, RectF(panel.right()-8.-confirmWidth,panel.top()+1.,confirmWidth,headerHeight), confirmTitle, Action::TextConfirm,
                           0, true);
            }
            if(!compactIme)textButton(painter, buttons, RectF(panel.right()-8.-appKeyboardWidth,field.bottom(),appKeyboardWidth,25.), appKeyboardTitle, Action::TextAppKeyboard);
            return;
        }

        constexpr std::array<std::u16string_view, 4> latin { u"1234567890-_", u"qwertyuiop", u"asdfghjkl", u"zxcvbnm" };
        constexpr std::array<std::u16string_view, 4> cyrillic { u"1234567890-_", u"йцукенгшщзх", u"фывапролджэ", u"ячсмитьбюёъ" };
        auto rows = m_cyrillic ? cyrillic : latin;
        if (!numericRow.empty()) {
            rows[0] = numericRow;
        }
        const double keyboardTop = field.bottom() + 17.;
        const double keyHeight = std::max(1., (panel.bottom() - keyboardTop - 4.) / 5.);
        const double keyWidth = (width - 16.) / rows.front().size();
        const auto y = [&](size_t row) { return keyboardTop + row * keyHeight; };
        for (size_t row = 0; row < rows.size(); ++row) {
            const double left = panel.center().x() - rows[row].size() * keyWidth / 2.;
            std::vector<RectF> preferred;
            for(size_t i=0;i<rows[row].size();++i)preferred.emplace_back(left+i*keyWidth,y(row),keyWidth-2.,keyHeight-2.);
            const auto fitted=uiFitDenseRow(painter,preferred,RectF(panel.left()+8.,y(row),width-16.,keyHeight-2.),16.);
            for (size_t i = 0; i < rows[row].size(); ++i) {
                char16_t value = rows[row][i];
                if (m_uppercase) {
                    if ((value >= u'a' && value <= u'z') || (value >= u'а' && value <= u'я')) {
                        value -= 32;
                    } else if (value == u'ё') {
                        value = u'Ё';
                    }
                }
                const auto key=fitted[i];
                if(!key.isValid())continue;
                windowTheme::fill(painter, key, windowTheme::fieldColor);
                textButton(painter, buttons, key, String::fromUcs4(value), Action::TextCharacter, value);
            }
        }
        const double unit = (width - 16.) / 8.;
        auto control = [&](double start, double span, const String& name, Action action, int argument = 0, bool active = false) {
            const auto key=uiFitControl(painter,RectF(panel.left() + 8. + start * unit, y(4), span * unit - 2., keyHeight - 2.),
                                        std::min(20.,span*unit-2.),std::min(16.,keyHeight-2.));
            if(!key.isValid())return;
            windowTheme::fill(painter, key, windowTheme::fieldColor);
            textButton(painter, buttons, key, uiMessage(name), action, argument, active);
        };
        control(0., 1., u"Cancel", Action::TextCancel);
        control(1., 1., m_cyrillic ? u"RU" : u"EN", Action::TextLanguage);
        control(2., 1., u"⇧", Action::TextShift, 0, m_uppercase);
        if (m_multiline) {
            control(3., 1.5, u"Space", Action::TextCharacter, ' ');
            control(4.5, 1., u"↵", Action::TextCharacter, '\n');
            control(5.5, 1., u"⌫", Action::TextErase);
            control(6.5, 1.5, confirmation, Action::TextConfirm, 0, true);
        } else {
            control(3., 2., u"Space", Action::TextCharacter, ' ');
            control(5., 1., u"⌫", Action::TextErase);
            control(6., 2., confirmation, Action::TextConfirm, 0, true);
        }
    }

private:
    size_t safeOffset(size_t offset) const
    {
        offset = std::min(offset, m_value.size());
        if (offset && offset < m_value.size() && m_value[offset] >= 0xdc00 && m_value[offset] <= 0xdfff) --offset;
        if (offset && offset < m_value.size() && m_value[offset] == u'\n' && m_value[offset - 1] == u'\r') ++offset;
        return offset;
    }

    void setCursor(size_t offset, bool extend)
    {
        m_cursor = safeOffset(offset);
        if (!extend) m_anchor = m_cursor;
        m_revealCaret = true;
    }

    void refreshLines()
    {
        const draw::FontMetrics metrics(multilineTextFont(15));
        m_lineHeight = multilineLineHeight(metrics, 15);
        m_lines = multilineTextLines(m_value, m_textBounds.isValid() ? m_textBounds.width() : 500., metrics);
    }

    size_t cursorLine() const
    {
        for (size_t i = 0; i < m_lines.size(); ++i) {
            if (m_cursor < m_lines[i].end || (m_cursor == m_lines[i].end
                && (i + 1 == m_lines.size() || m_lines[i + 1].start > m_cursor))) return i;
        }
        return m_lines.size() - 1;
    }

    size_t offsetAt(const MultilineTextLine& line, double x, const draw::FontMetrics& metrics) const
    {
        size_t index = line.start;
        double previous = 0.;
        for (; index < line.end;) {
            const auto next = nextTextOffset(m_value, index);
            const double width = metrics.horizontalAdvance(m_value.mid(line.start, next - line.start));
            if (x < (previous + width) / 2.) break;
            previous = width;
            index = next;
        }
        return index;
    }

    double maxScroll() const { return std::max(0., m_lines.size() * m_lineHeight - m_textBounds.height()); }
    String m_value;
    size_t m_limit = 48;
    size_t m_anchor = 0, m_cursor = 0;
    bool m_multiline = false;
    bool m_revealCaret = true;
    bool m_cyrillic = false;
    bool m_uppercase = false;
    RectF m_field, m_textBounds;
    std::vector<MultilineTextLine> m_lines;
    double m_scroll = 0., m_lineHeight = 19., m_textCenterOffset = 0.;
};
}
