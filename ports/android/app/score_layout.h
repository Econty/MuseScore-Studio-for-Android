// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "global/types/string.h"

namespace muse::android {
struct PageSettings {
    double width, height, left, right, top, bottom;
    double evenLeft, evenTop, evenBottom;
    double staffSpace;
    int firstPage;
    bool twoSided;

    bool operator==(const PageSettings&) const = default;
};

enum class StyleField {
#define LAYOUT_STYLE(field, ...) field,
#include "layout_styles.inc"
#undef LAYOUT_STYLE
    Count
};

enum class StyleKind { Toggle, Number, Text, MusicFont, Choice, Integer, Combo, Point, PointY };
// Native equivalents of the desktop QButtonGroup, QComboBox and OffsetSelect widgets.
enum class StyleChoiceSet {
    None, ArticulationAlign, LeftDividerAlign, RightDividerAlign, FiguredBassAlign, FiguredBassStyle,
    CourtesyBarline, MMRestWidth, SingleMMRest, ParenthesizeFret, TiedFret, CapoDisplay, DividerSymbol,
    EngravingFont, DynamicsPlacement, HarmonyDuration, HarmonyVoicing, LyricsDashPosition,
    TupletBracket, TupletDirection, TupletNumber, LineStyle, Placement, RestOffset, TupletCenter
};
struct StyleOption {
    const char16_t* label;
    int value = 0;
    const char16_t* text = nullptr; // String-valued choices use a real style string; others an enum ID.
};

struct StyleFieldSpec {
    const char16_t* section;
    const char16_t* label;
    StyleKind kind;
    double step = 0.;
    double minimum = 0.;
    double maximum = 0.;
    StyleChoiceSet choices = StyleChoiceSet::None;
    double displayScale = 1.; // Store native style units; e.g. 0.7 is shown as 70 percent.
};

struct StyleSetting {
    double number = 0.;
    String text;
    double second = 0.; // Y coordinate for a PointF; not used by scalar or text styles.

    bool operator==(const StyleSetting&) const = default;
};

using StyleSettings = std::array<StyleSetting, static_cast<size_t>(StyleField::Count)>;
const StyleFieldSpec& styleFieldSpec(StyleField field);
std::span<const StyleOption> styleFieldOptions(StyleField field);
bool isNumericStyle(StyleKind kind);

enum class LayoutCommand {
    LineBreak, PageBreak, SectionBreak, HorizontalFrame, VerticalFrame, TextFrame, FretFrame,
    LockSelectedSystems, LockAllSystems, MakeSystem, PreviousSystem, NextSystem, ResetPositions, HideEmpty, ShowEmpty, ResetEmpty
};

enum class MeasureNumber { Auto, Show, Hide };
enum class SettingOverride { Auto, On, Off };
struct MeasureStaffSettings {
    bool visible = true;
    bool stemless = false;
    SettingOverride hideWhenEmpty = SettingOverride::Auto;

    bool operator==(const MeasureStaffSettings&) const = default;
};

struct MeasureSettings {
    int startTick = -1;
    int number = 1;
    double stretch = 1.;
    int repeatCount = 2;
    MeasureNumber numbering = MeasureNumber::Auto;
    bool repeatEnd = false;
    bool breakMultiRest = false;
    bool excludeFromNumbering = false;
    int actualNumerator = 4;
    int actualDenominator = 4;
    int nominalNumerator = 4;
    int nominalDenominator = 4;
    int numberOffset = 0;
    bool hasPrevious = false;
    bool hasNext = false;
    std::vector<MeasureStaffSettings> staves;

    bool operator==(const MeasureSettings&) const = default;
};

enum class TabNoteValues { None, Symbols, Stems };
struct TablatureSettings {
    TabNoteValues noteValues = TabNoteValues::None;
    int halfNoteStyle = 0;
    int repeatSymbols = 0;
    bool useNumbers = true;
    bool onLines = true;
    bool linesThrough = false;
    bool upsideDown = false;
    bool showRests = true;
    bool showFingerings = false;
    bool showTiedNotes = true;
    bool stemsDown = true;
    bool stemsThrough = false;
    bool fretTextStyle = true;
    size_t fretPreset = 0;
    double fretFontSize = 10.;
    double fretOffset = 0.;
    String durationFont;
    double durationFontSize = 10.;
    double durationOffset = 0.;

