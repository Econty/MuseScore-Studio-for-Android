// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <optional>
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
    StaffDistance, SystemDistance, MaxSystemDistance, VerticalSpread, EmptyStaves, MultiMeasureRests, ConcertPitch,
    MeasureSpacing, MinMeasureWidth, MinNoteDistance, StaffLineWidth, StemWidth, LedgerLineWidth, LedgerLineLength,
    BeamWidth, BeamMinLength, BarWidth, EndBarWidth, BracketWidth, HairpinLineWidth, SlurEndWidth, SlurMidWidth,
    CourtesyClef, CourtesyKey, CourtesyTime, SmallStaffScale,
    PageNumbers, FirstPageNumber, MeasureNumbers, FirstMeasureNumber, MeasureNumberInterval, NumbersAtSystems,
    Header, HeaderFirstPage, HeaderOddEven, Footer, FooterFirstPage, FooterOddEven,
    OddHeaderLeft, OddHeaderCenter, OddHeaderRight, EvenHeaderLeft, EvenHeaderCenter, EvenHeaderRight,
    OddFooterLeft, OddFooterCenter, OddFooterRight, EvenFooterLeft, EvenFooterCenter, EvenFooterRight,
    MusicFont, TitleSize, SubtitleSize, ComposerSize, LyricSize,
    Count
};

enum class StyleKind { Toggle, Number, Text, MusicFont };
struct StyleFieldSpec {
    const char16_t* label;
    StyleKind kind;
    double step = 0.;
    double minimum = 0.;
    double maximum = 0.;
};

struct StyleSetting {
    double number = 0.;
    String text;

    bool operator==(const StyleSetting&) const = default;
};

using StyleSettings = std::array<StyleSetting, static_cast<size_t>(StyleField::Count)>;
const StyleFieldSpec& styleFieldSpec(StyleField field);

enum class LayoutCommand {
    LineBreak, PageBreak, SectionBreak, HorizontalFrame, VerticalFrame, TextFrame, FretFrame,
    LockSelectedSystems, LockAllSystems, MakeSystem, PreviousSystem, NextSystem, ResetPositions
};

enum class MeasureNumber { Auto, Show, Hide };
struct MeasureSettings {
    int number = 1;
    double stretch = 1.;
    int repeatCount = 2;
    MeasureNumber numbering = MeasureNumber::Auto;
    bool repeatEnd = false;
    bool breakMultiRest = false;
    bool excludeFromNumbering = false;

    bool operator==(const MeasureSettings&) const = default;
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
};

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
    LeadingSpace, FontSize, Velocity, VelocityChange, CapoFret, TupletNumber, TupletBracket, Reset
};
struct ItemPropertyValue {
    bool supported = false;
    bool mixed = false;
    double number = 0.;
};

struct TransposeSettings {
    bool byKey = false;
    int direction = 0; // Up, Down, Closest
    int interval = 0;
    int fifths = 0;
    bool keys = true;
    bool chords = true;
    bool doubleAccidentals = false;
};
}
