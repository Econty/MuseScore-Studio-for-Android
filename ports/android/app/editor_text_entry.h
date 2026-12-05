// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <string_view>

#include "window_theme.h"
#include "editor_controls.h"

namespace muse::android {
class EditorTextEntry
{
public:
    void open(const String& initial, size_t limit = 48)
    {
        m_value = initial;
        m_limit = std::max(limit, initial.size());
        m_uppercase = false;
    }

    const String& value() const { return m_value; }
    size_t limit() const { return m_limit; }
    void replace(const String& value) { m_value = value; }

    void append(char32_t character)
    {
        if (character >= U' ' && character <= 0x10ffff && !(character >= 0xd800 && character <= 0xdfff)
            && !(character >= 0x7f && character <= 0x9f) && m_value.size() + (character > 0xffff ? 2 : 1) <= m_limit) {
            m_value += String::fromUcs4(character);
        }
    }

    void backspace()
    {
        if (!m_value.empty()) {
            const auto last = m_value[m_value.size() - 1];
            m_value.chop(last >= 0xdc00 && last <= 0xdfff && m_value.size() >= 2 ? 2 : 1);
        }
    }

    void clear() { m_value.clear(); }
    void toggleCase() { m_uppercase = !m_uppercase; }
    void toggleLanguage() { m_cyrillic = !m_cyrillic; }

    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const String& title, const String& confirmation, const String& error, bool androidKeyboard) const
    {
        using namespace draw;
        painter.fillRect(screen, Color(17, 17, 50, 85));
        buttons.clear();
        buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(532., screen.width() - 16.);
        const double height = std::min(androidKeyboard ? 86. : 270., screen.height() - 12.);
        const double top = androidKeyboard ? screen.top() + 4. : screen.center().y() - height / 2.;
        const RectF panel(screen.center().x() - width / 2., top, width, height);
        windowTheme::frame(painter, panel);
        const double titleWidth = width - 151.;
        label(painter, RectF(panel.left() + 10., panel.top() + 1., titleWidth, 26.), title, 15, Color("#111132"));
        if (!androidKeyboard) {
            textButton(painter, buttons, RectF(panel.right() - 137., panel.top() + 1., 128., 25.), u"Android keyboard",
                       Action::TextAndroidKeyboard);
        }
        const RectF field(panel.left() + 10., panel.top() + 30., width - 20., 30.);
        painter.fillRect(field, Color::WHITE);
        painter.save();
        painter.setClipRect(field);
        const auto bounds = field.adjusted(6., 0., -6., 0.);
        const bool longValue = m_value.size() * 8. > bounds.width();
        label(painter, bounds, androidKeyboard ? m_value : m_value + u"│", 15, Color("#111132"),
              AlignVCenter | (longValue ? AlignRight : AlignLeft));
        painter.restore();
        label(painter, RectF(field.left(), field.bottom(), field.width() - (androidKeyboard ? 100. : 0.), 16.), error, 11,
              Color("#B53232"));
        if (androidKeyboard) {
            buttons.push_back({ field, Action::TextAndroidKeyboard });
            textButton(painter, buttons, RectF(panel.right() - 137., panel.top() + 1., 62., 27.), u"Cancel", Action::TextCancel);
            textButton(painter, buttons, RectF(panel.right() - 71., panel.top() + 1., 63., 27.), confirmation, Action::TextConfirm,
                       0, true);
            textButton(painter, buttons, RectF(panel.right() - 97., field.bottom(), 89., 25.), u"App keyboard", Action::TextAppKeyboard);
            return;
        }

        constexpr std::array<std::u16string_view, 4> latin { u"1234567890-_", u"qwertyuiop", u"asdfghjkl", u"zxcvbnm" };
        constexpr std::array<std::u16string_view, 4> cyrillic { u"1234567890-_", u"йцукенгшщзх", u"фывапролджэ", u"ячсмитьбюёъ" };
        const auto& rows = m_cyrillic ? cyrillic : latin;
        const double keyHeight = std::max(1., (height - 81.) / 5.);
        const double keyWidth = (width - 16.) / rows.front().size();
        const auto y = [&](size_t row) { return panel.top() + 77. + row * keyHeight; };
        for (size_t row = 0; row < rows.size(); ++row) {
            const double left = panel.center().x() - rows[row].size() * keyWidth / 2.;
            for (size_t i = 0; i < rows[row].size(); ++i) {
                char16_t value = rows[row][i];
                if (m_uppercase) {
                    if ((value >= u'a' && value <= u'z') || (value >= u'а' && value <= u'я')) {
                        value -= 32;
                    } else if (value == u'ё') {
                        value = u'Ё';
                    }
                }
                const RectF key(left + i * keyWidth, y(row), keyWidth - 2., keyHeight - 2.);
                painter.fillRect(key, Color::WHITE);
                textButton(painter, buttons, key, String::fromUcs4(value), Action::TextCharacter, value);
            }
        }
        const double unit = (width - 16.) / 8.;
        auto control = [&](double start, double span, const String& name, Action action, int argument = 0, bool active = false) {
            const RectF key(panel.left() + 8. + start * unit, y(4), span * unit - 2., keyHeight - 2.);
            painter.fillRect(key, Color::WHITE);
            textButton(painter, buttons, key, name, action, argument, active);
        };
        control(0., 1., u"Cancel", Action::TextCancel);
        control(1., 1., m_cyrillic ? u"RU" : u"EN", Action::TextLanguage);
        control(2., 1., u"⇧", Action::TextShift, 0, m_uppercase);
        control(3., 2., u"Space", Action::TextCharacter, ' ');
        control(5., 1., u"⌫", Action::TextErase);
        control(6., 2., confirmation, Action::TextConfirm, 0, true);
    }

private:
    String m_value;
    size_t m_limit = 48;
    bool m_cyrillic = false;
    bool m_uppercase = false;
};
}