    bool operator==(const TablatureSettings&) const = default;
};

// Values staged in the native Staff/Part dialog; intervals use the original
// engraving engine's 26-entry Interval::allIntervals table.
struct InstrumentPartSettings {
    String instrument;
    int minAmateur = 0, maxAmateur = 127, minProfessional = 0, maxProfessional = 127;
    int octaves = 0, interval = 0;
    bool up = true;
    int preferSharpFlat = 3;
    int strings = 0;
    std::vector<int> stringPitches;
    bool operator==(const InstrumentPartSettings&) const = default;
};

struct StaffSettings {
    int number = 1;
    double scale = 100.;
    double extraDistance = 0.;
    bool small = false;
    bool invisible = false;
    bool spanBarlines = false;
    int lines = 5;
    double lineDistance = 1.;
    bool showClef = true;
    bool showTime = true;
    bool showKey = true;
    bool showBarlines = true;
    bool showLedgerLines = true;
    bool stemless = false;
    bool hideInitialBarline = false;
    bool cutaway = false;
    bool reflectTransposition = true;
    SettingOverride mergeRests = SettingOverride::Auto;
    std::optional<int> noteHeadScheme;
    int barlineFrom = 0;
    int barlineTo = 0;
    String typeName;
    String lineColor;
    std::optional<TablatureSettings> tablature;

