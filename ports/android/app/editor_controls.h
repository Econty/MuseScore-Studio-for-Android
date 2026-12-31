// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

#include "draw/painter.h"
#include "ui/view/iconcodes.h"

namespace muse::android {
class ScoreSession;

enum class Action {
    Menu, Home, Score, NewTreble, NewPiano, Example, OpenScore, Save, SaveAs, SwitchScore, RecoverScore, OpenBackup, SaveCopy, SaveSelection, Export, ExportFormat, ExportRepeats, ExportMidiRpn, ExportLrcEnhanced, ExportSubmit, ExportCancel, ConfirmSave,
    AudioExportCancel, PageExportCancel, ExportPageScope, ExportPageRange, ExportDpi, ExportTransparency, Discard, Cancel,
    PanelToggle, PianoOctave, PianoKey, PercussionPad,
    Pages, Palettes, Properties, PaletteGroup, PaletteSearch, PaletteMaster, PaletteMore, PaletteOptions, PaletteSymbols, PaletteEdit, PaletteImport, PaletteExport, PaletteApply, Clef, KeySignature, TimeSignature, Dynamic,
    Mixer, MixerMute, MixerSolo, MixerScroll,
    GoToMeasure, MeasureDigit, MeasureErase, MeasureGo, MeasureCancel,
    ZoomOptions, ZoomPreset, ZoomCancel, Workspace, ResetWorkspace, SwapDocks, ShowNoteToolbar, ShowInvisible, ShowUnprintable, Timeline, TimelineMeasure, TimelineMetadata, TimelineSelect,
    CustomizeToolbar, ToolbarToggle, ToolbarDefaults, ToolbarClose,
    ScoreUtility, ExchangeVoices,
    ScoreText, InlineDone, InlineCancel, InlineFormat, InlineAdvance, InlineKeyboard,
    FretAdd, FretOpen, FretClose, FretDot, FretMarker, FretBarre, FretAdjust, FretClear, FretLabel, FretShape, FretDotType,
    PluginManager, PluginToggleColorNotes, PluginColorNotes, PluginImport, PluginRemove, PluginRun, PluginBrowse, PluginToggle,
    OpenDownloads, DownloadScore, DownloadListClose,
    EditPanel, EditPanelClose, EditPanelPage, SelectMode, SelectSimilar, SelectionFilterToggle, SelectionFilterReset,
    RehearsalFind, RehearsalJump, HistoryJump, ShortcutPick, ShortcutReset, CopyLyrics,
    CloseScore, SelectAll, SelectSection, ClearSelection, Copy, Cut, Paste, Handbook,
    Preferences, PreferencesPage, PreferencesReset, PreferencesLanguage, PreferencesTheme, PreferencesPaper, PreferencesAudition, PreferencesFollow, PreferencesMidi, Diagnostics, CheckUpdate, SupportClose, CopyDiagnostics, ReleasePage, BrailleToggle, BrailleInput, BrailleShort, BrailleDot, BrailleCommit, BrailleClear, NavNote, SplashDuration, PreferencesDone, PreferencesCancel, ToggleWindowGestures,
    WindowOverview, WindowOverviewClose, WindowScoreClose, WindowSidebar, WindowPartOpen, PartTabClose,
    ProjectProperties, ProjectPropertiesSave, ProjectPropertiesCancel, MetadataField, CatalogDetails, CatalogDetailsBack,
    ProjectMetadataTab, ProjectMetadataPage, ProjectMetadataAdd, ProjectMetadataRename, ProjectMetadataValue, ProjectMetadataRemove,
    InspectorSection, InspectorPopup, InspectorTab, InspectorPick, InspectorAdjust, InspectorChoice, InspectorBeamMode, InspectorParentheses, InspectorReset, InspectorSaveStyle, InspectorColor, InspectorHead, InspectorMore, InspectorStyle, InspectorText,
    LayoutDialog, LayoutPick, LayoutAdjust, LayoutMore, LayoutTab, LayoutApply, LayoutCancel, LayoutReset, LayoutText,
    RunLayoutCommand, StyleImport, StyleExport,
    DrumsetImport, DrumsetExport,
    TextAndroidKeyboard, TextAppKeyboard,
    TextCharacter, TextShift, TextLanguage, TextErase, TextCancel, TextConfirm,
    WorkspaceList, WorkspaceNew, WorkspaceRename, WorkspaceListClose, FloatSidebar, FloatProperties, DockTab,
    RecentScore, HomeHelp, HomeRecent, HomeLibrary, LibraryScore, LibrarySearch, LibrarySort, LibrarySave, LibraryRemove, LibraryConfirmRemove,
    Parts, PartsClose, PartOpen, PartCreate, PartsCreateAll, PartRemove, PartExport, PartSetup, PartsOpenAll, PartsChoose, PartToggleSelection, PartsOpenSelected, PartNew, PartRename, PartCopy, PartReset, PartInclude, PartStaffVisibility, PartVoiceVisibility,
    NewScore, Instruments, AddInstruments, InstrumentSelect, InstrumentShow, InstrumentUp, InstrumentDown, InstrumentRemove, InstrumentSetup, InstrumentReplace, InstrumentRename, InstrumentSoloist, InstrumentStaffSelect,
    InstrumentStaffEdit, InstrumentStaffType, InstrumentBracket, InstrumentTuning, InstrumentDrums, InstrumentStaffProperties,
    CatalogInstruments, CatalogTemplates, CatalogGroup, CatalogEntry, CatalogRemove, CatalogMove, CatalogSolo, CatalogSearch, CatalogFilter, CatalogTemplateSetup, CatalogMeasures, CatalogDone, CatalogCancel,
    CatalogSettings, CatalogBeats, CatalogBeatUnit, CatalogKey, CatalogPickup, CatalogTempo, CatalogTempoUnit, CatalogTempoDot,
    BlockInput,
    ViewMode, ViewModeMenu, FullScreen, MenuSubmenu, ShowStatusBar, ShowScoreMarks,
    Play, PlayFromSelection, PlaybackStop, PlaybackControls, PlaybackFollow, PlaybackRepeats, PlaybackChordSymbols, PlaybackTempo, PlaybackLoop, Metronome, CountIn, SoundDownload, SoundCancel, SoundLibrary, SoundLibraryClose, SoundLibrarySearch, SoundLibraryPage, SoundLibraryToggle, SoundLibrarySelected, SoundLibraryAll, Previous, Next, Shrink, Enlarge, Fit, Page, PitchDown, PitchUp, Undo, Redo,
    NoteInput, RealtimeAdvance, MidiConnect, MidiLearn, MidiClear, RepeatBarline, RepeatEnding, RepeatMarker, RepeatJump, RepeatEdit, RehearsalMark, SaveUnrolled, Pad, Accidental, Tie, PartialTie, LaissezVibrer, Slur, Articulation, Tremolo, Triplet, Tuplet, CustomTuplet, GraceNote, BeamMode, Flip, Voice, Delete, AppendMeasure, MeasureEdit, Visibility, MeasureStretch,
    ClearRecentScores, SwapClipboard,
    PreferencesStart, PreferencesAccent, PreferencesZoom, PreferencesPrecision, PreferencesDuration,
    PreferencesInterval, PreferencesShortcut, PreferencesShortcutReset, PreferencesPopupClose,
    PreferencesInvert, PreferencesDarkOnly, PreferencesColor, PreferencesWallpaper, PreferencesImage,
    PreferencesColorEditor, PreferencesFillReset, PreferencesChannel, PreferencesRestoreAppearance,
    DesktopDensity, HomeGrid, HomeList, LearnTab, LearnVideo, LearnCourse, InstrumentExpand, InstrumentStaffRow,
    FilterAll, ToggleSelection, ToggleEditing, CatalogHighlight, CatalogAdd, CatalogSelected, CatalogGenre, CatalogOrder,
    InstrumentHideEmpty, InstrumentHideTogether, InstrumentAdvanced,
    TouchChord, MixerOptions, MixerSend, MixerSlot, MixerEffect, MixerSection, MixerSound,
    AudioQuality, AudioRoute, UseBank, InstallBank, ExportParts, MidiAllTracks, MidiTracksPage,
    MidiGrid, MidiTracks, MidiLyrics, MidiImport, MidiCancel, TransportJump, PrefOption, SystemFolder,
    HomeCloud, CloudAccountWebsite, PreferencesBrowseWallpaper, PluginCourtesyAccidentals, PublishPreview, PublishPdf, PublishAudio, InspectorArrange, InspectorFlagStyle, InspectorGridSnap, InspectorFeathering, InspectorGridConfig, InspectorGridAdjust, InspectorGridApply, InspectorGridCancel, InspectorBarlineDefaults, InspectorAmbitusMatch, InspectorTremoloPoint, InspectorFretFinger, InspectorBarlinePreset, InstrumentStaffSettings, InstrumentAddStaff, InstrumentStaffOption, InstrumentResetFormatting, InstrumentStaffVisibility, ReaderMode, ReaderDirection, ReaderFit, ReaderTempo, PackageLibraryLanguage, PackageLibraryTab, PackageLibrarySelectAll, PackageLibraryPause, PackageLibraryActivate, PackageLibraryRemove, PackageLibraryConfirmRemove, PackageLibraryCancelRemove, ToggleAnimations, ToggleOutlineDrag, ToggleCompactToolbars,
    ExportPicker, ExportSelectScore, ExportSelectAll, ExportMusicXmlLayout, ExportMeiLayout, ExportMeiIds, ExportGrayscale, ExportPdfCombined, ExportAudioSetting, MixerReverbOpen, MixerReverbClose, MixerReverbAdjust, MixerReverbReset, MixerVst3Select, MixerVst3Package, MixerFxMode, MixerFxKnob, MixerFxInput, ExportRevealFolder, ExportMnxBeams, ExportMnxRestPositions, ExportMnxIndent, ExportVideoResolution, ExportVideoViewMode, VideoExportCancel, ToggleRoundScorePages, TabString, TabFret, TabAdvance, PreferencesCutout
};

struct EditorButton {
    RectF bounds;
    Action action;
    int argument = 0;
    String title {};
    bool active = false;
    // Non-zero only for a scroll rail. Content delta per logical pointer delta.
    double scrollFactor = 0.;
};

void label(draw::Painter& painter, const RectF& bounds, const String& value, int fontSize,
           draw::Color color, int alignment = draw::AlignVCenter);
void textButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                const String& title, Action action, int argument = 0, bool active = false,
                bool enabled = true, bool leftAligned = false, const RectF& clip = {});
