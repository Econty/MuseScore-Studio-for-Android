// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <vector>

#include "draw/painter.h"
#include "ui/view/iconcodes.h"

namespace muse::android {
class ScoreSession;

enum class Action {
    Menu, Home, Score, NewTreble, NewPiano, Example, Save, Export, ExportFormat, ExportSubmit, ExportCancel, ConfirmSave, Discard, Cancel,
    Pages, Palettes, Properties, PaletteGroup, Clef, KeySignature, TimeSignature, Dynamic,
    Mixer, MixerMute, MixerSolo, MixerScroll,
    GoToMeasure, MeasureDigit, MeasureErase, MeasureGo, MeasureCancel,
    ZoomOptions, ZoomPreset, ZoomCancel, Workspace, ResetWorkspace, SwapDocks, ShowNoteToolbar, ShowInvisible, ShowUnprintable, Timeline, TimelineMeasure, TimelineMetadata,
    RecentScore, HomeHelp, HomeRecent,
    Parts, PartsClose, PartOpen, PartCreate, PartsCreateAll, PartRemove, PartExport,
    NewScore, Instruments, AddInstruments, InstrumentSelect, InstrumentShow, InstrumentUp, InstrumentDown, InstrumentRemove,
    CatalogInstruments, CatalogTemplates, CatalogGroup, CatalogEntry, CatalogRemove, CatalogMeasures, CatalogDone, CatalogCancel,
    CatalogSettings, CatalogBeats, CatalogBeatUnit, CatalogKey, CatalogPickup, CatalogTempo,
    BlockInput,
    ViewMode, ViewModeMenu,
    Play, SoundDownload, SoundCancel, Previous, Next, Shrink, Enlarge, Fit, Page, PitchDown, PitchUp, Undo, Redo,
    NoteInput, Pad, Accidental, Tie, Slur, Articulation, Triplet, Flip, Voice, Delete, AppendMeasure, Visibility, MeasureStretch
};

struct EditorButton {
    RectF bounds;
    Action action;
    int argument = 0;
};

void label(draw::Painter& painter, const RectF& bounds, const String& value, int fontSize,
           draw::Color color, int alignment = draw::AlignVCenter);
void textButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                const String& title, Action action, int argument = 0, bool active = false,
                bool enabled = true, bool leftAligned = false, const RectF& clip = {});
void iconButton(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                ui::IconCode::Code icon, Action action, int argument = 0, bool active = false, bool enabled = true,
                const RectF& clip = {});
double noteInputToolbarWidth();
void drawNoteInputToolbar(draw::Painter& painter, std::vector<EditorButton>& buttons,
                          const ScoreSession& score, const RectF& bounds, double scroll);
}
