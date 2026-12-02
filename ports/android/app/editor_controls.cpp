// SPDX-License-Identifier: GPL-3.0-only
#include "editor_controls.h"

#include <array>

#include "draw/types/fontstypes.h"
#include "engraving/dom/score.h"

#include "score_session.h"

namespace muse::android {
using namespace draw;
using namespace mu::engraving;
using Icon = ui::IconCode::Code;

void textButton(Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                const String& title, Action action, int argument, bool active, bool enabled, bool leftAligned, const RectF& clip)
{
    const RectF hitArea = clip.isValid() ? bounds.intersected(clip) : bounds;
    if (!hitArea.isValid()) {
        return;
    }
    if (active) {
        painter.fillRect(bounds.adjusted(1, 1, -1, -1), Color("#BCD9F3"));
    }
    label(painter, leftAligned ? bounds.adjusted(9, 0, -5, 0) : bounds, title, 13,
          enabled ? Color("#111132") : Color("#A1A4B0"), leftAligned ? AlignVCenter : AlignCenter);
    if (enabled) {
        buttons.push_back({ hitArea, action, argument });
    }
}

namespace {
constexpr double buttonWidth = 28.;
constexpr double separatorWidth = 11.;

struct ToolbarItem {
    Icon icon;
    Action action = Action::Pad;
    int argument = 0;
    DurationType duration = DurationType::V_INVALID;
};

constexpr ToolbarItem separator { Icon::NONE };
constexpr auto items = std::to_array<ToolbarItem>({
    { Icon::EDIT, Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME) },
    { Icon::DURATION_CURSOR, Action::NoteInput, int(NoteEntryMethod::BY_DURATION) },
    separator,
    { Icon::NOTE_64TH, Action::Pad, int(Pad::NOTE64), DurationType::V_64TH },
    { Icon::NOTE_32ND, Action::Pad, int(Pad::NOTE32), DurationType::V_32ND },
    { Icon::NOTE_16TH, Action::Pad, int(Pad::NOTE16), DurationType::V_16TH },
    { Icon::NOTE_8TH, Action::Pad, int(Pad::NOTE8), DurationType::V_EIGHTH },
    { Icon::NOTE_QUARTER, Action::Pad, int(Pad::NOTE4), DurationType::V_QUARTER },
    { Icon::NOTE_HALF, Action::Pad, int(Pad::NOTE2), DurationType::V_HALF },
    { Icon::NOTE_WHOLE, Action::Pad, int(Pad::NOTE1), DurationType::V_WHOLE },
    separator,
    { Icon::NOTE_DOTTED, Action::Pad, int(Pad::DOT) },
    { Icon::REST, Action::Pad, int(Pad::REST) },
    separator,
    { Icon::FLAT_DOUBLE, Action::Accidental, int(AccidentalType::FLAT2) },
    { Icon::FLAT, Action::Accidental, int(AccidentalType::FLAT) },
    { Icon::NATURAL, Action::Accidental, int(AccidentalType::NATURAL) },
    { Icon::SHARP, Action::Accidental, int(AccidentalType::SHARP) },
    { Icon::SHARP_DOUBLE, Action::Accidental, int(AccidentalType::SHARP2) },
    separator,
    { Icon::NOTE_TIE, Action::Tie },
    { Icon::NOTE_SLUR, Action::Slur },
    separator,
    { Icon::MARCATO, Action::Articulation, int(SymId::articMarcatoAbove) },
    { Icon::ACCENT, Action::Articulation, int(SymId::articAccentAbove) },
    { Icon::TENUTO, Action::Articulation, int(SymId::articTenutoAbove) },
    { Icon::STACCATO, Action::Articulation, int(SymId::articStaccatoAbove) },
    separator,
    { Icon::NOTE_TUPLET, Action::Triplet },
    { Icon::NOTE_FLIP, Action::Flip },
    separator,
    { Icon::VOICE_1, Action::Voice, 0 },
    { Icon::VOICE_2, Action::Voice, 1 },
    { Icon::VOICE_3, Action::Voice, 2 },
    { Icon::VOICE_4, Action::Voice, 3 },
});

bool checked(const ToolbarItem& item, const InputState& input)
{
    switch (item.action) {
    case Action::NoteInput: return input.noteEntryMode() && int(input.noteEntryMethod()) == item.argument;
    case Action::Accidental: return int(input.accidentalType()) == item.argument;
    case Action::Voice: return int(input.voice()) == item.argument;
    case Action::Slur: return input.noteEntryMode() && input.slur();
    case Action::Articulation: return input.articulationIds().contains(static_cast<SymId>(item.argument));
    case Action::Pad:
        if (item.argument == int(Pad::REST)) {
            return input.rest();
        }
        if (item.argument == int(Pad::DOT)) {
            return input.duration().dots() == 1;
        }
        return input.duration().type() == item.duration;
    default: return false;
    }
}
}

void label(Painter& painter, const RectF& bounds, const String& value, int fontSize, Color color, int alignment)
{
    if (!bounds.isValid() || value.empty()) {
        return;
    }
    Font font(u"FreeSans", Font::Type::Text);
    font.setPointSizeF(fontSize * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(color));
    painter.drawText(bounds, alignment, value);
}

void iconButton(Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                Icon icon, Action action, int argument, bool active, bool enabled, const RectF& clip)
{
    if (active) {
        painter.fillRect(bounds.adjusted(1, 1, -1, -1), Color("#BCD9F3"));
    }
    Font font(u"MusescoreIcon", Font::Type::Icon);
    font.setPointSizeF(18. * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(enabled ? Color("#111132") : Color("#A1A4B0")));
    painter.drawText(bounds, AlignCenter, String::fromUcs4(static_cast<char32_t>(icon)));
    const RectF hitArea = clip.isValid() ? bounds.intersected(clip) : bounds;
    if (enabled && hitArea.isValid()) {
        buttons.push_back({ hitArea, action, argument });
    }
}

double noteInputToolbarWidth()
{
    double width = 8.;
    for (const ToolbarItem& item : items) {
        width += item.icon == Icon::NONE ? separatorWidth : buttonWidth;
    }
    return width;
}

void drawNoteInputToolbar(Painter& painter, std::vector<EditorButton>& buttons, const ScoreSession& score,
                          const RectF& bounds, double scroll)
{
    painter.fillRect(bounds, Color("#F5F5F6"));
    painter.fillRect(RectF(bounds.left(), bounds.bottom() - 1., bounds.width(), 1.), Color("#CED1D4"));
    if (!bounds.isValid()) {
        return;
    }
    painter.save();
    painter.setClipRect(bounds);
    const InputState* input = score.inputState();
    const bool entry = input && input->noteEntryMode();
    const bool hasSelection = score.hasSelection();
    double x = bounds.left() + 4. - scroll;
    for (const ToolbarItem& item : items) {
        if (item.icon == Icon::NONE) {
            painter.fillRect(RectF(x + (separatorWidth - 1.) / 2., bounds.top() + 8., 1., bounds.height() - 16.), Color("#CED1D4"));
            x += separatorWidth;
            continue;
        }
        const RectF button(x, bounds.top() + 3., buttonWidth, bounds.height() - 7.);
        if (button.intersects(bounds)) {
            const bool needsSelection = item.action == Action::Tie || item.action == Action::Slur
                                        || item.action == Action::Flip || item.action == Action::Triplet;
            iconButton(painter, buttons, button, item.icon, item.action, item.argument,
                       input && checked(item, *input), input && (!needsSelection || hasSelection || entry), bounds);
        }
        x += buttonWidth;
    }
    painter.restore();
}
}
