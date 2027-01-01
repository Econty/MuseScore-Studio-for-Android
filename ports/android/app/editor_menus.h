// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "draw/fontmetrics.h"
#include "draw/types/fontstypes.h"
#include "editor_controls.h"
#include "window_theme.h"
#include "list_scrollbar.h"
#include "ui_cutout_controls.h"
#include "menu_accessory_layout.h"
#include "ui_text_fit.h"
#include "interface_preferences.h"
#include "layout_dialog.h"
#include "workspace_layout.h"
#include "mixer_sound_categories.h"
#include "score_session.h"

namespace muse::android {
enum class EditorMenu {
    None, File, Edit, View, Add, Format, Tools, Plugins, Help, ScoreContext, ViewToolbars, ViewWorkspaces, ViewShow, ToolsEditor, InsertMeasures,
    FileRecent, FileSwitch, FileRecovery, FileBackups, FileSaveOther, ToolsVoices, ToolsMeasures, ToolsEnharmonic, EditMore,
    ContextMeasures, ContextNotes, ContextStaff, OutputDevices, MixerOptions, MixerFxMenu, MixerMuse, MixerNative, MixerSound, MixerBank, MixerGroupFirst,
    MixerGroupLast = MixerGroupFirst + static_cast<int>(MixerSoundGroup::Count) - 2
};

// SoundFont categories use the mixer cascade (source → bank → group → subgroup).
constexpr EditorMenu mixerMenu(MixerSoundGroup group)
{
    return group == MixerSoundGroup::Root ? EditorMenu::MixerBank
        : EditorMenu(int(EditorMenu::MixerGroupFirst) + int(group) - 1);
}
constexpr bool mixerCategoryMenu(EditorMenu menu)
{
    return menu >= EditorMenu::MixerGroupFirst && menu <= EditorMenu::MixerGroupLast;
}
constexpr MixerSoundGroup mixerMenuGroup(EditorMenu menu)
{
    return mixerCategoryMenu(menu)
        ? MixerSoundGroup(int(menu) - int(EditorMenu::MixerGroupFirst) + 1) : MixerSoundGroup::Root;
}
constexpr bool mixerSoundMenu(EditorMenu menu)
{
    return menu == EditorMenu::MixerSound || menu == EditorMenu::MixerBank || mixerCategoryMenu(menu);
}
static_assert(mixerMenu(MixerSoundGroup::MarchingKits) == EditorMenu::MixerGroupLast);

struct EditorMenuTab {
    EditorMenu menu;
    const char16_t* title;
    double width;
    char mnemonic;
};

inline constexpr auto editorMenuTabs = std::to_array<EditorMenuTab>({
    { EditorMenu::File, u"File", 33., 'F' },
    { EditorMenu::Edit, u"Edit", 36., 'E' },
    { EditorMenu::View, u"View", 39., 'V' },
    { EditorMenu::Add, u"Add", 35., 'A' },
    { EditorMenu::Format, u"Format", 51., 'O' },
    { EditorMenu::Tools, u"Tools", 45., 'T' },
    { EditorMenu::Plugins, u"Plugins", 54., 'P' },
    { EditorMenu::Help, u"Help", 42., 'H' }
});

enum class EditPanel { Context, Rehearsal, Shortcuts, NoteInput, Rhythm, Repeats, Midi, InstrumentSetup, InstrumentStaffTypes, InstrumentStaffSettings, InstrumentResetConfirm, PartSetup, ScoreText, TabFrets, SpecialCharacters };

struct EditorMenuState {
    bool canCreateScore = false;
    bool scoreOpen = false;
    bool canPrint = false;
    bool libraryScoreOpen = false;
    bool hasRecentScores = false;
    bool hasOtherScores = false;
    bool hasRecovery = false;
    bool hasBackups = false;
    bool scoreVisible = false;
    bool partOpen = false;
    bool canUndo = false;
    bool canRedo = false;
    bool hasSelection = false;
    bool hasRangeSelection = false;
    bool hasClipboard = false;
    bool canSelectSection = false;
    bool canExchangeVoices = false;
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
    bool metronome = false;
    bool countIn = false;
    bool showInvisible = false;
    bool showUnprintable = false;
    bool showFrames = false;
    bool showMargins = false;
    bool showIrregular = false;
    bool showSoundFlags = false;
    bool statusBar = true;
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
    bool canSetFullscreen = false;
    bool fullscreen = false;
};

inline String originalDesktopActionTitle(std::u16string_view source)
{
    const auto text=uiOriginal(u"musescore",u"action",source).toStdU16String();
    std::u16string clean;
    for(size_t i=0;i<text.size();++i){
        if(text[i]==u'&'){
            if(i+1<text.size()&&text[i+1]==u'&'){clean+=u'&';++i;}
            continue;
        }
        clean+=text[i];
    }
    return String(clean.c_str());
}

struct EditorMenuChoice {
    const char16_t* title;
    Action action;
    bool enabled = true;
    String shortcut {};
    bool checked = false;
    int argument = 0;
    bool separator = false;
    String scoreTitle {};

