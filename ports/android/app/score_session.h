// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "score_paper.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

#include "draw/types/geometry.h"
#include "global/types/bytearray.h"
#include "global/types/ret.h"
#include "global/types/string.h"

namespace muse::draw {
class Painter;
class Font;
}
namespace mu::engraving {
class EngravingItem;
class TextBase;
class Excerpt;
class MasterScore;
class Score;
class InputState;
class Drumset;
enum class Pad : char;
enum class NoteEntryMethod : char;
enum class LayoutMode : char;
enum class AccidentalType : unsigned char;
enum class SymId;
enum class ClefType : signed char;
enum class DynamicType : unsigned char;
enum class TremoloType : signed char;
enum class NoteType : unsigned char;
enum class BeamMode : signed char;
enum class MarkerType : unsigned char;
enum class JumpType : unsigned char;
enum class FretDotType : signed char;
enum class Voicing : signed char;
enum class HDuration : signed char;
}

#include "score_inline_text.h"
#include "score_keyboard.h"
#include "score_layout.h"
#include "score_metadata.h"
#include "score_text_styles.h"
#include "score_playback.h"
#include "startup_progress.h"
#include "score_timeline.h"

namespace muse::android {
using AssetReader = std::function<ByteArray(const std::string&)>;

Ret initializeEngraving(const AssetReader& readAsset, const std::string& dataPath, StartupProgress* progress = nullptr);

enum class SelectionMode { Single, Add, Range, Context, NoteRange };
struct SelectionFilterOption {
    String label;
    bool included;
    bool available = true;
};

struct RehearsalLocation {
    String label;
    size_t measure;
    int number;
};

enum class ScoreTemplate { TrebleClef, Piano };

struct CatalogEntry {
    String group;
    String name;
    std::string identifier;
    std::vector<String> filters;
};

// A staged row refers either to an existing part by its stable ID or to a new template.
struct InstrumentRow {
    uint64_t partId = 0;
    std::optional<size_t> catalogIndex;
    bool soloist = false;
};

struct ScoreInstrument {
    String name;
    bool visible;
    size_t staffCount;
    uint64_t id;
    bool soloist = false;

    String templateId {};
    bool operator==(const ScoreInstrument&) const = default;
};

enum class InstrumentEdit { ShowHide, MoveUp, MoveDown, Remove, Soloist };
enum class FretEdit { Dot, Marker, Barre, Clear, Offset, Strings, Frets };

struct FretDiagramState {
    int strings;
    int frets;
    int offset;
    String chord;
    std::vector<int> markers;
    struct Dot {
        int string;
        int fret;
        mu::engraving::FretDotType type;
    };
    std::vector<Dot> dots;
    size_t shapeCount = 0;
    std::optional<size_t> shapeIndex;
    std::vector<std::array<int, 3>> barres; // First string, last string and fret
};

enum class StaffEdit { Append, AppendLinked, Remove, ToggleVisible, ToggleBarline, SetType, SetBracket };
enum class StaffPopupOption { Small, Cutaway, HideEmpty, ShowWhenSystemEmpty, VoiceVisible };
struct StaffPopupSettings {
    bool small = false;
    bool cutaway = false;
    int hideEmpty = 0;
    bool showWhenSystemEmpty = false;
    std::array<bool, 4> voices {};
    bool operator==(const StaffPopupSettings&) const = default;
};

struct StaffSummary {
    String name;
    bool visible;
    bool barline;
    uint64_t id;
    int type;
    int bracket;
    std::array<bool, 4> voices;
};
enum class ScoreUtility {
    ResetBeams, ResetTextOverrides, RegroupRhythms, ResequenceRehearsalMarks, RemoveEmptyTail, FillSlashes, SlashRhythm, SpellPitches,
    Explode, Implode, RealizeHarmony, Enharmonic, ToggleConcertPitch, EnharmonicCurrent, SpellWithSharps, SpellWithFlats
};

enum class MeasureEdit { InsertBefore, InsertAfter, Append, Delete, DeleteTime, Split, Join, InsertAtStart };
enum class RepeatField { Text, Label, JumpTo, PlayUntil, ContinueAt, Endings };
enum class ScoreDisplayMark { Frames, PageMargins, IrregularMeasures, SoundFlags };

struct NewScoreSettings {
    int measures = 32;
    int numerator = 4;
    int denominator = 4;
    int keyFifths = 0;
    int pickupBeats = 0;
    int bpm = 0;
    int tempoBeatUnit = 4;
    bool dottedTempo = false;
    int meterType = 0; // Normal, common, cut
    bool atonal = false;
    int pickupDenominator = 0; // 0 preserves the older same-meter denominator convention
};

const std::vector<CatalogEntry>& scoreTemplates();
const std::vector<CatalogEntry>& instrumentCatalog();

struct TabInputState {
    int string = 0; // physical string, zero is the highest
    int strings = 0;
    int maxFret = 0;
    int currentFret = -1;
};

struct NoteInputCursor {
    size_t page;
    RectF rect;
    size_t voice;
};

struct MeasureLocation {
    size_t page;
    PointF center;
};

struct PlaybackCursor {
    size_t page;
    RectF rect;
    int tick;
};

enum class MusicXmlExportLayout { AllLayout, AllBreaks, ManualBreaks, None };

class ScoreSession
{
public:
    ScoreSession();
    ~ScoreSession();

