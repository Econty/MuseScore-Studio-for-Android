// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace muse::android {

// Stable native score operations for desktop physical-key mappings. Touch
// palettes and existing window gestures keep their independent entry points.
enum class ScoreKeyboardEdit {
    EnterNote, ChordNote, InsertNote, Rest, TabDigit, TabString,
    Pitch, Interval, Duration, DottedDuration, ChordTie, FlipHorizontal,
    FullMeasureRest, InsertMeasure, Parentheses, MirrorNote, ResetShapes,
    ToggleMmrest, VoiceAssignment, Hairpin, ApplySystemLock, MoveStaff,
    SwapChord, RepeatSelection, ToggleInsertMode, ExtendToNextNote, GuitarBend, HammerOnPullOff, Slur
};

// Compact signed parameter carried by the existing Action+argument dispatcher.
constexpr int scoreKeyboardArgument(ScoreKeyboardEdit edit,int value=0)
{
    return int(edit)*128+value+64;
}
constexpr ScoreKeyboardEdit scoreKeyboardOperation(int arg) { return ScoreKeyboardEdit(arg/128); }
constexpr int scoreKeyboardValue(int arg) { return arg%128-64; }

enum class ScoreKeyboardNav {
    PreviousChord, NextChord, PreviousMeasure, NextMeasure,
    ExtendPreviousChord, ExtendNextChord, ExtendPreviousMeasure, ExtendNextMeasure,
    ExtendStaffAbove, ExtendStaffBelow, ExtendBeginSystem, ExtendEndSystem,
    ExtendBeginScore, ExtendEndScore, FirstElement, LastElement,
    PreviousElement, NextElement, PreviousSegmentElement, NextSegmentElement,
    ChordAbove, ChordBelow, ChordTop, ChordBottom, GetLocation
};

enum class DesktopElementKey { Left, Right, Up, Down, Tab, Backtab, Home, End, Delete, Backspace, Return, Space };
struct DesktopElementModifiers {bool shift=false,ctrl=false,alt=false,meta=false;};
struct DesktopElementEditInfo {int grip=-1;int count=0;};

struct DesktopScoreKeyState {
    bool noteInput = false;
    bool tabInput = false;
    bool byDuration = false;
    bool rangeSelected = false;
    bool realtime = false;
    bool playing = false;
    bool selection = false;
    bool textEditing = false;
    bool textNavigable = false;
    bool lyricsText = false;
    bool harmonyText = false;
    bool figuredBassText = false;
};
}