// Canonical checkbox used by Preferences, package manager and inspectors.
enum class InterfaceTheme;
struct CheckboxPalette { draw::Color field, mark; };
CheckboxPalette checkboxPalette(InterfaceTheme theme);
void drawCheckbox(draw::Painter& painter, const RectF& box, bool checked, bool mixed = false, bool enabled = true,
                  CheckboxPalette palette = {draw::Color("#D6DCE4"),draw::Color("#111133")});
void drawEditorIcon(draw::Painter& painter, const RectF& bounds, ui::IconCode::Code icon, bool enabled);
void iconButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                ui::IconCode::Code icon, Action action, int argument = 0, bool active = false, bool enabled = true,
                const RectF& clip = {}, const String& title = {});
void label(draw::Painter& painter, const RectF& bounds, const char16_t* value, int fontSize,
           draw::Color color, int alignment = draw::AlignVCenter);
void textButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                const char16_t* title, Action action, int argument = 0, bool active = false,
                bool enabled = true, bool leftAligned = false, const RectF& clip = {});
String actionTitle(Action action, int argument = 0);
void drawGridSnapButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const ScoreSession& score,
                        const RectF& bounds, const RectF& clip = {});
inline constexpr uint64_t defaultNoteToolbar = ~uint64_t{0};
double noteInputToolbarWidth(uint64_t visible = defaultNoteToolbar, bool tabInput = false);
uint64_t toggleNoteToolbarItem(uint64_t visible, int index);
int adjacentNoteToolbarItem(int index, int direction);
RectF drawNoteToolbarOptions(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel,
                             uint64_t visible, double& scroll, int focused, bool revealFocus);
void drawNoteInputToolbar(draw::Painter& painter, std::vector<EditorButton>& buttons,
                          const ScoreSession& score, const RectF& bounds, double scroll, uint64_t visible = defaultNoteToolbar, bool editing = true);
}