    Ret openScore(const std::string& name, const ByteArray& contents);
    Ret openSharedScore(const ByteArray& contents, const String& fallbackTitle = {}, bool importedFallback = false);
    Ret openExample();
    void closeScore();
    Ret newScore(ScoreTemplate scoreTemplate);
    Ret newScoreFromTemplate(size_t index, const ScoreMetadata& metadata = {}, const NewScoreSettings* settings = nullptr);
    Ret newScoreFromInstruments(std::span<const size_t> instruments, const NewScoreSettings& settings,
                                const ScoreMetadata& metadata = {}, std::span<const size_t> soloists = {}, std::optional<size_t> order = {});
    ScoreMetadata metadata() const;
    bool setMetadata(const ScoreMetadata& info);
    ScoreProjectMetadata projectMetadata() const;
    bool setProjectMetadata(const ScoreProjectMetadata& info);
    std::vector<ScoreInstrument> scoreInstruments() const;
    TimelineData timelineData() const;
    std::optional<TimelineSelection> timelineSelection() const;
    bool selectTimelineRange(TimelineCell first, TimelineCell last);
    size_t instrumentOrderIndex() const;
    bool applyInstrumentRows(std::span<const InstrumentRow> rows, std::optional<size_t> orderIndex = {});
    std::pair<int, bool> emptyStaffOptions(size_t part) const;
    bool setEmptyStaffOptions(size_t part, int mode, bool together);
    bool addInstruments(std::span<const size_t> instruments, std::span<const size_t> soloists = {});
    bool editInstrument(size_t index, InstrumentEdit action);
    bool canEditInstruments() const;
    bool canInsertInstrumentChange() const;
    bool replaceInstrument(size_t part, size_t catalog, bool atSelection);
    String instrumentName(size_t part, bool shortName) const;
    bool setInstrumentName(size_t part, bool shortName, const String& name);
    std::optional<InstrumentPartSettings> instrumentPartSettings(size_t part) const;
    bool applyInstrumentPartSettings(size_t part, const InstrumentPartSettings& settings);
    std::optional<InstrumentReplacementDraft> instrumentReplacementDraft(size_t catalog,const StaffSettings& staff) const;
    std::vector<StaffSummary> instrumentStaves(size_t part) const;
    std::vector<std::pair<int, String>> instrumentStaffTypes(size_t part) const;
    bool editInstrumentStaff(size_t part, size_t staff, StaffEdit action, int value = 0);
    bool selectInstrumentStaff(size_t part, size_t staff);
    std::optional<StaffPopupSettings> instrumentStaffPopup(size_t part, size_t staff) const;
    bool setInstrumentStaffPopup(size_t part, size_t staff, StaffPopupOption option, int value = 0);
    bool addLinkedInstrumentStaff(size_t part, size_t staff);
    bool resetInstrumentFormatting(size_t part);
    std::optional<String> instrumentTuning(size_t part) const;
    bool setInstrumentTuning(size_t part, const String& tuning);
    std::vector<String> partNames() const;
    std::vector<ScoreInstrument> availableParts() const;
    std::optional<size_t> activePart() const;
    bool switchPart(std::optional<size_t> index);
    bool isPartTabOpen(size_t index) const;
    bool closePartTab(size_t index);
    bool createParts(std::optional<uint64_t> instrumentId = {});
    bool removePart(size_t index);
    bool canChangeParts() const;
    std::vector<ScoreInstrument> masterInstruments() const;
    std::vector<uint64_t> partInstrumentIds(size_t index) const;
    bool createCustomPart(const String& name, std::span<const uint64_t> instruments = {});
    bool renamePart(size_t index, const String& name);
    bool copyPart(size_t index, const String& name);
    bool resetPart(size_t index);
    bool changePartInstrument(size_t index, uint64_t instrument, bool included);
    std::vector<StaffSummary> partStaves(size_t index) const;
    bool setPartStaffVisible(size_t index, uint64_t staffId, std::optional<size_t> voice = {});
    bool openPartTab(size_t index);
    void openAllParts();
    size_t pageCount() const;
    SizeF pageSize(size_t index) const;
    RectF pageCanvasBounds(size_t index) const;
    SizeF paperSize() const;
    mu::engraving::LayoutMode layoutMode() const;
    bool setLayoutMode(mu::engraving::LayoutMode mode);
    // Apply video layout only to an independent export snapshot.
    bool prepareVideoLayout(int width, int height, bool reflow);
    String title() const;
    // A translation key only for app-generated title placeholders. Real score
    // metadata and supplied filenames are never looked up in the UI dictionary.
    const char16_t* generatedTitleKey() const;
    String composer() const;
    size_t measureCount() const;
    std::optional<size_t> measureIndexForNumber(int number) const;
    std::optional<MeasureLocation> findScoreLocation(const String& command);
    std::optional<MeasureLocation> measureLocation(size_t index) const;
    bool showsInvisible() const;
    bool showsUnprintable() const;
    bool showsMark(ScoreDisplayMark mark) const;
    void toggleShowInvisible();
    void toggleShowUnprintable();
    void toggleShowMark(ScoreDisplayMark mark);
    void paintPage(draw::Painter& painter, size_t index, const RectF& visible = {}, const ScorePaper& paper = {}) const;
    void paintPrintedPage(draw::Painter& painter, size_t index, const RectF& visible = {}) const;
    uint64_t paintRevision() const { return m_paintRevision; }
    std::vector<NoteEvent> noteEvents() const;
    std::shared_ptr<const ScorePlayback> playbackEvents() const;
    // UI-only part/channel metadata, never a substitute for rendered events.
    std::shared_ptr<const ScorePlayback> mixerOverview() const;
    std::shared_ptr<const ScorePlayback> cachedPlaybackEvents() const { return m_playbackEvents; }
    std::shared_ptr<const ScorePlayback> playbackEventsForAudioExport() const;
    bool playbackRepeats() const { return m_playbackRepeats; }
    void setPlaybackRepeats(bool enabled);
    bool playbackChordSymbols() const { return m_playbackChordSymbols; }
    void setPlaybackChordSymbols(bool enabled);
    int playbackTempo() const { return m_playbackTempo; }
    bool setPlaybackTempo(int percent);
    std::optional<PlaybackCursor> playbackCursor(double seconds) const;
    // Resolve a printed note to its performed time without changing selection
    // or the active score/part. Restrict a seek to the active loop if present.
    std::optional<double> notePlaybackSecondsAt(size_t page, const PointF& position, double radius,
                                                std::optional<PlaybackLoop> loop = std::nullopt) const;
    std::optional<double> selectionPlaybackSeconds() const;
    std::optional<PlaybackLoop> selectionPlaybackLoop() const;
    String playbackBeat(int tick) const;
    int playbackBpm(int tick) const;
    bool selectItem(size_t page, const PointF& position, double radius, bool notesOnly = false,
                    SelectionMode mode = SelectionMode::Single);
    bool selectPreciseRangeEndpoint(size_t page,const PointF& position,double radius,bool first);
    // Preview the same item a single selection would hit, without changing score/selection state.
    std::optional<RectF> itemBoundsAt(size_t page, const PointF& position, double radius) const;
    bool selectContextMeasure(size_t page, const PointF& position);
    bool selectSimilar(bool sameStaff);
    std::vector<SelectionFilterOption> selectionFilters() const;
    void toggleSelectionFilter(size_t index);
    void resetSelectionFilters();
    std::vector<RehearsalLocation> rehearsalLocations() const;
    std::optional<MeasureLocation> moveSelection(int direction, bool extend);
    DesktopScoreKeyState desktopScoreKeyState() const;
    bool keyboardEdit(ScoreKeyboardEdit command, int value, size_t page, int* requestedGrip = nullptr);
    std::optional<MeasureLocation> keyboardNavigate(ScoreKeyboardNav command);
    bool keyboardSelectPlaybackTick(int tick);
    std::optional<DesktopElementEditInfo> desktopElementEditInfo() const;
    std::optional<DesktopElementEditInfo> desktopAutoEditInfo() const;
    bool keyboardEditSelectedElement(DesktopElementKey key,DesktopElementModifiers modifiers,int& grip);
    bool keyboardMoveTimeAnchor(bool forward,DesktopElementModifiers modifiers);
    bool keyboardTimeAnchors(bool show);
    std::vector<RectF> selectionRangeRects(size_t page) const;
    void drawSelectionRange(draw::Painter& painter, size_t page, double scale, draw::Color color) const;
    std::optional<PointF> chordAnchor(size_t page) const;
    std::vector<PointF> selectionGrips(size_t page) const;
    RectF draggableSelection(size_t page) const;
    bool canSelectDraggableItem(size_t page, const PointF& position, double radius) const;
    bool selectDraggableItem(size_t page, const PointF& position, double radius);
    bool beginSelectionDrag(size_t page, const PointF& origin, std::optional<size_t> grip,bool desktop=false);
    bool mouseHitsSelectedDraggable(size_t page,const PointF& origin,double radius) const;
    void updateSelectionDrag(const PointF& delta);
    bool finishSelectionDrag(bool commit);
    bool dragSelection(size_t page, const PointF& origin, const PointF& delta, std::optional<size_t> grip);
    String lyricsText() const;
    bool hasSelectedNote() const;
    void transposeSelectedNote(bool up);
    void transposeSelectedNote(bool up, bool octave);
    bool canEditScoreText() const;
    bool canAddScoreText(ScoreTextKind kind) const;
    bool beginScoreText(ScoreTextKind kind, int verse = 0);
    bool beginHairpinGripDynamic(int grip);
    bool scoreTextActive() const { return bool(m_inlineText); }
    std::optional<InlineTextState> scoreTextState() const;
    std::optional<InlineTextPosition> scoreTextPosition() const;
    bool updateScoreText(const String& text, size_t selectionStart, size_t selectionEnd);
    bool undoRedoScoreText(bool undo);
    bool keyboardScoreTextSpecial(int key,DesktopElementModifiers modifiers,bool keypad);
    bool finishScoreTextHex();
    bool moveScoreTextCursor(size_t page, const PointF& position, bool extend = false);
    void changeScoreTextFormat(ScoreTextFormat format);
    bool moveScoreTextCursor(ScoreTextCursorMove move,bool extend);
    bool insertScoreTextSpecialCharacter(int code,bool scoreSymbol);
    String scoreTextSymbolGlyph(int code) const;
    draw::Font scoreTextPreviewFont() const;
    bool advanceScoreText(ScoreTextAdvance move);
    void finishScoreText(bool commit);
    bool canAddFretDiagram() const;
    bool addFretDiagram();
    std::optional<FretDiagramState> fretDiagramState() const;
    bool editFretDiagram(FretEdit command, int string = 0, int fret = 0,
                         mu::engraving::FretDotType type = static_cast<mu::engraving::FretDotType>(0));
    bool cycleFretShape();
    StringList fretLegendOrder() const;
    bool reorderFretLegend(const StringList& order);
    bool canRealizeHarmony() const;
    bool realizeHarmony(bool literal, mu::engraving::Voicing voicing, mu::engraving::HDuration duration);
    bool concertPitch() const;

