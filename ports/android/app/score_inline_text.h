// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>

#include "draw/types/geometry.h"
#include "global/types/string.h"

namespace muse::android {
enum class ScoreTextKind {
    Edit, Title, Subtitle, Composer, Lyricist, Frame, System, Staff, Expression, Tempo, Rehearsal,
    Fingering, GuitarLeft, GuitarRight, StringNumber, Sticking, Lyrics, Chord, Roman, Nashville, FiguredBass, Dynamic
};
enum class ScoreTextFormat { Bold, Italic, Underline, Strike, Super, Sub, Count };
inline constexpr bool acceptsScoreTextNewlines(ScoreTextKind kind)
{
    return kind != ScoreTextKind::Lyrics && kind != ScoreTextKind::Chord
           && kind != ScoreTextKind::Roman && kind != ScoreTextKind::Nashville && kind != ScoreTextKind::Dynamic;
}

enum class ScoreTextAdvance {
    Previous, Next, Hyphen, Melisma, VerseUp, VerseDown, NextWord, AddVerse,
    BeatPrevious, BeatNext, DurationLonga, DurationBreve, DurationWhole,
    DurationHalf, DurationQuarter, DurationEighth, Duration16, Duration32, Duration64
};
enum class ScoreTextCursorMove { Left, Right, Up, Down, LineStart, LineEnd, TextStart, TextEnd, WordLeft, WordRight };

struct InlineTextState {
    ScoreTextKind kind;
    String value;
    size_t selectionStart;
    size_t selectionEnd;
    int verse;
    std::array<bool, static_cast<size_t>(ScoreTextFormat::Count)> formats;
};

struct InlineTextPosition {
    size_t page;
    RectF caret;
    RectF bounds;
};
}