    bool operator==(const StaffSettings&) const = default;
};

struct InstrumentReplacementDraft {
    InstrumentPartSettings instrument;
    StaffSettings staff;
    String longName,shortName;
};

bool validMeasureLength(int numerator, int denominator);
std::vector<String> tablatureFontNames(bool duration);

struct CapoSettings {
    int fret = 1;
    int transposeMode = 0;
    size_t stringCount = 0;
    bool active = true;
    bool automaticLabel = true;
    bool aboveStaff = true;
    std::vector<int> ignoredStrings;
    String label;
};

struct StringTuningSettings {
    int frets = 0;
    std::vector<int> pitches;
};

enum class ItemProperty {
    Visible, Autoplace, OffsetX, OffsetY, MinimumDistance, Color, Play, Small,
    LeadingSpace, FontSize, Velocity, VelocityChange, CapoFret, TupletNumber, TupletBracket,
    Placement, TupletDirection, TupletWidth, NoteHead, NoteHeadType, NoteHeadScheme, NoteHeadSide,
    DotPosition, NoteParentheses, StemDirection, Stemless, StemSlash, CombineVoices, StemLength, StemWidth,
    AccidentalBrackets, AccidentalOrder, SlurDirection, SlurLine, TiePlacement, HairpinNiente, HairpinHeight,
    HairpinEndHeight, HairpinLineWidth, HairpinSnapBefore, HairpinSnapAfter, BarlineSpan, BarlineFrom, BarlineTo,
    Courtesy, ClefPosition, FontFamily, Bold, Italic, Underline, Strike, TextLineSpacing, StaffRelativeText,
    TextAlignH, TextAlignV, FrameType, FrameWidth, FramePadding, FrameRound, FrameBorder, FrameFill,
    DynamicSymbolScale, DynamicAvoidBarlines, DynamicCenter, DynamicAtPrevious, DynamicSpeed,
    NoteTuning, NoteVelocity, WrittenTempo, Tempo, FermataStretch, BreathPause, HairpinMethod, HairpinSingleNote,
    VoiceScope, BendStart, BendEnd, SlideLine, SlidePlayback, SlideText, TextStyle, BeamMode, BeamDirection, BeamHorizontal,
    BeamGrowLeft, BeamGrowRight, BeamLeft, BeamRight, BeamCross, StemX, StemY, FlagX, FlagY,
    AlignWithOtherRests, BarlineShowTips, BoxAutosize, CreateSystemHeader, Diagonal, ExcludeVerticalAlign,
    FretNut, FretShowFingerings, HarmonyDoNotStackModifiers, LockAspectRatio, LineVisible, MarkerCenterOnSymbol,
    MmrestNumberVisible, NumbersOnly, PlayRepeats, SizeIsSpatium, SnapToDynamics, StaffGenClef,
    StaffGenKeysig, StaffGenTimesig, StaffInvisible, StaffShowBarlines, StaffShowLedgerlines, StaffStemless,
    StartOnUpperNote, StartWithLongNames, StartWithMeasureOne, Autoscale, BracketRightSide, ImageWidth,
    ImageHeight, BoxHeight, BoxWidth, TopMargin, BottomMargin, LeftMargin,
    RightMargin, TopGap, BottomGap, StaffLines, LineDistance, StaffYoffset,
    SymbolAngle, MmrestNumberOffset, MeasureRepeatNumberPos, GapBetweenTextAndLine, BeginHookHeight, EndHookHeight,
    DashLineLen, DashGapLen, FretFrameDiagramScale, FretFrameTextScale, FretFrameChordsPerRow, FretFrameColumnGap,
    FretFrameRowGap, FretFrets, FretStrings, FretOffset, HarmonyBassScale, StepOffset,
    RepeatCount, TempoChangeFactor, Verse, Z, BeginText, EndText,
    ContinueText, GlissText, JumpTo, PlayUntil, ContinueAt, Label,
    NativeCenterBetweenStaves, NativeOrnamentShowCueNote, NativeImageFramed, NativeTextSizeSpatiumDependent,
    NativeHarmonyVoiceLiteral, NativeChordLineStraight, NativeChordLineWavy, NativeFirstSystemIndentation,
    NativeStaffCutaway, NativeStaffHideSystemBarline, NativeStaffBarlineSpan, NativeCapoGenerateText,
    NativeHarpIsDiagram, NativePlaybackVoice1, NativePlaybackVoice2, NativePlaybackVoice3,
    NativePlaybackVoice4, NativeBendTargetTimeFactor, NativeMag, NativeMusicSymbolSize,
    NativeSymbolsSize, NativeSpace, NativeBracketHookLen, NativePaddingToNotationAbove,
    NativePaddingToNotationBelow, NativeArpUserLen1, NativeArpUserLen2, NativeMinLength,
    NativeBeginFilledArrowHeight, NativeBeginFilledArrowWidth, NativeBeginLineArrowHeight, NativeBeginLineArrowWidth,
    NativeEndFilledArrowHeight, NativeEndFilledArrowWidth, NativeEndLineArrowHeight, NativeEndLineArrowWidth,
    NativeTempoEasing, NativeVoice, NativeAmbitusTopTpc, NativeAmbitusBottomTpc, NativeAmbitusTopPitch, NativeAmbitusBottomPitch, NativeAmbitusTopOctave, NativeAmbitusBottomOctave,
    NativeArticulationAnchor, NativeBarlineType, NativePlayCountText, NativePlayCountTextSetting, NativeBendHoldLine, NativeDivePosition, NativeVibratoLineType, NativeLineStyle,
    NativeBracketColumn, NativeBracketSpan, NativeHarmonyDuration, NativeHarmonyVoicing, NativeFretFrameAlign, NativeFretFingerings, NativeOrientation, NativeKeyMode,
    NativeBracketHookPosition, NativeOttavaType, NativeBeginHookType, NativeEndHookType, NativeBeginTextOffsetX, NativeBeginTextOffsetY, NativeContinueTextOffsetX, NativeContinueTextOffsetY, NativeEndTextOffsetX, NativeEndTextOffsetY,
    NativeVibratoType, NativeVoltaEnding, NativeMarkerType, NativeMarkerPosition, NativeBeamUserModified, NativeOrnamentAboveStep, NativeOrnamentAboveType, NativeOrnamentBelowStep, NativeOrnamentBelowType,
    NativeOrnamentAccidental, NativeStaffColor, NativeSymbolFont, NativeSymbolName, NativeTimeScaleX, NativeTimeScaleY, NativeTremoloBarCurve, NativeTremoloBarType, NativeTremoloStyle, NativeTextScriptAlign,
    PositionLinked, AppearanceLinked, TextLinked, ExcludeFromParts, MeasureWidth, AppearanceOffsetX, AppearanceOffsetY, Reset
};
enum class ItemPropertySection { General, Notation, Text, Playback, Count };
enum class ItemPropertyControl { Toggle, Number, Choice, Color, Text };
struct ItemPropertySpec {
    const char16_t* label;
    ItemPropertySection section;
    ItemPropertyControl control;
    double step = 0.;
    double minimum = 0.;
    double maximum = 0.;
    std::span<const char16_t* const> choices;
};
struct ItemPropertyValue {
    bool supported = false;
    bool mixed = false;
    double number = 0.;
    String text;
    bool styled = false;
    bool modified = false;
};
using ItemPropertyValues = std::array<ItemPropertyValue, static_cast<size_t>(ItemProperty::Reset)>;
const ItemPropertySpec& itemPropertySpec(ItemProperty property);

struct TransposeSettings {
    bool byKey = false;
    int direction = 0; // Up, Down, Closest
    int interval = 0;
    int fifths = 0;
    bool keys = true;
    bool chords = true;
    bool doubleAccidentals = false;
    bool wholeScore = false;
};
}