    void undoRedo(bool undo);
    size_t historySize() const;
    size_t historyIndex() const;
    void mergeHistoryFrom(size_t index);
    String historyLabel(size_t index) const;
    void goToHistory(size_t index);
    bool canUndo() const;
    bool canRedo() const;
    bool hasUnsavedChanges() const;
    bool needsFormatUpgrade() const { return m_legacySource; }
    bool openedNativeArchive() const { return !m_savedArchive.empty(); }
    void swapDocument(ScoreSession& other);
    void markSaved(const ByteArray& archive = {});
    bool hasSelection() const;
    bool hasRangeSelection() const;
    void selectAll();
    bool canSelectSection() const;
    void selectSection();
    void clearSelection();
    bool copySelection();
    bool cutSelection();
    const std::string& clipboardMime() const { return m_clipboardType; }
    const ByteArray& clipboardBytes() const { return m_clipboardContents; }
    bool setClipboard(std::string mime, ByteArray bytes);
    bool hasClipboard() const { return !m_clipboardContents.empty(); }
    bool pasteSelection(int durationPower = 0);
    bool swapWithClipboard();
    bool colorNotesByPitch();
    bool addCourtesyAccidentals();
    void runUtility(ScoreUtility command);
    bool canExchangeVoices() const;
    void exchangeVoices(int first, int second);

