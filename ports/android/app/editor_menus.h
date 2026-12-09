// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <optional>

#include "editor_controls.h"
#include "interface_preferences.h"
#include "layout_dialog.h"
#include "workspace_layout.h"
#include "score_session.h"

namespace muse::android {
enum class EditorMenu { None, File, Edit, View, Add, Format, Tools, Plugins, Help };

struct EditorMenuTab {
    EditorMenu menu;
    const char16_t* title;
    double width;
    char mnemonic;
};

inline constexpr auto editorMenuTabs = std::to_array<EditorMenuTab>({
    { EditorMenu::File, u"File", 42., 'F' },
    { EditorMenu::Edit, u"Edit", 45., 'E' },
    { EditorMenu::View, u"View", 50., 'V' },
    { EditorMenu::Add, u"Add", 46., 'A' },
    { EditorMenu::Format, u"Format", 59., 'O' },
    { EditorMenu::Tools, u"Tools", 50., 'T' },
    { EditorMenu::Plugins, u"Plugins", 61., 'P' },
    { EditorMenu::Help, u"Help", 45., 'H' }
});

enum class EditPanel { Context, Rehearsal, Shortcuts, NoteInput, Rhythm, Repeats, Midi, InstrumentSetup, InstrumentStaffTypes, PartSetup, ScoreText };

struct EditorMenuState {
    bool canCreateScore = false;
    bool scoreOpen = false;
    bool libraryScoreOpen = false;
    bool scoreVisible = false;
    bool partOpen = false;
    bool canUndo = false;
    bool canRedo = false;
    bool hasSelection = false;
    bool hasRangeSelection = false;
    bool hasClipboard = false;
    bool canSelectSection = false;
    bool hasSelectedNote = false;
    bool canAddInstruments = false;
    bool canInsertInstrumentChange = false;
    bool canStretchMeasure = false;
    bool canResetMeasureStretch = false;
    bool canChangeLayout = false;
    bool hasMeasure = false;
    bool hasStaff = false;
    bool hasHarpPedal = false;
    bool hasStringTuning = false;
    bool hasDrumset = false;
    bool hasCapo = false;
    bool canLockSystems = false;
    bool canDeleteMeasures = false;
    bool canDeleteTime = false;
    bool canSplitMeasure = false;
    bool canJoinMeasures = false;
    bool canAddTuplet = false;
    bool canAdvanceRealtime = false;
    bool parts = false;
    PanelPlacements panels;
    bool instruments = false;
    bool palettes = false;
    bool properties = false;
    bool mixer = false;
    bool navigator = false;
    bool timeline = false;
    bool playing = false;
    bool playbackActive = false;
    bool transport = false;
    bool followPlayback = true;
    bool playbackRepeats = true;
    bool playbackChordSymbols = true;
    bool playbackLoop = false;
    bool showInvisible = false;
    bool showUnprintable = false;
    bool noteToolbar = true;
    bool braille = false;
    size_t workspace = 0;
    bool floatSidebar = false;
    bool floatProperties = false;
    bool colorNotesEnabled = true;
    bool canEditText = false;
    bool canAddFret = false;
    bool canEditFret = false;
    bool canEditFretLegend = false;
    bool canRealizeHarmony = false;
    bool concertPitch = false;
};

struct EditorMenuChoice {
    const char16_t* title;
    Action action;
    bool enabled = true;
    String shortcut {};
    bool checked = false;
    int argument = 0;
};

inline std::vector<EditorMenuChoice> editorMenuChoices(EditorMenu menu, const EditorMenuState& state)
{
    const bool selection = state.scoreVisible && state.hasSelection;
    const bool range = state.scoreVisible && state.hasRangeSelection;
    const bool note = state.scoreVisible && state.hasSelectedNote;

    switch (menu) {
    case EditorMenu::None: return {};
    case EditorMenu::File:
        return {
            { u"New Score…", Action::NewScore, state.canCreateScore, u"Ctrl+N" },
            { u"Open…", Action::OpenScore, state.canCreateScore, u"Ctrl+O" },
            { u"Open from Downloads…", Action::OpenDownloads, state.canCreateScore },
            { u"Open Recent…", Action::HomeRecent, state.canCreateScore },
            { u"Score Library…", Action::HomeLibrary, state.canCreateScore },
            { u"Save to Library", Action::LibrarySave, state.scoreOpen },
            { u"Remove from Library…", Action::LibraryRemove, state.libraryScoreOpen },
            { u"Close Score", Action::CloseScore, state.scoreOpen, u"Ctrl+W" },
            { u"Save As…", Action::Save, state.scoreOpen, u"Ctrl+S" },
            { u"Save a Copy…", Action::SaveCopy, state.scoreOpen },
            { u"Save Selection…", Action::SaveSelection, range },
            { u"Project Properties…", Action::ProjectProperties, state.scoreOpen },
            { u"Export…", Action::Export, state.scoreOpen },
            { u"Export Part as MSCZ…", Action::PartExport, state.partOpen },
            { u"Parts…", Action::Parts, state.scoreVisible, u"", state.parts },
        };
    case EditorMenu::Edit:
        return {
            { u"Undo", Action::Undo, state.scoreVisible && state.canUndo, u"Ctrl+Z" },
            { u"Redo", Action::Redo, state.scoreVisible && state.canRedo, u"Ctrl+Shift+Z" },
            { u"Undo History…", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::History)].open, int(Panel::History) },
            { u"Cut", Action::Cut, selection, u"Ctrl+X" },
            { u"Copy", Action::Copy, selection, u"Ctrl+C" },
            { u"Paste", Action::Paste, selection && state.hasClipboard, u"Ctrl+V" },
            { u"Paste at Half Duration", Action::Paste, selection && state.hasClipboard, u"", false, -1 },
            { u"Paste at Double Duration", Action::Paste, selection && state.hasClipboard, u"", false, 1 },
            { u"Selection Actions…", Action::EditPanel, state.scoreVisible, u"", false, static_cast<int>(EditPanel::Context) },
            { u"Selection Filter…", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::SelectionFilter)].open, int(Panel::SelectionFilter) },
            { u"Edit Selected Text", Action::ScoreText, state.canEditText, u"F2", false, int(ScoreTextKind::Edit) },
            { u"Copy Lyrics", Action::CopyLyrics, state.scoreVisible },
            { u"Select All", Action::SelectAll, state.scoreVisible, u"Ctrl+A" },
            { u"Select Section", Action::SelectSection, state.scoreVisible && state.canSelectSection },
            { u"Clear Selection", Action::ClearSelection, selection },
            { u"Delete", Action::Delete, selection, u"Delete" },
            { u"Go to Measure…", Action::GoToMeasure, state.scoreVisible, u"Ctrl+F" },
            { u"Go to Rehearsal Mark…", Action::EditPanel, state.scoreVisible, u"", false, static_cast<int>(EditPanel::Rehearsal) },
            { u"Keyboard Shortcuts…", Action::EditPanel, true, u"", false, static_cast<int>(EditPanel::Shortcuts) },
            { u"Preferences…", Action::Preferences, true, u"Ctrl+," },
        };
    case EditorMenu::View:
        return {
            { u"Windows & Tabs…", Action::WindowOverview, state.scoreOpen },
            { u"Palettes", Action::Palettes, state.scoreVisible, u"", state.palettes },
            { u"Instruments", Action::Instruments, state.scoreVisible, u"F7", state.instruments },
            { u"Properties", Action::Properties, state.scoreVisible, u"", state.properties },
            { u"Navigator", Action::Pages, state.scoreVisible, u"", state.navigator },
            { u"Layout", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Layout)].open, int(Panel::Layout) },
            { u"Selection Filter", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::SelectionFilter)].open, int(Panel::SelectionFilter) },
            { u"History", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::History)].open, int(Panel::History) },
            { u"Piano Keyboard", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Piano)].open, int(Panel::Piano) },
            { u"Drumset Tools", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Drumset)].open, int(Panel::Drumset) },
            { u"Percussion", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Percussion)].open, int(Panel::Percussion) },
            { u"Timeline", Action::Timeline, state.scoreVisible, u"F12", state.timeline },
            { u"Mixer", Action::Mixer, state.scoreVisible, u"F10", state.mixer },
            { u"Playback Controls", Action::PlaybackControls, state.scoreVisible, u"", state.transport },
            { u"Concert Pitch", Action::ScoreUtility, state.canChangeLayout, u"", state.concertPitch, int(ScoreUtility::ToggleConcertPitch) },
            { u"Follow Playback", Action::PlaybackFollow, state.scoreVisible, u"", state.followPlayback },
            { u"Play Repeats", Action::PlaybackRepeats, state.scoreVisible, u"", state.playbackRepeats },
            { u"Play Chord Symbols", Action::PlaybackChordSymbols, state.scoreVisible, u"", state.playbackChordSymbols },
            { u"Playback Tempo…", Action::PlaybackTempo, state.scoreVisible },
            { u"Loop Selection (A–B)", Action::PlaybackLoop, range || (state.scoreVisible && state.playbackLoop), u"", state.playbackLoop },
            { u"Display Mode…", Action::ViewModeMenu, state.scoreVisible },
            { u"Zoom…", Action::ZoomOptions, state.scoreVisible },
            { u"Show Invisible", Action::ShowInvisible, state.scoreVisible, u"", state.showInvisible },
            { u"Show Unprintable", Action::ShowUnprintable, state.scoreVisible, u"", state.showUnprintable },
            { u"Note Input Toolbar", Action::ShowNoteToolbar, state.scoreVisible, u"", state.noteToolbar },
            { u"Braille", Action::BrailleToggle, state.scoreVisible, u"", state.braille },
            { u"Extensions Toolbar", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Extensions)].open, int(Panel::Extensions) },
            { u"Customize Note Input Toolbar…", Action::CustomizeToolbar, state.scoreVisible },
            { u"Swap Dock Sides", Action::SwapDocks, state.scoreVisible },
            { u"Workspace: Editing", Action::Workspace, state.scoreVisible, u"", state.workspace == static_cast<size_t>(WorkspaceProfile::Editing),
              static_cast<int>(WorkspaceProfile::Editing) },
            { u"Workspace: Review", Action::Workspace, state.scoreVisible, u"", state.workspace == static_cast<size_t>(WorkspaceProfile::Review),
              static_cast<int>(WorkspaceProfile::Review) },
            { u"Workspaces…", Action::WorkspaceList, state.scoreVisible },
            { u"Detach Palettes", Action::FloatSidebar, state.scoreVisible, u"", state.floatSidebar },
            { u"Detach Properties", Action::FloatProperties, state.scoreVisible && state.properties, u"", state.floatProperties },
            { u"Restore Default Layout", Action::ResetWorkspace, state.scoreVisible },
        };
    case EditorMenu::Add:
        return {
            { u"Add Instruments…", Action::AddInstruments, state.scoreVisible && state.canAddInstruments, u"I" },
            { u"Instrument Change at Selection…", Action::InstrumentReplace, state.canInsertInstrumentChange, u"", false, 1 },
            { u"Append One Measure", Action::AppendMeasure, state.scoreVisible, u"Ctrl+B" },
            { u"Insert Measures Before…", Action::MeasureEdit, state.hasMeasure, u"", false, int(MeasureEdit::InsertBefore) },
            { u"Insert Measures After…", Action::MeasureEdit, state.hasMeasure, u"", false, int(MeasureEdit::InsertAfter) },
            { u"Append Measures…", Action::MeasureEdit, state.canChangeLayout, u"", false, int(MeasureEdit::Append) },
            { u"Horizontal Frame", Action::RunLayoutCommand, state.canChangeLayout, u"", false, int(LayoutCommand::HorizontalFrame) },
            { u"Vertical Frame", Action::RunLayoutCommand, state.canChangeLayout, u"", false, int(LayoutCommand::VerticalFrame) },
            { u"Text and Harmony…", Action::EditPanel, state.canChangeLayout, u"", false, int(EditPanel::ScoreText) },
            { u"Fretboard Diagram", Action::FretAdd, state.canAddFret },
            { u"Text Frame", Action::RunLayoutCommand, state.canChangeLayout, u"", false, int(LayoutCommand::TextFrame) },
            { u"Fretboard Diagram Legend", Action::RunLayoutCommand, state.canChangeLayout, u"", false, int(LayoutCommand::FretFrame) },
            { u"Repeats and Rehearsal Marks…", Action::EditPanel, state.hasMeasure, u"", false, int(EditPanel::Repeats) },
            { u"Rhythm and Tuplets…", Action::EditPanel, state.canChangeLayout, u"", false, int(EditPanel::Rhythm) },
            { u"Triplet", Action::Tuplet, state.canAddTuplet, u"Ctrl+3", false, 3 },
            { u"Tie", Action::Tie, note, u"T" },
            { u"Slur", Action::Slur, note, u"S" },
        };
    case EditorMenu::Format:
        return {
            { u"Style…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::Style) },
            { u"Edit Fretboard Diagram…", Action::FretOpen, state.canEditFret },
            { u"Fretboard Diagram Legend…", Action::LayoutDialog, state.canEditFretLegend, u"", false, int(LayoutDialogKind::FretLegend) },
            { u"Text Styles…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::TextStyles) },
            { u"Page Settings…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::Page) },
            { u"System Layout…", Action::LayoutDialog, state.canLockSystems, u"", false, int(LayoutDialogKind::Systems) },
            { u"Measure Properties…", Action::LayoutDialog, state.hasMeasure, u"", false, int(LayoutDialogKind::Measure) },
            { u"Staff Properties…", Action::LayoutDialog, state.hasStaff, u"", false, int(LayoutDialogKind::Staff) },
            { u"Element Properties…", Action::LayoutDialog, selection, u"", false, int(LayoutDialogKind::Elements) },
            { u"Harp Pedals…", Action::LayoutDialog, state.hasHarpPedal, u"", false, int(LayoutDialogKind::Harp) },
            { u"String Tuning…", Action::LayoutDialog, state.hasStringTuning, u"", false, int(LayoutDialogKind::Strings) },
            { u"Drumset…", Action::LayoutDialog, state.hasDrumset, u"", false, int(LayoutDialogKind::Drums) },
            { u"Capo Settings…", Action::LayoutDialog, state.hasCapo, u"", false, int(LayoutDialogKind::Capo) },
            { u"Load Style…", Action::StyleImport, state.canChangeLayout },
            { u"Save Style…", Action::StyleExport, state.scoreOpen },
            { u"Toggle System Break", Action::RunLayoutCommand, selection, u"", false, int(LayoutCommand::LineBreak) },
            { u"Toggle Page Break", Action::RunLayoutCommand, selection, u"", false, int(LayoutCommand::PageBreak) },
            { u"Toggle Section Break", Action::RunLayoutCommand, selection, u"", false, int(LayoutCommand::SectionBreak) },
            { u"Increase Layout Stretch", Action::MeasureStretch, state.scoreVisible && state.canStretchMeasure, u"}", false, 1 },
            { u"Decrease Layout Stretch", Action::MeasureStretch, state.scoreVisible && state.canStretchMeasure, u"{", false, -1 },
            { u"Reset Layout Stretch", Action::MeasureStretch, state.scoreVisible && state.canResetMeasureStretch },
            { u"Reset Beams", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::ResetBeams) },
            { u"Reset Text Style Overrides", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::ResetTextOverrides) },
            { u"Reset Score Positions", Action::RunLayoutCommand, state.canChangeLayout, u"", false, int(LayoutCommand::ResetPositions) },
        };
    case EditorMenu::Tools:
        return {
            { u"Note Input Modes…", Action::EditPanel, state.canChangeLayout, u"", false, int(EditPanel::NoteInput) },
            { u"MIDI Input and Remote…", Action::EditPanel, state.scoreVisible, u"", false, int(EditPanel::Midi) },
            { u"Advance Real-time Input", Action::RealtimeAdvance, state.canAdvanceRealtime, u"Enter" },
            { u"Delete Selected Measures", Action::MeasureEdit, state.canDeleteMeasures, u"", false, int(MeasureEdit::Delete) },
            { u"Delete Selected Time", Action::MeasureEdit, state.canDeleteTime, u"", false, int(MeasureEdit::DeleteTime) },
            { u"Split Measure at Selection", Action::MeasureEdit, state.canSplitMeasure, u"", false, int(MeasureEdit::Split) },
            { u"Join Selected Measures", Action::MeasureEdit, state.canJoinMeasures, u"", false, int(MeasureEdit::Join) },
            { u"Transpose…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::Transpose) },
            { u"Raise Pitch by a Semitone", Action::PitchUp, note, u"↑" },
            { u"Lower Pitch by a Semitone", Action::PitchDown, note, u"↓" },
            { u"Flip Direction", Action::Flip, selection, u"X" },
            { u"Swap Voices 1 and 2", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 1 },
            { u"Swap Voices 1 and 3", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 2 },
            { u"Swap Voices 1 and 4", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 3 },
            { u"Swap Voices 2 and 3", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 6 },
            { u"Swap Voices 2 and 4", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 7 },
            { u"Swap Voices 3 and 4", Action::ExchangeVoices, state.canSelectSection && state.scoreVisible, u"", false, 11 },
            { u"Enharmonic Spelling", Action::ScoreUtility, note, u"", false, int(ScoreUtility::Enharmonic) },
            { u"Explode", Action::ScoreUtility, range, u"", false, int(ScoreUtility::Explode) },
            { u"Implode", Action::ScoreUtility, range, u"", false, int(ScoreUtility::Implode) },
            { u"Realize Chord Symbols…", Action::LayoutDialog, state.canRealizeHarmony, u"", false, int(LayoutDialogKind::Harmony) },
            { u"Fill with Slashes", Action::ScoreUtility, range, u"", false, int(ScoreUtility::FillSlashes) },
            { u"Toggle Rhythmic Slash Notation", Action::ScoreUtility, selection, u"", false, int(ScoreUtility::SlashRhythm) },
            { u"Regroup Rhythms", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::RegroupRhythms) },
            { u"Optimize Enharmonic Spelling", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::SpellPitches) },
            { u"Save with Repeats Unrolled…", Action::SaveUnrolled, state.canChangeLayout },
            { u"Resequence Rehearsal Marks", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::ResequenceRehearsalMarks) },
            { u"Remove Empty Trailing Measures", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::RemoveEmptyTail) },
            { state.playing ? u"Pause" : state.playbackActive ? u"Resume" : u"Start Playback", Action::Play, state.scoreVisible, u"Space" },
            { u"Play from Selection", Action::PlayFromSelection, selection, u"Shift+Space" },
            { u"Stop Playback", Action::PlaybackStop, state.playbackActive, u"Ctrl+Space" },
        };
    case EditorMenu::Plugins:
        return {
            { u"Manage Extensions…", Action::PluginManager },
            { u"Color Notes", Action::PluginColorNotes, state.scoreVisible && state.colorNotesEnabled },
        };
    case EditorMenu::Help:
        return {
            { u"Getting Started", Action::HomeHelp, true, u"F1" },
            { u"MuseScore Studio Handbook", Action::Handbook },
            { u"Diagnostics…", Action::Diagnostics },
            { u"Check for updates…", Action::CheckUpdate },
        };
    }
    return {};
}

