// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <list>
#include <map>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

#include "engraving/dom/accidental.h"
#include "engraving/dom/beam.h"
#include "engraving/dom/hook.h"
#include "engraving/infrastructure/smufl.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/page.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/note.h"
#include "engraving/dom/score.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/stem.h"
#include "engraving/dom/tuplet.h"
#include "engraving/types/typesconv.h"

namespace muse::android {
namespace {
using namespace mu::engraving;
using Section = ItemPropertySection;
using Control = ItemPropertyControl;

enum class Target { Selection, Tuplet, Chord, Stem, Accidental, Spanner, Text, Barline, Clef, Beam, Flag, Segment, Measure, AppearanceOffset };

struct Binding {
    Pid pid;
    ItemPropertySpec spec;
    Target target = Target::Selection;
    int fontStyleBit = 0;
};

constexpr const char16_t* upDown[] { u"Auto", u"Up", u"Down" };
constexpr const char16_t* leftRight[] { u"Auto", u"Left", u"Right" };
constexpr const char16_t* aboveBelow[] { u"Above", u"Below" };
constexpr const char16_t* autoOnOff[] { u"Auto", u"On", u"Off" };
constexpr const char16_t* numberTypes[] { u"Number", u"Ratio", u"None" };
constexpr const char16_t* brackets[] { u"Auto", u"Show", u"Hide" };
constexpr const char16_t* accidentalBrackets[] { u"None", u"Parentheses", u"Square brackets" };
constexpr const char16_t* slurLines[] { u"Solid", u"Dotted", u"Dashed", u"Wide dashed" };
constexpr const char16_t* tiePlacements[] { u"Auto", u"Inside", u"Outside" };
constexpr const char16_t* clefPositions[] { u"Auto", u"Before", u"After" };
constexpr const char16_t* horizontalAlign[] { u"Left", u"Right", u"Center", u"Justify" };
constexpr const char16_t* verticalAlign[] { u"Top", u"Center", u"Bottom", u"Baseline" };
constexpr const char16_t* frames[] { u"None", u"Rectangle", u"Circle" };
constexpr const char16_t* speeds[] { u"Slow", u"Normal", u"Fast" };
constexpr const char16_t* curves[] { u"Linear", u"Exponential", u"Ease in", u"Ease out", u"Ease in and out" };
constexpr const char16_t* slideLines[] { u"Straight", u"Wavy" };
constexpr const char16_t* slideStyles[] { u"Chromatic", u"White keys", u"Black keys", u"Diatonic", u"Portamento" };
constexpr const char16_t* beamModes[] { u"Auto", u"No beam", u"Break beam left", u"Break inner beams (8th)", u"Break inner beams (16th)", u"Join beams", u"End beam" };
constexpr const char16_t* scopes[] { u"All instrument voices", u"All staff voices", u"Selected voice" };

constexpr ItemPropertySpec toggle(const char16_t* label, Section section)
{
    return { label, section, Control::Toggle, 0., 0., 0., {} };
}

constexpr ItemPropertySpec number(const char16_t* label, Section section, double step, double minimum, double maximum)
{
    return { label, section, Control::Number, step, minimum, maximum, {} };
}

constexpr ItemPropertySpec choice(const char16_t* label, Section section, std::span<const char16_t* const> options)
{
    return { label, section, Control::Choice, 0., 0., double(options.size()) - 1., options };
}

constexpr ItemPropertySpec enumChoice(const char16_t* label, int first, int last)
{
    return { label, Section::Notation, Control::Choice, 0., double(first), double(last), {} };
}

constexpr Binding bindings[] {
    { Pid::VISIBLE, toggle(u"Visibility", Section::General) },
    { Pid::AUTOPLACE, toggle(u"Automatic placement", Section::General) },
    { Pid::OFFSET, number(u"Horizontal offset (sp)", Section::General, .25, -100., 100.) },
    { Pid::OFFSET, number(u"Vertical offset (sp)", Section::General, .25, -100., 100.) },
    { Pid::MIN_DISTANCE, number(u"Minimum distance (sp)", Section::General, .25, 0., 20.) },
    { Pid::COLOR, { u"Color", Section::General, Control::Color, 0., 0., 0., {} } },
    { Pid::PLAY, toggle(u"Play", Section::Playback) },
    { Pid::SMALL, toggle(u"Small", Section::General) },
    { Pid::LEADING_SPACE, number(u"Leading space (sp)", Section::General, .25, 0., 20.), Target::Segment },
    { Pid::FONT_SIZE, number(u"Font size (pt)", Section::Text, 1., 4., 160.) },
    { Pid::VELOCITY, number(u"Dynamic velocity", Section::Playback, 1., 1., 127.) },
    { Pid::VELO_CHANGE, number(u"Velocity change", Section::Playback, 1., -127., 127.), Target::Spanner },
    { Pid::CAPO_FRET_POSITION, number(u"Capo fret", Section::Notation, 1., 0., 24.) },
    { Pid::NUMBER_TYPE, choice(u"Tuplet number", Section::Notation, numberTypes), Target::Tuplet },
    { Pid::BRACKET_TYPE, choice(u"Tuplet bracket", Section::Notation, brackets), Target::Tuplet },
    { Pid::PLACEMENT, choice(u"Placement", Section::General, aboveBelow) },
    { Pid::DIRECTION, choice(u"Tuplet direction", Section::Notation, upDown), Target::Tuplet },
    { Pid::LINE_WIDTH, number(u"Tuplet bracket width (sp)", Section::Notation, .05, .01, 4.), Target::Tuplet },
    { Pid::HEAD_GROUP, enumChoice(u"Notehead shape", int(NoteHeadGroup::HEAD_NORMAL), int(NoteHeadGroup::HEAD_HEAVY_CROSS_HAT)) },
    { Pid::HEAD_TYPE, enumChoice(u"Notehead duration", int(NoteHeadType::HEAD_AUTO), int(NoteHeadType::HEAD_BREVIS)) },
    { Pid::HEAD_SCHEME, enumChoice(u"Notehead system", int(NoteHeadScheme::HEAD_AUTO), int(NoteHeadScheme::HEAD_SCHEMES) - 1) },
    { Pid::MIRROR_HEAD, choice(u"Notehead side", Section::Notation, leftRight) },
    { Pid::DOT_POSITION, choice(u"Augmentation dot position", Section::Notation, upDown) },
    { Pid::HAS_PARENTHESES, toggle(u"Notehead parentheses", Section::Notation) },
    { Pid::STEM_DIRECTION, choice(u"Stem direction", Section::Notation, upDown), Target::Chord },
    { Pid::NO_STEM, toggle(u"Stemless", Section::Notation), Target::Chord },
    { Pid::SHOW_STEM_SLASH, toggle(u"Grace note stem slash", Section::Notation), Target::Chord },
    { Pid::COMBINE_VOICE, choice(u"Combine voices", Section::Notation, autoOnOff), Target::Chord },
    { Pid::USER_LEN, number(u"Stem length adjustment (sp)", Section::Notation, .25, -20., 20.), Target::Stem },
    { Pid::LINE_WIDTH, number(u"Stem width (sp)", Section::Notation, .05, .01, 2.), Target::Stem },
    { Pid::ACCIDENTAL_BRACKET, choice(u"Accidental brackets", Section::Notation, accidentalBrackets), Target::Accidental },
    { Pid::ACCIDENTAL_STACKING_ORDER_OFFSET, number(u"Accidental stacking order", Section::Notation, 1., -32., 32.), Target::Accidental },
    { Pid::SLUR_DIRECTION, choice(u"Slur or tie direction", Section::Notation, upDown), Target::Spanner },
    { Pid::SLUR_STYLE_TYPE, choice(u"Slur or tie line", Section::Notation, slurLines), Target::Spanner },
    { Pid::TIE_PLACEMENT, choice(u"Tie placement", Section::Notation, tiePlacements), Target::Spanner },
    { Pid::HAIRPIN_CIRCLEDTIP, toggle(u"Niente circle", Section::Notation), Target::Spanner },
    { Pid::HAIRPIN_HEIGHT, number(u"Hairpin height (sp)", Section::Notation, .25, 0., 20.), Target::Spanner },
    { Pid::HAIRPIN_CONT_HEIGHT, number(u"Hairpin continuation height (sp)", Section::Notation, .25, 0., 20.), Target::Spanner },
    { Pid::LINE_WIDTH, number(u"Hairpin line width (sp)", Section::Notation, .05, .01, 4.), Target::Spanner },
    { Pid::SNAP_BEFORE, toggle(u"Attach to preceding marking", Section::Notation), Target::Spanner },
    { Pid::SNAP_AFTER, toggle(u"Attach to following marking", Section::Notation), Target::Spanner },
    { Pid::BARLINE_SPAN, toggle(u"Span to next staff", Section::Notation), Target::Barline },
    { Pid::BARLINE_SPAN_FROM, number(u"Barline start (half spaces)", Section::Notation, 1., -20., 20.), Target::Barline },
    { Pid::BARLINE_SPAN_TO, number(u"Barline end (half spaces)", Section::Notation, 1., -20., 20.), Target::Barline },
    { Pid::SHOW_COURTESY, toggle(u"Show courtesy clef", Section::Notation), Target::Clef },
    { Pid::CLEF_TO_BARLINE_POS, choice(u"Clef relative to barline", Section::Notation, clefPositions), Target::Clef },
    { Pid::FONT_FACE, { u"Font family", Section::Text, Control::Text, 0., 0., 0., {} }, Target::Text },
    { Pid::FONT_STYLE, toggle(u"Bold", Section::Text), Target::Text, int(FontStyle::Bold) },
    { Pid::FONT_STYLE, toggle(u"Italic", Section::Text), Target::Text, int(FontStyle::Italic) },
    { Pid::FONT_STYLE, toggle(u"Underline", Section::Text), Target::Text, int(FontStyle::Underline) },
    { Pid::FONT_STYLE, toggle(u"Strikethrough", Section::Text), Target::Text, int(FontStyle::Strike) },
    { Pid::TEXT_LINE_SPACING, number(u"Line spacing", Section::Text, .1, .1, 10.), Target::Text },
    { Pid::SIZE_SPATIUM_DEPENDENT, toggle(u"Scale text with staff", Section::Text), Target::Text },
    { Pid::ALIGN, choice(u"Horizontal alignment", Section::Text, horizontalAlign), Target::Text },
    { Pid::ALIGN, choice(u"Vertical alignment", Section::Text, verticalAlign), Target::Text },
    { Pid::FRAME_TYPE, choice(u"Text frame", Section::Text, frames), Target::Text },
    { Pid::FRAME_WIDTH, number(u"Frame border (sp)", Section::Text, .05, 0., 8.), Target::Text },
    { Pid::FRAME_PADDING, number(u"Frame padding (sp)", Section::Text, .1, 0., 20.), Target::Text },
    { Pid::FRAME_ROUND, number(u"Frame rounding", Section::Text, 1., 0., 100.), Target::Text },
    { Pid::FRAME_FG_COLOR, { u"Frame border color (hex)", Section::Text, Control::Text, 0., 0., 0., {} }, Target::Text },
    { Pid::FRAME_BG_COLOR, { u"Frame fill color (hex)", Section::Text, Control::Text, 0., 0., 0., {} }, Target::Text },
    { Pid::MUSICAL_SYMBOLS_SCALE, number(u"Dynamic symbol scale", Section::Notation, .1, .1, 5.) },
    { Pid::AVOID_BARLINES, toggle(u"Avoid barlines", Section::Notation) },
    { Pid::CENTER_ON_NOTEHEAD, toggle(u"Center dynamic on notehead", Section::Notation) },
    { Pid::ANCHOR_TO_END_OF_PREVIOUS, toggle(u"Attach to end of preceding note", Section::Notation) },
    { Pid::VELO_CHANGE_SPEED, choice(u"Dynamic change speed", Section::Playback, speeds) },
    { Pid::TUNING, number(u"Note tuning (cents)", Section::Playback, 1., -200., 200.) },
    { Pid::USER_VELOCITY, number(u"Note velocity override", Section::Playback, 1., 0., 127.) },
    { Pid::TEMPO_FOLLOW_TEXT, toggle(u"Follow written tempo", Section::Playback) },
    { Pid::TEMPO, number(u"Tempo (quarter notes/min.)", Section::Playback, 1., 5., 999.) },
    { Pid::TIME_STRETCH, number(u"Fermata duration multiplier", Section::Playback, .25, .25, 20.) },
    { Pid::PAUSE, number(u"Breath or caesura pause (s)", Section::Playback, .1, 0., 30.) },
    { Pid::VELO_CHANGE_METHOD, choice(u"Hairpin velocity curve", Section::Playback, curves), Target::Spanner },
    { Pid::SINGLE_NOTE_DYNAMICS, toggle(u"Shape sustained notes", Section::Playback), Target::Spanner },
    { Pid::VOICE_ASSIGNMENT, choice(u"Apply to voices", Section::Playback, scopes), Target::Spanner },
    { Pid::BEND_START_TIME_FACTOR, number(u"Bend start (fraction of note)", Section::Playback, .05, 0., 1.), Target::Spanner },
    { Pid::BEND_END_TIME_FACTOR, number(u"Bend end (fraction of note)", Section::Playback, .05, 0., 1.), Target::Spanner },
    { Pid::GLISS_TYPE, choice(u"Slide line", Section::Notation, slideLines), Target::Spanner },
    { Pid::GLISS_STYLE, choice(u"Slide playback", Section::Playback, slideStyles), Target::Spanner },
    { Pid::GLISS_SHOW_TEXT, toggle(u"Show glissando text", Section::Notation), Target::Spanner },
    { Pid::TEXT_STYLE, { u"Text style", Section::Text, Control::Choice, 0., int(TextStyleType::DEFAULT) + 1.,
                        int(TextStyleType::TEXT_TYPES) - 1., {} }, Target::Text },
    { Pid::BEAM_MODE, choice(u"Beam mode", Section::Notation, beamModes), Target::Chord },
    { Pid::STEM_DIRECTION, choice(u"Beam direction", Section::Notation, upDown), Target::Beam },
    { Pid::BEAM_NO_SLOPE, toggle(u"Force horizontal", Section::Notation), Target::Beam },
    { Pid::GROW_LEFT, number(u"Feathering left", Section::Notation, .1, 0., 4.), Target::Beam },
    { Pid::GROW_RIGHT, number(u"Feathering right", Section::Notation, .1, 0., 4.), Target::Beam },
    { Pid::BEAM_POS, number(u"Beam height left", Section::Notation, .25, -100., 100.), Target::Beam },
    { Pid::BEAM_POS, number(u"Beam height right", Section::Notation, .25, -100., 100.), Target::Beam },
    { Pid::BEAM_CROSS_STAFF_MOVE, number(u"Move cross-staff beam", Section::Notation, 1., -16., 16.), Target::Beam },
    { Pid::OFFSET, number(u"Stem offset X", Section::Notation, .25, -100., 100.), Target::Stem },
    { Pid::OFFSET, number(u"Stem offset Y", Section::Notation, .25, -100., 100.), Target::Stem },
    { Pid::OFFSET, number(u"Flag offset X", Section::Notation, .25, -100., 100.), Target::Flag },
    { Pid::OFFSET, number(u"Flag offset Y", Section::Notation, .25, -100., 100.), Target::Flag },
    { Pid::ALIGN_WITH_OTHER_RESTS, toggle(u"Align with other rests", Section::Notation) },
    { Pid::BARLINE_SHOW_TIPS, toggle(u"Show tips", Section::Notation) },
    { Pid::BOX_AUTOSIZE, toggle(u"Automatic height", Section::Notation) },
    { Pid::CREATE_SYSTEM_HEADER, toggle(u"Create system header", Section::Notation) },
    { Pid::DIAGONAL, toggle(u"Diagonal", Section::Notation), Target::Spanner },
    { Pid::EXCLUDE_VERTICAL_ALIGN, toggle(u"Exclude from vertical alignment", Section::Notation) },
    { Pid::FRET_NUT, toggle(u"Show nut", Section::Notation) },
    { Pid::FRET_SHOW_FINGERINGS, toggle(u"Show fingerings", Section::Notation) },
    { Pid::HARMONY_DO_NOT_STACK_MODIFIERS, toggle(u"Do not stack modifiers", Section::Notation) },
    { Pid::LOCK_ASPECT_RATIO, toggle(u"Lock aspect ratio", Section::Notation) },
    { Pid::LINE_VISIBLE, toggle(u"Show line", Section::Notation), Target::Spanner },
    { Pid::MARKER_CENTER_ON_SYMBOL, toggle(u"Center on symbol", Section::Notation) },
    { Pid::MMREST_NUMBER_VISIBLE, toggle(u"Show number", Section::Notation) },
    { Pid::NUMBERS_ONLY, toggle(u"Numbers only", Section::Notation), Target::Spanner },
    { Pid::PLAY_REPEATS, toggle(u"Play repeats", Section::Notation) },
    { Pid::SIZE_IS_SPATIUM, toggle(u"Scale with staff size", Section::Notation) },
    { Pid::SNAP_TO_DYNAMICS, toggle(u"Snap to dynamics", Section::Notation) },
    { Pid::STAFF_GEN_CLEF, toggle(u"Generate clefs", Section::Notation) },
    { Pid::STAFF_GEN_KEYSIG, toggle(u"Generate key signatures", Section::Notation) },
    { Pid::STAFF_GEN_TIMESIG, toggle(u"Generate time signatures", Section::Notation) },
    { Pid::STAFF_INVISIBLE, toggle(u"Invisible staff", Section::Notation) },
    { Pid::STAFF_SHOW_BARLINES, toggle(u"Show barlines", Section::Notation) },
    { Pid::STAFF_SHOW_LEDGERLINES, toggle(u"Show ledger lines", Section::Notation) },
    { Pid::STAFF_STEMLESS, toggle(u"Stemless staff", Section::Notation) },
    { Pid::START_ON_UPPER_NOTE, toggle(u"Start on upper note", Section::Notation) },
    { Pid::START_WITH_LONG_NAMES, toggle(u"Start with long instrument names", Section::Notation) },
    { Pid::START_WITH_MEASURE_ONE, toggle(u"Restart measure numbering", Section::Notation) },
    { Pid::AUTOSCALE, toggle(u"Auto scale", Section::Notation) },
    { Pid::BRACKET_RIGHT_SIDE, toggle(u"Right bracket", Section::Notation) },
    { Pid::IMAGE_WIDTH, number(u"Image width", Section::Notation, .1, 0.1, 1000) },
    { Pid::IMAGE_HEIGHT, number(u"Image height", Section::Notation, .1, 0.1, 1000) },
    { Pid::BOX_HEIGHT, number(u"Frame height", Section::Notation, .5, 0, 500) },
    { Pid::BOX_WIDTH, number(u"Frame width", Section::Notation, .5, 0, 500) },
    { Pid::TOP_MARGIN, number(u"Top margin", Section::Notation, .5, 0, 100) },
    { Pid::BOTTOM_MARGIN, number(u"Bottom margin", Section::Notation, .5, 0, 100) },
    { Pid::LEFT_MARGIN, number(u"Left margin", Section::Notation, .5, 0, 100) },
    { Pid::RIGHT_MARGIN, number(u"Right margin", Section::Notation, .5, 0, 100) },
    { Pid::TOP_GAP, number(u"Top gap", Section::Notation, .5, 0, 100) },
    { Pid::BOTTOM_GAP, number(u"Bottom gap", Section::Notation, .5, 0, 100) },
    { Pid::STAFF_LINES, number(u"Staff lines", Section::Notation, 1, 1, 12) },
    { Pid::LINE_DISTANCE, number(u"Line distance", Section::Notation, .1, .1, 10) },
    { Pid::STAFF_YOFFSET, number(u"Staff offset", Section::Notation, .25, -50, 50) },
    { Pid::SYMBOL_ANGLE, number(u"Symbol rotation", Section::Notation, 1, -360, 360) },
    { Pid::MMREST_NUMBER_OFFSET, number(u"Number offset", Section::Notation, .25, -50, 50) },
    { Pid::MEASURE_REPEAT_NUMBER_POS, number(u"Repeat number position", Section::Notation, .25, -50, 50) },
    { Pid::GAP_BETWEEN_TEXT_AND_LINE, number(u"Text gap", Section::Notation, .1, 0, 20), Target::Spanner },
    { Pid::BEGIN_HOOK_HEIGHT, number(u"Start hook height", Section::Notation, .1, -20, 20), Target::Spanner },
    { Pid::END_HOOK_HEIGHT, number(u"End hook height", Section::Notation, .1, -20, 20), Target::Spanner },
    { Pid::DASH_LINE_LEN, number(u"Dash length", Section::Notation, .1, .1, 50), Target::Spanner },
    { Pid::DASH_GAP_LEN, number(u"Dash spacing", Section::Notation, .1, .1, 50), Target::Spanner },
    { Pid::FRET_FRAME_DIAGRAM_SCALE, number(u"Diagram scale", Section::Notation, .1, .1, 5) },
    { Pid::FRET_FRAME_TEXT_SCALE, number(u"Text scale", Section::Notation, .1, .1, 5) },
    { Pid::FRET_FRAME_CHORDS_PER_ROW, number(u"Chords per row", Section::Notation, 1, 1, 32) },
    { Pid::FRET_FRAME_COLUMN_GAP, number(u"Column gap", Section::Notation, .1, 0, 50) },
    { Pid::FRET_FRAME_ROW_GAP, number(u"Row gap", Section::Notation, .1, 0, 50) },
    { Pid::FRET_FRETS, number(u"Frets", Section::Notation, 1, 1, 24) },
    { Pid::FRET_STRINGS, number(u"Strings", Section::Notation, 1, 1, 12) },
    { Pid::FRET_OFFSET, number(u"Fret offset", Section::Notation, 1, 0, 24) },
    { Pid::HARMONY_BASS_SCALE, number(u"Bass note scale", Section::Notation, .1, .1, 5) },
    { Pid::STEP_OFFSET, number(u"Step offset", Section::Notation, 1, -50, 50) },
    { Pid::REPEAT_COUNT, number(u"Repeat count", Section::Notation, 1, 2, 100) },
    { Pid::TEMPO_CHANGE_FACTOR, number(u"Tempo change factor", Section::Notation, .05, .05, 5), Target::Spanner },
    { Pid::VERSE, number(u"Verse index", Section::Notation, 1, 0, 99) },
    { Pid::Z, number(u"Stacking order", Section::General, 1, -10000, 10000) },
    { Pid::BEGIN_TEXT, { u"Start text", Section::Notation, Control::Text, 0., 0., 0., {} }, Target::Spanner },
    { Pid::END_TEXT, { u"End text", Section::Notation, Control::Text, 0., 0., 0., {} }, Target::Spanner },
    { Pid::CONTINUE_TEXT, { u"Continuation text", Section::Notation, Control::Text, 0., 0., 0., {} }, Target::Spanner },
    { Pid::GLISS_TEXT, { u"Glissando text", Section::Notation, Control::Text, 0., 0., 0., {} }, Target::Spanner },
    { Pid::JUMP_TO, { u"Jump to", Section::Notation, Control::Text, 0., 0., 0., {} } },
    { Pid::PLAY_UNTIL, { u"Play until", Section::Notation, Control::Text, 0., 0., 0., {} } },
    { Pid::CONTINUE_AT, { u"Continue at", Section::Notation, Control::Text, 0., 0., 0., {} } },
    { Pid::LABEL, { u"Marker label", Section::Notation, Control::Text, 0., 0., 0., {} } },
    { Pid::CENTER_BETWEEN_STAVES, choice(u"Center between staves", Section::Notation, autoOnOff) },
    { Pid::ORNAMENT_SHOW_CUE_NOTE, choice(u"Show ornament cue note", Section::Notation, autoOnOff) },
    { Pid::IMAGE_FRAMED, toggle(u"Frame image", Section::Notation) },
    { Pid::TEXT_SIZE_SPATIUM_DEPENDENT, toggle(u"Scale text with staff", Section::Notation) },
    { Pid::HARMONY_VOICE_LITERAL, toggle(u"Literal chord voicing", Section::Notation) },
    { Pid::CHORD_LINE_STRAIGHT, toggle(u"Straight chord line", Section::Notation) },
    { Pid::CHORD_LINE_WAVY, toggle(u"Wavy chord line", Section::Notation) },
    { Pid::FIRST_SYSTEM_INDENTATION, toggle(u"Indent first system", Section::Notation) },
    { Pid::STAFF_CUTAWAY, toggle(u"Cutaway staff", Section::Notation) },
    { Pid::STAFF_HIDE_SYSTEM_BARLINE, toggle(u"Hide system barline", Section::Notation) },
    { Pid::STAFF_BARLINE_SPAN, toggle(u"Extend barline to next staff", Section::Notation) },
    { Pid::CAPO_GENERATE_TEXT, toggle(u"Automatic capo text", Section::Notation) },
    { Pid::HARP_IS_DIAGRAM, toggle(u"Harp pedal diagram", Section::Notation) },
    { Pid::PLAYBACK_VOICE1, toggle(u"Play voice 1", Section::Notation) },
    { Pid::PLAYBACK_VOICE2, toggle(u"Play voice 2", Section::Notation) },
    { Pid::PLAYBACK_VOICE3, toggle(u"Play voice 3", Section::Notation) },
    { Pid::PLAYBACK_VOICE4, toggle(u"Play voice 4", Section::Notation) },
    { Pid::BEND_TARGET_TIME_FACTOR, number(u"Bend target time", Section::Notation, .05, 0, 1) },
    { Pid::MAG, number(u"Magnification", Section::Notation, .05, .1, 10) },
    { Pid::MUSIC_SYMBOL_SIZE, number(u"Music symbol size", Section::Notation, .05, .1, 10) },
    { Pid::SYMBOLS_SIZE, number(u"Symbol scale", Section::Notation, .05, .1, 10) },
    { Pid::SPACE, number(u"Spacer height (sp)", Section::Notation, .25, 0, 200) },
    { Pid::BRACKET_HOOK_LEN, number(u"Bracket hook length (sp)", Section::Notation, .1, 0, 20) },
    { Pid::PADDING_TO_NOTATION_ABOVE, number(u"Padding above notation (sp)", Section::Notation, .25, 0, 100) },
    { Pid::PADDING_TO_NOTATION_BELOW, number(u"Padding below notation (sp)", Section::Notation, .25, 0, 100) },
    { Pid::ARP_USER_LEN1, number(u"Arpeggio extension above", Section::Notation, .1, -20, 20) },
    { Pid::ARP_USER_LEN2, number(u"Arpeggio extension below", Section::Notation, .1, -20, 20) },
    { Pid::MIN_LENGTH, number(u"Minimum line length (sp)", Section::Notation, .1, 0, 100), Target::Spanner },
    { Pid::BEGIN_FILLED_ARROW_HEIGHT, number(u"Begin filled arrow height", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::BEGIN_FILLED_ARROW_WIDTH, number(u"Begin filled arrow width", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::BEGIN_LINE_ARROW_HEIGHT, number(u"Begin line arrow height", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::BEGIN_LINE_ARROW_WIDTH, number(u"Begin line arrow width", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::END_FILLED_ARROW_HEIGHT, number(u"End filled arrow height", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::END_FILLED_ARROW_WIDTH, number(u"End filled arrow width", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::END_LINE_ARROW_HEIGHT, number(u"End line arrow height", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::END_LINE_ARROW_WIDTH, number(u"End line arrow width", Section::Notation, .05, .05, 10), Target::Spanner },
    { Pid::POSITION_LINKED_TO_MASTER, toggle(u"Position", Section::General) },
    { Pid::APPEARANCE_LINKED_TO_MASTER, toggle(u"Style/appearance", Section::General) },
    { Pid::TEXT_LINKED_TO_MASTER, toggle(u"Text", Section::General), Target::Text },
    { Pid::EXCLUDE_FROM_OTHER_PARTS, toggle(u"Exclude from parts", Section::General) },
    { Pid::USER_STRETCH, number(u"Measure width", Section::General, 10., 10., 400.), Target::Measure },
    { Pid::OFFSET, number(u"Horizontal offset (sp)", Section::General, .25, -100., 100.), Target::AppearanceOffset },
    { Pid::OFFSET, number(u"Vertical offset (sp)", Section::General, .25, -100., 100.), Target::AppearanceOffset },
};
static_assert(std::size(bindings) == static_cast<size_t>(ItemProperty::Reset));

EngravingItem* propertyTarget(EngravingItem* item, ItemProperty field, bool range)
{
    const auto target = bindings[static_cast<size_t>(field)].target;
    if (target == Target::Measure) {
        if (!item->isMeasure()) item = item->findAncestor(ElementType::MEASURE);
    } else if (target == Target::Segment) {
        if (!item->isSegment()) item = item->findAncestor(ElementType::SEGMENT);
    } else if (target == Target::AppearanceOffset) {
        if (item->isNote() || item->isStem() || item->isHook()) {
            auto* parent = item->parentItem();
            if (parent && parent->isChord()) item = parent;
        }
    } else if (target == Target::Tuplet && !item->isTuplet()) {
        if (range) {
            return nullptr;
        }
        const auto* chordRest = item->isNote() ? toNote(item)->chord() : item->isChordRest() ? toChordRest(item) : nullptr;
        item = chordRest ? chordRest->tuplet() : nullptr;
    } else if (target == Target::Chord) {
        if (item->isNote()) {
            item = toNote(item)->chord();
        } else if (item->isStem()) {
            item = toStem(item)->chord();
        }
        if (!item || !item->isChord() || (field == ItemProperty::StemSlash && toChord(item)->noteType() == NoteType::NORMAL)) {
            return nullptr;
        }
    } else if (target == Target::Beam && !item->isBeam()) {
        const auto* cr = item->isNote() ? toNote(item)->chord() : item->isChordRest() ? toChordRest(item) : nullptr;
        item = cr ? cr->beam() : nullptr;
    } else if (target == Target::Flag && !item->isHook()) {
        auto* chord = item->isNote() ? toNote(item)->chord() : item->isChord() ? toChord(item) : nullptr;
        item = chord ? chord->hook() : nullptr;
    } else if (target == Target::Stem && !item->isStem()) {
        const auto* chord = item->isNote() ? toNote(item)->chord() : item->isChord() ? toChord(item) : nullptr;
        item = chord ? chord->stem() : nullptr;
    } else if (target == Target::Accidental && item->isNote()) {
        item = toNote(item)->accidental();
    } else if (target == Target::Spanner && item->isSpannerSegment()) {
        item = toSpannerSegment(item)->spanner();
    }
    if (!item || (item->generated() && target != Target::Barline && target != Target::Clef && target != Target::Stem
                  && target != Target::Accidental && target != Target::Beam && target != Target::Flag)
        || (target == Target::Text && !item->isTextBase())
        || (target == Target::Clef && !item->isClef())
        || (target == Target::Barline && !item->isBarLine())) {
        return nullptr;
    }
    switch (field) {
    case ItemProperty::ExcludeVerticalAlign: return item->isFretDiagram() || item->isHarmony() ? item : nullptr;
    case ItemProperty::BeamCross: return toBeam(item)->cross() ? item : nullptr;
    case ItemProperty::PositionLinked: case ItemProperty::AppearanceLinked: case ItemProperty::TextLinked:
        return !item->score()->isMaster() && !item->isLayoutBreak() && !item->isFBox() && !item->isAccidental() && !item->isSoundFlag()
               ? item : nullptr;
    case ItemProperty::ExcludeFromParts: return item->canBeExcludedFromOtherParts() ? item : nullptr;
    case ItemProperty::TextStyle:
        return item->type() == ElementType::TEXT || item->type() == ElementType::STAFF_TEXT
               || item->type() == ElementType::SYSTEM_TEXT ? item : nullptr;
    case ItemProperty::NoteParentheses: return item->isNote() ? item : nullptr;
    case ItemProperty::StemWidth: case ItemProperty::StemLength: return item->isStem() ? item : nullptr;
    case ItemProperty::HairpinLineWidth: return item->isHairpin() ? item : nullptr;
    case ItemProperty::DynamicSymbolScale: case ItemProperty::DynamicSpeed:
        return item->isDynamic() && (field != ItemProperty::DynamicSpeed || item->getProperty(Pid::VELO_CHANGE).isValid()) ? item : nullptr;
    case ItemProperty::Tempo:
        return item->isTempoText() && !item->getProperty(Pid::TEMPO_FOLLOW_TEXT).toBool() ? item : nullptr;
    case ItemProperty::FermataStretch: return item->isFermata() ? item : nullptr;
    case ItemProperty::BreathPause: return item->isBreath() ? item : nullptr;
    case ItemProperty::VoiceScope:
        return item->isDynamic() || item->isHairpin() || item->isExpression() ? item : nullptr;
    case ItemProperty::Placement:
        return item->isTextBase() || item->isFermata() || item->isBreath() || item->isTextLineBaseSegment() ? item : nullptr;
    default: return item;
    }
}

template<typename Visitor>
void visitItems(Score* score, ItemProperty field, Visitor visit)
{
    if (!score || score->readOnly()) {
        return;
    }
    const auto& selection = score->selection();
    std::unordered_set<EngravingItem*> visited;
    for (auto* item : selection.elements()) {
        if (!item || (item->isMeasure() && field != ItemProperty::MeasureWidth)) {
            continue;
        }
        auto* target = propertyTarget(item, field, selection.isRange());
        if (target && visited.insert(target).second && !visit(target)) {
            break;
        }
    }
}

double numericProperty(ItemProperty field, const Binding& binding, const PropertyValue& value, const EngravingItem& item)
{
    switch (field) {
    case ItemProperty::BeamLeft: return value.value<PairF>().first;
    case ItemProperty::BeamRight: return value.value<PairF>().second;
    case ItemProperty::StemX: case ItemProperty::FlagX: case ItemProperty::OffsetX: case ItemProperty::AppearanceOffsetX: return value.value<PointF>().x() / item.spatium();
    case ItemProperty::StemY: case ItemProperty::FlagY: case ItemProperty::OffsetY: case ItemProperty::AppearanceOffsetY: return value.value<PointF>().y() / item.spatium();
    case ItemProperty::MeasureWidth: return value.toReal() * 100.;
    case ItemProperty::TextAlignH: return static_cast<int>(value.value<Align>().horizontal);
    case ItemProperty::TextAlignV: return static_cast<int>(value.value<Align>().vertical);
    default: break;
    }
    if (binding.fontStyleBit) {
        return (std::max(0, value.toInt()) & binding.fontStyleBit) != 0;
    }
    switch (value.type()) {
    case P_TYPE::BOOL: return value.toBool();
    case P_TYPE::SPATIUM: return value.value<Spatium>().val();
    case P_TYPE::REAL: return value.toReal();
    case P_TYPE::TEMPO: return value.value<BeatsPerSecond>().toBPM().val;
    case P_TYPE::PARENTHESES_MODE: return value.value<ParenthesesMode>() == ParenthesesMode::BOTH;
    case P_TYPE::COLOR: {
        const auto color = value.value<draw::Color>();
        return (color.red() << 16) | (color.green() << 8) | color.blue();
    }
    case P_TYPE::STRING: return 0.;
    default: return value.toInt();
    }
}

PropertyValue choiceValue(ItemProperty field, const PropertyValue& before, int value)
{
    switch (before.type()) {
    case P_TYPE::BEAM_MODE: return static_cast<BeamMode>(value);
    case P_TYPE::TEXT_STYLE: return static_cast<TextStyleType>(value);
    case P_TYPE::PLACEMENT_V: return static_cast<PlacementV>(value);
    case P_TYPE::DIRECTION_V: return static_cast<DirectionV>(value);
    case P_TYPE::DIRECTION_H: return static_cast<DirectionH>(value);
    case P_TYPE::NOTEHEAD_GROUP: return static_cast<NoteHeadGroup>(value);
    case P_TYPE::NOTEHEAD_TYPE: return static_cast<NoteHeadType>(value);
    case P_TYPE::NOTEHEAD_SCHEME: return static_cast<NoteHeadScheme>(value);
    case P_TYPE::AUTO_ON_OFF: return static_cast<AutoOnOff>(value);
    case P_TYPE::SLUR_STYLE_TYPE: return static_cast<SlurStyleType>(value);
    case P_TYPE::TIE_PLACEMENT: return static_cast<TiePlacement>(value);
    case P_TYPE::CLEF_TO_BARLINE_POS: return static_cast<ClefToBarlinePosition>(value);
    case P_TYPE::DYNAMIC_SPEED: return static_cast<DynamicSpeed>(value);
    case P_TYPE::CHANGE_METHOD: return static_cast<ChangeMethod>(value);
    case P_TYPE::VOICE_ASSIGNMENT: return static_cast<VoiceAssignment>(value);
    case P_TYPE::GLISS_TYPE: return static_cast<GlissandoType>(value);
    case P_TYPE::GLISS_STYLE: return static_cast<GlissandoStyle>(value);
    case P_TYPE::ALIGN: {
        auto alignment = before.value<Align>();
        if (field == ItemProperty::TextAlignH) {
            alignment.horizontal = static_cast<AlignH>(value);
        } else {
            alignment.vertical = static_cast<AlignV>(value);
        }
        return alignment;
    }
    default: return value;
    }
}

ItemPropertyValue collectProperty(Score* score, ItemProperty field)
{
    ItemPropertyValue result;
    Sid style = Sid::NOSTYLE;
    const auto& binding = bindings[static_cast<size_t>(field)];
    visitItems(score, field, [&](const EngravingItem* item) {
        const auto value = item->getProperty(binding.pid);
        if (!value.isValid()) {
            return true;
        }
        const double number = numericProperty(field, binding, value, *item);
        String content;
        if (value.type() == P_TYPE::STRING) {
            content = value.value<String>();
        } else if (value.type() == P_TYPE::COLOR) {
            content = String::fromStdString(value.value<draw::Color>().toString());
        }
        if (!result.supported) {
            result = { true, false, number, content };
            style = item->getPropertyStyle(binding.pid);
            result.styled = style != Sid::NOSTYLE && MStyle::valueType(style) == value.type() && value.type() != P_TYPE::POINT;
        } else {
            result.mixed = std::abs(result.number - number) > 1e-6 || result.text != content;
            result.styled = result.styled && item->getPropertyStyle(binding.pid) == style;
        }
        if (!result.modified) {
            const auto standard = item->propertyDefault(binding.pid);
            result.modified = item->propertyFlags(binding.pid) == PropertyFlags::UNSTYLED
                              || (standard.isValid() && standard != value);
        }
        return !result.mixed;
    });
    return result;
}

PropertyValue adjustedValue(ItemProperty field, const Binding& binding, const ItemPropertyValue& aggregate,
                            const PropertyValue& before, double change, std::optional<int> choice, const EngravingItem& item)
{
    const auto& spec = binding.spec;
    switch (spec.control) {
    case Control::Toggle: {
        const bool enabled = choice ? *choice != 0 : aggregate.mixed || aggregate.number == 0.;
        if (binding.fontStyleBit) {
            const int mask = std::max(0, before.toInt());
            return enabled ? mask | binding.fontStyleBit : mask & ~binding.fontStyleBit;
        }
        if (field == ItemProperty::NoteParentheses) {
            return enabled ? ParenthesesMode::BOTH : ParenthesesMode::NONE;
        }
        return enabled;
    }
    case Control::Number: {
        const double oldValue = numericProperty(field, binding, before, item);
        double next = std::clamp(oldValue + change, spec.minimum, spec.maximum);
        if (field == ItemProperty::BendStart) {
            next = std::min(next, item.getProperty(Pid::BEND_END_TIME_FACTOR).toReal());
        } else if (field == ItemProperty::BendEnd) {
            next = std::max(next, item.getProperty(Pid::BEND_START_TIME_FACTOR).toReal());
        }
        if (field == ItemProperty::MeasureWidth) return next / 100.;
        if (binding.pid == Pid::BEAM_POS) {
            auto pos = before.value<PairF>();
            if (item.getProperty(Pid::BEAM_NO_SLOPE).toBool()) {
                pos.first = pos.second = next;
            } else if (field == ItemProperty::BeamLeft) {
                pos.first = next;
            } else {
                pos.second = next;
            }
            return PropertyValue::fromValue(pos);
        }
        switch (before.type()) {
        case P_TYPE::POINT: {
            auto point = before.value<PointF>();
            if (field == ItemProperty::OffsetX || field == ItemProperty::AppearanceOffsetX || field == ItemProperty::StemX || field == ItemProperty::FlagX) {
                point.setX(next * item.spatium());
            } else {
                point.setY(next * item.spatium());
            }
            return point;
        }
        case P_TYPE::SPATIUM: return Spatium(next);
        case P_TYPE::REAL: return next;
        case P_TYPE::TEMPO: return BeatsPerSecond::fromBPM(BeatsPerMinute(next));
        default: return static_cast<int>(next);
        }
    }
    case Control::Choice: {
        if (choice) {
            return choiceValue(field, before, *choice);
        }
        const double next = aggregate.mixed || aggregate.number < spec.minimum || aggregate.number >= spec.maximum
                            ? spec.minimum : aggregate.number + 1.;
        return choiceValue(field, before, static_cast<int>(next));
    }
    case Control::Color: {
        const auto rgb = static_cast<unsigned>(change);
        const auto alpha = before.value<draw::Color>().alpha();
        return draw::Color((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u, alpha);
    }
    case Control::Text: return {};
    }
    return {};
}

struct PropertyChange {
    EngravingItem* item;
    PropertyValue value;
};

void rememberTextFormatting(EngravingItem& item)
{
    // Applying a text style replaces character formatting as well as element properties.
    for (auto* linked : item.linkListForPropertyPropagation()) {
        if (linked == &item || (linked->isEngravingItem()
                               && item.propertyPropagation(toEngravingItem(linked), Pid::TEXT_STYLE) == PropertyPropagation::PROPAGATE)) {
            linked->undoPushProperty(Pid::TEXT);
        }
    }
}

void applyChanges(Pid pid, const std::vector<PropertyChange>& changes)
{
    for (const auto& change : changes) {
        if (change.item->getProperty(pid) != change.value) {
            if (pid == Pid::TEXT_STYLE) {
                rememberTextFormatting(*change.item);
            }
            if (pid == Pid::BEAM_POS) {
                change.item->undoChangeProperty(Pid::USER_MODIFIED, true);
            }
            const auto flags = change.item->propertyFlags(pid);
            change.item->undoChangeProperty(pid, change.value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
        }
    }
}
}

const ItemPropertySpec& itemPropertySpec(ItemProperty property)
{
    return bindings[static_cast<size_t>(property)].spec;
}

String ScoreSession::itemPropertyChoice(ItemProperty property, int value) const
{
    const auto& spec = itemPropertySpec(property);
    if (property == ItemProperty::TextStyle && value >= int(TextStyleType::DEFAULT) && value < int(TextStyleType::TEXT_TYPES)) {
        const auto style = static_cast<TextStyleType>(value);
        return m_score ? m_score->getTextStyleUserName(style).translated() : TConv::translatedUserName(style);
    }
    if (value < spec.minimum || value > spec.maximum) {
        return u"Custom";
    }
    switch (property) {
    case ItemProperty::NoteHead: return TConv::translatedUserName(static_cast<NoteHeadGroup>(value));
    case ItemProperty::NoteHeadType: return TConv::translatedUserName(static_cast<NoteHeadType>(value));
    case ItemProperty::NoteHeadScheme: return TConv::translatedUserName(static_cast<NoteHeadScheme>(value));
    default: return spec.choices[static_cast<size_t>(value)];
    }
}

ItemPropertyValue ScoreSession::itemProperty(ItemProperty field) const
{
    return field == ItemProperty::Reset ? ItemPropertyValue() : collectProperty(m_score, field);
}

ItemPropertyValues ScoreSession::itemProperties() const
{
    ItemPropertyValues result;
    for (size_t i = 0; i < result.size(); ++i) {
        result[i] = collectProperty(m_score, static_cast<ItemProperty>(i));
    }
    return result;
}

String ScoreSession::inspectorHeadGlyph(int group) const
{
    if (!m_score || group < 0 || group > int(NoteHeadGroup::HEAD_HEAVY_CROSS_HAT)) {
        return {};
    }
    const auto type = group == int(NoteHeadGroup::HEAD_BREVIS_ALT) ? NoteHeadType::HEAD_BREVIS : NoteHeadType::HEAD_QUARTER;
    return String::fromUcs4(Smufl::smuflCode(Note::noteHead(0, NoteHeadGroup(group), type)));
}

void ScoreSession::saveItemStyle(ItemProperty field)
{
    if (!canChangeLayout() || field >= ItemProperty::PositionLinked || itemProperty(field).mixed) {
        return;
    }
    const auto pid = bindings[size_t(field)].pid;
    Sid style = Sid::NOSTYLE;
    PropertyValue value;
    std::vector<EngravingItem*> items;
    bool compatible = true;
    visitItems(m_score, field, [&](EngravingItem* item) {
        auto current = item->getProperty(pid);
        if (!current.isValid()) {
            return true;
        }
        const auto sid = item->getPropertyStyle(pid);
        if (sid == Sid::NOSTYLE || (style != Sid::NOSTYLE && (sid != style || current != value))
            || MStyle::valueType(sid) != current.type() || current.type() == P_TYPE::POINT) {
            compatible = false;
            return false;
        }
        items.push_back(item);
        value = current;
        style = sid;
        return true;
    });
    if (compatible && !items.empty()) {
        edit("Save as default style for this score", [&] {
            m_score->undoChangeStyleVal(style, value);
            for (auto* item : items) {
                item->undoResetProperty(pid);
            }
        });
    }
}

void ScoreSession::resetItemProperty(ItemProperty field)
{
    if (field >= ItemProperty::PositionLinked) {
        return;
    }
    if (field == ItemProperty::NoteParentheses) {
        changeItemProperty(field, 0., 0);
        return;
    }
    const auto& binding = bindings[size_t(field)];
    const auto pid = binding.pid == Pid::BEAM_POS ? Pid::USER_MODIFIED : binding.pid;
    std::vector<EngravingItem*> targets;
    std::vector<PropertyChange> components;
    visitItems(m_score, field, [&](EngravingItem* item) {
        const auto before = item->getProperty(pid);
        if (!before.isValid()) {
            return true;
        }
        const auto standard = item->propertyDefault(pid);
        if (!standard.isValid() || before == standard) {
            return true;
        }
        // Horizontal and vertical editors share a single engraving property.
        if (pid == Pid::OFFSET || pid == Pid::ALIGN) {
            const auto number = numericProperty(field, binding, standard, *item);
            const auto after = pid == Pid::ALIGN ? choiceValue(field, before, int(number))
                               : adjustedValue(field, binding, {}, before, number - numericProperty(field, binding, before, *item), {}, *item);
            if (after != before) {
                components.push_back({ item, after });
            }
        } else if (!binding.fontStyleBit) {
            targets.push_back(item);
        }
        return true;
    });
    if (!targets.empty() || !components.empty()) {
        edit("Reset property", [&] {
            applyChanges(pid, components);
            for (auto* item : targets) {
                if (pid == Pid::TEXT_STYLE) {
                    rememberTextFormatting(*item);
                }
                item->undoResetProperty(pid);
            }
        });
    }
}


bool ScoreSession::arrangeSelectedItems(int mode)
{
    if (mode < 0 || mode > 3 || !canChangeLayout()) return false;
    std::map<Page*, std::vector<EngravingItem*>> selected;
    visitItems(m_score, ItemProperty::Z, [&](EngravingItem* item) {
        if (auto* page = item->findAncestor(ElementType::PAGE); page && item->getProperty(Pid::Z).isValid())
            selected[toPage(page)].push_back(item);
        return true;
    });
    std::vector<PropertyChange> changes;
    constexpr int low = -std::numeric_limits<int>::max() + 50;
    constexpr int high = std::numeric_limits<int>::max() - 50;
    for (const auto& [page, group] : selected) {
        if (group.empty()) continue;
        RectF region = group.front()->pageBoundingRect();
        int minZ = group.front()->z(), maxZ = minZ;
        for (const auto* item : group) {
            region |= item->pageBoundingRect();
            minZ = std::min(minZ, item->z());
            maxZ = std::max(maxZ, item->z());
        }
        const bool forwards = mode == 0 || mode == 1;
        const bool absolute = mode == 1 || mode == 3;
        const auto objects = absolute || !region.isValid() ? page->elements() : page->items(region);
        int candidate = forwards ? maxZ : minZ;
        bool found = false;
        for (const auto* item : objects) {
            if (!item || item->z() < low || item->z() > high
                || std::find(group.begin(), group.end(), item) != group.end()) continue;
            const int z = item->z();
            if (forwards ? z > maxZ : z < minZ) {
                if (!found || (absolute ? (forwards ? z > candidate : z < candidate)
                                         : (forwards ? z < candidate : z > candidate))) {
                    candidate = z;
                    found = true;
                }
            }
        }
        if (!found && absolute) continue;
        const int next = int(std::clamp(int64_t(candidate) + (forwards ? 50 : -50), int64_t(low), int64_t(high)));
        for (auto* item : group) if (item->z() != next) changes.push_back({ item, next });
    }
    return !changes.empty() && edit("Arrange elements", [&] { applyChanges(Pid::Z, changes); });
}

bool ScoreSession::setBeamFeathering(int mode)
{
    if (mode < 0 || mode > 2 || !canChangeLayout()) return false;
    std::vector<PropertyChange> left, right;
    visitItems(m_score, ItemProperty::BeamGrowLeft, [&](EngravingItem* item) {
        if (item->getProperty(Pid::GROW_LEFT).isValid() && item->getProperty(Pid::GROW_RIGHT).isValid()) {
            left.push_back({ item, mode == 2 ? 0. : 1. });
            right.push_back({ item, mode == 1 ? 0. : 1. });
        }
        return true;
    });
    return !left.empty() && edit("Feather beam", [&] { applyChanges(Pid::GROW_LEFT, left); applyChanges(Pid::GROW_RIGHT, right); });
}

void ScoreSession::changeItemProperty(ItemProperty field, double change, std::optional<int> choice)
{
    if (!std::isfinite(change)) {
        return;
    }
    if (field == ItemProperty::Reset) {
        std::unordered_map<EngravingItem*, std::unordered_set<Pid>> registered;
        std::vector<std::pair<EngravingItem*, Pid>> reset;
        std::list<Note*> parentheses;
        visitItems(m_score, ItemProperty::NoteParentheses, [&](EngravingItem* item) {
            auto* note = toNote(item);
            if (note->parenthesesMode() == ParenthesesMode::BOTH || note->parenthesisInfo()) {
                parentheses.push_back(note);
            }
            return true;
        });
        for (size_t i = 0; i < std::size(bindings); ++i) {
            // Keep part membership and synchronization independent of appearance resets.
            if ((ItemProperty(i) >= ItemProperty::PositionLinked && ItemProperty(i) <= ItemProperty::ExcludeFromParts) || bindings[i].spec.control == Control::Text) {
                continue;
            }
            const auto pid = bindings[i].pid == Pid::BEAM_POS ? Pid::USER_MODIFIED : bindings[i].pid;
            if (pid == Pid::HAS_PARENTHESES) continue; // Reset actual parentheses via the score command.
            visitItems(m_score, static_cast<ItemProperty>(i), [&](EngravingItem* item) {
                if (item->getProperty(pid).isValid() && item->propertyDefault(pid).isValid() && registered[item].insert(pid).second) {
                    reset.emplace_back(item, pid);
                }
                return true;
            });
        }
        if (!reset.empty() || !parentheses.empty()) {
            edit("Reset element properties", [&] {
                if (!parentheses.empty()) m_score->cmdRemoveParenthesesFromNotes(parentheses);
                for (const auto& [item, pid] : reset) {
                    if (pid == Pid::TEXT_STYLE && item->getProperty(pid) != item->propertyDefault(pid)) {
                        rememberTextFormatting(*item);
                    }
                    item->undoResetProperty(pid);
                }
            });
        }
        return;
    }
    const auto& binding = bindings[static_cast<size_t>(field)];
    if (binding.spec.control == Control::Color && (change < 0. || change > 0xffffff)) {
        return;
    }
    if (choice && !(field == ItemProperty::NoteParentheses && (*choice == 0 || *choice == 1))
        && (binding.spec.control != Control::Choice || *choice < binding.spec.minimum || *choice > binding.spec.maximum)) {
        return;
    }
    const auto current = collectProperty(m_score, field);
    if (field == ItemProperty::NoteParentheses) {
        // The HAS_PARENTHESES flag alone does not create the left and right
        // engraving elements. Use the same undoable score commands as Studio's
        // NoteheadSettingsModel, including chord grouping and linked parts.
        const bool enabled = choice ? *choice != 0 : current.mixed || current.number == 0.;
        std::list<Note*> notes;
        bool needsChange = false;
        visitItems(m_score, field, [&](EngravingItem* item) {
            auto* note = toNote(item);
            notes.push_back(note);
            needsChange |= (note->parenthesesMode() == ParenthesesMode::BOTH) != enabled
                           || bool(note->parenthesisInfo()) != enabled;
            return true;
        });
        if (needsChange && !notes.empty()) {
            edit(enabled ? "Add notehead parentheses" : "Remove notehead parentheses", [&] {
                if (enabled) m_score->cmdAddParenthesesToNotes(notes);
                else m_score->cmdRemoveParenthesesFromNotes(notes);
            });
        }
        return;
    }
    std::vector<PropertyChange> changes;
    visitItems(m_score, field, [&](EngravingItem* item) {
        const auto before = item->getProperty(binding.pid);
        if (before.isValid()) {
            auto after = adjustedValue(field, binding, current, before, change, choice, *item);
            if (after.isValid() && before != after) {
                changes.push_back({ item, std::move(after) });
            }
        }
        return true;
    });
    if (!changes.empty()) {
        edit("Edit element properties", [&] { applyChanges(binding.pid, changes); });
    }
}

bool ScoreSession::changeItemPropertyText(ItemProperty field, const String& text)
{
    if (field == ItemProperty::Reset) {
        return false;
    }
    auto input = text.trimmed();
    const auto& binding = bindings[static_cast<size_t>(field)];
    if (binding.spec.control == Control::Number) {
        const auto bytes = input.replace(u',', u'.').toStdString();
        char* end = nullptr;
        const double number = std::strtod(bytes.c_str(), &end);
        if (bytes.empty() || end != bytes.c_str() + bytes.size() || !std::isfinite(number)
            || number < binding.spec.minimum || number > binding.spec.maximum
            || ((field == ItemProperty::Velocity || field == ItemProperty::NoteVelocity || field == ItemProperty::VelocityChange
                 || field == ItemProperty::AccidentalOrder || field == ItemProperty::CapoFret || field == ItemProperty::BarlineFrom
                 || field == ItemProperty::BarlineTo || field == ItemProperty::FrameRound || field == ItemProperty::BeamCross || field == ItemProperty::Z) && std::trunc(number) != number)) {
            return false;
        }
        std::vector<PropertyChange> changes;
        bool supported = false;
        visitItems(m_score, field, [&](EngravingItem* item) {
            const auto before = item->getProperty(binding.pid);
            if (before.isValid()) {
                supported = true;
                const auto delta = number - numericProperty(field, binding, before, *item);
                auto after = adjustedValue(field, binding, {}, before, delta, {}, *item);
                if (after.isValid() && before != after) {
                    changes.push_back({ item, std::move(after) });
                }
            }
            return true;
        });
        if (!changes.empty()) {
            edit("Edit element properties", [&] { applyChanges(binding.pid, changes); });
        }
        return supported;
    }
    PropertyValue value;
    if (binding.spec.control == Control::Text && field != ItemProperty::FontFamily
        && field != ItemProperty::FrameFill && field != ItemProperty::FrameBorder && input.size() <= 1024) {
        value = input;
    } else if (field == ItemProperty::FontFamily && !input.empty() && input.size() <= 120) {
        value = input;
    } else if (field == ItemProperty::Color || field == ItemProperty::FrameBorder || field == ItemProperty::FrameFill) {
        if (!input.empty() && input[0] != u'#') {
            input.prepend(u'#');
        }
        const auto color = draw::Color::fromString(input);
        if (color.isValid()) {
            value = color;
        }
    }
    if (!value.isValid()) {
        return false;
    }
    const auto pid = bindings[static_cast<size_t>(field)].pid;
    std::vector<PropertyChange> changes;
    bool supported = false;
    visitItems(m_score, field, [&](EngravingItem* item) {
        const auto before = item->getProperty(pid);
        if (before.isValid()) {
            supported = true;
            if (before != value) {
                changes.push_back({ item, value });
            }
        }
        return true;
    });
    if (!changes.empty()) {
        edit("Edit element properties", [&] { applyChanges(pid, changes); });
    }
    return supported;
}
}