    const mu::engraving::InputState* inputState() const;
    bool startNoteInput(mu::engraving::NoteEntryMethod method, size_t page);
    void endNoteInput();
    std::optional<NoteInputCursor> noteInputCursor() const;
    Ret putNote(size_t page, const PointF& position, bool addToChord = false);
    Ret mousePutNote(size_t page, const PointF& position, bool replace, bool insert, bool remove);
    bool mouseSelectChord(size_t page,const PointF& position,double radius,bool add);
    bool mouseSelectRectangle(size_t page,const RectF& area);
    bool mouseSelectRectangles(const std::vector<std::pair<size_t,RectF>>& areas);
    bool mouseArmOutgoingElement(size_t page,const PointF& position,double radius);
    bool mouseDropOutgoingElement(size_t page,const PointF& position,double radius);
    bool mouseCycleOverlap(size_t page,const PointF& position,double radius);
    bool mouseDeferSelection(size_t page,const PointF& position,double radius) const;
    enum class MouseRepeatEditor { None, Harp, Capo, Strings, Text, Dynamic, StaffVisibility, PartialTie };
    MouseRepeatEditor mouseRepeatEditorAt(size_t page,const PointF& position,double radius) const;
    bool paintMouseDynamicSymbol(draw::Painter& painter,const RectF& bounds,int type) const;
    std::optional<int> mouseDynamicType() const;
    bool mouseChangeDynamic(int type);
    bool mouseToggleDynamicHairpin(bool crescendo);
    struct MouseTieChoice { String id,title; bool checked=false; };
    std::vector<MouseTieChoice> mouseTieChoices() const;
    bool mouseToggleTieChoice(const String& id);
    void mouseCloseTieChoices(size_t lastToggleHistory);
    struct MouseStaffChoice { String title; size_t firstStaff=0,staffCount=0; bool visible=false,canChange=false,canReset=false,child=false; };
    struct MouseStaffVisibility { size_t system=0; std::vector<MouseStaffChoice> rows; };
    std::optional<MouseStaffVisibility> mouseStaffVisibility() const;
    bool mouseSetStaffVisibility(size_t first,size_t count,int value);
    bool mouseHasHit(size_t page,const PointF& position,double radius) const;
    bool mouseSelectAt(size_t page,const PointF& position,double radius,SelectionMode mode);
    bool mouseCopyRangeAt(size_t page,const PointF& position,bool aligned,bool move=false);
    std::vector<std::pair<size_t,RectF>> mouseRangePreview(size_t page,const PointF& position,bool aligned);
    bool paintMouseOutgoing(draw::Painter& painter,const PointF& point,double scale) const;
    bool mouseSelectTextUnit(bool all);
    struct MouseDrumPopup { String name,shortcut; int pitch=-1; bool multiple=false; };
    std::optional<MouseDrumPopup> mouseDrumPopupAt(size_t page,const PointF& position) const;
    bool cycleMouseDrum(size_t page,const PointF& position,int direction);
    bool paintMouseShadow(draw::Painter& painter,size_t page,const PointF& position);
    void enterPanelPitch(int pitch, size_t page, bool percussion);
    std::optional<TabInputState> tabInput() const;
    void moveTabString(int delta);
    bool enterTabFret(int fret);
    void advanceTabInput();
    void midiNote(int pitch, int velocity);
    void clearMidiNotes();
    bool holdsMidiNotes() const;
    std::shared_ptr<const ScorePlayback> auditionNotes(std::optional<int> pitch = {}, int velocity = 90, int durationMs = 230) const;
    std::vector<int> mouseSelectionPitches() const;
    std::shared_ptr<const ScorePlayback> auditionMouseSelection(int durationMs=230) const;
    void enterNote(int note, bool addToChord, size_t page);
    bool enterDrumShortcut(char16_t key);
    void enterRest(size_t page);
    void padNote(mu::engraving::Pad pad);
    void applyAccidental(mu::engraving::AccidentalType accidental);
    void applyArticulation(mu::engraving::SymId symbol);
    void applySingleTremolo(mu::engraving::TremoloType type);
    void changeVoice(size_t voice);
    void addTie();
    void addSlur();
    bool canAddTuplet() const;
    bool addTuplet(int numerator, int denominator = 0);
    void addTriplet() { addTuplet(3); }
    void addGraceNote(mu::engraving::NoteType type);
    void setBeamMode(mu::engraving::BeamMode mode);
    void toggleLaissezVibrer();
    void togglePartialTie(bool outgoing);
    std::optional<double> realtimeIntervalMs() const;
    void advanceRealtime();
    bool canEditMeasures(MeasureEdit command) const;
    bool editMeasures(MeasureEdit command, int count = 1);
    bool toggleRepeatBarline(bool start);
    bool addEnding(int pass, bool open);
    bool addMarker(mu::engraving::MarkerType type);
    bool addJump(mu::engraving::JumpType type);
    bool setRehearsalMark(const String& text, bool changeSelected);
    std::optional<String> selectedRehearsalMark() const;
    std::optional<String> repeatField(RepeatField field) const;
    bool setRepeatField(RepeatField field, const String& value);
    ByteArray saveUnrolledScore(bool createThumbnail = false) const;
    ByteArray saveSelection() const;
    void flipSelection();
    void deleteSelection();
    void appendMeasure();
    bool canResetMeasureStretch() const;
    bool canStretchMeasure() const;
    void changeMeasureStretch(int steps);
    bool canChangeLayout() const;
    PageSettings pageSettings(bool defaults = false) const;
    bool applyPageSettings(const PageSettings& settings, bool includeParts = false);
    StyleSettings layoutStyle(bool defaults = false) const;
    bool stageLayoutFontDefaults(StyleSettings& settings,const String& font) const;
    bool applyLayoutStyle(const StyleSettings& settings,std::span<const String> optimizedFonts={},bool legacyTextFont=true);
    std::optional<TextStyleSettings> textStyleSettings(int id, bool defaults = false) const;
    bool applyTextStyle(const TextStyleSettings& settings);
    bool importStyle(const ByteArray& data);
    ByteArray exportStyle() const;
    bool selectedSystemsLocked() const;
    bool canRunLayoutCommand(LayoutCommand command) const;
    bool runLayoutCommand(LayoutCommand command);
    bool setMeasuresPerSystem(int interval, bool lockEachSystem = false);
    std::optional<MeasureSettings> measureSettings(std::optional<int> startTick = std::nullopt) const;
    bool applyMeasureSettings(const MeasureSettings& settings);
    std::optional<MeasureSettings> selectAdjacentMeasure(int startTick, int direction);
    std::optional<StaffSettings> staffSettings(std::optional<int> preset = std::nullopt) const;
    std::vector<std::pair<int, String>> staffPresetOptions() const;
    std::optional<int> staffResetPreset() const;
    bool applyStaffSettings(const StaffSettings& settings, std::optional<int> preset = std::nullopt);
    std::optional<CapoSettings> capoSettings() const;
    bool applyCapoSettings(const CapoSettings& settings);
    std::optional<std::array<int, 7>> harpPedals() const;
    bool applyHarpPedals(const std::array<int, 7>& settings);
    std::optional<StringTuningSettings> stringTuningSettings() const;
    bool applyStringTuningSettings(const StringTuningSettings& settings);
    const mu::engraving::Drumset* drumset() const;
    void paintEngravingSymbol(draw::Painter& painter, mu::engraving::SymId symbol, const RectF& bounds) const;
    bool applyDrumset(const mu::engraving::Drumset& kit);
    ItemPropertyValue itemProperty(ItemProperty property) const;
    String itemPropertyChoice(ItemProperty property, int value) const;
    ItemPropertyValues itemProperties() const;
    String inspectorHeadGlyph(int group) const;
    void saveItemStyle(ItemProperty field);
    void resetItemProperty(ItemProperty property);
    bool arrangeSelectedItems(int mode);
    bool setBeamFeathering(int mode);
    bool canFeatherBeam() const;
    bool setBarlineSpanAsStaffDefault();
    bool setBarlineSpanPreset(int preset);
    bool matchAmbitusToStaff();
    std::optional<std::vector<std::pair<int, int>>> inspectorTremoloPoints() const;
    bool editInspectorTremoloPoint(int column, int row);
    std::vector<int> inspectorFingerings() const;
    bool editInspectorFingering(int string, int finger);
    bool snapToGrid() const { return m_snapToGrid; }
    void setSnapToGrid(bool enabled) { m_snapToGrid = enabled; }
    void changeItemProperty(ItemProperty property, double change = 0., std::optional<int> choice = {});
    bool changeItemPropertyText(ItemProperty property, const String& text);
    bool transposeScore(const TransposeSettings& settings);
    void toggleVisibility();
    bool applyPaletteElement(mu::engraving::EngravingItem& prototype, std::optional<MeasureLocation>* placement = nullptr);
    void applyClef(mu::engraving::ClefType clef);
    void applyKeySignature(int fifths);
    void applyTimeSignature(int numerator, int denominator);
    void applyDynamic(mu::engraving::DynamicType dynamic);
    String selectedItemName() const;
    String selectedNoteDescription() const;
    String selectedBraille() const;
    ByteArray saveScore(bool createThumbnail = false, const ByteArray& mixer = {}) const;
    ByteArray savedMixer() const;
    ByteArray exportPart(bool createThumbnail = false) const;
    ByteArray exportMusicXml(bool compressed = false, MusicXmlExportLayout layout = MusicXmlExportLayout::AllLayout) const;
    ByteArray exportMei(bool includeBreaks = true, bool useMuseScoreIds = false) const;
#ifdef MUSE_PORT_MNX_EXPORT
    ByteArray exportMnx(bool beams = true, bool rests = false, int indent = 4) const;
#endif
    ByteArray exportLyrics(bool enhanced = false) const;
    ByteArray exportBraille() const;
    ByteArray exportMidi(bool expandRepeats, bool exportRpns = true) const;

private:
    std::shared_ptr<const ScorePlayback> buildPlayback(bool expandRepeats, int percent, bool chordSymbols, bool renderEvents = true) const;
    Ret open(const std::string& path);
    Ret openTemplate(const std::string& path);
    static bool validNewScoreSettings(const NewScoreSettings& settings);
    void applyNewScoreSettings(const NewScoreSettings& settings);
    void applyNewScoreMetadata(const ScoreMetadata& info);
    void applyMetadata(const ScoreMetadata& info, bool newScore, const ScoreProjectMetadata* project = nullptr);
    void removeInstrumentPart(size_t index);
    void replaceScore(std::unique_ptr<mu::engraving::MasterScore> score);
    mu::engraving::EngravingItem* selectedItemOnPage(size_t page) const;
    mu::engraving::EngravingItem* itemNear(size_t page, const PointF& position, double radius,
                                          bool notesOnly, bool draggableOnly) const;
    bool edit(const char* label, const std::function<void()>& operation);
    void enterPitchAtCursor(int pitch, bool writtenPitch, bool chord);
    bool startScoreTextEdit(mu::engraving::TextBase* target,ScoreTextKind kind,bool created,size_t undoIndex);
    bool advanceTimedScoreText(ScoreTextAdvance move);
    std::optional<bool> advanceAdvancedLyrics(ScoreTextAdvance move);
    bool advanceNearScoreText(bool previous);
    struct InlineTextEdit;
    std::shared_ptr<InlineTextEdit> m_inlineText;
    std::unique_ptr<mu::engraving::MasterScore> m_masterScore;
    bool m_snapToGrid = true;
    struct SelectionDrag;
    std::shared_ptr<SelectionDrag> m_selectionDrag;
    std::unordered_set<const mu::engraving::Excerpt*> m_closedPartTabs;
    mu::engraving::Score* m_score = nullptr;
    String m_openedTitle;
    bool m_importedTitleFallback = false;
    bool m_untitledTitleFallback = false;
    ByteArray m_savedArchive;
    bool m_legacySource = false;
    ByteArray m_clipboardContents;
    std::string m_clipboardType;
    uint64_t m_paintRevision = 0;
    mutable std::shared_ptr<const ScorePlayback> m_playbackEvents;
    bool m_playbackRepeats = true;
    bool m_playbackChordSymbols = true;
    int m_playbackTempo = 100;
};
}
