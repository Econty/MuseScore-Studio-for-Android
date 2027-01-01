// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <android/input.h>
#include <android/keycodes.h>
#include "editor_shortcuts.h"
#include "score_keyboard.h"
#include "panel_placement.h"
#include "score_inline_text.h"
#include "score_layout.h"
#include "score_playback.h"
#include <algorithm>
#include <optional>
#include "engraving/dom/score.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/accidental.h"

namespace muse::android {
using mu::engraving::Pad;
using mu::engraving::NoteEntryMethod;
using mu::engraving::AccidentalType;
using mu::engraving::NoteType;
using mu::engraving::SymId;

// Original action IDs and key contexts from 4.7.8 shortcuts.xml,
// notationuiactions.cpp and notationactioncontroller.cpp.
enum class DesktopKeyboardContext { Score, NotTab, Tab, NoteInput, Normal, Range, ListSelection, Realtime, Text, TextNavigable, LyricsText, HarmonyText, HarmonyOrFiguredBass };
struct DesktopScoreBinding {
    const char* code;
    KeyChord chord;
    Action action;
    int argument;
    DesktopKeyboardContext context;
    bool autoRepeat;
};
inline constexpr DesktopScoreBinding desktopScoreBindings[] {
    { "show-keys", { AKEYCODE_F2, AMETA_SHIFT_ON }, Action::SpecialCharactersToggle, 0, DesktopKeyboardContext::Text, true },
    { "text-b", { AKEYCODE_B, AMETA_CTRL_ON }, Action::InlineFormat, int(ScoreTextFormat::Bold), DesktopKeyboardContext::Text, true },
    { "text-i", { AKEYCODE_I, AMETA_CTRL_ON }, Action::InlineFormat, int(ScoreTextFormat::Italic), DesktopKeyboardContext::Text, true },
    { "text-u", { AKEYCODE_U, AMETA_CTRL_ON }, Action::InlineFormat, int(ScoreTextFormat::Underline), DesktopKeyboardContext::Text, true },
    { "next-word", { AKEYCODE_SPACE, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::NextWord), DesktopKeyboardContext::TextNavigable, true },
    { "next-text-element", { AKEYCODE_DPAD_RIGHT, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::Next), DesktopKeyboardContext::TextNavigable, true },
    { "prev-text-element", { AKEYCODE_DPAD_LEFT, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::Previous), DesktopKeyboardContext::TextNavigable, true },
    { "prev-text-element", { AKEYCODE_SPACE, AMETA_SHIFT_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Previous), DesktopKeyboardContext::TextNavigable, true },
    { "prev-text-element", { AKEYCODE_DEL, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::Previous), DesktopKeyboardContext::TextNavigable, true },
    { "next-syllable", { AKEYCODE_MINUS, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::Hyphen), DesktopKeyboardContext::LyricsText, true },
    { "next-syllable", { AKEYCODE_NUMPAD_SUBTRACT, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::Hyphen), DesktopKeyboardContext::LyricsText, true },
    { "add-melisma", { AKEYCODE_MINUS, AMETA_SHIFT_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Melisma), DesktopKeyboardContext::LyricsText, true },
    { "next-lyric-verse", { AKEYCODE_DPAD_DOWN, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::VerseDown), DesktopKeyboardContext::LyricsText, true },
    { "prev-lyric-verse", { AKEYCODE_DPAD_UP, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::VerseUp), DesktopKeyboardContext::LyricsText, true },
    { "add-lyric-verse", { AKEYCODE_ENTER, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::AddVerse), DesktopKeyboardContext::LyricsText, true },
    { "add-lyric-verse", { AKEYCODE_NUMPAD_ENTER, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::AddVerse), DesktopKeyboardContext::LyricsText, true },
    { "prev-beat-TEXT", { AKEYCODE_SEMICOLON, AMETA_SHIFT_ON }, Action::InlineAdvance, int(ScoreTextAdvance::BeatPrevious), DesktopKeyboardContext::HarmonyText, true },
    { "next-beat-TEXT", { AKEYCODE_SEMICOLON, 0 }, Action::InlineAdvance, int(ScoreTextAdvance::BeatNext), DesktopKeyboardContext::HarmonyText, true },
    { "advance-longa", { AKEYCODE_9, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationLonga), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-longa", { AKEYCODE_NUMPAD_9, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationLonga), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-breve", { AKEYCODE_8, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationBreve), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-breve", { AKEYCODE_NUMPAD_8, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationBreve), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-1", { AKEYCODE_7, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationWhole), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-1", { AKEYCODE_NUMPAD_7, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationWhole), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-2", { AKEYCODE_6, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationHalf), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-2", { AKEYCODE_NUMPAD_6, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationHalf), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-4", { AKEYCODE_5, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationQuarter), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-4", { AKEYCODE_NUMPAD_5, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationQuarter), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-8", { AKEYCODE_4, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationEighth), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-8", { AKEYCODE_NUMPAD_4, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::DurationEighth), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-16", { AKEYCODE_3, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration16), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-16", { AKEYCODE_NUMPAD_3, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration16), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-32", { AKEYCODE_2, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration32), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-32", { AKEYCODE_NUMPAD_2, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration32), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-64", { AKEYCODE_1, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration64), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "advance-64", { AKEYCODE_NUMPAD_1, AMETA_CTRL_ON }, Action::InlineAdvance, int(ScoreTextAdvance::Duration64), DesktopKeyboardContext::HarmonyOrFiguredBass, true },
    { "fret-10", { AKEYCODE_UNKNOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,10), DesktopKeyboardContext::Tab, true },
    { "fret-11", { AKEYCODE_UNKNOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,11), DesktopKeyboardContext::Tab, true },
    { "fret-12", { AKEYCODE_UNKNOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,12), DesktopKeyboardContext::Tab, true },
    { "fret-13", { AKEYCODE_UNKNOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,13), DesktopKeyboardContext::Tab, true },
    { "fret-14", { AKEYCODE_UNKNOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,14), DesktopKeyboardContext::Tab, true },
    { "fret-0", { AKEYCODE_0, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,0), DesktopKeyboardContext::Tab, true },
    { "fret-0", { AKEYCODE_A, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,0), DesktopKeyboardContext::Tab, true },
    { "fret-1", { AKEYCODE_1, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,1), DesktopKeyboardContext::Tab, true },
    { "fret-1", { AKEYCODE_B, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,1), DesktopKeyboardContext::Tab, true },
    { "fret-2", { AKEYCODE_2, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,2), DesktopKeyboardContext::Tab, true },
    { "fret-2", { AKEYCODE_C, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,2), DesktopKeyboardContext::Tab, true },
    { "fret-3", { AKEYCODE_3, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,3), DesktopKeyboardContext::Tab, true },
    { "fret-3", { AKEYCODE_D, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,3), DesktopKeyboardContext::Tab, true },
    { "fret-4", { AKEYCODE_4, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,4), DesktopKeyboardContext::Tab, true },
    { "fret-4", { AKEYCODE_E, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,4), DesktopKeyboardContext::Tab, true },
    { "fret-5", { AKEYCODE_5, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,5), DesktopKeyboardContext::Tab, true },
    { "fret-5", { AKEYCODE_F, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,5), DesktopKeyboardContext::Tab, true },
    { "fret-6", { AKEYCODE_6, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,6), DesktopKeyboardContext::Tab, true },
    { "fret-6", { AKEYCODE_G, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,6), DesktopKeyboardContext::Tab, true },
    { "fret-7", { AKEYCODE_7, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,7), DesktopKeyboardContext::Tab, true },
    { "fret-7", { AKEYCODE_H, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,7), DesktopKeyboardContext::Tab, true },
    { "fret-8", { AKEYCODE_8, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,8), DesktopKeyboardContext::Tab, true },
    { "fret-8", { AKEYCODE_J, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,8), DesktopKeyboardContext::Tab, true },
    { "fret-9", { AKEYCODE_9, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,9), DesktopKeyboardContext::Tab, true },
    { "fret-9", { AKEYCODE_K, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabDigit,9), DesktopKeyboardContext::Tab, true },
    { "pad-note-128-TAB", { AKEYCODE_0, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE128), DesktopKeyboardContext::Tab, true },
    { "pad-note-128-TAB", { AKEYCODE_NUMPAD_0, 0 }, Action::Pad, int(Pad::NOTE128), DesktopKeyboardContext::Tab, true },
    { "pad-note-64-TAB", { AKEYCODE_1, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE64), DesktopKeyboardContext::Tab, true },
    { "pad-note-64-TAB", { AKEYCODE_NUMPAD_1, 0 }, Action::Pad, int(Pad::NOTE64), DesktopKeyboardContext::Tab, true },
    { "pad-note-32-TAB", { AKEYCODE_2, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE32), DesktopKeyboardContext::Tab, true },
    { "pad-note-32-TAB", { AKEYCODE_NUMPAD_2, 0 }, Action::Pad, int(Pad::NOTE32), DesktopKeyboardContext::Tab, true },
    { "pad-note-16-TAB", { AKEYCODE_3, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE16), DesktopKeyboardContext::Tab, true },
    { "pad-note-16-TAB", { AKEYCODE_NUMPAD_3, 0 }, Action::Pad, int(Pad::NOTE16), DesktopKeyboardContext::Tab, true },
    { "pad-note-8-TAB", { AKEYCODE_4, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE8), DesktopKeyboardContext::Tab, true },
    { "pad-note-8-TAB", { AKEYCODE_NUMPAD_4, 0 }, Action::Pad, int(Pad::NOTE8), DesktopKeyboardContext::Tab, true },
    { "pad-note-4-TAB", { AKEYCODE_5, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE4), DesktopKeyboardContext::Tab, true },
    { "pad-note-4-TAB", { AKEYCODE_NUMPAD_5, 0 }, Action::Pad, int(Pad::NOTE4), DesktopKeyboardContext::Tab, true },
    { "pad-note-2-TAB", { AKEYCODE_6, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE2), DesktopKeyboardContext::Tab, true },
    { "pad-note-2-TAB", { AKEYCODE_NUMPAD_6, 0 }, Action::Pad, int(Pad::NOTE2), DesktopKeyboardContext::Tab, true },
    { "pad-note-1-TAB", { AKEYCODE_7, AMETA_SHIFT_ON }, Action::Pad, int(Pad::NOTE1), DesktopKeyboardContext::Tab, true },
    { "pad-note-1-TAB", { AKEYCODE_NUMPAD_7, 0 }, Action::Pad, int(Pad::NOTE1), DesktopKeyboardContext::Tab, true },
    { "rest-TAB", { AKEYCODE_SEMICOLON, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Rest,0), DesktopKeyboardContext::Tab, true },
    { "string-above", { AKEYCODE_DPAD_UP, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabString,-1), DesktopKeyboardContext::Tab, true },
    { "string-below", { AKEYCODE_DPAD_DOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::TabString,1), DesktopKeyboardContext::Tab, true },
    { "move-left", { AKEYCODE_DPAD_LEFT, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::SwapChord,-1), DesktopKeyboardContext::NoteInput, true },
    { "move-right", { AKEYCODE_DPAD_RIGHT, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::SwapChord,1), DesktopKeyboardContext::NoteInput, true },
    { "realtime-advance", { AKEYCODE_ENTER, 0 }, Action::RealtimeAdvance, 0, DesktopKeyboardContext::Realtime, true },
    { "realtime-advance", { AKEYCODE_NUMPAD_ENTER, 0 }, Action::RealtimeAdvance, 0, DesktopKeyboardContext::Realtime, true },
    { "move-measure-to-prev-system", { AKEYCODE_DPAD_UP, AMETA_ALT_ON }, Action::RunLayoutCommand, int(LayoutCommand::PreviousSystem), DesktopKeyboardContext::Range, true },
    { "move-measure-to-next-system", { AKEYCODE_DPAD_DOWN, AMETA_ALT_ON }, Action::RunLayoutCommand, int(LayoutCommand::NextSystem), DesktopKeyboardContext::Range, true },
    { "note-c", { AKEYCODE_C, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,0), DesktopKeyboardContext::NotTab, true },
    { "chord-c", { AKEYCODE_C, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,0), DesktopKeyboardContext::NotTab, true },
    { "insert-c", { AKEYCODE_C, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,0), DesktopKeyboardContext::NotTab, true },
    { "note-d", { AKEYCODE_D, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,1), DesktopKeyboardContext::NotTab, true },
    { "chord-d", { AKEYCODE_D, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,1), DesktopKeyboardContext::NotTab, true },
    { "insert-d", { AKEYCODE_D, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,1), DesktopKeyboardContext::NotTab, true },
    { "note-e", { AKEYCODE_E, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,2), DesktopKeyboardContext::NotTab, true },
    { "chord-e", { AKEYCODE_E, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,2), DesktopKeyboardContext::NotTab, true },
    { "insert-e", { AKEYCODE_E, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,2), DesktopKeyboardContext::NotTab, true },
    { "note-f", { AKEYCODE_F, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,3), DesktopKeyboardContext::NotTab, true },
    { "chord-f", { AKEYCODE_F, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,3), DesktopKeyboardContext::NotTab, true },
    { "insert-f", { AKEYCODE_F, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,3), DesktopKeyboardContext::NotTab, true },
    { "note-g", { AKEYCODE_G, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,4), DesktopKeyboardContext::NotTab, true },
    { "chord-g", { AKEYCODE_G, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,4), DesktopKeyboardContext::NotTab, true },
    { "insert-g", { AKEYCODE_G, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,4), DesktopKeyboardContext::NotTab, true },
    { "note-a", { AKEYCODE_A, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,5), DesktopKeyboardContext::NotTab, true },
    { "chord-a", { AKEYCODE_A, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,5), DesktopKeyboardContext::NotTab, true },
    { "insert-a", { AKEYCODE_A, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,5), DesktopKeyboardContext::NotTab, true },
    { "note-b", { AKEYCODE_B, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,6), DesktopKeyboardContext::NotTab, true },
    { "chord-b", { AKEYCODE_B, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,6), DesktopKeyboardContext::NotTab, true },
    { "insert-b", { AKEYCODE_B, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,6), DesktopKeyboardContext::NotTab, true },
    { "note-b", { AKEYCODE_H, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::EnterNote,6), DesktopKeyboardContext::NotTab, true },
    { "chord-b", { AKEYCODE_H, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordNote,6), DesktopKeyboardContext::NotTab, true },
    { "insert-b", { AKEYCODE_H, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertNote,6), DesktopKeyboardContext::NotTab, true },
    { "pad-note-64", { AKEYCODE_1, 0 }, Action::Pad, int(Pad::NOTE64), DesktopKeyboardContext::NotTab, true },
    { "pad-note-64", { AKEYCODE_NUMPAD_1, 0 }, Action::Pad, int(Pad::NOTE64), DesktopKeyboardContext::NotTab, true },
    { "pad-note-32", { AKEYCODE_2, 0 }, Action::Pad, int(Pad::NOTE32), DesktopKeyboardContext::NotTab, true },
    { "pad-note-32", { AKEYCODE_NUMPAD_2, 0 }, Action::Pad, int(Pad::NOTE32), DesktopKeyboardContext::NotTab, true },
    { "pad-note-16", { AKEYCODE_3, 0 }, Action::Pad, int(Pad::NOTE16), DesktopKeyboardContext::NotTab, true },
    { "pad-note-16", { AKEYCODE_NUMPAD_3, 0 }, Action::Pad, int(Pad::NOTE16), DesktopKeyboardContext::NotTab, true },
    { "pad-note-8", { AKEYCODE_4, 0 }, Action::Pad, int(Pad::NOTE8), DesktopKeyboardContext::NotTab, true },
    { "pad-note-8", { AKEYCODE_NUMPAD_4, 0 }, Action::Pad, int(Pad::NOTE8), DesktopKeyboardContext::NotTab, true },
    { "pad-note-4", { AKEYCODE_5, 0 }, Action::Pad, int(Pad::NOTE4), DesktopKeyboardContext::NotTab, true },
    { "pad-note-4", { AKEYCODE_NUMPAD_5, 0 }, Action::Pad, int(Pad::NOTE4), DesktopKeyboardContext::NotTab, true },
    { "pad-note-2", { AKEYCODE_6, 0 }, Action::Pad, int(Pad::NOTE2), DesktopKeyboardContext::NotTab, true },
    { "pad-note-2", { AKEYCODE_NUMPAD_6, 0 }, Action::Pad, int(Pad::NOTE2), DesktopKeyboardContext::NotTab, true },
    { "pad-note-1", { AKEYCODE_7, 0 }, Action::Pad, int(Pad::NOTE1), DesktopKeyboardContext::NotTab, true },
    { "pad-note-1", { AKEYCODE_NUMPAD_7, 0 }, Action::Pad, int(Pad::NOTE1), DesktopKeyboardContext::NotTab, true },
    { "note-breve", { AKEYCODE_8, 0 }, Action::Pad, int(Pad::NOTE0), DesktopKeyboardContext::NotTab, true },
    { "note-breve", { AKEYCODE_NUMPAD_8, 0 }, Action::Pad, int(Pad::NOTE0), DesktopKeyboardContext::NotTab, true },
    { "note-longa", { AKEYCODE_9, 0 }, Action::Pad, int(Pad::NOTE00), DesktopKeyboardContext::NotTab, true },
    { "note-longa", { AKEYCODE_NUMPAD_9, 0 }, Action::Pad, int(Pad::NOTE00), DesktopKeyboardContext::NotTab, true },
    { "rest", { AKEYCODE_0, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Rest,0), DesktopKeyboardContext::NotTab, true },
    { "rest", { AKEYCODE_NUMPAD_0, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Rest,0), DesktopKeyboardContext::NotTab, true },
    { "pad-dot", { AKEYCODE_PERIOD, 0 }, Action::Pad, int(Pad::DOT), DesktopKeyboardContext::Score, true },
    { "pad-dot", { AKEYCODE_NUMPAD_DOT, 0 }, Action::Pad, int(Pad::DOT), DesktopKeyboardContext::Score, true },
    { "pad-dot", { AKEYCODE_NUMPAD_COMMA, 0 }, Action::Pad, int(Pad::DOT), DesktopKeyboardContext::Score, true },
    { "sharp", { AKEYCODE_PLUS, 0 }, Action::Accidental, int(AccidentalType::SHARP), DesktopKeyboardContext::NotTab, true },
    { "sharp", { AKEYCODE_PLUS, AMETA_SHIFT_ON }, Action::Accidental, int(AccidentalType::SHARP), DesktopKeyboardContext::NotTab, true },
    { "sharp", { AKEYCODE_NUMPAD_ADD, 0 }, Action::Accidental, int(AccidentalType::SHARP), DesktopKeyboardContext::NotTab, true },
    { "sharp", { AKEYCODE_EQUALS, AMETA_SHIFT_ON }, Action::Accidental, int(AccidentalType::SHARP), DesktopKeyboardContext::NotTab, true },
    { "nat", { AKEYCODE_EQUALS, 0 }, Action::Accidental, int(AccidentalType::NATURAL), DesktopKeyboardContext::NotTab, true },
    { "flat", { AKEYCODE_MINUS, 0 }, Action::Accidental, int(AccidentalType::FLAT), DesktopKeyboardContext::NotTab, true },
    { "flat", { AKEYCODE_NUMPAD_SUBTRACT, 0 }, Action::Accidental, int(AccidentalType::FLAT), DesktopKeyboardContext::NotTab, true },
    { "zoomin", { AKEYCODE_PLUS, AMETA_CTRL_ON }, Action::Enlarge, 0, DesktopKeyboardContext::Score, true },
    { "zoomin", { AKEYCODE_PLUS, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::Enlarge, 0, DesktopKeyboardContext::Score, true },
    { "zoomin", { AKEYCODE_EQUALS, AMETA_CTRL_ON }, Action::Enlarge, 0, DesktopKeyboardContext::Score, true },
    { "zoomout", { AKEYCODE_MINUS, AMETA_CTRL_ON }, Action::Shrink, 0, DesktopKeyboardContext::Score, true },
    { "zoomin", { AKEYCODE_NUMPAD_ADD, AMETA_CTRL_ON }, Action::Enlarge, 0, DesktopKeyboardContext::Score, true },
    { "zoomout", { AKEYCODE_NUMPAD_SUBTRACT, AMETA_CTRL_ON }, Action::Shrink, 0, DesktopKeyboardContext::Score, true },
    { "zoomin", { AKEYCODE_EQUALS, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::Enlarge, 0, DesktopKeyboardContext::Score, true },
    { "zoomout", { AKEYCODE_MINUS, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::Shrink, 0, DesktopKeyboardContext::Score, true },
    { "zoom100", { AKEYCODE_0, AMETA_CTRL_ON }, Action::ZoomPreset, 100, DesktopKeyboardContext::Score, true },
    { "add-staccato", { AKEYCODE_S, AMETA_SHIFT_ON }, Action::Articulation, int(SymId::articStaccatoAbove), DesktopKeyboardContext::Score, true },
    { "add-tenuto", { AKEYCODE_N, AMETA_SHIFT_ON }, Action::Articulation, int(SymId::articTenutoAbove), DesktopKeyboardContext::Score, true },
    { "add-marcato", { AKEYCODE_O, AMETA_SHIFT_ON }, Action::Articulation, int(SymId::articMarcatoAbove), DesktopKeyboardContext::Score, true },
    { "add-sforzato", { AKEYCODE_V, AMETA_SHIFT_ON }, Action::Articulation, int(SymId::articAccentAbove), DesktopKeyboardContext::Score, true },
    { "stretch+", { AKEYCODE_RIGHT_BRACKET, AMETA_SHIFT_ON }, Action::MeasureStretch, 1, DesktopKeyboardContext::Score, true },
    { "stretch-", { AKEYCODE_LEFT_BRACKET, AMETA_SHIFT_ON }, Action::MeasureStretch, -1, DesktopKeyboardContext::Score, true },
    { "interval1", { AKEYCODE_1, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,1), DesktopKeyboardContext::Score, true },
    { "interval2", { AKEYCODE_2, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,2), DesktopKeyboardContext::Score, true },
    { "interval-2", { AKEYCODE_2, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-2), DesktopKeyboardContext::Score, true },
    { "interval3", { AKEYCODE_3, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,3), DesktopKeyboardContext::Score, true },
    { "interval-3", { AKEYCODE_3, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-3), DesktopKeyboardContext::Score, true },
    { "interval4", { AKEYCODE_4, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,4), DesktopKeyboardContext::Score, true },
    { "interval-4", { AKEYCODE_4, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-4), DesktopKeyboardContext::Score, true },
    { "interval5", { AKEYCODE_5, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,5), DesktopKeyboardContext::Score, true },
    { "interval-5", { AKEYCODE_5, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-5), DesktopKeyboardContext::Score, true },
    { "interval6", { AKEYCODE_6, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,6), DesktopKeyboardContext::Score, true },
    { "interval-6", { AKEYCODE_6, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-6), DesktopKeyboardContext::Score, true },
    { "interval7", { AKEYCODE_7, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,7), DesktopKeyboardContext::Score, true },
    { "interval-7", { AKEYCODE_7, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-7), DesktopKeyboardContext::Score, true },
    { "interval8", { AKEYCODE_8, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,8), DesktopKeyboardContext::Score, true },
    { "interval-8", { AKEYCODE_8, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-8), DesktopKeyboardContext::Score, true },
    { "interval9", { AKEYCODE_9, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,9), DesktopKeyboardContext::Score, true },
    { "interval-9", { AKEYCODE_9, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-9), DesktopKeyboardContext::Score, true },
    { "interval10", { AKEYCODE_0, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,10), DesktopKeyboardContext::Score, true },
    { "interval-10", { AKEYCODE_0, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Interval,-10), DesktopKeyboardContext::Score, true },
    { "pitch-up", { AKEYCODE_DPAD_UP, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,1), DesktopKeyboardContext::Score, true },
    { "pitch-up-octave", { AKEYCODE_DPAD_UP, AMETA_CTRL_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,2), DesktopKeyboardContext::Score, true },
    { "pitch-up-diatonic", { AKEYCODE_DPAD_UP, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,3), DesktopKeyboardContext::Score, true },
    { "up-chord", { AKEYCODE_DPAD_UP, AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ChordAbove), DesktopKeyboardContext::ListSelection, true },
    { "top-chord", { AKEYCODE_DPAD_UP, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ChordTop), DesktopKeyboardContext::Score, true },
    { "select-staff-above", { AKEYCODE_DPAD_UP, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendStaffAbove), DesktopKeyboardContext::Normal, true },
    { "move-up", { AKEYCODE_DPAD_UP, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::MoveStaff,-1), DesktopKeyboardContext::Score, true },
    { "pitch-down", { AKEYCODE_DPAD_DOWN, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,-1), DesktopKeyboardContext::Score, true },
    { "pitch-down-octave", { AKEYCODE_DPAD_DOWN, AMETA_CTRL_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,-2), DesktopKeyboardContext::Score, true },
    { "pitch-down-diatonic", { AKEYCODE_DPAD_DOWN, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Pitch,-3), DesktopKeyboardContext::Score, true },
    { "down-chord", { AKEYCODE_DPAD_DOWN, AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ChordBelow), DesktopKeyboardContext::ListSelection, true },
    { "bottom-chord", { AKEYCODE_DPAD_DOWN, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ChordBottom), DesktopKeyboardContext::Score, true },
    { "select-staff-below", { AKEYCODE_DPAD_DOWN, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendStaffBelow), DesktopKeyboardContext::Normal, true },
    { "move-down", { AKEYCODE_DPAD_DOWN, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::MoveStaff,1), DesktopKeyboardContext::Score, true },
    { "notation-move-left", { AKEYCODE_DPAD_LEFT, 0 }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::PreviousChord), DesktopKeyboardContext::Score, true },
    { "notation-move-left-quickly", { AKEYCODE_DPAD_LEFT, AMETA_CTRL_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::PreviousMeasure), DesktopKeyboardContext::Score, true },
    { "select-prev-chord", { AKEYCODE_DPAD_LEFT, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendPreviousChord), DesktopKeyboardContext::Normal, true },
    { "select-prev-measure", { AKEYCODE_DPAD_LEFT, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendPreviousMeasure), DesktopKeyboardContext::Normal, true },
    { "prev-element", { AKEYCODE_DPAD_LEFT, AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::PreviousElement), DesktopKeyboardContext::Score, true },
    { "prev-segment-element", { AKEYCODE_DPAD_LEFT, AMETA_CTRL_ON|AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::PreviousSegmentElement), DesktopKeyboardContext::Score, true },
    { "notation-move-right", { AKEYCODE_DPAD_RIGHT, 0 }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::NextChord), DesktopKeyboardContext::Score, true },
    { "notation-move-right-quickly", { AKEYCODE_DPAD_RIGHT, AMETA_CTRL_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::NextMeasure), DesktopKeyboardContext::Score, true },
    { "select-next-chord", { AKEYCODE_DPAD_RIGHT, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendNextChord), DesktopKeyboardContext::Normal, true },
    { "select-next-measure", { AKEYCODE_DPAD_RIGHT, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendNextMeasure), DesktopKeyboardContext::Normal, true },
    { "next-element", { AKEYCODE_DPAD_RIGHT, AMETA_ALT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::NextElement), DesktopKeyboardContext::Score, true },
    { "next-segment-element", { AKEYCODE_DPAD_RIGHT, AMETA_CTRL_ON|AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::NextSegmentElement), DesktopKeyboardContext::Score, true },
    { "first-element", { AKEYCODE_MOVE_HOME, AMETA_CTRL_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::FirstElement), DesktopKeyboardContext::Score, true },
    { "select-begin-line", { AKEYCODE_MOVE_HOME, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendBeginSystem), DesktopKeyboardContext::Normal, true },
    { "select-begin-score", { AKEYCODE_MOVE_HOME, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendBeginScore), DesktopKeyboardContext::Normal, true },
    { "last-element", { AKEYCODE_MOVE_END, AMETA_CTRL_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::LastElement), DesktopKeyboardContext::Score, true },
    { "select-end-line", { AKEYCODE_MOVE_END, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendEndSystem), DesktopKeyboardContext::Normal, true },
    { "select-end-score", { AKEYCODE_MOVE_END, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::ExtendEndScore), DesktopKeyboardContext::Normal, false },
    { "scr-prev", { AKEYCODE_PAGE_UP, 0 }, Action::DesktopPlayback, 10, DesktopKeyboardContext::Score, true },
    { "page-prev", { AKEYCODE_PAGE_UP, AMETA_CTRL_ON }, Action::DesktopPlayback, 12, DesktopKeyboardContext::Score, true },
    { "scr-next", { AKEYCODE_PAGE_DOWN, 0 }, Action::DesktopPlayback, 11, DesktopKeyboardContext::Score, true },
    { "page-next", { AKEYCODE_PAGE_DOWN, AMETA_CTRL_ON }, Action::DesktopPlayback, 13, DesktopKeyboardContext::Score, true },
    { "page-top", { AKEYCODE_MOVE_HOME, 0 }, Action::DesktopPlayback, 14, DesktopKeyboardContext::Score, false },
    { "page-end", { AKEYCODE_MOVE_END, 0 }, Action::DesktopPlayback, 15, DesktopKeyboardContext::Score, false },
    { "duplet", { AKEYCODE_2, AMETA_CTRL_ON }, Action::Tuplet, 2, DesktopKeyboardContext::Score, true },
    { "triplet", { AKEYCODE_3, AMETA_CTRL_ON }, Action::Tuplet, 3, DesktopKeyboardContext::Score, true },
    { "quadruplet", { AKEYCODE_4, AMETA_CTRL_ON }, Action::Tuplet, 4, DesktopKeyboardContext::Score, true },
    { "quintuplet", { AKEYCODE_5, AMETA_CTRL_ON }, Action::Tuplet, 5, DesktopKeyboardContext::Score, true },
    { "sextuplet", { AKEYCODE_6, AMETA_CTRL_ON }, Action::Tuplet, 6, DesktopKeyboardContext::Score, true },
    { "septuplet", { AKEYCODE_7, AMETA_CTRL_ON }, Action::Tuplet, 7, DesktopKeyboardContext::Score, true },
    { "octuplet", { AKEYCODE_8, AMETA_CTRL_ON }, Action::Tuplet, 8, DesktopKeyboardContext::Score, true },
    { "nonuplet", { AKEYCODE_9, AMETA_CTRL_ON }, Action::Tuplet, 9, DesktopKeyboardContext::Score, true },
    { "voice-1", { AKEYCODE_1, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::Voice, 0, DesktopKeyboardContext::Score, true },
    { "voice-2", { AKEYCODE_2, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::Voice, 1, DesktopKeyboardContext::Score, true },
    { "voice-3", { AKEYCODE_3, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::Voice, 2, DesktopKeyboardContext::Score, true },
    { "voice-4", { AKEYCODE_4, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::Voice, 3, DesktopKeyboardContext::Score, true },
    { "voice-assignment-all-in-instrument", { AKEYCODE_0, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::VoiceAssignment,0), DesktopKeyboardContext::Score, true },
    { "voice-assignment-all-in-staff", { AKEYCODE_MINUS, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::VoiceAssignment,1), DesktopKeyboardContext::Score, true },
    { "time-delete", { AKEYCODE_FORWARD_DEL, AMETA_CTRL_ON }, Action::MeasureEdit, int(MeasureEdit::DeleteTime), DesktopKeyboardContext::Score, true },
    { "full-measure-rest", { AKEYCODE_FORWARD_DEL, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::FullMeasureRest,0), DesktopKeyboardContext::Score, true },
    { "time-delete", { AKEYCODE_DEL, AMETA_CTRL_ON }, Action::MeasureEdit, int(MeasureEdit::DeleteTime), DesktopKeyboardContext::Score, true },
    { "full-measure-rest", { AKEYCODE_DEL, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::FullMeasureRest,0), DesktopKeyboardContext::Score, true },
    { "append-measure", { AKEYCODE_B, AMETA_CTRL_ON }, Action::AppendMeasure, 0, DesktopKeyboardContext::Score, true },
    { "append-measures", { AKEYCODE_B, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::MeasureEdit, int(MeasureEdit::Append), DesktopKeyboardContext::Score, true },
    { "insert-measure", { AKEYCODE_INSERT, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::InsertMeasure,0), DesktopKeyboardContext::Score, true },
    { "insert-measures", { AKEYCODE_INSERT, AMETA_CTRL_ON }, Action::MeasureEdit, int(MeasureEdit::InsertBefore), DesktopKeyboardContext::Score, true },
    { "acciaccatura", { AKEYCODE_SLASH, 0 }, Action::GraceNote, int(NoteType::ACCIACCATURA), DesktopKeyboardContext::Score, true },
    { "acciaccatura", { AKEYCODE_NUMPAD_DIVIDE, 0 }, Action::GraceNote, int(NoteType::ACCIACCATURA), DesktopKeyboardContext::Score, true },
    { "flip", { AKEYCODE_X, 0 }, Action::Flip, 0, DesktopKeyboardContext::Score, true },
    { "flip-horizontally", { AKEYCODE_X, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::FlipHorizontal,0), DesktopKeyboardContext::Score, true },
    { "tie", { AKEYCODE_T, 0 }, Action::Tie, 0, DesktopKeyboardContext::Score, true },
    { "chord-tie", { AKEYCODE_PLUS, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordTie,0), DesktopKeyboardContext::Score, true },
    { "chord-tie", { AKEYCODE_EQUALS, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordTie,0), DesktopKeyboardContext::Score, true },
    { "chord-tie", { AKEYCODE_NUMPAD_ADD, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ChordTie,0), DesktopKeyboardContext::Score, true },
    { "add-slur", { AKEYCODE_S, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Slur), DesktopKeyboardContext::Score, true },
    { "add-hairpin", { AKEYCODE_COMMA, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Hairpin,1), DesktopKeyboardContext::Score, true },
    { "add-hairpin-reverse", { AKEYCODE_PERIOD, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Hairpin,-1), DesktopKeyboardContext::Score, true },
    { "system-break", { AKEYCODE_ENTER, 0 }, Action::RunLayoutCommand, int(LayoutCommand::LineBreak), DesktopKeyboardContext::Score, true },
    { "page-break", { AKEYCODE_ENTER, AMETA_CTRL_ON }, Action::RunLayoutCommand, int(LayoutCommand::PageBreak), DesktopKeyboardContext::Score, true },
    { "apply-system-lock", { AKEYCODE_ENTER, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ApplySystemLock,0), DesktopKeyboardContext::Score, true },
    { "system-break", { AKEYCODE_NUMPAD_ENTER, 0 }, Action::RunLayoutCommand, int(LayoutCommand::LineBreak), DesktopKeyboardContext::Score, true },
    { "page-break", { AKEYCODE_NUMPAD_ENTER, AMETA_CTRL_ON }, Action::RunLayoutCommand, int(LayoutCommand::PageBreak), DesktopKeyboardContext::Score, true },
    { "apply-system-lock", { AKEYCODE_NUMPAD_ENTER, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ApplySystemLock,0), DesktopKeyboardContext::Score, true },
    { "toggle-system-lock", { AKEYCODE_L, AMETA_ALT_ON }, Action::RunLayoutCommand, int(LayoutCommand::LockSelectedSystems), DesktopKeyboardContext::Score, true },
    { "toggle-score-lock", { AKEYCODE_L, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::RunLayoutCommand, int(LayoutCommand::LockAllSystems), DesktopKeyboardContext::Score, true },
    { "make-into-system", { AKEYCODE_S, AMETA_ALT_ON }, Action::RunLayoutCommand, int(LayoutCommand::MakeSystem), DesktopKeyboardContext::Score, true },
    { "double-duration", { AKEYCODE_W, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Duration,-1), DesktopKeyboardContext::Score, true },
    { "half-duration", { AKEYCODE_Q, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Duration,1), DesktopKeyboardContext::Score, true },
    { "inc-duration-dotted", { AKEYCODE_W, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::DottedDuration,-1), DesktopKeyboardContext::Score, true },
    { "dec-duration-dotted", { AKEYCODE_Q, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::DottedDuration,1), DesktopKeyboardContext::Score, true },
    { "repeat-sel", { AKEYCODE_R, 0 }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::RepeatSelection,0), DesktopKeyboardContext::Score, true },
    { "reset", { AKEYCODE_R, AMETA_CTRL_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ResetShapes,0), DesktopKeyboardContext::Score, true },
    { "mirror-note", { AKEYCODE_X, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::MirrorNote,0), DesktopKeyboardContext::Score, true },
    { "add-parentheses", { AKEYCODE_9, AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::Parentheses,0), DesktopKeyboardContext::Score, true },
    { "toggle-mmrest", { AKEYCODE_M, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ToggleMmrest,0), DesktopKeyboardContext::Score, false },
    { "toggle-insert-mode", { AKEYCODE_I, AMETA_CTRL_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ToggleInsertMode,0), DesktopKeyboardContext::Score, true },
    { "toggle-visible", { AKEYCODE_V, 0 }, Action::Visibility, 0, DesktopKeyboardContext::Score, true },
    { "lyrics", { AKEYCODE_L, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Lyrics), DesktopKeyboardContext::Score, true },
    { "chord-text", { AKEYCODE_K, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Chord), DesktopKeyboardContext::Score, true },
    { "tempo", { AKEYCODE_T, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::ScoreText, int(ScoreTextKind::Tempo), DesktopKeyboardContext::Score, true },
    { "system-text", { AKEYCODE_T, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::ScoreText, int(ScoreTextKind::System), DesktopKeyboardContext::Score, true },
    { "staff-text", { AKEYCODE_T, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Staff), DesktopKeyboardContext::Score, true },
    { "expression-text", { AKEYCODE_E, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Expression), DesktopKeyboardContext::Score, true },
    { "rehearsalmark-text", { AKEYCODE_M, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Rehearsal), DesktopKeyboardContext::Score, true },
    { "figured-bass", { AKEYCODE_G, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::FiguredBass), DesktopKeyboardContext::Score, true },
    { "edit-element", { AKEYCODE_F2, 0 }, Action::DesktopEditElement, 0, DesktopKeyboardContext::Score, false },
    { "edit-element", { AKEYCODE_E, AMETA_ALT_ON|AMETA_SHIFT_ON }, Action::DesktopEditElement, 0, DesktopKeyboardContext::Score, false },
    { "instruments", { AKEYCODE_I, 0 }, Action::AddInstruments, 0, DesktopKeyboardContext::Score, true },
    { "note-input-by-note-name", { AKEYCODE_N, 0 }, Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME), DesktopKeyboardContext::Score, false },
    { "note-input-by-duration", { AKEYCODE_M, 0 }, Action::NoteInput, int(NoteEntryMethod::BY_DURATION), DesktopKeyboardContext::Score, false },
    { "note-input-repitch", { AKEYCODE_I, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::NoteInput, int(NoteEntryMethod::REPITCH), DesktopKeyboardContext::Score, true },
    { "toggle-instruments", { AKEYCODE_F7, 0 }, Action::Instruments, 0, DesktopKeyboardContext::Score, false },
    { "toggle-palettes", { AKEYCODE_F9, 0 }, Action::Palettes, 0, DesktopKeyboardContext::Score, false },
    { "palette-search", { AKEYCODE_F9, AMETA_CTRL_ON }, Action::PaletteSearch, 0, DesktopKeyboardContext::Score, false },
    { "masterpalette", { AKEYCODE_F9, AMETA_SHIFT_ON }, Action::PaletteMaster, 0, DesktopKeyboardContext::Score, false },
    { "inspector", { AKEYCODE_F8, 0 }, Action::Properties, 0, DesktopKeyboardContext::Score, false },
    { "toggle-mixer", { AKEYCODE_F10, 0 }, Action::Mixer, 0, DesktopKeyboardContext::Score, false },
    { "toggle-timeline", { AKEYCODE_F12, 0 }, Action::Timeline, 0, DesktopKeyboardContext::Score, false },
    { "toggle-braille-panel", { AKEYCODE_F11, AMETA_ALT_ON }, Action::BrailleToggle, 0, DesktopKeyboardContext::Score, false },
    { "toggle-piano-keyboard", { AKEYCODE_P, 0 }, Action::PanelToggle, int(Panel::Piano), DesktopKeyboardContext::Score, false },
    { "toggle-percussion-panel", { AKEYCODE_O, 0 }, Action::PanelToggle, int(Panel::Percussion), DesktopKeyboardContext::Score, false },
    { "enh-both", { AKEYCODE_J, 0 }, Action::ScoreUtility, int(ScoreUtility::Enharmonic), DesktopKeyboardContext::Score, true },
    { "enh-current", { AKEYCODE_J, AMETA_CTRL_ON }, Action::ScoreUtility, int(ScoreUtility::EnharmonicCurrent), DesktopKeyboardContext::Score, true },
    { "play", { AKEYCODE_SPACE, 0 }, Action::Play, 0, DesktopKeyboardContext::Score, false },
    { "play-from-selection", { AKEYCODE_SPACE, AMETA_SHIFT_ON }, Action::PlayFromSelection, 0, DesktopKeyboardContext::Score, false },
    { "pause-and-select", { AKEYCODE_SPACE, AMETA_CTRL_ON }, Action::DesktopPlayback, 0, DesktopKeyboardContext::Score, false },
    { "notation-swap", { AKEYCODE_X, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::SwapClipboard, 0, DesktopKeyboardContext::Score, true },
    { "print", { AKEYCODE_P, AMETA_CTRL_ON }, Action::PrintScore, 0, DesktopKeyboardContext::Score, false },
    { "file-new", { AKEYCODE_N, AMETA_CTRL_ON }, Action::NewScore, 0, DesktopKeyboardContext::Score, false },
    { "file-open", { AKEYCODE_O, AMETA_CTRL_ON }, Action::OpenScore, 0, DesktopKeyboardContext::Score, false },
    { "file-save", { AKEYCODE_S, AMETA_CTRL_ON }, Action::Save, 0, DesktopKeyboardContext::Score, false },
    { "file-save-as", { AKEYCODE_S, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::SaveAs, 0, DesktopKeyboardContext::Score, false },
    { "file-close", { AKEYCODE_W, AMETA_CTRL_ON }, Action::CloseScore, 0, DesktopKeyboardContext::Score, false },
    { "file-close", { AKEYCODE_F4, AMETA_CTRL_ON }, Action::CloseScore, 0, DesktopKeyboardContext::Score, false },
    { "help", { AKEYCODE_F1, 0 }, Action::HomeHelp, 0, DesktopKeyboardContext::Score, false },
    { "action://delete", { AKEYCODE_FORWARD_DEL, 0 }, Action::Delete, 0, DesktopKeyboardContext::Score, true },
    { "action://delete", { AKEYCODE_DEL, 0 }, Action::Delete, 0, DesktopKeyboardContext::Score, true },
    { "extend-to-next-note", { AKEYCODE_W, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::ExtendToNextNote), DesktopKeyboardContext::Score, true },
    { "standard-bend", { AKEYCODE_B, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::GuitarBend,0), DesktopKeyboardContext::Score, true },
    { "grace-note-bend", { AKEYCODE_B, AMETA_CTRL_ON|AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::GuitarBend,1), DesktopKeyboardContext::Score, true },
    { "hammer-on-pull-off", { AKEYCODE_H, AMETA_ALT_ON }, Action::DesktopScoreEdit, scoreKeyboardArgument(ScoreKeyboardEdit::HammerOnPullOff), DesktopKeyboardContext::Score, true },
    { "get-location", { AKEYCODE_L, AMETA_SHIFT_ON }, Action::DesktopScoreNavigation, int(ScoreKeyboardNav::GetLocation), DesktopKeyboardContext::Score, true },
    { "add-dynamic", { AKEYCODE_D, AMETA_CTRL_ON }, Action::ScoreText, int(ScoreTextKind::Dynamic), DesktopKeyboardContext::Score, true },
    { "notation-context-menu", { AKEYCODE_F10, AMETA_SHIFT_ON }, Action::EditPanel, int(EditPanel::Context), DesktopKeyboardContext::Score, true },
    { "notation-context-menu", { AKEYCODE_F10, AMETA_CTRL_ON|AMETA_SHIFT_ON }, Action::EditPanel, int(EditPanel::Context), DesktopKeyboardContext::Score, true },
    { "notation-context-menu", { AKEYCODE_MENU, 0 }, Action::EditPanel, int(EditPanel::Context), DesktopKeyboardContext::Score, true },
};

// Closest allowed context wins: specialized records precede general records.
inline constexpr bool desktopScoreBindingAllowed(const DesktopScoreBinding& binding,const DesktopScoreKeyState& state)
{
    if(state.textEditing!=(int(binding.context)>=int(DesktopKeyboardContext::Text)))return false;
    switch(binding.context){
    case DesktopKeyboardContext::Score:return true;
    case DesktopKeyboardContext::NotTab:return !state.tabInput;
    case DesktopKeyboardContext::Tab:return state.tabInput;
    case DesktopKeyboardContext::NoteInput:return state.noteInput;
    case DesktopKeyboardContext::Normal:return !state.noteInput;
    case DesktopKeyboardContext::Range:return state.rangeSelected;
    case DesktopKeyboardContext::ListSelection:return state.selection&&!state.rangeSelected;
    case DesktopKeyboardContext::Realtime:return state.realtime;
    case DesktopKeyboardContext::Text:return true;
    case DesktopKeyboardContext::TextNavigable:return state.textNavigable;
    case DesktopKeyboardContext::LyricsText:return state.lyricsText;
    case DesktopKeyboardContext::HarmonyText:return state.harmonyText;
    case DesktopKeyboardContext::HarmonyOrFiguredBass:return state.harmonyText||state.figuredBassText;
    }
    return false;
}
template<typename Enabled>
inline constexpr const DesktopScoreBinding* resolveDesktopScoreShortcut(int key,int meta,const DesktopScoreKeyState& state,Enabled enabled)
{
    if(key==AKEYCODE_UNKNOWN)return nullptr; // unbound records are customization only
    const KeyChord chord{key,normalizedEditorModifiers(meta)&editorModifierMask};
    for(const auto& binding:desktopScoreBindings)
        if(binding.chord==chord&&desktopScoreBindingAllowed(binding,state)&&enabled(binding.code))return &binding;
    return nullptr;
}
inline constexpr const DesktopScoreBinding* resolveDesktopScoreShortcut(int key,int meta,const DesktopScoreKeyState& state)
{
    return resolveDesktopScoreShortcut(key,meta,state,[](const char*){return true;});
}

// Existing performed-time beat map includes repeated measures and pickup
// measures, so never guess a fixed beat length or use visual page positions.
inline std::optional<double> desktopPlaybackSeekTarget(const std::vector<PlaybackBeat>& beats,double seconds,bool next,bool measure)
{
    if(beats.empty())return {};
    const auto after=std::upper_bound(beats.begin(),beats.end(),seconds,
        [](double time,const PlaybackBeat& beat){return time<beat.seconds;});
    size_t index=after==beats.begin()?0:size_t(after-beats.begin()-1);
    if(!measure){
        if(next)index=std::min(index+1,beats.size()-1);
        else if(index)index--;
        return beats[index].seconds;
    }
    const auto start=[&](size_t i){return !i||beats[i].index==0||beats[i].index<=beats[i-1].index;};
    if(next){for(size_t i=index+1;i<beats.size();i++)if(start(i))return beats[i].seconds;}
    else{
        while(index&&!start(index))index--;
        if(!index)return beats.front().seconds;
        do{index--;}while(index&&!start(index));
        return beats[index].seconds;
    }
    return beats[index].seconds;
}
}