inline constexpr double editorMenuRowHeight = 34.;
inline constexpr double editorMenuPadding = 4.;

inline double editorMenuMaxScroll(size_t count, double availableHeight)
{
    return std::max(0., count * editorMenuRowHeight + 2. * editorMenuPadding - availableHeight);
}

inline void drawEditorMenu(draw::Painter& painter, std::vector<EditorButton>& buttons,
                           const RectF& bounds, const std::vector<EditorMenuChoice>& choices,
                           double scroll, std::optional<size_t> focus)
{
    if (!bounds.isValid()) {
        return;
    }
    using namespace draw;
    painter.fillRect(bounds.adjusted(0., 0., 1., 2.), Color("#CED1D4"));
    painter.fillRect(bounds, Color("#F5F5F6"));
    painter.save();
    painter.setClipRect(bounds);
    for (size_t i = 0; i < choices.size(); ++i) {
        const double y = bounds.top() + editorMenuPadding + i * editorMenuRowHeight - scroll;
        const RectF row(bounds.left() + editorMenuPadding, y, bounds.width() - 2. * editorMenuPadding, editorMenuRowHeight);
        const RectF hit = row.intersected(bounds);
        if (!hit.isValid()) {
            continue;
        }
        const auto& choice = choices[i];
        if (focus == i) {
            painter.fillRect(row, Color("#BCD9F3"));
        }
        if (choice.checked) {
            label(painter, RectF(row.left(), y, 21., row.height()), u"✓", 13, Color("#111132"), AlignCenter);
        }
        const Color ink(choice.enabled ? "#111132" : "#868796");
        const bool hasShortcut = !choice.shortcut.empty();
        label(painter, row.adjusted(23., 0., hasShortcut ? -82. : -5., 0.), choice.title, 13, ink);
        if (hasShortcut) {
            label(painter, RectF(row.right() - 80., y, 75., row.height()), choice.shortcut, 12, ink, AlignRight | AlignVCenter);
        }
        if (choice.enabled) {
            buttons.push_back({ hit, choice.action, choice.argument, uiText(choice.title), choice.checked });
        }
    }
    const double listHeight = choices.size() * editorMenuRowHeight + 2. * editorMenuPadding;
    if (listHeight > bounds.height()) {
        const double thumbHeight = bounds.height() * bounds.height() / listHeight;
        const double y = bounds.top() + scroll * bounds.height() / listHeight;
        painter.fillRect(RectF(bounds.right() - 3., y, 2., thumbHeight), Color("#868796"));
    }
    painter.restore();
}
}