    String displayTitle() const { return scoreTitle.empty() ? uiText(title) : scoreTitle; }
};

inline std::vector<EditorMenuChoice> editorMenuChoices(EditorMenu menu, const EditorMenuState& state)
{
    const bool selection = state.scoreVisible && state.hasSelection;
    const bool range = state.scoreVisible && state.hasRangeSelection;
    const bool note = state.scoreVisible && state.hasSelectedNote;

    switch (menu) {
    case EditorMenu::ContextStaff:
        return {
            { u"Staff Properties…", Action::LayoutDialog, state.hasStaff, {}, false, int(LayoutDialogKind::Staff) },
            { u"Measure Properties…", Action::LayoutDialog, state.hasMeasure, {}, false, int(LayoutDialogKind::Measure) },
            { u"Drumset…", Action::LayoutDialog, state.hasDrumset, {}, false, int(LayoutDialogKind::Drums) },
            { u"Selection filter", Action::PanelToggle, true, {}, false, int(Panel::SelectionFilter) },
        };
    case EditorMenu::ContextNotes:
        return {
            { u"Add tie", Action::Tie, note },
            { u"Change enharmonic spelling", Action::ScoreUtility, note, {}, false, int(ScoreUtility::Enharmonic) },
            { u"Reset Beams", Action::ScoreUtility, selection, {}, false, int(ScoreUtility::ResetBeams) },
            { u"Play from selection", Action::PlayFromSelection, selection },
        };
    case EditorMenu::ContextMeasures:
        return {
            { u"Split measure before selected note/rest", Action::MeasureEdit, state.canSplitMeasure, {}, false, int(MeasureEdit::Split) },
            { u"Join selected measures", Action::MeasureEdit, state.canJoinMeasures, {}, false, int(MeasureEdit::Join) },
            { u"Remove selected range", Action::MeasureEdit, state.canDeleteTime, {}, false, int(MeasureEdit::DeleteTime) },
            { u"Save selection…", Action::SaveSelection, range },
            { u"Loop Selection (A–B)", Action::PlaybackLoop, range },
        };
    case EditorMenu::OutputDevices:
    case EditorMenu::None:
    case EditorMenu::MixerOptions: case EditorMenu::MixerFxMenu: case EditorMenu::MixerMuse: case EditorMenu::MixerNative:
    case EditorMenu::MixerSound: case EditorMenu::MixerBank:
    case EditorMenu::MixerGroupFirst: case EditorMenu::MixerGroupLast:
    case EditorMenu::FileRecent: case EditorMenu::FileSwitch: case EditorMenu::FileRecovery: case EditorMenu::FileBackups: return {};
    case EditorMenu::FileSaveOther:
        return {
            { u"Save a copy…", Action::SaveCopy, state.scoreOpen },
            { u"Save selection…", Action::SaveSelection, range },
        };
    case EditorMenu::ToolsVoices:
        return {
            { u"Exchange voice 1-2", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 1 },
            { u"Exchange voice 1-3", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 2 },
            { u"Exchange voice 1-4", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 3 },
            { u"Exchange voice 2-3", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 6 },
            { u"Exchange voice 2-4", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 7 },
            { u"Exchange voice 3-4", Action::ExchangeVoices, state.canExchangeVoices, u"", false, 11 },
        };
    case EditorMenu::ToolsMeasures:
        return {
            { u"Split measure before selected note/rest", Action::MeasureEdit, state.canSplitMeasure, u"", false, int(MeasureEdit::Split) },
            { u"Join selected measures", Action::MeasureEdit, state.canJoinMeasures, u"", false, int(MeasureEdit::Join) },
        };
    case EditorMenu::ToolsEnharmonic:
        return {
            { u"Change enharmonic spelling (concert and transposed pitch)", Action::ScoreUtility,
              note && state.canChangeLayout, u"J", false, int(ScoreUtility::Enharmonic) },
            { u"Change enharmonic spelling (current pitch mode only)", Action::ScoreUtility,
              note && state.canChangeLayout, u"Ctrl+J", false, int(ScoreUtility::EnharmonicCurrent) },
            { u"Optimize enharmonic spelling", Action::ScoreUtility,
              state.canChangeLayout, u"", false, int(ScoreUtility::SpellPitches) },
        };
    case EditorMenu::ScoreContext: {
        std::vector<EditorMenuChoice> choices {
            { u"Cut", Action::Cut, selection, u"Ctrl+X" },
            { u"Copy", Action::Copy, selection, u"Ctrl+C" },
            { u"Paste", Action::Paste, selection && state.hasClipboard, u"Ctrl+V" },
            { u"Swap with clipboard", Action::SwapClipboard, selection },
        };
        if (range) {
            choices.insert(choices.end(), {
                { u"Clear measures", Action::Delete, true, u"Delete", false, 0, true },
                { u"Delete Selected Measures", Action::MeasureEdit, state.canDeleteMeasures, u"", false, int(MeasureEdit::Delete) },
                { u"Staff Properties…", Action::LayoutDialog, state.hasStaff, u"", false, int(LayoutDialogKind::Staff), true },
                { u"Insert measures", Action::MenuSubmenu, state.canChangeLayout, u"", false, int(EditorMenu::InsertMeasures), true },
                { u"Measure Properties…", Action::LayoutDialog, state.hasMeasure, u"", false, int(LayoutDialogKind::Measure), true },
            });
        } else {
            choices.insert(choices.end(), {
                { u"Delete", Action::Delete, selection, u"Delete" },
                { u"Select Similar", Action::SelectSimilar, selection },
                { u"Select Similar on This Staff", Action::SelectSimilar, selection, u"", false, 1 },
            });
            if (state.canEditText) {
                choices.push_back({ u"Edit Selected Text", Action::ScoreText, true, u"F2", false, int(ScoreTextKind::Edit), true });
            }
            choices.push_back({ u"Element Properties…", Action::LayoutDialog, selection, u"", false, int(LayoutDialogKind::Elements), true });
            choices.push_back({ u"Style…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::Style), true });
        }
        choices.push_back({ u"Staff", Action::MenuSubmenu, true, {}, false, int(EditorMenu::ContextStaff), true });
        choices.push_back({ u"Measures", Action::MenuSubmenu, state.hasMeasure, {}, false, int(EditorMenu::ContextMeasures) });
        if (note) {
            choices.push_back({ u"Note", Action::MenuSubmenu, true, {}, false, int(EditorMenu::ContextNotes) });
            choices.push_back({ u"Voices", Action::MenuSubmenu, true, {}, false, int(EditorMenu::ToolsVoices) });
        }
        choices.push_back({ u"Paste half duration", Action::Paste, selection && state.hasClipboard, {}, false, -1 });
        choices.push_back({ u"Paste double duration", Action::Paste, selection && state.hasClipboard, {}, false, 1 });
        return choices;
    }
    case EditorMenu::InsertMeasures:
        return {
            { u"After selection…", Action::MeasureEdit, state.hasMeasure, u"", false, int(MeasureEdit::InsertAfter) },
            { u"Before selection…", Action::MeasureEdit, state.hasMeasure, u"Ctrl+Ins", false, int(MeasureEdit::InsertBefore) },
            { u"At start of score…", Action::MeasureEdit, state.canChangeLayout, u"", false, int(MeasureEdit::InsertAtStart), true },
            { u"At end of score…", Action::MeasureEdit, state.canChangeLayout, u"Alt+Shift+B", false, int(MeasureEdit::Append) },
        };
    case EditorMenu::File:
        return {
            { u"New Score…", Action::NewScore, state.canCreateScore, u"Ctrl+N" },
            { u"Open…", Action::OpenScore, state.canCreateScore, u"Ctrl+O" },
            { u"Open recent", Action::MenuSubmenu, state.canCreateScore && state.hasRecentScores, u"", false, int(EditorMenu::FileRecent) },
            { u"Switch score", Action::MenuSubmenu, state.hasOtherScores, u"Ctrl+Tab", false, int(EditorMenu::FileSwitch) },
            { u"Open from Downloads…", Action::OpenDownloads, state.canCreateScore },
            { u"Score Library…", Action::HomeLibrary, state.canCreateScore },
            { u"Save to Library", Action::LibrarySave, state.scoreOpen },
            { u"Remove from Library…", Action::LibraryRemove, state.libraryScoreOpen },
            { u"Close Score", Action::CloseScore, state.scoreOpen, u"Ctrl+W" },
            { u"Save", Action::Save, state.scoreOpen, u"Ctrl+S" },
            { u"Save As…", Action::SaveAs, state.scoreOpen, u"Ctrl+Shift+S" },
            { u"Save other", Action::MenuSubmenu, state.scoreOpen, u"", false, int(EditorMenu::FileSaveOther) },
            { u"Project Properties…", Action::ProjectProperties, state.scoreOpen },
            { u"Export…", Action::Export, state.scoreOpen },
            { u"", Action::PrintScore, state.scoreOpen&&state.canPrint, u"Ctrl+P", false, 0, false, originalDesktopActionTitle(u"&Print…") },
            { u"Export Part as MSCZ…", Action::PartExport, state.partOpen },
            { u"Parts…", Action::Parts, state.scoreVisible, u"", state.parts },
            { u"Recover unsaved scores", Action::MenuSubmenu, state.hasRecovery, u"", false, int(EditorMenu::FileRecovery) },
            { u"Open backup", Action::MenuSubmenu, state.hasBackups, u"", false, int(EditorMenu::FileBackups) },
            { u"", Action::Quit, true, u"Ctrl+Q", false, 0, true, uiOriginal(u"musescore",u"action",u"Quit") },
        };
    case EditorMenu::Edit:
        return {
            { u"Undo", Action::Undo, state.scoreVisible && state.canUndo, u"Ctrl+Z" },
            { u"Redo", Action::Redo, state.scoreVisible && state.canRedo, u"Ctrl+Shift+Z" },
            { u"History", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::History)].open, int(Panel::History) },
            { u"Cut", Action::Cut, selection, u"Ctrl+X", false, 0, true },
            { u"Copy", Action::Copy, selection, u"Ctrl+C" },
            { u"Paste", Action::Paste, selection && state.hasClipboard, u"Ctrl+V" },
            { u"Paste half duration", Action::Paste, selection && state.hasClipboard, u"", false, -1 },
            { u"Paste double duration", Action::Paste, selection && state.hasClipboard, u"", false, 1 },
            { u"Swap with clipboard", Action::SwapClipboard, selection },
            { u"Delete", Action::Delete, selection, u"Del / Backspace" },
            { u"Select all", Action::SelectAll, state.scoreVisible, u"Ctrl+A", false, 0, true },
            { u"Select section", Action::SelectSection, state.scoreVisible && state.canSelectSection },
            { u"", Action::ScoreFind, state.scoreVisible, u"Ctrl+F", false, 0, false, originalDesktopActionTitle(u"Find / Go to") },
            { u"More commands", Action::MenuSubmenu, true, u"", false, int(EditorMenu::EditMore) },
            { u"Preferences…", Action::Preferences, true, u"Ctrl+,", false, 0, true },
        };
    case EditorMenu::EditMore:
        return {
            { u"Selection Actions…", Action::EditPanel, state.scoreVisible, u"", false, static_cast<int>(EditPanel::Context) },
            { u"Selection Filter…", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::SelectionFilter)].open, int(Panel::SelectionFilter) },
            { u"Edit Selected Text", Action::ScoreText, state.canEditText, u"F2", false, int(ScoreTextKind::Edit) },
            { u"Clear Selection", Action::ClearSelection, selection },
            { u"Go to Rehearsal Mark…", Action::EditPanel, state.scoreVisible, u"", false, static_cast<int>(EditPanel::Rehearsal) },
            { u"Keyboard Shortcuts…", Action::EditPanel, true, u"", false, static_cast<int>(EditPanel::Shortcuts) },
        };
    case EditorMenu::View: {
        std::vector<EditorMenuChoice> choices {
            { u"Sight-reading mode", Action::ReaderMode, state.scoreVisible },
            { u"Palettes", Action::Palettes, state.scoreVisible, u"F9", state.palettes },
            { u"Master palette…", Action::PaletteMaster, state.scoreVisible, u"Shift+F9" },
            { u"Layout", Action::PanelToggle, state.scoreVisible, u"F7", state.panels[panelIndex(Panel::Layout)].open, int(Panel::Layout) },
            { u"Properties", Action::Properties, state.scoreVisible, u"F8", state.properties },
            { u"Selection filter", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::SelectionFilter)].open,
              int(Panel::SelectionFilter) },
            { u"History", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::History)].open, int(Panel::History) },
            { u"Navigator", Action::Pages, state.scoreVisible, u"", state.navigator },
            { u"Braille", Action::BrailleToggle, state.scoreVisible, u"Alt+F11", state.braille },
            { u"Timeline", Action::Timeline, state.scoreVisible, u"F12", state.timeline },
            { u"Mixer", Action::Mixer, state.scoreVisible, u"F10", state.mixer },
            { u"Piano keyboard", Action::PanelToggle, state.scoreVisible, u"P", state.panels[panelIndex(Panel::Piano)].open, int(Panel::Piano) },
            { u"Percussion", Action::PanelToggle, state.scoreVisible, u"O", state.panels[panelIndex(Panel::Percussion)].open, int(Panel::Percussion) },
            { u"Playback setup", Action::Preferences, true, {}, false, 1 },
            { u"Toolbars", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ViewToolbars), true },
            { u"Workspaces", Action::MenuSubmenu, true, u"", false, int(EditorMenu::ViewWorkspaces) },
            { u"Show", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ViewShow), true },
            { u"Restore the default layout", Action::ResetWorkspace, state.scoreVisible, u"", false, 0, true },
        };
        if (state.canSetFullscreen) {
            choices.insert(choices.begin(), { u"Full screen", Action::FullScreen, true, u"F11", state.fullscreen });
        }
        return choices;
    }
    case EditorMenu::ViewToolbars:
        return {
            { u"Playback controls", Action::PlaybackControls, state.scoreVisible, u"", state.transport, 1 },
            { u"Note input", Action::ShowNoteToolbar, state.scoreVisible, u"", state.noteToolbar },
            { u"Score Controls Toolbar", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::ScoreControls)].open, int(Panel::ScoreControls) },
            { u"Status bar", Action::ShowStatusBar, state.scoreVisible, u"", state.statusBar },
        };
    case EditorMenu::ViewWorkspaces:
        return {
            { u"Editing", Action::Workspace, true, u"", state.workspace == static_cast<size_t>(WorkspaceProfile::Editing),
              static_cast<int>(WorkspaceProfile::Editing) },
            { u"Review", Action::Workspace, true, u"", state.workspace == static_cast<size_t>(WorkspaceProfile::Review),
              static_cast<int>(WorkspaceProfile::Review) },
            { u"Manage workspaces…", Action::WorkspaceList, true, u"", false, 0, true },
        };
    case EditorMenu::ViewShow:
        return {
            { u"Show invisible", Action::ShowInvisible, state.scoreVisible, u"", state.showInvisible },
            { u"Show formatting", Action::ShowUnprintable, state.scoreVisible, u"", state.showUnprintable },
            { u"Show frames", Action::ShowScoreMarks, state.scoreVisible, u"", state.showFrames, int(ScoreDisplayMark::Frames) },
            { u"Show page margins", Action::ShowScoreMarks, state.scoreVisible, u"", state.showMargins, int(ScoreDisplayMark::PageMargins) },
            { u"Mark irregular measures", Action::ShowScoreMarks, state.scoreVisible, u"", state.showIrregular,
              int(ScoreDisplayMark::IrregularMeasures) },
            { u"Show sound flags", Action::ShowScoreMarks, state.scoreVisible, u"", state.showSoundFlags, int(ScoreDisplayMark::SoundFlags) },
        };
    case EditorMenu::ToolsEditor:
        return {
            { u"Windows & Tabs…", Action::WindowOverview, state.scoreOpen },
            { u"Display Mode…", Action::ViewModeMenu, state.scoreVisible },
            { u"Zoom…", Action::ZoomOptions, state.scoreVisible },
            { u"Concert Pitch", Action::ScoreUtility, state.canChangeLayout, u"", state.concertPitch, int(ScoreUtility::ToggleConcertPitch) },
            { u"Extensions Toolbar", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Extensions)].open,
              int(Panel::Extensions), true },
            { u"Score Controls Toolbar", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::ScoreControls)].open, int(Panel::ScoreControls) },
            { u"Customize Note Input Toolbar…", Action::CustomizeToolbar, state.scoreVisible },
            { u"Swap Dock Sides", Action::SwapDocks, state.scoreVisible },
            { u"Detach Palettes", Action::FloatSidebar, state.scoreVisible, u"", state.floatSidebar },
            { u"Detach Properties", Action::FloatProperties, state.scoreVisible && state.properties, u"", state.floatProperties },
            { u"Instruments", Action::Instruments, state.scoreVisible, u"", state.instruments, 0, true },
            { u"Drumset Tools", Action::PanelToggle, state.scoreVisible, u"", state.panels[panelIndex(Panel::Drumset)].open, int(Panel::Drumset) },
            { u"Follow Playback", Action::PlaybackFollow, state.scoreVisible, u"", state.followPlayback, 0, true },
            { u"Metronome", Action::Metronome, state.scoreVisible, u"", state.metronome },
            { u"Count-in", Action::CountIn, state.scoreVisible, u"", state.countIn },
            { u"Play Repeats", Action::PlaybackRepeats, state.scoreVisible, u"", state.playbackRepeats },
            { u"Play Chord Symbols", Action::PlaybackChordSymbols, state.scoreVisible, u"", state.playbackChordSymbols },
            { u"Playback Tempo…", Action::PlaybackTempo, state.scoreVisible },
            { u"Loop Selection (A–B)", Action::PlaybackLoop, range || (state.scoreVisible && state.playbackLoop), u"", state.playbackLoop },
        };
    case EditorMenu::Add:
        return {
            { u"Add Instruments…", Action::AddInstruments, state.scoreVisible && state.canAddInstruments, u"I" },
            { u"Instrument Change at Selection…", Action::InstrumentReplace, state.canInsertInstrumentChange, u"", false, 1 },
            { u"Append One Measure", Action::AppendMeasure, state.scoreVisible, u"Ctrl+B" },
            { u"Insert Measures Before…", Action::MeasureEdit, state.hasMeasure, u"", false, int(MeasureEdit::InsertBefore) },
            { u"Insert Measures After…", Action::MeasureEdit, state.hasMeasure, u"", false, int(MeasureEdit::InsertAfter) },
            { u"Insert Measures at Start…", Action::MeasureEdit, state.canChangeLayout, u"", false, int(MeasureEdit::InsertAtStart) },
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
            { u"Editor controls", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ToolsEditor) },
            { u"Note Input Modes…", Action::EditPanel, state.canChangeLayout, u"", false, int(EditPanel::NoteInput) },
            { u"MIDI Input and Remote…", Action::EditPanel, state.scoreVisible, u"", false, int(EditPanel::Midi) },
            { u"Advance Real-time Input", Action::RealtimeAdvance, state.canAdvanceRealtime, u"Enter" },
            { u"Delete Selected Measures", Action::MeasureEdit, state.canDeleteMeasures, u"", false, int(MeasureEdit::Delete) },
            { u"Transpose…", Action::LayoutDialog, state.canChangeLayout, u"", false, int(LayoutDialogKind::Transpose) },
            { u"Raise Pitch by a Semitone", Action::PitchUp, note, u"↑" },
            { u"Lower Pitch by a Semitone", Action::PitchDown, note, u"↓" },
            { u"Flip Direction", Action::Flip, selection, u"X" },
            { u"Explode", Action::ScoreUtility, range, u"", false, int(ScoreUtility::Explode) },
            { u"Implode", Action::ScoreUtility, range, u"", false, int(ScoreUtility::Implode) },
            { u"Realize Chord Symbols…", Action::LayoutDialog, state.canRealizeHarmony, u"", false, int(LayoutDialogKind::Harmony) },
            { u"Voices", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ToolsVoices) },
            { u"Measures", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ToolsMeasures) },
            { u"Remove selected range", Action::MeasureEdit, state.canDeleteTime, u"Ctrl+Del, Ctrl+Backspace", false, int(MeasureEdit::DeleteTime) },
            { u"Fill with Slashes", Action::ScoreUtility, range, u"", false, int(ScoreUtility::FillSlashes) },
            { u"Toggle Rhythmic Slash Notation", Action::ScoreUtility, selection, u"", false, int(ScoreUtility::SlashRhythm) },
            { u"Respell pitches with sharps", Action::ScoreUtility, note && state.canChangeLayout, u"", false, int(ScoreUtility::SpellWithSharps) },
            { u"Respell pitches with flats", Action::ScoreUtility, note && state.canChangeLayout, u"", false, int(ScoreUtility::SpellWithFlats) },
            { u"Enharmonic spelling", Action::MenuSubmenu, state.scoreVisible, u"", false, int(EditorMenu::ToolsEnharmonic) },
            { u"Regroup Rhythms", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::RegroupRhythms) },
            { u"Save with Repeats Unrolled…", Action::SaveUnrolled, state.canChangeLayout },
            { u"Resequence Rehearsal Marks", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::ResequenceRehearsalMarks) },
            { u"Copy lyrics to clipboard", Action::CopyLyrics, state.scoreVisible },
            { u"Remove Empty Trailing Measures", Action::ScoreUtility, state.scoreVisible, u"", false, int(ScoreUtility::RemoveEmptyTail) },
            { state.playing ? u"Pause" : state.playbackActive ? u"Resume" : u"Start Playback", Action::Play, state.scoreVisible, u"Space" },
            { u"Play from Selection", Action::PlayFromSelection, selection, u"Shift+Space" },
            { u"Stop Playback", Action::PlaybackStop, state.playbackActive, u"Ctrl+Space" },
        };
    case EditorMenu::Plugins:
        return {
            { u"Manage Extensions…", Action::PluginManager },
            { u"Color Notes", Action::PluginColorNotes, state.scoreVisible && state.colorNotesEnabled },
            { u"Courtesy Accidentals · Add", Action::PluginCourtesyAccidentals, state.canChangeLayout },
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

inline constexpr double editorMenuRowHeight = 36.;
inline constexpr double editorMenuPadding = 6.;
inline constexpr double editorMenuLabelPadding = 8.;
inline constexpr double editorMenuCheckWidth = 16.;
inline constexpr double editorMenuAccessoryGap = 16.;

inline draw::Font editorMenuFont(int size)
{
    draw::Font font(u"Studio UI", draw::Font::Type::Text);
    font.setPointSizeF((size == 13 ? 12 : size) * 72. / draw::DPI);
    return font;
}

inline double editorMenuTextWidth(const String& text,const draw::FontMetrics& metrics)
{
    return text.empty()?0.:std::ceil(uiTextRequiredWidth(metrics,text)+1.5);
}

inline double editorMenuAccessoryWidth(const EditorMenuChoice& choice, const draw::FontMetrics& metrics)
{
    const double shortcut = editorMenuTextWidth(choice.shortcut,metrics);
    return menuAccessories(shortcut, choice.action == Action::MenuSubmenu,
                           shortcut + menuSubmenuArrowWidth + menuShortcutArrowGap).width();
}

inline ui::IconCode::Code editorMenuIcon(const EditorMenuChoice& choice)
{
    using Icon = ui::IconCode::Code;
    switch (choice.action) {
    case Action::Undo: return Icon::UNDO;
    case Action::Redo: return Icon::REDO;
    case Action::Cut: return Icon::CUT;
    case Action::Copy: return Icon::COPY;
    case Action::Paste: return choice.argument == 0 ? Icon::PASTE : Icon::NONE;
    case Action::Delete: return Icon::DELETE_TANK;
    default: return Icon::NONE;
    }
}

inline double editorMenuGutter(const std::vector<EditorMenuChoice>& choices)
{
    return std::any_of(choices.begin(), choices.end(), [](const auto& choice) {
        return choice.checked || editorMenuIcon(choice) != ui::IconCode::Code::NONE;
    }) ? editorMenuCheckWidth + 5. : 0.;
}

inline double editorMenuWidth(const std::vector<EditorMenuChoice>& choices)
{
    const draw::FontMetrics titleMetrics(editorMenuFont(13));
    const draw::FontMetrics shortcutMetrics(editorMenuFont(12));
    double width = 0.;
    for (const auto& choice : choices) {
        const double accessory = editorMenuAccessoryWidth(choice, shortcutMetrics);
        const auto titleWidth=std::max(editorMenuTextWidth(choice.displayTitle(),titleMetrics),
            choice.title?editorMenuTextWidth(String(choice.title),titleMetrics):0.);
        width = std::max(width, std::ceil(titleWidth)
                         + (accessory > 0. ? accessory + editorMenuAccessoryGap : 0.));
    }
    return std::max(130., width + 2. * (editorMenuPadding + editorMenuLabelPadding) + editorMenuGutter(choices));
}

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
    painter.save();
    const auto viewport = bounds.adjusted(3., 4., -3., -4.);
    const double contentHeight = choices.size() * editorMenuRowHeight + 2. * editorMenuPadding;
    const double reserve = editorMenuMaxScroll(choices.size(), bounds.height()) > 0. ? scrollRailInset : 0.;
    painter.setClipRect(viewport);
    const FontMetrics shortcutMetrics(editorMenuFont(12));
    const FontMetrics titleMetrics(editorMenuFont(13));
    const auto gutter = editorMenuGutter(choices);
    for (size_t i = 0; i < choices.size(); ++i) {
        const double y = bounds.top() + editorMenuPadding + i * editorMenuRowHeight - scroll;
        const auto row=uiFitRow(painter,RectF(bounds.left()+editorMenuPadding,y,bounds.width()-2.*editorMenuPadding-reserve,editorMenuRowHeight),44.);
        if(!row.isValid())continue;
        const RectF hit = row.intersected(viewport);
        if (!hit.isValid()) {
            continue;
        }
        const auto& choice = choices[i];
        if (focus == i) {
            windowTheme::fill(painter, row.adjusted(0., 1., 0., -1.), windowTheme::selected);
        }
        if (choice.separator) {
            painter.fillRect(RectF(row.left(), row.top(), row.width(), 1.), windowTheme::stroke);
        }
        const Color ink(choice.enabled ? windowTheme::title : windowTheme::disabled);
        if (choice.checked) {
            const PointF start(row.left() + editorMenuLabelPadding, row.center().y());
            painter.setPen(Pen(windowTheme::title, 1.25));
            painter.drawLine(start, start + PointF(4., 4.));
            painter.drawLine(start + PointF(4., 4.), start + PointF(10., -3.));
        } else if (const auto symbol = editorMenuIcon(choice); symbol != ui::IconCode::Code::NONE) {
            Font font(u"MusescoreIcon", Font::Type::Icon);
            font.setPointSizeF(15. * 72. / draw::DPI);
            painter.setFont(font);
            painter.setPen(Pen(ink));
            painter.drawText(RectF(row.left() + editorMenuLabelPadding - 2., y, editorMenuCheckWidth, row.height()),
                             AlignCenter, String::fromUcs4(static_cast<char32_t>(symbol)));
        }
        const double left = row.left() + editorMenuLabelPadding + gutter;
        const double right = row.right() - editorMenuLabelPadding;
        const auto title=choice.displayTitle();
        const auto layout=menuRowTextLayout(editorMenuTextWidth(title,titleMetrics),
            editorMenuTextWidth(choice.shortcut,shortcutMetrics),choice.action==Action::MenuSubmenu,
            std::max(0.,right-left),editorMenuAccessoryGap);
        const auto& accessory=layout.accessory;
        const RectF titleRect(left,y,layout.titleWidth,row.height());
        if (titleRect.isValid()) {
            painter.save();
            painter.setClipRect(titleRect.intersected(viewport));
            label(painter, titleRect, title, 13, ink);
            painter.restore();
        }
        if (!choice.shortcut.empty() && accessory.shortcutWidth > 0.) {
            const double shortcutRight = accessory.shortcutRight(right);
            const RectF shortcutRect(shortcutRight-accessory.shortcutWidth,y,accessory.shortcutWidth,row.height());
            painter.save();
            painter.setClipRect(shortcutRect.intersected(viewport));
            painter.setPen(Pen(ink));
            // A key combination is indivisible; always keep it on one row.
            // If the physical screen runs out of room, keep glyph height
            // and compress the X axis instead of breaking Ctrl+ and its key.
            drawFittedUiText(painter,shortcutRect,AlignRight|AlignVCenter,choice.shortcut,editorMenuFont(12),false);
            painter.restore();
        }
        if (choice.action == Action::MenuSubmenu && accessory.arrowWidth >= menuSubmenuArrowWidth) {
            const PointF tip(right, row.center().y());
            painter.setPen(Pen(ink, 1.2));
            painter.drawLine(tip - PointF(4., 4.), tip);
            painter.drawLine(tip, tip + PointF(-4., 4.));
        }
        if (choice.enabled) {
            buttons.push_back({ hit, choice.action, choice.argument, title, choice.checked });
        }
    }
    painter.restore();
    drawListScrollBar(painter, bounds, contentHeight, scroll, &buttons);
}
}
