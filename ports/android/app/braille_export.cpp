/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 * Qt-free adaptation of MuseScore Studio 4.7.8 braille/internal/braille.cpp.
 * Export-only bar-over-bar writer; live Braille conversion remains separate.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "score_session.h"
#include "types/string.h"
#include <map>
#include <vector>
#include <regex>



#include "containers.h"

#include "engraving/dom/accidental.h"
#include "engraving/dom/arpeggio.h"
#include "engraving/dom/articulation.h"
#include "engraving/dom/barline.h"
#include "engraving/dom/breath.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/durationtype.h"
#include "engraving/dom/dynamic.h"
#include "engraving/dom/engravingitem.h"
#include "engraving/dom/fermata.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/hairpin.h"
#include "engraving/dom/jump.h"
#include "engraving/dom/keysig.h"
#include "engraving/dom/marker.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/mmrest.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/page.h"
#include "engraving/dom/part.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/rest.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/system.h"
#include "engraving/dom/tempotext.h"
#include "engraving/dom/text.h"
#include "engraving/dom/tie.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/tuplet.h"
#include "engraving/dom/utils.h"
#include "engraving/dom/volta.h"




namespace mu::engraving {
namespace {
using muse::String;
using muse::Char;
class StringAppender {
public:
    explicit StringAppender(String& dest) : m_dest(dest) {}
    StringAppender& operator<<(const String& value) { m_dest += value; return *this; }
    StringAppender& operator<<(char16_t value) { m_dest += value; return *this; }
    void flush() {}
private:
    String& m_dest;
};
String leftJustified(String text, size_t width) {
    while (text.size() < width) text += String(Char(u' '));
    return text;
}

using muse::StringList;

//This class currently supports just a limited conversion from text to braille
//TODO: enhance it to have full support from text to UEB, including contractions
//http://www.brailleauthority.org/learn/braillebasic.pdf
//https://www.teachingvisuallyimpaired.com/uploads/1/4/1/2/14122361/ueb_braille_chart.pdf
class TextToUEBBraille
{
public:
    TextToUEBBraille();
    String braille(Char c);
    String braille(const String& text);

private:
    const String ASCII_PREFIX_CAPITAL_LETTER   = String(u",");
    const String ASCII_PREFIX_CAPITAL_WORD     = String(u",,");
    const String ASCII_PREFIX_NUMBER           = String(u"#");
    const String ASCII_END_OF_CAPITALISATION   = String(u",");
    const String ASCII_END_OF_NUMBER           = String(u";");
    std::map<String, String> textToBrailleASCII;
};

struct BrailleContext {
    std::vector<Note*> previousNote;
    std::vector<ClefType> currentClefType;
    std::vector<Key> currentKey;
};

// Braille export is implemented according to Music Braille Code 2015
// published by the Braille Authority of North America
// http://www.brailleauthority.org/music/Music_Braille_Code_2015.pdf
// This class is not thread safe.
class Braille
{
public:
    Braille(Score* s);
    bool write(String& device);

private:
    static constexpr int MAX_CHARS_PER_LINE = 40;

    Score* m_score = nullptr;
    BrailleContext m_context;

    void resetOctave(size_t stave);
    void resetOctaves();

    void credits(String& device);
    void instruments(String& device);

    /* --------------- Utils. Move these to engraving? --------------- */
    int computeInterval(Note* rootNote, Note* note, bool ignoreOctaves);
    std::vector<Slur*> slurs(ChordRest* chordRest);
    std::vector<Hairpin*> hairpins(ChordRest* chordRest);
    int notesInSlur(Slur* slur);
    bool isShortSlur(Slur* slur);
    bool isLongSlur(Slur* slur);
    bool isShortShortSlurConvergence(const std::vector<Slur*>& slurs);
    bool isLongLongSlurConvergence(const std::vector<Slur*>& slurs);
    bool hasTies(ChordRest* chordRest);
    bool ascendingChords(ClefType clefType);
    BarLine* firstBarline(Measure* measure, track_idx_t track);
    BarLine* lastBarline(Measure* measure, track_idx_t track);
    /* --------------------------------------------------------------- */


    String brailleAccidentalType(AccidentalType accidental);
    String brailleArpeggio(Arpeggio* arpeggio);
    String brailleArticulation(Articulation* articulation);
    String brailleBarline(BarLine* barline);
    String brailleBreath(Breath* breath);
    String brailleChord(Chord* chord);
    String brailleChordInterval(Note* rootNote, const std::vector<Note*>& notes, Note* note);
    String brailleChordRootNote(Chord* chord, Note* rootNote);
    String brailleClef(Clef* clef);
    String brailleDynamic(Dynamic* dynamic);
    String brailleFermata(Fermata* fermata);
    String brailleFingeringAfter(Fingering* fingering);
    String brailleGlissando(Note* note);
    String brailleGraceNoteMarking(Chord* chord);
    String brailleJump(Jump* jump);
    String brailleKeySig(KeySig* keySig);
    String brailleMarker(Marker* marker);
    String brailleMeasure(Measure* measure, int staffCount);
    String brailleMeasureRepeat(MeasureRepeat* measureRepeat);
    String brailleMMRest(MMRest* mmRest);
    String brailleNote(const String& pitchName, DurationType durationType, int dots);
    String brailleOctave(int octave);
    String brailleRest(Rest* rest);
    String brailleTempoText(TempoText* tempoText, int staffIdx);
    String brailleTie(Chord* chord);
    String brailleTie(Note* note);
    String brailleTimeSig(TimeSig* timeSig);
    String brailleTremolo(Chord* chord);
    String brailleTuplet(Tuplet* tuplet, DurationElement* el);
    String brailleVolta(Measure* measure, Volta* volta, int staffCount);

    String brailleHairpinBefore(ChordRest* chordRest, const std::vector<Hairpin*>& hairpin);
    String brailleHairpinAfter(ChordRest* chordRest, const std::vector<Hairpin*>& hairpin);
    String brailleSlurBefore(ChordRest* chordRest, const std::vector<Slur*>& slur);
    String brailleSlurAfter(ChordRest* chordRest, const std::vector<Slur*>& slur);
};

// Table 1. Page 2. Music Braille Code 2015.
#define BRAILLE_EQUALS_METRONOME        String(u"7")
#define BRAILLE_MUSICAL_HYPEN           String(u"\"")
#define BRAILLE_BARLINE                 String(u" ")
#define BRAILLE_BARLINE_BROKEN          String(u"K")
#define BRAILLE_BARLINE_DOUBLE          String(u"<K'")
#define BRAILLE_BARLINE_END             String(u"<K")
#define BRAILLE_BARLINE_DOTTED          String(u"l")

#define BRAILLE_ACC_NATURAL             String(u"*")
#define BRAILLE_ACC_SHARP               String(u"%")
#define BRAILLE_ACC_FLAT                String(u"<")
#define BRAILLE_ACC_QUARTER_STEP        String(u"@")
#define BRAILLE_ACC_3QUARTER_STEP       String(u"_")
#define BRAILLE_ACC_5QUARTER_STEP       String(u".") //extrapolated from octave marks. not sure.

// Table 2. Page 4. Music Braille Code 2015
//8th and 128th notes have the same representation in Braille
#define BRAILLE_C_8TH_128TH             String(Char(u'D'))
#define BRAILLE_D_8TH_128TH             String(Char(u'E'))
#define BRAILLE_E_8TH_128TH             String(Char(u'F'))
#define BRAILLE_F_8TH_128TH             String(Char(u'G'))
#define BRAILLE_G_8TH_128TH             String(Char(u'H'))
#define BRAILLE_A_8TH_128TH             String(Char(u'I'))
#define BRAILLE_B_8TH_128TH             String(Char(u'J'))
//64th and quarter notes have the same representation in Braille
#define BRAILLE_C_64TH_QUARTER          String(Char(u'?'))
#define BRAILLE_D_64TH_QUARTER          String(Char(u':'))
#define BRAILLE_E_64TH_QUARTER          String(Char(u'$'))
#define BRAILLE_F_64TH_QUARTER          String(Char(u']'))
#define BRAILLE_G_64TH_QUARTER          String(Char(u'\\'))
#define BRAILLE_A_64TH_QUARTER          String(Char(u'['))
#define BRAILLE_B_64TH_QUARTER          String(Char(u'W'))
//32nd and half notes have the same representation in Braille
#define BRAILLE_C_32ND_HALF             String(Char(u'N'))
#define BRAILLE_D_32ND_HALF             String(Char(u'o'))
#define BRAILLE_E_32ND_HALF             String(Char(u'p'))
#define BRAILLE_F_32ND_HALF             String(Char(u'q'))
#define BRAILLE_G_32ND_HALF             String(Char(u'r'))
#define BRAILLE_A_32ND_HALF             String(Char(u's'))
#define BRAILLE_B_32ND_HALF             String(Char(u't'))
//16th and whole notes have the same representation in Braille.
// Breve has the same representation, but with an extra suffix;
// 256th has the same representation, but with an extra prefix;
#define BRAILLE_C_16TH_WHOLE            String(Char(u'Y'))
#define BRAILLE_D_16TH_WHOLE            String(Char(u'Z'))
#define BRAILLE_E_16TH_WHOLE            String(Char(u'&'))
#define BRAILLE_F_16TH_WHOLE            String(Char(u'='))
#define BRAILLE_G_16TH_WHOLE            String(Char(u'('))
#define BRAILLE_A_16TH_WHOLE            String(Char(u'!'))
#define BRAILLE_B_16TH_WHOLE            String(Char(u')'))

#define BRAILLE_BREVE_SUFFIX            String(u"k")
#define BRAILLE_256TH_PREFIX            String(u";<1")
#define BRAILLE_DURATION_DOT            String(u"'")

// Table 3. Page 4. Music Braille Code 2015.
#define BRAILLE_BELOW_FIRST_OCTAVE      String(u"@@")
#define BRAILLE_1ST_OCTAVE              String(u"@")
#define BRAILLE_2ND_OCTAVE              String(u"^")
#define BRAILLE_3RD_OCTAVE              String(u"_")
#define BRAILLE_4TH_OCTAVE              String(u"\"")
#define BRAILLE_5TH_OCTAVE              String(u".")
#define BRAILLE_6TH_OCTAVE              String(u";")
#define BRAILLE_7TH_OCTAVE              String(u",")
#define BRAILLE_ABOVE_7TH_OCTAVE        String(u",,")

// Table 4. Page 4. Music Braille Code 2015.
#define BRAILLE_TREBLE_CLEF             String(u">/l")
#define BRAILLE_TREBLE_CLEF_15MB        String(u">/l#15")
#define BRAILLE_TREBLE_CLEF_8VB         String(u">/l#8")
#define BRAILLE_TREBLE_CLEF_8VA         String(u">/l#h")
#define BRAILLE_TREBLE_CLEF_15MA        String(u">/l#ae")
#define BRAILLE_D_TREBLE_CLEF_8VB_O     String(u">/l/l#8")
#define BRAILLE_TREBLE_CLEF_8VB_P       String(u">/l#787")
#define BRAILLE_FRENCH_VIOLINE_CLEF     String(u">/@l")
#define BRAILLE_SOPRANO_CLEF            String(u">+@l")
#define BRAILLE_MEZZO_SOPRANO_CLEF      String(u">+^l")
#define BRAILLE_ALTO_CLEF               String(u">+l")
#define BRAILLE_TENOR_CLEF              String(u">+\"l")
#define BRAILLE_BARITONE_C_CLEF         String(u">+.l")
#define BRAILLE_BASS_CLEF               String(u">#l")
#define BRAILLE_BASS_CLEF_15MB          String(u">#l#15")
#define BRAILLE_BASS_CLEF_8VB           String(u">#l#8")
#define BRAILLE_BASS_CLEF_8VA           String(u">#l#h")
#define BRAILLE_BASS_CLEF_15MA          String(u">#l#ae")
#define BRAILLE_BARITONE_F_CLEF         String(u">#_l")
#define BRAILLE_SUBBASS_CLEF            String(u">#.l")

// Table 5. Page 5. Music Braille Code 2015.
#define BRAILLE_REST_LONG               String(u"m^c^cm")
#define BRAILLE_REST_BREVE              String(u"mk")
#define BRAILLE_REST_WHOLE              String(u"m")
#define BRAILLE_REST_HALF               String(u"u")
#define BRAILLE_REST_QUARTER            String(u"v")
#define BRAILLE_REST_EIGHTH             String(u"x")
#define BRAILLE_REST_16TH               String(u"m")
#define BRAILLE_REST_32ND               String(u"u")
#define BRAILLE_REST_64TH               String(u"v")
#define BRAILLE_REST_128TH              String(u"x")
#define BRAILLE_REST_256TH              String(u";<1m")
#define BRAILLE_REST_MEASURE            String(u"m")

// Table 9. Page 7. Music Braille Code 2015.
#define BRAILLE_OCTAVE                  String(u"-")
#define BRAILLE_SECOND                  String(u"/")
#define BRAILLE_THIRD                   String(u"+")
#define BRAILLE_FOURTH                  String(u"#")
#define BRAILLE_FIFTH                   String(u"9")
#define BRAILLE_SIXTH                   String(u"0")
#define BRAILLE_SEVENTH                 String(u"3")

// Table 10. Page 7. Music Braille Code 2015
#define BRAILLE_TIE                     String(u"@c")
#define BRAILLE_TIE_CHORD               String(u".c")

// Table 11. Page 8. Music Braille Code 2015
#define BRAILLE_FULL_MEASURE_IN_ACORD   String(u"<>")
#define BRAILLE_PART_MEASURE_IN_ACORD   String(u"\"1")
#define BRAILLE_MEASURE_DIVISION        String(u".k")

// Table 13. Page 9. Music Braille Code 2015.
#define BRAILLE_SLUR_SHORT              String(u"c")
#define BRAILLE_SLUR_SHORT_CONVERGENCE  String(u",c")
#define BRAILLE_SLUR_BRACKET_START      String(u";b")
#define BRAILLE_SLUR_BRACKET_END        String(u"^2")

// Table 14. Page 10. Music Braille Code 2015
#define BRAILLE_TREMOLO_8THS            String(u"^b")
#define BRAILLE_TREMOLO_16THS           String(u"^l")
#define BRAILLE_TREMOLO_32NDS           String(u"^1")
#define BRAILLE_TREMOLO_64THS           String(u"^k")
#define BRAILLE_TREMOLO_128THS          String(u"^'")
#define BRAILLE_TREMOLO_8THS_ALT        String(u".b")
#define BRAILLE_TREMOLO_16THS_ALT       String(u".l")
#define BRAILLE_TREMOLO_32NDS_ALT       String(u".1")
#define BRAILLE_TREMOLO_64THS_ALT       String(u".k")
#define BRAILLE_TREMOLO_128THS_ALT      String(u".'")

// Table 15. Page 11. Music Braille Code 2015.
#define BRAILLE_FINGERING_OPEN          String(u"K")
#define BRAILLE_FINGERING_1ST           String(u"a")
#define BRAILLE_FINGERING_2ND           String(u"b")
#define BRAILLE_FINGERING_3RD           String(u"l")
#define BRAILLE_FINGERING_4TH           String(u"1")
#define BRAILLE_FINGERING_5TH           String(u"k")
#define BRAILLE_FINGERING_CHANGE        String(u"c")

// Table 16.A. Page 12. Music Braille Code 2015.
#define BRAILLE_GRACE_LONG              String(u"\"5")
#define BRAILLE_GRACE_SHORT             String(u"5")

// Table 16.B. Page 12. Music Braille Code 2015.
#define BRAILLE_TRILL                   String(u"6")
#define BRAILLE_TRILL_FLAT              String(u"<6")
#define BRAILLE_TRILL_SHARP             String(u"%6")
#define BRAILLE_TURN_BTWN_NOTES         String(u"4")
#define BRAILLE_TURN_NOTE               String(u",4")
#define BRAILLE_INVERTED_TURN_BTWN_NOTES String(u"4l")
#define BRAILLE_INVERTED_TURN_NOTE      String(u",4l")

// Table 16.C. Page 13. Music Braille Code 2015
#define BRAILLE_SHORT_TRILL             String(u"\"6")
#define BRAILLE_TREBLEMENT              String(u";6")
#define BRAILLE_MORDENT                 String(u"\"6l")
#define BRAILLE_PRALL_MORDENT           String(u";6l")

// Table 16.D. Page 13. Music Braille Code 2015
#define BRAILLE_GLISSANDO               String(u"@a")

// Table 16.F. Page 14. Music Braille Code 2015
#define BRAILLE_MORDENT_WITH_UPPER_FIX  String(u"4;6")
#define BRAILLE_UP_PRALL                String(u"4l;6")
#define BRAILLE_UP_MORDENT              String(u"4l;6l") //extrapolated. not sure
#define BRAILLE_DOWN_MORDENT            String(u"4;6")  //extrapolated. not sure
#define BRAILLE_PRALL_DOWN              String(u";64l")  //extrapolated. not sure
#define BRAILLE_PRALL_UP                String(u";64")   //extrapolated. not sure
#define BRAILLE_LINE_PRALL              String(u";6l4")  //extrapolated. not sure

// Table 17. Page 15.x Music Braille Code 2015
#define BRAILLE_BARLINE_START_REPEAT    String(u"<7")
#define BRAILLE_BARLINE_END_REPEAT      String(u"<2")

// Table 18. Page 15. Music Braille Code 2015
#define BRAILLE_MEASURE_REPEAT          String(u"7")

// Table 20. Page 16. Music Braille Code 2015
#define BRAILLE_SEGNO                   String(u"+ ")
#define BRAILLE_CODA                    String(u"+l ")
#define BRAILLE_FINE                    String(u">fine> ")
#define BRAILLE_TOCODA                  String(u">to coda> ")
#define BRAILLE_DA_CAPO                 String(u">d'c'> ")
#define BRAILLE_DA_CAPO_AL_FINE         String(u">d'c' al fine> ")
#define BRAILLE_DA_CAPO_AL_CODA         String(u">d'c' al coda> ")
#define BRAILLE_DAL_SEGNO_AL_CODA       String(u">d's' al coda> ")
#define BRAILLE_DAL_SEGNO_AL_FINE       String(u">d's' al fine> ")
#define BRAILLE_DAL_SEGNO               String(u">d's'> ")

// Table 21. Page 16. Music Braille Code 2015
#define BRAILLE_MUSIC_PARENTHESES       String(u",'")

// Table 22. Page 17. Music Braille Code 2015.
#define BRAILLE_ARPEGGIO_UPWARD         String(u">k")
#define BRAILLE_ARPEGGIO_DOWNWARD       String(u">kk")
#define BRAILLE_ARPEGGIO_MULTISTAVES    String(u"\"")

// Table 22.A. Page 17. Music Braille Code 2015.
#define BRAILLE_ARTIC_STACCATO          String(u"8")
#define BRAILLE_ARTIC_STACCATISSIMO     String(u",8")
#define BRAILLE_ARTIC_TENUTO_STACCATO   String(u"\"8")
#define BRAILLE_ARTIC_TENUTO            String(u"_8")
#define BRAILLE_ARTIC_ACCENT            String(u".8")
#define BRAILLE_ARTIC_MARCATO           String(u";8")
#define BRAILLE_ARTIC_REVERSED_ACCENT   String(u"@8")
#define BRAILLE_ARTIC_EXPRESSIVE_ACCENT String(u"^8")
#define BRAILLE_ARTIC_SWELL             String(u"*'")

// Table 22.2.B. Page 18. Music Braille Code 2015.
#define BRAILLE_FERMATA                 String(u"<l")
#define BRAILLE_SHORT_FERMATA           String(u"^<l")
#define BRAILLE_LONG_FERMATA            String(u";<l")
#define BRAILLE_BREATH                  String(u">1")
#define BRAILLE_CAESURA                 String(u",/")

// Table 22.C
#define BRAILLE_HAIRPIN_DIV_START       String(u">c")
#define BRAILLE_HAIRPIN_DIV_END         String(u">3")
#define BRAILLE_HAIRPIN_CONV_START      String(u">d")
#define BRAILLE_HAIRPIN_CONV_END        String(u">4")
#define BRAILLE_CRESC                   String(u">cr'")
#define BRAILLE_DESCRESC                String(u">decr'")
#define BRAILLE_DIM                     String(u">dim'")
#define BRAILLE_LV                      String(u">lvb'")
#define BRAILLE_LINE_CONT_START_1       String(u"''")
#define BRAILLE_LINE_CONT_END_1         String(u">'")
#define BRAILLE_LINE_CONT_START_2       String(u"--")
#define BRAILLE_LINE_CONT_END_2         String(u">-")

// TABLE 24.B. Page 22. Music Braille Code 2015
#define BRAILLE_DOWN_BOW                String(u"<b")
#define BRAILLE_UP_BOW                  String(u"<'")
#define BRAILLE_LEFT_HAND_PIZZICATO     String(u"_>")

TextToUEBBraille::TextToUEBBraille()
{
    textToBrailleASCII[u"a"] = String(Char(u'a'));
    textToBrailleASCII[u"b"] = String(Char(u'b'));
    textToBrailleASCII[u"c"] = String(Char(u'c'));
    textToBrailleASCII[u"d"] = String(Char(u'd'));
    textToBrailleASCII[u"e"] = String(Char(u'e'));
    textToBrailleASCII[u"f"] = String(Char(u'f'));
    textToBrailleASCII[u"g"] = String(Char(u'g'));
    textToBrailleASCII[u"h"] = String(Char(u'h'));
    textToBrailleASCII[u"i"] = String(Char(u'i'));
    textToBrailleASCII[u"j"] = String(Char(u'j'));
    textToBrailleASCII[u"k"] = String(Char(u'k'));
    textToBrailleASCII[u"l"] = String(Char(u'l'));
    textToBrailleASCII[u"m"] = String(Char(u'm'));
    textToBrailleASCII[u"n"] = String(Char(u'n'));
    textToBrailleASCII[u"o"] = String(Char(u'o'));
    textToBrailleASCII[u"p"] = String(Char(u'p'));
    textToBrailleASCII[u"q"] = String(Char(u'q'));
    textToBrailleASCII[u"r"] = String(Char(u'r'));
    textToBrailleASCII[u"s"] = String(Char(u's'));
    textToBrailleASCII[u"t"] = String(Char(u't'));
    textToBrailleASCII[u"u"] = String(Char(u'u'));
    textToBrailleASCII[u"v"] = String(Char(u'v'));
    textToBrailleASCII[u"w"] = String(Char(u'w'));
    textToBrailleASCII[u"x"] = String(Char(u'x'));
    textToBrailleASCII[u"y"] = String(Char(u'y'));
    textToBrailleASCII[u"z"] = String(Char(u'z'));

    textToBrailleASCII[u"A"] = String(Char(u'a'));
    textToBrailleASCII[u"B"] = String(Char(u'b'));
    textToBrailleASCII[u"C"] = String(Char(u'c'));
    textToBrailleASCII[u"D"] = String(Char(u'd'));
    textToBrailleASCII[u"E"] = String(Char(u'e'));
    textToBrailleASCII[u"F"] = String(Char(u'f'));
    textToBrailleASCII[u"G"] = String(Char(u'g'));
    textToBrailleASCII[u"H"] = String(Char(u'h'));
    textToBrailleASCII[u"I"] = String(Char(u'i'));
    textToBrailleASCII[u"J"] = String(Char(u'j'));
    textToBrailleASCII[u"K"] = String(Char(u'k'));
    textToBrailleASCII[u"L"] = String(Char(u'l'));
    textToBrailleASCII[u"M"] = String(Char(u'm'));
    textToBrailleASCII[u"N"] = String(Char(u'n'));
    textToBrailleASCII[u"O"] = String(Char(u'o'));
    textToBrailleASCII[u"P"] = String(Char(u'p'));
    textToBrailleASCII[u"Q"] = String(Char(u'q'));
    textToBrailleASCII[u"R"] = String(Char(u'r'));
    textToBrailleASCII[u"S"] = String(Char(u's'));
    textToBrailleASCII[u"T"] = String(Char(u't'));
    textToBrailleASCII[u"U"] = String(Char(u'u'));
    textToBrailleASCII[u"V"] = String(Char(u'v'));
    textToBrailleASCII[u"W"] = String(Char(u'w'));
    textToBrailleASCII[u"X"] = String(Char(u'x'));
    textToBrailleASCII[u"Y"] = String(Char(u'y'));
    textToBrailleASCII[u"Z"] = String(Char(u'z'));

    textToBrailleASCII[u"1"] = String(Char(u'a'));
    textToBrailleASCII[u"2"] = String(Char(u'b'));
    textToBrailleASCII[u"3"] = String(Char(u'c'));
    textToBrailleASCII[u"4"] = String(Char(u'd'));
    textToBrailleASCII[u"5"] = String(Char(u'e'));
    textToBrailleASCII[u"6"] = String(Char(u'f'));
    textToBrailleASCII[u"7"] = String(Char(u'g'));
    textToBrailleASCII[u"8"] = String(Char(u'h'));
    textToBrailleASCII[u"9"] = String(Char(u'i'));
    textToBrailleASCII[u"0"] = String(Char(u'j'));

    textToBrailleASCII[u" "] = String(Char(u' '));
    textToBrailleASCII[u","] = String(Char(u'1'));
    textToBrailleASCII[u";"] = String(Char(u'2'));
    textToBrailleASCII[u":"] = String(Char(u'3'));
    textToBrailleASCII[u"."] = String(Char(u'4'));
    textToBrailleASCII[u"!"] = String(Char(u'6'));
    textToBrailleASCII[u"("] = String(Char(u'7'));
    textToBrailleASCII[u")"] = String(Char(u'7'));
    textToBrailleASCII[u"?"] = String(Char(u'8'));
    textToBrailleASCII[u"="] = u"\"7";
    textToBrailleASCII[u"\n"] = String(Char(u'\n'));
    textToBrailleASCII[u"©"] = u"~c";
    textToBrailleASCII[u"-"] = u"-";
    textToBrailleASCII[u"*"] = u"99";

    // Appendix B: Foreign language signs. Page 31.
    // https://www.ukaaf.org/wp-content/uploads/B017-Braille-Music-and-Unified-English-Braille.pdf
    textToBrailleASCII[u"ç"] = u"&";
    textToBrailleASCII[u"é"] = u"=";
    textToBrailleASCII[u"à"] = u"(";
    textToBrailleASCII[u"è"] = u"!";
    textToBrailleASCII[u"ù"] = u")";
    textToBrailleASCII[u"â"] = u"*";
    textToBrailleASCII[u"ê"] = u"<";
    textToBrailleASCII[u"î"] = u"%";
    textToBrailleASCII[u"ô"] = u"?";
    textToBrailleASCII[u"û"] = u":";
    textToBrailleASCII[u"ë"] = u"$";
    textToBrailleASCII[u"ï"] = u"]";
    textToBrailleASCII[u"ü"] = u"\\";
    textToBrailleASCII[u"œ"] = u"[";
    textToBrailleASCII[u"ß"] = u"!";
    textToBrailleASCII[u"ö"] = u"[";
    textToBrailleASCII[u"ä"] = u">";
    textToBrailleASCII[u"ì"] = u"/";
    textToBrailleASCII[u"ò"] = u"+";
    textToBrailleASCII[u"á"] = u"(";
    textToBrailleASCII[u"ú"] = u")";
    textToBrailleASCII[u"ñ"] = u"]";
    textToBrailleASCII[u"í"] = u"/";
    textToBrailleASCII[u"ó"] = u"+";

    // dynamics symbols
    textToBrailleASCII[Char(0xE520)] = u"p";
    textToBrailleASCII[Char(0xE521)] = u"m";
    textToBrailleASCII[Char(0xE522)] = u"f";
    textToBrailleASCII[Char(0xE523)] = u"r";
    textToBrailleASCII[Char(0xE524)] = u"s";
    textToBrailleASCII[Char(0xE525)] = u"z";
    textToBrailleASCII[Char(0xE526)] = u"n";
}

String TextToUEBBraille::braille(Char c)
{
    if (textToBrailleASCII.contains(String(c))) {
        return String(textToBrailleASCII[String(c)]);
    }
    return String(c);
}

String TextToUEBBraille::braille(const String& text)
{
    String buffer, t, p;
    StringAppender rez(buffer), tmp(t);
    Char prev;

    for (Char c : text.toStdU16String()) {
        if (prev.isDigit() && c.isLetter()) {
            rez << ASCII_END_OF_NUMBER;
        }

        if (prev.isLetter() && prev.toLower() != prev && (!c.isLetter() || c.toUpper() != c)) {
            tmp.flush();
            rez << p << t;
            t.clear();
            p.clear();
        }

        if (c.isLetter()) {
            if (c.toLower() != c) {
                if (prev.isLetter() && prev.toLower() != prev) {
                    p = ASCII_PREFIX_CAPITAL_WORD;
                } else {
                    p = ASCII_PREFIX_CAPITAL_LETTER;
                }
                tmp << braille(c);
            } else {
                rez << braille(c);
            }
        } else if (c.isDigit()) {
            if (!prev.isDigit()) {
                rez << ASCII_PREFIX_NUMBER;
            }
            rez << braille(c);
        } else {
            rez << braille(c);
        }
        prev = c;
    }

    tmp.flush();
    rez << p << t;
    t.clear();
    p.clear();

    return buffer;
}

Braille::Braille(Score* s)
{
    m_score = s;
    for (size_t i = 0; i < m_score->staves().size(); ++i) {
        m_context.previousNote.push_back(nullptr);
        m_context.currentClefType.push_back(ClefType::INVALID);
        m_context.currentKey.push_back(Key::INVALID);
    }
}

bool Braille::write(String& device)
{
    credits(device);
    instruments(device);
    size_t nrStaves = m_score->staves().size();
    std::vector<String> measureBraille(nrStaves);
    std::vector<String> line(nrStaves + 1);
    std::vector<String> lyrics(nrStaves + 1);
    size_t currentLineLength = 0;
    size_t currentMeasureMaxLength = 0;
    bool measureAboveMax = false;

    for (MeasureBase* mb = m_score->measures()->first(); mb != nullptr;) {
        if (!mb->isMeasure()) {
            mb = mb->next();
            continue;
        }
        currentMeasureMaxLength = 0;
        const bool firstOnLine = currentLineLength == 0;
        const auto previousContext = m_context;
        Measure* m = toMeasure(mb);
        // if we are at the beginning of the line
        // we write the measure number
        if (currentLineLength == 0) {
            TextToUEBBraille textToBraille;
            String measureNumber = textToBraille.braille(String::number(m->no() + 1)).remove(0, 1) + u" ";
            int measureNumberLen = measureNumber.size();
            line[0] += measureNumber;
            for (size_t i = 1; i < nrStaves; i++) {
                line[i] += leftJustified(String(), measureNumberLen);
            }
            currentLineLength += measureNumberLen;
        }

        if (m->hasMMRest() && m_score->style().styleB(Sid::createMultiMeasureRests)) {
            mb = m = m->mmRest();
        }

        for (size_t i = 0; i < nrStaves; ++i) {
            measureBraille[i] = brailleMeasure(m, static_cast<int>(i));

            if (measureBraille[i].size() > currentMeasureMaxLength) {
                currentMeasureMaxLength = measureBraille[i].size();
            }
        }

        // TODO handle better the case when the size of the current measure
        // by itself is larger than the MAX_CHARS_PER_LINE. The measure will
        // have to be split on multiple lines based on specific rules
        if ((currentMeasureMaxLength + currentLineLength > MAX_CHARS_PER_LINE) && !measureAboveMax && !firstOnLine) {
            StringAppender out(device);
            for (size_t i = 0; i < nrStaves; ++i) {
                out << line[i] << u'\n';
                line[i] = String();
            }
            out.flush();
            currentLineLength = 0;
            // We need to re-render the current measure
            // as it will be on a new line.
            m_context = previousContext;
            resetOctaves();
            continue;
        }

        measureAboveMax = currentMeasureMaxLength + currentLineLength > MAX_CHARS_PER_LINE;
        currentLineLength += currentMeasureMaxLength;
        for (size_t i = 0; i < nrStaves; ++i) {
            line[i] += leftJustified(measureBraille[i], currentMeasureMaxLength);
            measureBraille[i] = String();
        }

        if (measureAboveMax || m->sectionBreak()) {
            StringAppender out(device);
            for (size_t i = 0; i < nrStaves; ++i) {
                out << line[i] << u'\n';
                if (!lyrics[i].isEmpty()) {
                    out << lyrics[i] << u'\n';
                }
                line[i] = lyrics[i] = String();
            }
            currentLineLength = 0;
            // 3.2.1. Page 53. Music Braille Code 2015.
            // The octave is always marked for the first note of a braille line
            resetOctaves();
            measureAboveMax = false;
            if (m->sectionBreak()) {
                out << u'\n';
            }
            out.flush();
        }
        mb = mb->next();
    }

    // Write the last measures
    StringAppender out(device);
    for (size_t i = 0; i < nrStaves; ++i) {
        out << line[i] << u'\n';
        line[i] = String();
    }
    out.flush();

    return true;
}

void Braille::resetOctave(size_t stave)
{
    m_context.previousNote[stave]  = nullptr;
}

void Braille::resetOctaves()
{
    for (size_t i = 0; i < m_score->staves().size(); ++i) {
        resetOctave(i);
    }
}

void Braille::credits(String& device)
{
    StringAppender out(device);
    // find the vboxes in every page and write their elements as credit-words
    for (const auto page : m_score->pages()) {
        for (const auto system : page->systems()) {
            for (const auto mb : system->measures()) {
                if (mb->isVBox()) {
                    for (const EngravingItem* element : mb->el()) {
                        if (element->isText()) {
                            const Text* text = toText(element);
                            out << TextToUEBBraille().braille(text->plainText()) << u'\n';
                        }
                    }
                }
            }
        }
    }

    StringList creators;
    // the creator types commonly found in MusicXML
    creators << u"arranger" << u"composer" << u"lyricist" << u"poet" << u"translator";
    for (const String& type : creators) {
        String creator = m_score->metaTag(type);
        if (!creator.isEmpty()) {
            out << TextToUEBBraille().braille(type + u" " + creator) << u'\n';
        }
    }
    if (!m_score->metaTag(u"copyright").isEmpty()) {
        out << TextToUEBBraille().braille(u"© " + m_score->metaTag(u"copyright")) << u'\n';
    }
    out << u'\n';
    out.flush();
}

void Braille::instruments(String& device)
{
    //Print staff number to instrument mapping.
    StringAppender out(device);
    for (size_t i = 0; i < m_score->staves().size(); ++i) {
        out << TextToUEBBraille().braille(String::number(i + 1) + u" " + m_score->staves()[i]->part()->instrumentName()) << u'\n';
    }
    out << u'\n';
    out.flush();
}

int Braille::computeInterval(Note* note1, Note* note2, bool ignoreOctave)
{
    // TODO is it possible to not have pitch?
    // if yes, then this algorithm will fail in that case

    StringList initNotes;
    if (note1->epitch() < note2->epitch()) {
        initNotes << u"A" << u"B" << u"C" << u"D" << u"E" << u"F" << u"G";
    } else {
        initNotes << u"G" << u"F" << u"E" << u"D" << u"C" << u"B" << u"A";
    }

    String note1PitchName;
    String note2PitchName;
    String accidental; //We don't need this, but tpc2name requires it
    tpc2name(note1->tpc(), NoteSpellingType::STANDARD, NoteCaseType::UPPER, note1PitchName, accidental);
    tpc2name(note2->tpc(), NoteSpellingType::STANDARD, NoteCaseType::UPPER, note2PitchName, accidental);

    StringList notes;
    const size_t rootNodeIdx = initNotes.indexOf(note1PitchName);
    if (rootNodeIdx >= initNotes.size()) return 1;
    for (size_t i = rootNodeIdx; i < initNotes.size(); i++) {
        notes << initNotes.at(i);
    }
    for (size_t i = 0; i < rootNodeIdx; i++) {
        notes << initNotes.at(i);
    }

    int interval = notes.indexOf(note2PitchName) + 1;
    if (!ignoreOctave && std::abs(note1->epitch() - note2->epitch()) >= 12) {
        interval += (std::abs(note1->epitch() - note2->epitch()) / 12) * 8 - 1;
    }

    return interval;
}

std::vector<Slur*> Braille::slurs(ChordRest* chordRest)
{
    std::vector<Slur*> result;
    SpannerMap& smap = m_score->spannerMap();
    auto spanners = smap.findOverlapping(chordRest->tick().ticks(), chordRest->tick().ticks());
    for (auto interval : spanners) {
        Spanner* spanner = interval.value;
        if (spanner && spanner->isSlur()
            && spanner->track() == chordRest->track()
            && spanner->effectiveTrack2() == chordRest->track()) {
            result.push_back(toSlur(spanner));
        }
    }

    return result;
}

std::vector<Hairpin*> Braille::hairpins(ChordRest* chordRest)
{
    std::vector<Hairpin*> result;
    SpannerMap& smap = m_score->spannerMap();
    auto spanners = smap.findOverlapping(chordRest->tick().ticks(), chordRest->tick().ticks());
    for (auto interval : spanners) {
        Spanner* spanner = interval.value;
        if (spanner && spanner->isHairpin()
            && spanner->track() == chordRest->track()
            && spanner->effectiveTrack2() == chordRest->track()) {
            result.push_back(toHairpin(spanner));
        }
    }

    return result;
}

int Braille::notesInSlur(Slur* slur)
{
    int result = 0;
    for (Segment* segment = slur->startSegment(); segment; segment = segment->next1()) {
        if (!segment->isChordRestType()) {
            continue;
        }

        ChordRest* cr = toChordRest(segment->element(slur->track()));
        if (!cr) {
            continue;
        }

        // Notes in tie do not count in slur.
        // See Bar 5, Example 13.5.1.b, page 98. Music Braille Code 2015
        if (cr->isChord() && cr != slur->endCR() && segment->next1()) {
            Chord* chord = toChord(cr);
            bool skip = false;
            for (Note* note : chord->notes()) {
                if (note->tieFor() && note->tieFor()->endNote()->chord() == segment->next1()->nextChordRest(chord->track())) {
                    skip = true;
                    break;
                }
            }
            if (skip) {
                continue;
            }
        }

        result++;
        if (segment == slur->endSegment()) {
            break;
        }
    }
    return result;
}

bool Braille::isShortSlur(Slur* slur)
{
    int notesNr = notesInSlur(slur);

    //13.2. Page 94. Braille Music Code 2015.
    if (notesNr <= 4) {
        return true;
    }
    return false;
}

bool Braille::isLongSlur(Slur* slur)
{
    //13.3. Page 94. Braille Music Code 2015.
    return !isShortSlur(slur);
}

bool Braille::isShortShortSlurConvergence(const std::vector<Slur*>& slurs)
{
    for (Slur* slur1 : slurs) {
        for (Slur* slur2 : slurs) {
            if (slur1 != slur2
                && isShortSlur(slur1)
                && isShortSlur(slur2)
                && (slur1->startCR() == slur2->endCR() || slur2->startCR() == slur1->endCR())) {
                return true;
            }
        }
    }
    return false;
}

bool Braille::isLongLongSlurConvergence(const std::vector<Slur*>& slurs)
{
    for (Slur* slur1 : slurs) {
        for (Slur* slur2 : slurs) {
            if (slur1 != slur2
                && isLongSlur(slur1)
                && isLongSlur(slur2)
                && (slur1->startCR() == slur2->endCR() || slur2->startCR() == slur1->endCR())) {
                return true;
            }
        }
    }
    return false;
}

bool Braille::hasTies(ChordRest* chordRest)
{
    if (chordRest->isRest()) {
        return false;
    }

    Chord* chord = toChord(chordRest);
    for (Note* note : chord->notes()) {
        if (note->tieFor()) {
            return true;
        }
    }

    return false;
}

bool Braille::ascendingChords(ClefType clefType)
{
    // 9.2. Direction of Intervals (in Chords). Page 75. Music Braille Code 2015
    // In Treble, Soprano, Alto clefs: Write the highest note, then give remaining notes as intervals downward.
    // In Tenor, Baritone, Bass clefs: Write the lowest note, then give remaining notes as intervals upward.
    // All intervals are relative to the original (highest or lowest) note.
    switch (clefType) {
    case ClefType::G:              //Treble clef
    case ClefType::G15_MB:         //Treble clef 15ma bassa
    case ClefType::G8_VB:          //Treble clef 8va bassa
    case ClefType::G8_VA:          //Treble clef 8va alta
    case ClefType::G15_MA:         //Treble clef 15ma alta
    case ClefType::G8_VB_O:        //Double treble clef 8va bassa on 2nd line
    case ClefType::G8_VB_P:        //Treble clef optional 8va bassa
    case ClefType::G_1:            //French violin clef
    case ClefType::C1:             //Soprano clef
    case ClefType::C1_F18C:        //Soprano clef (French, 18th century)
    case ClefType::C1_F20C:        //Soprano clef (French, 20th century)
    case ClefType::C2:             //Mezzo-soprano clef
    case ClefType::C3:             //Alto clef
    case ClefType::C3_F18C:        //Alto clef (French, 18th century)
    case ClefType::C3_F20C:        //Alto clef (French, 20th century)
    case ClefType::C_19C:          //C clef, H shape (19th century)
    case ClefType::TAB:            //TAB
    case ClefType::TAB4:           //TAB
    case ClefType::TAB_SERIF:      //TAB
    case ClefType::TAB4_SERIF:     //TAB
        return false;
    case ClefType::C4:             //Tenor clef
    case ClefType::C4_8VB:         //Tenor clef ottava bassa
    case ClefType::C4_F18C:        //Tenor clef (French, 18th century)
    case ClefType::C4_F20C:        //Tenor clef (French, 20th century)
    case ClefType::C5:             //Baritone clef (C clef)
    case ClefType::F:              //Bass clef
    case ClefType::F_F18C:         //F clef (French, 18th century)
    case ClefType::F_19C:          //F clef (19th century)
    case ClefType::F15_MB:         //Bass clef 15ma bassa
    case ClefType::F8_VB:          //Bass clef 8va bassa
    case ClefType::F_8VA:          //Bass clef 8va alta
    case ClefType::F_15MA:         //Bass clef 15ma alta
    case ClefType::F_B:            //Baritone clef (F clef)
    case ClefType::F_C:            //Subbass clef
        return true;
    case ClefType::PERC:           //Percussion
    case ClefType::PERC2:          //Percussion
        return false;
    default:
        break;
    }
    return false;
}

BarLine* Braille::firstBarline(Measure* measure, track_idx_t track)
{
    for (Segment* seg = measure->first(); seg; seg = seg->next()) {
        EngravingItem* el = seg->element(track);
        if (el && el->isChordRest()) {
            return nullptr;
        }
        if (el && el->isBarLine()) {
            return toBarLine(el);
        }
    }
    return nullptr;
}

BarLine* Braille::lastBarline(Measure* measure, track_idx_t track)
{
    for (Segment* seg = measure->last(); seg; seg = seg->prev()) {
        EngravingItem* el = seg->element(track);
        if (el && el->isBarLine()) {
            return toBarLine(el);
        }
    }
    return nullptr;
}

String Braille::brailleAccidentalType(AccidentalType accidental)
{
    switch (accidental) {
    case AccidentalType::NONE:               return String();
    case AccidentalType::FLAT:               return BRAILLE_ACC_FLAT;
    case AccidentalType::NATURAL:            return BRAILLE_ACC_NATURAL;
    case AccidentalType::SHARP:              return BRAILLE_ACC_SHARP;
    case AccidentalType::SHARP2:             return BRAILLE_ACC_SHARP + BRAILLE_ACC_SHARP;
    case AccidentalType::FLAT2:              return BRAILLE_ACC_FLAT + BRAILLE_ACC_FLAT;
    case AccidentalType::NATURAL_FLAT:       return BRAILLE_ACC_NATURAL + BRAILLE_ACC_FLAT;     //extrapolated
    case AccidentalType::NATURAL_SHARP:      return BRAILLE_ACC_NATURAL + BRAILLE_ACC_SHARP;     //extrapolated
    case AccidentalType::SHARP_SHARP:        return BRAILLE_ACC_SHARP + BRAILLE_ACC_SHARP;
    case AccidentalType::FLAT_ARROW_UP:      return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::FLAT_ARROW_DOWN:    return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::NATURAL_ARROW_UP:   return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::NATURAL_ARROW_DOWN: return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::SHARP_ARROW_UP:     return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::SHARP_ARROW_DOWN:   return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::SHARP2_ARROW_UP:    return BRAILLE_ACC_5QUARTER_STEP + BRAILLE_ACC_SHARP;     //extrapolated. not sure
    case AccidentalType::SHARP2_ARROW_DOWN:  return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::FLAT2_ARROW_UP:     return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::FLAT2_ARROW_DOWN:   return BRAILLE_ACC_5QUARTER_STEP + BRAILLE_ACC_FLAT;     //extrapolated. not sure
    case AccidentalType::MIRRORED_FLAT:      return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::MIRRORED_FLAT2:     return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_FLAT;
    case AccidentalType::SHARP_SLASH:        return BRAILLE_ACC_QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::SHARP_SLASH4:       return BRAILLE_ACC_3QUARTER_STEP + BRAILLE_ACC_SHARP;
    case AccidentalType::FLAT_SLASH2:        return BRAILLE_ACC_FLAT;
    case AccidentalType::FLAT_SLASH:         return BRAILLE_ACC_FLAT;
    case AccidentalType::SHARP_SLASH3:       return BRAILLE_ACC_SHARP;
    case AccidentalType::SHARP_SLASH2:       return BRAILLE_ACC_SHARP;
    //TODO the rest of the accidentals
    default:
        break;
    }
    return String();
}

String Braille::brailleArpeggio(Arpeggio* arpeggio)
{
    if (!arpeggio) {
        return String();
    }

    // Table 22. Page 17. Music Braille Code 2015.
    String result = String();
    // fix me - this is a simple heuristic. can we do better?
    if (arpeggio->ldata()->arpeggioHeight > 200) {
        result += BRAILLE_ARPEGGIO_MULTISTAVES;
    }

    if (arpeggio->arpeggioType() == ArpeggioType::NORMAL
        || arpeggio->arpeggioType() == ArpeggioType::UP
        || arpeggio->arpeggioType() == ArpeggioType::UP_STRAIGHT
        || arpeggio->arpeggioType() == ArpeggioType::BRACKET) {
        result += BRAILLE_ARPEGGIO_UPWARD;
    }

    if (arpeggio->arpeggioType() == ArpeggioType::DOWN
        || arpeggio->arpeggioType() == ArpeggioType::DOWN_STRAIGHT) {
        result += BRAILLE_ARPEGGIO_DOWNWARD;
    }

    return result;
}

String Braille::brailleArticulation(Articulation* artic)
{
    switch (artic->symId()) {
    case SymId::articAccentAbove:
    case SymId::articAccentBelow:
        return BRAILLE_ARTIC_ACCENT;
    case SymId::articStaccatoAbove:
    case SymId::articStaccatoBelow:
        return BRAILLE_ARTIC_STACCATO;
    case SymId::articStaccatissimoAbove:
    case SymId::articStaccatissimoBelow:
    case SymId::articStaccatissimoStrokeAbove:     //extrapolated
    case SymId::articStaccatissimoStrokeBelow:     //extrapolated
    case SymId::articStaccatissimoWedgeAbove:      //extrapolated
    case SymId::articStaccatissimoWedgeBelow:      //extrapolated
        return BRAILLE_ARTIC_STACCATISSIMO;
    case SymId::articTenutoAbove:
    case SymId::articTenutoBelow:
        return BRAILLE_ARTIC_TENUTO;
    case SymId::articTenutoStaccatoAbove:
    case SymId::articTenutoStaccatoBelow:
        return BRAILLE_ARTIC_TENUTO_STACCATO;
    case SymId::articMarcatoAbove:
    case SymId::articMarcatoBelow:
        return BRAILLE_ARTIC_MARCATO;
    case SymId::articAccentStaccatoAbove:
    case SymId::articAccentStaccatoBelow:
        return BRAILLE_ARTIC_STACCATO + BRAILLE_ARTIC_ACCENT;     //extrapolated
    case SymId::articMarcatoStaccatoAbove:
    case SymId::articMarcatoStaccatoBelow:
        return BRAILLE_ARTIC_STACCATO + BRAILLE_ARTIC_MARCATO;     //extrapolated
    case SymId::articMarcatoTenutoAbove:
    case SymId::articMarcatoTenutoBelow:
        return BRAILLE_ARTIC_MARCATO + BRAILLE_ARTIC_TENUTO;       //extrapolated
    case SymId::articStressAbove:
    case SymId::articStressBelow:
        return String();     //TODO
    case SymId::articTenutoAccentAbove:
    case SymId::articTenutoAccentBelow:
        return BRAILLE_ARTIC_TENUTO + BRAILLE_ARTIC_ACCENT;     //extrapolated
    case SymId::articUnstressAbove:
    case SymId::articUnstressBelow:
        return String();     //TODO
    case SymId::articSoftAccentAbove:
    case SymId::articSoftAccentBelow:
        return String();     //TODO
    case SymId::articSoftAccentStaccatoAbove:
    case SymId::articSoftAccentStaccatoBelow:
        return String();     //TODO
    case SymId::articSoftAccentTenutoAbove:
    case SymId::articSoftAccentTenutoBelow:
        return String();     //TODO
    case SymId::articSoftAccentTenutoStaccatoAbove:
    case SymId::articSoftAccentTenutoStaccatoBelow:
        return String();     //TODO
    case SymId::guitarFadeIn:
        return BRAILLE_ARTIC_REVERSED_ACCENT;     // not sure
    case SymId::guitarFadeOut:
        return BRAILLE_ARTIC_EXPRESSIVE_ACCENT;     //not sure
    case SymId::guitarVolumeSwell:
        return BRAILLE_ARTIC_SWELL;
    case SymId::stringsDownBow:
        return BRAILLE_DOWN_BOW;
    case SymId::stringsUpBow:
        return BRAILLE_UP_BOW;
    case SymId::pluckedLeftHandPizzicato:
    case SymId::pluckedBuzzPizzicato:     // extrapolated. not sure
    case SymId::pluckedSnapPizzicatoAbove:     // extrapolated. not sure
    case SymId::pluckedSnapPizzicatoBelow:     // extrapolated. not sure
        return BRAILLE_LEFT_HAND_PIZZICATO;
    case SymId::ornamentTurn:
        return BRAILLE_TURN_NOTE;
    case SymId::ornamentTurnInverted:
        return BRAILLE_INVERTED_TURN_NOTE;
    case SymId::ornamentTrill:
        return BRAILLE_TRILL;
    case SymId::ornamentMordent:
        return BRAILLE_MORDENT;
    case SymId::ornamentShortTrill:
        return BRAILLE_SHORT_TRILL;
    case SymId::ornamentTremblement:
        return BRAILLE_TREBLEMENT;
    case SymId::ornamentPrallMordent:
        return BRAILLE_PRALL_MORDENT;
    case SymId::ornamentUpPrall:
        return BRAILLE_UP_PRALL;
    case SymId::ornamentPrecompMordentUpperPrefix:
        return BRAILLE_MORDENT_WITH_UPPER_FIX;
    case SymId::ornamentUpMordent:
        return BRAILLE_UP_MORDENT;
    case SymId::ornamentDownMordent:
        return BRAILLE_DOWN_MORDENT;
    case SymId::ornamentPrallDown:
        return BRAILLE_PRALL_DOWN;
    case SymId::ornamentPrallUp:
        return BRAILLE_PRALL_UP;
    case SymId::ornamentLinePrall:
        return BRAILLE_LINE_PRALL;
    //TODO. there are still more articulations
    default:
        break;
    }
    return String();
}

String Braille::brailleBarline(BarLine* barline)
{
    if (!barline) {
        return String();
    }

    if (barline->measure()->system()
        && barline->measure()->system()->firstMeasure()
        && barline->measure()->system()->firstMeasure()->segments().first() == barline->segment()
        && barline->barLineType() == BarLineType::NORMAL) {
        // This is the barline at the beginning of the system
        // We don't need to render it
        return String();
    }

    bool spaceAfter = false;
    bool spaceBefore = false;
    String barlineBraille = String();

    switch (barline->barLineType()) {
    // Table 1. Page 2.  Music Braille Code 2015
    case BarLineType::NORMAL:
        barlineBraille = BRAILLE_BARLINE;
        break;
    case BarLineType::BROKEN:
        barlineBraille = BRAILLE_BARLINE_BROKEN;
        spaceBefore = true;
        spaceAfter = true;
        break;
    case BarLineType::DOUBLE:
        barlineBraille = BRAILLE_BARLINE_DOUBLE;
        resetOctave(barline->staffIdx());
        spaceAfter = true;
        break;
    case BarLineType::END:
        resetOctave(barline->staffIdx());
        barlineBraille = BRAILLE_BARLINE_END;
        spaceAfter = true;
        break;
    case BarLineType::DOTTED:
        barlineBraille = BRAILLE_BARLINE_DOTTED;
        spaceBefore = true;
        spaceAfter = true;
        break;
    // Start/End Repeat Table 17. Page 15. Music Braille Code 2015
    case BarLineType::START_REPEAT:
        resetOctave(barline->staffIdx());
        barlineBraille = BRAILLE_BARLINE_START_REPEAT;
        break;
    case BarLineType::END_REPEAT:
        resetOctave(barline->staffIdx());
        barlineBraille = BRAILLE_BARLINE_END_REPEAT;
        spaceAfter = true;
        break;
    //This sign was not present in the book. Extrapolated from the above two signs
    case BarLineType::END_START_REPEAT:
        barlineBraille = BRAILLE_BARLINE_START_REPEAT + u" " + BRAILLE_BARLINE_END_REPEAT;
        break;
    case BarLineType::REVERSE_END:
    //case BarLineType::REVERSE_FINALE: // duplicate of the above, alternative name
    case BarLineType::HEAVY:
    case BarLineType::DOUBLE_HEAVY:
        break; // ToDo ?!
    }

    String fermataBraille = String();
    for (EngravingItem* el : barline->segment()->annotations()) {
        if (el->isFermata()) {
            fermataBraille = brailleFermata(toFermata(el));
        }
    }

    //This is a special case
    if (!fermataBraille.isEmpty() && barline->barLineType() == BarLineType::NORMAL) {
        barlineBraille = BRAILLE_BARLINE_DOTTED;
        spaceBefore = true;
        spaceAfter = true;
    }

    String musicalHypenBrailleBefore = String();
    String musicalHypenBrailleAfter = String();

    // 1.10.1. Page 43. Music Braille Code 2015.
    if ((barline->barLineType() == BarLineType::BROKEN || barline->barLineType() == BarLineType::DOTTED)
        && barline != lastBarline(barline->measure(), barline->track())) {
        musicalHypenBrailleBefore = BRAILLE_MUSICAL_HYPEN;
    }

    // 17.1. Page 120. Music Braille Code 2015.
    if ((barline->barLineType() == BarLineType::START_REPEAT || barline->barLineType() == BarLineType::END_START_REPEAT)
        && barline != firstBarline(barline->measure(), barline->track())) {
        spaceBefore = true;
        musicalHypenBrailleBefore = BRAILLE_MUSICAL_HYPEN;
    }

    // 17.1. Page 120. Music Braille Code 2015.
    if ((barline->barLineType() == BarLineType::END_REPEAT || barline->barLineType() == BarLineType::END_START_REPEAT)
        && barline != lastBarline(barline->measure(), barline->track())) {
        musicalHypenBrailleAfter = BRAILLE_MUSICAL_HYPEN;
    }

    return
        musicalHypenBrailleBefore
        + (spaceBefore ? u" " : u"")
        + barlineBraille
        + fermataBraille
        + (spaceAfter ? u" " : u"")
        + musicalHypenBrailleAfter;
}

String Braille::brailleBreath(Breath* breath)
{
    if (!breath) {
        return String();
    }

    if (breath->isCaesura()) {
        return BRAILLE_CAESURA;
    } else {
        return BRAILLE_BREATH;
    }
}

String Braille::brailleChord(Chord* chord)
{
    // 9.3 Interval Doubling and 9.5 Moving notes methods are not implemented as they are optional methods

    if (!chord || chord->notes().empty()) {
        return String();
    }

    String graceNoteMarking = brailleGraceNoteMarking(chord);
    String graceNotesBefore = String();
    for (Chord* graceChord : chord->graceNotesBefore()) {
        graceNotesBefore += brailleChord(graceChord);
    }

    String tupletBraille = brailleTuplet(chord->tuplet(), chord);

    std::vector<Hairpin*> chordHairpins = hairpins(chord);
    String hairpinBrailleBefore = brailleHairpinBefore(chord, chordHairpins);

    // 9.2. Direction of Intervals (in Chords). Page 75. Music Braille Code 2015
    // In Treble, Soprano, Alto clefs: Write the highest note, then give remaining notes as intervals downward.
    // In Tenor, Baritone, Bass clefs: Write the lowest note, then give remaining notes as intervals upward.
    // All intervals are relative to the original (highest or lowest) note.
    std::vector<Note*> notes;
    if (ascendingChords(m_context.currentClefType[chord->staffIdx()])) {
        for (auto it = chord->notes().begin(); it != chord->notes().end(); ++it) {
            notes.push_back(*it);
        }
    } else {
        for (auto it = chord->notes().rbegin(); it != chord->notes().rend(); ++it) {
            notes.push_back(*it);
        }
    }

    Note* rootNote = notes.front();
    String rootNoteBraille = brailleChordRootNote(chord, rootNote);

    String intervals = String();
    for (auto it = notes.begin() + 1; it != notes.end(); ++it) {
        intervals += brailleChordInterval(rootNote, notes, *it);
    }

    String graceNotesAfter = String();
    for (Chord* graceChord : chord->graceNotesAfter()) {
        graceNotesAfter  += brailleChord(graceChord);
    }

    String chordTieBraille = brailleTie(chord);

    String fermata = String();
    for (EngravingItem* el : chord->segment()->annotations()) {
        if (el->isFermata()) {
            fermata = brailleFermata(toFermata(el));
        }
    }

    String articulationsBraille = String();
    for (Articulation* artic : chord->articulations()) {
        articulationsBraille += brailleArticulation(artic);
    }

    std::vector<Slur*> chordSlurs = slurs(chord);
    String slurBrailleBefore = brailleSlurBefore(chord, chordSlurs);
    String slurBrailleAfter  = brailleSlurAfter(chord, chordSlurs);

    String hairpinBrailleAfter = brailleHairpinAfter(chord, chordHairpins);

    String arpeggio = brailleArpeggio(chord->arpeggio());
    String tremoloBraille = brailleTremolo(chord);
    String glissandoLastNoteBraille = brailleGlissando(notes.back());

    // In Braille the order of elements is clearly defined
    String result = String();
    result += hairpinBrailleBefore;
    result += graceNotesBefore;
    result += graceNoteMarking;
    result += arpeggio;
    result += articulationsBraille;
    result += slurBrailleBefore;
    result += tupletBraille;
    result += rootNoteBraille;
    result += intervals;
    result += tremoloBraille;
    result += chordTieBraille;
    result += slurBrailleAfter;
    result += glissandoLastNoteBraille;
    /* not really sure where grace notes that follow the chord should be put
     * MBC 2015, doesn't mention them, so tentatively putting them here. */
    result += graceNotesAfter;
    result += hairpinBrailleAfter;
    result += fermata;

    return result;
}

//-----------------------------------------------------------------------------------
//   brailleChordInterval
//    rootNote: The root note of the chord.
//    notes: The notes in the chord in the order that they are brailled
//    note:  The note for which we are currently representing the braille interval
//    return the braille interval representation in the chord
//-----------------------------------------------------------------------------------
String Braille::brailleChordInterval(Note* rootNote, const std::vector<Note*>& notes, Note* note)
{
    if (!rootNote || !note || notes.size() < 2) {
        return String();
    }

    int interval = computeInterval(rootNote, note, true);
    String intervalBraille;
    //Table 9. Intervals. Page 7. Music Braille Code 2015
    switch (interval) {
    case 1: intervalBraille = BRAILLE_OCTAVE;
        break;
    case 2: intervalBraille = BRAILLE_SECOND;
        break;
    case 3: intervalBraille = BRAILLE_THIRD;
        break;
    case 4: intervalBraille = BRAILLE_FOURTH;
        break;
    case 5: intervalBraille = BRAILLE_FIFTH;
        break;
    case 6: intervalBraille = BRAILLE_SIXTH;
        break;
    case 7: intervalBraille = BRAILLE_SEVENTH;
        break;
    }
    String noteOctaveBraille = String();
    String noteAccidentalBraille = String();
    if (note->accidental() != nullptr) {
        noteAccidentalBraille = brailleAccidentalType(note->accidental()->accidentalType());
    }

    // 9.1.1. Page 74. Music Braille Code 2015.
    // A note represented by an interval sign must be preceded by the appropriate octave mark when:
    // (a) it forms a unison with the written note (the octave-interval sign is used with the appropriate octave mark),
    if (interval == 1 && rootNote->octave() == note->octave()) {
        noteOctaveBraille = brailleOctave(note->octave());
    }
    size_t noteIdx = muse::indexOf(notes, note);
    int intervalWithPreviousNoteInChord = computeInterval(notes.at(noteIdx - 1), note, false);
    // (b) it is the first or only interval and is more than an octave from the written note,
    if (noteIdx == 1 && intervalWithPreviousNoteInChord > 8) {
        noteOctaveBraille = brailleOctave(note->octave());
    }
    // (c) it is the second of two adjacent intervals that are an octave or more apart, or
    if (noteIdx != 1 && intervalWithPreviousNoteInChord >= 8) {
        noteOctaveBraille = brailleOctave(note->octave());
    }
    // (d) it forms a unison with another interval that has been given previously in the chord.
    if (noteIdx != 1 && intervalWithPreviousNoteInChord == 1) {
        noteOctaveBraille = brailleOctave(note->octave());
    }

    String noteTieBraille = brailleTie(note);

    String fingeringAfterBraille = String();
    for (EngravingItem* el : rootNote->el()) {
        if (el->isFingering()) {
            fingeringAfterBraille += brailleFingeringAfter(toFingering(el));
        }
    }

    return
        noteAccidentalBraille
        + noteOctaveBraille
        + intervalBraille
        + fingeringAfterBraille
        + noteTieBraille;
}

String Braille::brailleChordRootNote(Chord* chord, Note* rootNote)
{
    String pitchName;
    String accidental; //TODO, do we need this for anything?
    String octaveBraille;
    tpc2name(rootNote->tpc(), NoteSpellingType::STANDARD, NoteCaseType::UPPER, pitchName, accidental);
    String noteBraille = brailleNote(pitchName, chord->durationType().type(), chord->dots());

    int octave = rootNote->octave();
    // 3.2.1. Page 53. Music Braille Code 2015.
    // Octave signs at the beginning of the line or when the melodic line is interrupted by specific elements
    if (!this->m_context.previousNote[chord->staffIdx()]) {
        octaveBraille = brailleOctave(octave);
    }
    // 3.2.2. Octave signs in a melodic progression. Page 53. Music Braille Code 2015.
    // a. the octave is not marked for the second of two consecutive notes if the interval is less than a fourth
    // b. the octave is always marked in a skip greater than a fifth
    // c. the octave is only marked in a skip of a fourth or fifth when the second note is in a different octave from the first.
    else {
        int interval = computeInterval(m_context.previousNote[chord->staffIdx()], rootNote, false);
        if (interval > 5 || (interval > 3 && (m_context.previousNote[chord->staffIdx()]->octave() != rootNote->octave()))) {
            octaveBraille = brailleOctave(octave);
        }
    }
    m_context.previousNote[chord->staffIdx()] = rootNote;

    String accidentalBraille = String();
    if (rootNote->accidental()) {
        accidentalBraille = brailleAccidentalType(rootNote->accidental()->accidentalType());
    }

    String noteTieBraille = brailleTie(rootNote);

    String fingeringAfterBraille = String();
    for (EngravingItem* el : rootNote->el()) {
        if (el->isFingering()) {
            fingeringAfterBraille += brailleFingeringAfter(toFingering(el));
        }
    }

    return
        accidentalBraille
        + octaveBraille
        + noteBraille
        + fingeringAfterBraille
        + noteTieBraille;
}

String Braille::brailleClef(Clef* clef)
{
    //In Braille, the clef is printed only at it's first appearance.
    if (m_context.currentClefType[clef->staffIdx()] == clef->clefType()) {
        return String();
    }

    m_context.currentClefType[clef->staffIdx()] = clef->clefType();
    resetOctave(clef->staffIdx());

    switch (clef->clefType()) {
    case ClefType::G:              //Treble clef
        return BRAILLE_TREBLE_CLEF;
    case ClefType::G15_MB:         //Treble clef 15ma bassa
        return BRAILLE_TREBLE_CLEF_15MB;
    case ClefType::G8_VB:          //Treble clef 8va bassa
        return BRAILLE_TREBLE_CLEF_8VB;
    case ClefType::G8_VA:          //Treble clef 8va alta
        return BRAILLE_TREBLE_CLEF_8VA;
    case ClefType::G15_MA:         //Treble clef 15ma alta
        return BRAILLE_TREBLE_CLEF_15MA;
    case ClefType::G8_VB_O:        //Double treble clef 8va bassa on 2nd line
        return BRAILLE_D_TREBLE_CLEF_8VB_O;
    case ClefType::G8_VB_P:        //Treble clef optional 8va bassa
        return BRAILLE_TREBLE_CLEF_8VB_P;
    case ClefType::G_1:            //French violin clef
        return BRAILLE_FRENCH_VIOLINE_CLEF;
    case ClefType::C1:             //Soprano clef
    case ClefType::C1_F18C:        //Soprano clef (French, 18th century)
    case ClefType::C1_F20C:        //Soprano clef (French, 20th century)
        return BRAILLE_SOPRANO_CLEF;
    case ClefType::C2:             //Mezzo-soprano clef
        return BRAILLE_MEZZO_SOPRANO_CLEF;
    case ClefType::C3:             //Alto clef
    case ClefType::C3_F18C:        //Alto clef (French, 18th century)
    case ClefType::C3_F20C:        //Alto clef (French, 20th century)
    case ClefType::C_19C:          //C clef, H shape (19th century)
        return BRAILLE_ALTO_CLEF;
    case ClefType::C4:             //Tenor clef
    case ClefType::C4_8VB:         //Tenor clef ottava bassa
    case ClefType::C4_F18C:        //Tenor clef (French, 18th century)
    case ClefType::C4_F20C:        //Tenor clef (French, 20th century)
        return BRAILLE_TENOR_CLEF;
    case ClefType::C5:             //Baritone clef (C clef)
        return BRAILLE_BARITONE_C_CLEF;
    case ClefType::F:              //Bass clef
    case ClefType::F_F18C:         //F clef (French, 18th century)
    case ClefType::F_19C:          //F clef (19th century)
        return BRAILLE_BASS_CLEF;
    case ClefType::F15_MB:         //Bass clef 15ma bassa
        return BRAILLE_BASS_CLEF_15MB;
    case ClefType::F8_VB:          //Bass clef 8va bassa
        return BRAILLE_BASS_CLEF_8VB;
    case ClefType::F_8VA:          //Bass clef 8va alta
        return BRAILLE_BASS_CLEF_8VA;
    case ClefType::F_15MA:         //Bass clef 15ma alta
        return BRAILLE_BASS_CLEF_15MA;
    case ClefType::F_B:            //Baritone clef (F clef)
        return BRAILLE_BARITONE_F_CLEF;
    case ClefType::F_C:            //Subbass clef
        return BRAILLE_SUBBASS_CLEF;
    case ClefType::PERC:           //Percussion
    case ClefType::PERC2:          //Percussion
    case ClefType::TAB:            //TAB
    case ClefType::TAB4:           //TAB
    case ClefType::TAB_SERIF:      //TAB
    case ClefType::TAB4_SERIF:     //TAB
        return String();
    default:
        return String();
    }
}

String Braille::brailleDynamic(Dynamic* dynamic)
{
    if (!dynamic || dynamic->plainText().isEmpty()) {
        return String();
    }

    resetOctave(dynamic->staffIdx());
    // Table 22C. Page 19. Music Braille Code 2015
    return u">" + TextToUEBBraille().braille(dynamic->plainText());
}

String Braille::brailleFermata(Fermata* fermata)
{
    if (!fermata) {
        return String();
    }

    // Table 22B. Page 18. Music Braille Code 2015.
    // TODO Could not find dedicated Braille symbols for Henze
    // or very long variants, so regular ones were used. Are there dedicated symbols?
    switch (fermata->symId()) {
    case SymId::fermataAbove:
    case SymId::fermataBelow:
        return BRAILLE_FERMATA;
    case SymId::fermataVeryShortAbove:
    case SymId::fermataVeryShortBelow:
    case SymId::fermataShortHenzeAbove:
    case SymId::fermataShortHenzeBelow:
    case SymId::fermataShortAbove:
    case SymId::fermataShortBelow:
        return BRAILLE_SHORT_FERMATA;
    case SymId::fermataVeryLongAbove:
    case SymId::fermataVeryLongBelow:
    case SymId::fermataLongHenzeAbove:
    case SymId::fermataLongHenzeBelow:
    case SymId::fermataLongAbove:
    case SymId::fermataLongBelow:
        return BRAILLE_LONG_FERMATA;
    default:
        break;
    }
    return String();
}

String Braille::brailleFingeringAfter(Fingering* fingering)
{
    // 15.1 - 15.2. Page 108. Music Braille Code 2015.
    // TODO: 15.3 - 15.4. Page 108. Music Braille Code 2015.
    String result = String();
    if (fingering->textStyleType() == TextStyleType::FINGERING
        || fingering->textStyleType() == TextStyleType::LH_GUITAR_FINGERING) {
        String plainText = fingering->plainText();
        for (Char c : plainText.toStdU16String()) {
            if (c == Char(u'0')) {
                result += BRAILLE_FINGERING_OPEN;
            }
            if (c == Char(u'1')) {
                result += BRAILLE_FINGERING_1ST;
            }
            if (c == Char(u'2')) {
                result += BRAILLE_FINGERING_2ND;
            }
            if (c == Char(u'3')) {
                result += BRAILLE_FINGERING_3RD;
            }
            if (c == Char(u'4')) {
                result += BRAILLE_FINGERING_4TH;
            }
            if (c == Char(u'5')) {
                result += BRAILLE_FINGERING_5TH;
            }
            if (c == Char(u'-')) {
                result += BRAILLE_FINGERING_CHANGE;
            }
        }
    }

    return result;
}

String Braille::brailleGlissando(Note* note)
{
    if (!note) {
        return String();
    }

    for (Spanner* spanner : note->spannerFor()) {
        if (spanner->isGlissando()) {
            return BRAILLE_GLISSANDO;
        }
    }

    return String();
}

String Braille::brailleGraceNoteMarking(Chord* chord)
{
    // 16.2.1 - 16.2.3. Page 111 - 112. Music Braille Code 2015.
    // TODO: doubling the grace note sign where there are more than 4 grace notes.
    //       the book is not very clear how this doubling is done and how the user
    //       understands where do grace notes end.
    if (!chord->isGrace() || !chord->explicitParent()->isChord()) {
        return String();
    }

    String result = String();
    if (chord->stemSlash()) {
        result = BRAILLE_GRACE_SHORT;
    } else {
        result = BRAILLE_GRACE_LONG;
    }
    return result;
}

String Braille::brailleJump(Jump* jump)
{
    switch (jump->jumpType()) {
    case JumpType::DC:
        return BRAILLE_DA_CAPO;
    case JumpType::DC_AL_FINE:
        return BRAILLE_DA_CAPO_AL_FINE;
    case JumpType::DC_AL_CODA:
        return BRAILLE_DA_CAPO_AL_CODA;
    case JumpType::DS_AL_CODA:
        return BRAILLE_DAL_SEGNO_AL_CODA;
    case JumpType::DS_AL_FINE:
        return BRAILLE_DAL_SEGNO_AL_FINE;
    case JumpType::DS:
        return BRAILLE_DAL_SEGNO;
    case JumpType::USER:
        return String(u">") + TextToUEBBraille().braille(jump->plainText().toLower()) + String(u"> ");
    case JumpType::DC_AL_DBLCODA:
    case JumpType::DS_AL_DBLCODA:
    case JumpType::DSS:
    case JumpType::DSS_AL_CODA:
    case JumpType::DSS_AL_DBLCODA:
    case JumpType::DSS_AL_FINE:
        break;
    }
    return String();
}

String Braille::brailleKeySig(KeySig* keySig)
{
    //In Braille, the key signature is printed only at it's first appearance.
    //Paragraf 6.5. Page 61. Music Braille Code 2015.
    if (!keySig || keySig->segment()->isKeySigAnnounceType()
        || (m_context.currentKey[keySig->staffIdx()] == keySig->key() && !keySig->isCustom())) {
        return String();
    }

    m_context.currentKey[keySig->staffIdx()] = keySig->key();
    resetOctave(keySig->staffIdx());

    String brailleKeySig = String();
    if (keySig->isCustom()) {
        //Section 6.5.1. Page 62. Music Braille Code 2015.
        //TODO
    } else {
        //Section 6.5. Page 61. Music Braille Code 2015.
        //Table 6. Page 5. Music Braille Code 2015.
        switch (keySig->key()) {
        case Key::C_B: brailleKeySig = String(TextToUEBBraille().braille(u"7") + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::G_B: brailleKeySig = String(TextToUEBBraille().braille(u"6") + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::D_B: brailleKeySig = String(TextToUEBBraille().braille(u"5") + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::A_B: brailleKeySig = String(TextToUEBBraille().braille(u"4") + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::E_B: brailleKeySig = String(brailleAccidentalType(AccidentalType::FLAT) + brailleAccidentalType(
                                                   AccidentalType::FLAT) + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::B_B: brailleKeySig = String(brailleAccidentalType(AccidentalType::FLAT) + brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::F:   brailleKeySig = String(brailleAccidentalType(AccidentalType::FLAT));
            break;
        case Key::C:   return String();
        case Key::G:   brailleKeySig = String(brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::D:   brailleKeySig = String(brailleAccidentalType(AccidentalType::SHARP) + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::A:   brailleKeySig = String(brailleAccidentalType(AccidentalType::SHARP) + brailleAccidentalType(
                                                   AccidentalType::SHARP) + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::E:   brailleKeySig = String(TextToUEBBraille().braille(u"4") + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::B:   brailleKeySig = String(TextToUEBBraille().braille(u"5") + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::F_S: brailleKeySig = String(TextToUEBBraille().braille(u"6") + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::C_S: brailleKeySig = String(TextToUEBBraille().braille(u"7") + brailleAccidentalType(AccidentalType::SHARP));
            break;
        case Key::INVALID: return String();
        case Key::NUM_OF:  return String();     //TODO What is this?
        case Key::DELTA_ENHARMONIC: return String();     //TODO What is this?
        }
    }

    if (keySig->segment()->prev() && !keySig->prevSegmentElement()->isClef()) {
        brailleKeySig = u" " + brailleKeySig;
    }

    if (!keySig->nextSegmentElement()->isTimeSig()) {
        brailleKeySig += u" ";
    }

    return brailleKeySig;
}

String Braille::brailleMarker(Marker* marker)
{
    switch (marker->markerType()) {
    case MarkerType::SEGNO:
    case MarkerType::VARSEGNO:
        return BRAILLE_SEGNO;
    case MarkerType::CODA:
    case MarkerType::VARCODA:
    case MarkerType::CODETTA:
        return BRAILLE_CODA;
    case MarkerType::FINE:
        return BRAILLE_FINE;
    case MarkerType::TOCODA:
    case MarkerType::TOCODASYM:
    case MarkerType::DA_CODA:
    case MarkerType::DA_DBLCODA:
        return BRAILLE_TOCODA;
    case MarkerType::USER:
        return String(u">") + TextToUEBBraille().braille(marker->plainText().toLower()) + String(u"> ");
    }
    return String();
}

String Braille::brailleMeasure(Measure* measure, int staffCount)
{
    String rez;
    StringAppender out(rez);

    //LOGD("Braille::brailleMeasure %d", staffCount);
    //Render all repeats and jumps that are on the left
    for (EngravingItem* el : measure->el()) {
        if (el->isMarker()) {
            Marker* marker = toMarker(el);
            if (marker->textStyleType() == TextStyleType::REPEAT_LEFT) {
                out << brailleMarker(toMarker(el));
            }
        }
        if (el->isJump()) {
            Jump* jump = toJump(el);
            if (jump->textStyleType() == TextStyleType::REPEAT_LEFT) {
                out << brailleJump(toJump(el));
            }
        }
    }

    auto spanners = m_score->spannerMap().findOverlapping(measure->tick().ticks(), measure->endTick().ticks());
    for (auto interval : spanners) {
        Spanner* s = interval.value;
        if (s && s->isVolta()) {
            out << brailleVolta(measure, toVolta(s), staffCount);
        }
    }

    //Render everything that is in Voice 1
    for (auto seg = measure->first(); seg; seg = seg->next()) {
        for (EngravingItem* annotation : seg->annotations()) {
            if (annotation->isTempoText()) {
                out << brailleTempoText(toTempoText(annotation), staffCount);
            }
            if (annotation->track() == staffCount * VOICES) {
                if (annotation->isDynamic()) {
                    out << brailleDynamic(toDynamic(annotation));
                }
            }
        }

        EngravingItem* el = seg->element(staffCount * VOICES);
        if (!el) {
            continue;
        }

        if (el->isClef()) {
            out << brailleClef(toClef(el));
        } else if (el->isKeySig()) {
            out << brailleKeySig(toKeySig(el));
        } else if (el->isTimeSig()) {
            out << brailleTimeSig(toTimeSig(el));
        } else if (el->isMMRest()) {
            out << brailleMMRest(toMMRest(el));
        } else if (el->isRest()) {
            out << brailleRest(toRest(el));
        } else if (el->isChord()) {
            out << brailleChord(toChord(el));
        } else if (el->isBreath()) {
            out << brailleBreath(toBreath(el));
        } else if (el->isBarLine() && toBarLine(el) != lastBarline(measure, el->track())) {
            out << brailleBarline(toBarLine(el));
        } else if (el->isMeasureRepeat()) {
            out << brailleMeasureRepeat(toMeasureRepeat(el));
        }
    }

    // Render the rest of the voices
    for (size_t i = 1; i < VOICES; ++i) {
        if (measure->hasVoice(staffCount * VOICES + i)) {
            // 11.1.1. Page 87. Music Braille Code 2015.
            // All voices must be complete when writing the other voices in Braille.
            // The upstream voice-completion code is disabled. Like the original
            // writer, encode the voice's existing notes and rests. Do not edit the
            // score or undo unrelated user commands in the course of export.
            resetOctave(staffCount);
            out << BRAILLE_FULL_MEASURE_IN_ACORD;
            for (auto seg = measure->first(); seg; seg = seg->next()) {
                EngravingItem* el = seg->element(staffCount * VOICES + i);
                if (!el) {
                    continue;
                }

                if (el->isRest()) {
                    out << brailleRest(toRest(el));
                }
                if (el->isChord()) {
                    out << brailleChord(toChord(el));
                }
                if (el->isBreath()) {
                    out << brailleBreath(toBreath(el));
                }
            }
            resetOctave(staffCount);

        }
    }

    //Render the barline
    BarLine* bl = lastBarline(measure, staffCount * VOICES);
    out << brailleBarline(bl);

    //Render repeats and jumps that are on the right
    for (EngravingItem* el : measure->el()) {
        if (el->isMarker()) {
            Marker* marker = toMarker(el);
            if (marker->textStyleType() == TextStyleType::REPEAT_RIGHT) {
                out << brailleMarker(toMarker(el));
            }
        }
        if (el->isJump()) {
            Jump* jump = toJump(el);
            if (jump->textStyleType() == TextStyleType::REPEAT_RIGHT) {
                out << brailleJump(toJump(el));
            }
        }
    }
    out.flush();
    return rez;
}

String Braille::brailleMeasureRepeat(MeasureRepeat* measureRepeat)
{
    if (!measureRepeat) {
        return String();
    }

    return BRAILLE_MEASURE_REPEAT;
}

String Braille::brailleMMRest(MMRest* mmRest)
{
    if (!mmRest) {
        return String();
    }
    // 5.3 Multiple-Measure Rests. Page 58. MBC2015.

    if (mmRest->measure()->mmRestCount() <= 3) {
        String rests;
        for (int i = 0; i < mmRest->measure()->mmRestCount(); ++i) rests += BRAILLE_REST_MEASURE;
        return rests;
    }

    resetOctave(mmRest->staffIdx());
    return TextToUEBBraille().braille(String::number(mmRest->measure()->mmRestCount())) + BRAILLE_REST_MEASURE;
}

String Braille::brailleNote(const String& pitchName, DurationType durationType, int dots)
{
    String noteBraille = String();
    static thread_local std::map<DurationType, std::map<String, String> > noteToBraille;
    if (noteToBraille.empty()) {
        //8th and 128th notes have the same representation in Braille
        noteToBraille[DurationType::V_128TH][u"C"] = noteToBraille[DurationType::V_EIGHTH][u"C"] = BRAILLE_C_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"D"] = noteToBraille[DurationType::V_EIGHTH][u"D"] = BRAILLE_D_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"E"] = noteToBraille[DurationType::V_EIGHTH][u"E"] = BRAILLE_E_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"F"] = noteToBraille[DurationType::V_EIGHTH][u"F"] = BRAILLE_F_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"G"] = noteToBraille[DurationType::V_EIGHTH][u"G"] = BRAILLE_G_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"A"] = noteToBraille[DurationType::V_EIGHTH][u"A"] = BRAILLE_A_8TH_128TH;
        noteToBraille[DurationType::V_128TH][u"B"] = noteToBraille[DurationType::V_EIGHTH][u"B"] = BRAILLE_B_8TH_128TH;

        //64th and quarter notes have the same representation in Braille
        noteToBraille[DurationType::V_64TH][u"C"] = noteToBraille[DurationType::V_QUARTER][u"C"]
                                                       = BRAILLE_C_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"D"] = noteToBraille[DurationType::V_QUARTER][u"D"]
                                                       = BRAILLE_D_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"E"] = noteToBraille[DurationType::V_QUARTER][u"E"]
                                                       = BRAILLE_E_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"F"] = noteToBraille[DurationType::V_QUARTER][u"F"]
                                                       = BRAILLE_F_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"G"] = noteToBraille[DurationType::V_QUARTER][u"G"]
                                                       = BRAILLE_G_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"A"] = noteToBraille[DurationType::V_QUARTER][u"A"]
                                                       = BRAILLE_A_64TH_QUARTER;
        noteToBraille[DurationType::V_64TH][u"B"] = noteToBraille[DurationType::V_QUARTER][u"B"]
                                                       = BRAILLE_B_64TH_QUARTER;

        //32nd and half notes have the same representation in Braille
        noteToBraille[DurationType::V_32ND][u"C"] = noteToBraille[DurationType::V_HALF][u"C"] = BRAILLE_C_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"D"] = noteToBraille[DurationType::V_HALF][u"D"] = BRAILLE_D_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"E"] = noteToBraille[DurationType::V_HALF][u"E"] = BRAILLE_E_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"F"] = noteToBraille[DurationType::V_HALF][u"F"] = BRAILLE_F_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"G"] = noteToBraille[DurationType::V_HALF][u"G"] = BRAILLE_G_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"A"] = noteToBraille[DurationType::V_HALF][u"A"] = BRAILLE_A_32ND_HALF;
        noteToBraille[DurationType::V_32ND][u"B"] = noteToBraille[DurationType::V_HALF][u"B"] = BRAILLE_B_32ND_HALF;

        //16th and whole notes have the same representation in Braille.
        // Breve has the same representation, but with an extra suffix;
        // 256th has the same representation, but with an extra prefix;
        noteToBraille[DurationType::V_256TH][u"C"] = noteToBraille[DurationType::V_16TH][u"C"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"C"]
                                                          = noteToBraille[DurationType::V_BREVE][u"C"]
                                                            = BRAILLE_C_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"D"] = noteToBraille[DurationType::V_16TH][u"D"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"D"]
                                                          = noteToBraille[DurationType::V_BREVE][u"D"]
                                                            = BRAILLE_D_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"E"] = noteToBraille[DurationType::V_16TH][u"E"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"E"]
                                                          = noteToBraille[DurationType::V_BREVE][u"E"]
                                                            = BRAILLE_E_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"F"] = noteToBraille[DurationType::V_16TH][u"F"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"F"]
                                                          = noteToBraille[DurationType::V_BREVE][u"F"]
                                                            = BRAILLE_F_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"G"] = noteToBraille[DurationType::V_16TH][u"G"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"G"]
                                                          = noteToBraille[DurationType::V_BREVE][u"G"]
                                                            = BRAILLE_G_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"A"] = noteToBraille[DurationType::V_16TH][u"A"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"A"]
                                                          = noteToBraille[DurationType::V_BREVE][u"A"]
                                                            = BRAILLE_A_16TH_WHOLE;

        noteToBraille[DurationType::V_256TH][u"B"] = noteToBraille[DurationType::V_16TH][u"B"]
                                                        =noteToBraille[DurationType::V_WHOLE][u"B"]
                                                          = noteToBraille[DurationType::V_BREVE][u"B"]
                                                            = BRAILLE_B_16TH_WHOLE;
    }

    switch (durationType) {
    case DurationType::V_LONG:      break;     //TODO
    case DurationType::V_BREVE:
        noteBraille = noteToBraille[DurationType::V_BREVE][pitchName] + BRAILLE_BREVE_SUFFIX;
        break;
    case DurationType::V_WHOLE:
    case DurationType::V_HALF:
    case DurationType::V_QUARTER:
    case DurationType::V_EIGHTH:
    case DurationType::V_16TH:
    case DurationType::V_32ND:
    case DurationType::V_64TH:
    case DurationType::V_128TH:
        noteBraille = String(noteToBraille[durationType][pitchName]);
        break;
    case DurationType::V_256TH:
        noteBraille = BRAILLE_256TH_PREFIX + String(noteToBraille[DurationType::V_256TH][pitchName]);
        break;
    case DurationType::V_512TH:     break;     //TODO not supported in braille?
    case DurationType::V_1024TH:    break;     //TODO not supported in braille?
    case DurationType::V_ZERO:      break;     //TODO
    case DurationType::V_MEASURE:   break;     //TODO
    case DurationType::V_INVALID:   break;
    }

    for (int i = 0; i < dots; ++i) {
        noteBraille += BRAILLE_DURATION_DOT;
    }

    return noteBraille;
}

String Braille::brailleOctave(int octave)
{
    //Table 9. Page 7. Music Braille Code 2015.
    if (octave < 1) {
        return BRAILLE_BELOW_FIRST_OCTAVE;
    }
    if (octave == 1) {
        return BRAILLE_1ST_OCTAVE;
    }
    if (octave == 2) {
        return BRAILLE_2ND_OCTAVE;
    }
    if (octave == 3) {
        return BRAILLE_3RD_OCTAVE;
    }
    if (octave == 4) {
        return BRAILLE_4TH_OCTAVE;
    }
    if (octave == 5) {
        return BRAILLE_5TH_OCTAVE;
    }
    if (octave == 6) {
        return BRAILLE_6TH_OCTAVE;
    }
    if (octave == 7) {
        return BRAILLE_7TH_OCTAVE;
    }
    if (octave > 7) {
        return BRAILLE_ABOVE_7TH_OCTAVE;
    }

    return String();
}

String Braille::brailleRest(Rest* rest)
{
    String restBraille;
    switch (rest->durationType().type()) {
    case DurationType::V_LONG:      restBraille = BRAILLE_REST_LONG;
        break;
    case DurationType::V_BREVE:     restBraille = BRAILLE_REST_BREVE;
        break;
    case DurationType::V_WHOLE:     restBraille = BRAILLE_REST_WHOLE;
        break;
    case DurationType::V_HALF:      restBraille = BRAILLE_REST_HALF;
        break;
    case DurationType::V_QUARTER:   restBraille = BRAILLE_REST_QUARTER;
        break;
    case DurationType::V_EIGHTH:    restBraille = BRAILLE_REST_EIGHTH;
        break;
    case DurationType::V_16TH:      restBraille = BRAILLE_REST_16TH;
        break;
    case DurationType::V_32ND:      restBraille = BRAILLE_REST_32ND;
        break;
    case DurationType::V_64TH:      restBraille = BRAILLE_REST_64TH;
        break;
    case DurationType::V_128TH:     restBraille = BRAILLE_REST_128TH;
        break;
    case DurationType::V_256TH:     restBraille = BRAILLE_REST_256TH;
        break;
    case DurationType::V_512TH:     restBraille = String();
        break;                                                                                //not supported in braille
    case DurationType::V_1024TH:    restBraille = String();
        break;                                                                                //not supported in braille
    case DurationType::V_ZERO:      restBraille = String();
        break;                                                                                //not sure what this means
    case DurationType::V_MEASURE:   restBraille = BRAILLE_REST_MEASURE;
        break;
    case DurationType::V_INVALID:   restBraille = String();
        break;
    }

    for (int i = 0; i < rest->dots(); ++i) {
        restBraille += BRAILLE_DURATION_DOT;
    }

    String fermata = String();
    for (EngravingItem* el : rest->segment()->annotations()) {
        if (el->isFermata()) {
            fermata = brailleFermata(toFermata(el));
        }
    }
    std::vector<Slur*> restSlurs = slurs(rest);
    String slurBrailleBefore = brailleSlurBefore(rest, restSlurs);
    String slurBrailleAfter  = brailleSlurAfter(rest, restSlurs);
    std::vector<Hairpin*> restHairpins = hairpins(rest);
    String hairpinBrailleBefore = brailleHairpinBefore(rest, restHairpins);
    String hairpinBrailleAfter = brailleHairpinAfter(rest, restHairpins);

    String tupletBraille = brailleTuplet(rest->tuplet(), rest);

    String result = String();
    result += hairpinBrailleBefore;
    result += slurBrailleBefore;
    result += tupletBraille;
    result += restBraille;
    result += slurBrailleAfter;
    result += hairpinBrailleAfter;
    result += fermata;

    return result;
}

String Braille::brailleTempoText(TempoText* tempoText, int staffIdx)
{
    if (!tempoText) {
        return String();
    }
    resetOctave(staffIdx);
    // Sections 1.8 and 1.8.1. Page 42. Music Braille Code 2015.
    TDuration t1;
    TDuration t2;
    int len1;
    int len2;
    String text = tempoText->plainText();
    String firstPart = text.split(String(u" = ")).front();
    String secondPart = text.split(String(u" = ")).back();
    int x1 = TempoText::findTempoDuration(firstPart, len1, t1);
    int x2 = TempoText::findTempoDuration(secondPart, len2, t2);

    if (x1 != -1) {
        String dots1;
        String dots2;
        dots1 = brailleNote(u"C", t1.type(), t1.dots());
        if (x2 != -1) {
            dots2 = brailleNote(u"C", t2.type(), t2.dots());
            String result = BRAILLE_MUSIC_PARENTHESES + dots1 + BRAILLE_EQUALS_METRONOME + dots2 + BRAILLE_MUSIC_PARENTHESES;
            result += u" ";
            return result;
        } else {
            String result = BRAILLE_MUSIC_PARENTHESES + dots1 + BRAILLE_EQUALS_METRONOME + TextToUEBBraille().braille(secondPart)
                             + BRAILLE_MUSIC_PARENTHESES;
            result += u" ";
            return result;
        }
    } else {
        return u">" + TextToUEBBraille().braille(text.toLower()) + u"'";
    }
}

String Braille::brailleTie(Chord* chord)
{
    // This is not a chord
    if (!chord || chord->notes().size() < 2) {
        return String();
    }

    int nrTies = 0;
    Tie* firstTie = nullptr;
    for (Note* note : chord->notes()) {
        if (note->tieFor() != nullptr) {
            if (firstTie == nullptr) {
                firstTie = note->tieFor();
            }
            nrTies++;
        }
    }

    // There are no notes in this chord with ties
    // or there is just one note with tie
    if (nrTies < 2) {
        return String();
    }

    // There is at least one tie in the chord
    Chord* nextChord = firstTie->endNote()->chord();
    for (Note* chord1Note : chord->notes()) {
        for (Note* chord2Note : nextChord->notes()) {
            if (chord1Note->epitch() == chord2Note->epitch()
                && (!chord1Note->tieFor()
                    || chord1Note->tieFor() != chord2Note->tieBack())) {
                // Not all notes with the same pitch are tied in the
                // two chords, so we cannot use the chord tie symbol;
                // Each note that is tied will receive individual note tie symbol.
                // 10.2-3. Page 83. Music Braille Code 2015.
                return String();
            }
        }
    }

    return BRAILLE_TIE_CHORD;
}

String Braille::brailleTie(Note* note)
{
    if (!note || !note->tieFor() || !brailleTie(note->chord()).isEmpty()) {
        return String();
    }

    return BRAILLE_TIE;
}

String Braille::brailleTimeSig(TimeSig* timeSig)
{
    if (!timeSig || timeSig->segment()->isTimeSigAnnounceType()) {
        return String();
    }
    resetOctave(timeSig->staffIdx());

    String rez;
    StringAppender rezult(rez);
    if (timeSig->timeSigType() == TimeSigType::FOUR_FOUR) {
        return String(u".c");
    } else if (timeSig->timeSigType() == TimeSigType::ALLA_BREVE) {
        return String(u"_c");
    }
    std::map<String, String> numeratorToBraille;
    numeratorToBraille[u"1"] = String(Char(u'a'));
    numeratorToBraille[u"2"] = String(Char(u'b'));
    numeratorToBraille[u"3"] = String(Char(u'c'));
    numeratorToBraille[u"4"] = String(Char(u'd'));
    numeratorToBraille[u"5"] = String(Char(u'e'));
    numeratorToBraille[u"6"] = String(Char(u'f'));
    numeratorToBraille[u"7"] = String(Char(u'g'));
    numeratorToBraille[u"8"] = String(Char(u'h'));
    numeratorToBraille[u"9"] = String(Char(u'i'));
    numeratorToBraille[u"0"] = String(Char(u'j'));

    std::map<String, String> denominatorToBraille;
    denominatorToBraille[u"1"] = String(Char(u'1'));
    denominatorToBraille[u"2"] = String(Char(u'2'));
    denominatorToBraille[u"3"] = String(Char(u'3'));
    denominatorToBraille[u"4"] = String(Char(u'4'));
    denominatorToBraille[u"5"] = String(Char(u'5'));
    denominatorToBraille[u"6"] = String(Char(u'6'));
    denominatorToBraille[u"7"] = String(Char(u'7'));
    denominatorToBraille[u"8"] = String(Char(u'8'));
    denominatorToBraille[u"9"] = String(Char(u'9'));
    denominatorToBraille[u"0"] = String(Char(u'0'));

    rezult << u"#";

    for (Char n : String::number(timeSig->numerator()).toStdU16String()) {
        rezult << numeratorToBraille[String(n)];
    }

    for (Char d : String::number(timeSig->denominator()).toStdU16String()) {
        rezult << denominatorToBraille[String(d)];
    }

    rezult << u" ";
    rezult.flush();
    return rez;
}

String Braille::brailleTremolo(Chord* chord)
{
    if (chord->tremoloChordType() == TremoloChordType::TremoloSecondChord) {
        return String();
    }

    switch (chord->tremoloType()) {
    case TremoloType::R8:  return BRAILLE_TREMOLO_8THS;
    case TremoloType::R16: return BRAILLE_TREMOLO_16THS;
    case TremoloType::R32: return BRAILLE_TREMOLO_32NDS;
    case TremoloType::R64: return BRAILLE_TREMOLO_64THS;
    case TremoloType::C8:  return BRAILLE_TREMOLO_8THS_ALT;
    case TremoloType::C16: return BRAILLE_TREMOLO_16THS_ALT;
    case TremoloType::C32: return BRAILLE_TREMOLO_32NDS_ALT;
    case TremoloType::C64: return BRAILLE_TREMOLO_64THS_ALT;
    case TremoloType::BUZZ_ROLL: return String();     //TODO
    case TremoloType::INVALID_TREMOLO: return String();
    }
    return String();
}

String Braille::brailleTuplet(Tuplet* tuplet, DurationElement* el)
{
    if (tuplet == nullptr || tuplet->elements().empty() || *tuplet->elements().begin() != el) {
        return String();
    }

    if (tuplet->ratio().numerator() == 3) {
        // Special handling for triplets.
        return String(u"2"); // u'⠆' (dots 2-3)
    }

    return String(u"_") + String::number(tuplet->ratio().numerator()) + String(u"'");
}

String Braille::brailleVolta(Measure* measure, Volta* volta, int staffCount)
{
    if (!volta || volta->startMeasure() != measure || volta->text().isEmpty()) {
        return String();
    }

    // 17.1.1. Page 121. Music Braille Code 2015.
    resetOctave(staffCount);
    static const std::regex regex("(,|\\.| )");
    const StringList voltaNumbers = volta->text().split(regex);
    String result = String();
    for (const String& voltaNumber : voltaNumbers) {
        if (voltaNumber.isEmpty()) {
            continue;
        }
        result += String(u"#") + voltaNumber;
    }

    // Note: Normally the separator is only added in certain
    // conditions, but for simplicity we add it everytime
    result += u"'";

    return result;
}

String Braille::brailleHairpinBefore(ChordRest* chordRest, const std::vector<Hairpin*>& hairpins)
{
    if (!chordRest) {
        return String();
    }
    //TODO we are supposed to use line continuation 1 and 2 if there are multiple lines overlapping
    String result = String();
    for (Hairpin* hairpin : hairpins) {
        if (!hairpin || hairpin->startCR() != chordRest) {
            continue;
        }
        String beginTextBraille = String();
        if (!hairpin->beginText().isEmpty()) {
            //TODO handle symbols
            String beginText = hairpin->beginText().toLower();
            if (beginText.endsWith(u".")) {
                beginText = beginText.left(beginText.lastIndexOf(Char(u'.')));
            }
            if (beginText.endsWith(u"'")) {
                beginText = beginText.left(beginText.lastIndexOf(Char(u'\'')));
            }
            beginTextBraille = String(u">") + TextToUEBBraille().braille(beginText);
            resetOctave(hairpin->staffIdx());
        }

        switch (hairpin->hairpinType()) {
        case HairpinType::CRESC_HAIRPIN:
            result += beginTextBraille + BRAILLE_HAIRPIN_DIV_START;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::DIM_HAIRPIN:
            result += beginTextBraille + BRAILLE_HAIRPIN_CONV_START;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::CRESC_LINE:
        case HairpinType::DIM_LINE:
            result += beginTextBraille + BRAILLE_LINE_CONT_START_1;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::INVALID:
            ;
        }
    }

    return result;
}

String Braille::brailleHairpinAfter(ChordRest* chordRest, const std::vector<Hairpin*>& hairpins)
{
    if (!chordRest) {
        return String();
    }
    //TODO we are supposed to use line continuation 1 and 2 if there are multiple lines overlapping

    // 23.3.3.C says end of  *may* be omitted in some specific cases,
    // but since it is not mandatory, we don't do it for simplicity.
    // This needs to be accounted when using examples from MBC2015 for tests
    String result = String();
    for (Hairpin* hairpin : hairpins) {
        if (!hairpin || hairpin->endCR() != chordRest) {
            continue;
        }
        switch (hairpin->hairpinType()) {
        case HairpinType::CRESC_HAIRPIN:
            result += BRAILLE_HAIRPIN_DIV_END;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::DIM_HAIRPIN:
            result += BRAILLE_HAIRPIN_CONV_END;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::CRESC_LINE:
        case HairpinType::DIM_LINE:
            result += BRAILLE_LINE_CONT_END_1;
            resetOctave(hairpin->staffIdx());
            break;
        case HairpinType::INVALID:
            ;
        }
    }
    return result;
}

String Braille::brailleSlurBefore(ChordRest* chordRest, const std::vector<Slur*>& slurs)
{
    if (!chordRest || slurs.empty()) {
        return String();
    }

    // 13.4 Page 98. Music Braille Code 2015.
    if (isLongLongSlurConvergence(slurs)) {
        return BRAILLE_SLUR_BRACKET_START + BRAILLE_SLUR_BRACKET_END;
    }

    String longSlur = String();
    for (Slur* slur : slurs) {
        //13.3. Page 94. Braille Music Code 2015.
        if (isLongSlur(slur) && chordRest->segment() == slur->startSegment()) {
            longSlur += BRAILLE_SLUR_BRACKET_START;
        }
    }

    // TODO Implement 13.6 - 13.10.  Page 98. Music Braille Code 2015.

    return longSlur;
}

String Braille::brailleSlurAfter(ChordRest* chordRest, const std::vector<Slur*>& crSlurs)
{
    if (!chordRest || crSlurs.empty()) {
        return String();
    }

    // 13.4 Page 98. Music Braille Code 2015.
    if (isLongLongSlurConvergence(crSlurs)) {
        return String();
    }

    bool hasShortSlurSymbol = false;
    String longSlurBraille = String();
    String shortSlurBraille = String();

    for (Slur* slur : crSlurs) {
        // 13.2. Page 94. Braille Music Code 2015.
        // 13.5. Page 98. Music Braille Code 2015. In Braille, slurs are redundant on notes with ties
        if (isShortSlur(slur) && chordRest->segment() != slur->endSegment() && !hasTies(chordRest)) {
            hasShortSlurSymbol = true;
        }

        //13.3. Page 94. Braille Music Code 2015.
        if (isLongSlur(slur) && chordRest->segment() == slur->endSegment() && !isLongLongSlurConvergence(crSlurs)) {
            longSlurBraille += BRAILLE_SLUR_BRACKET_END;
        }
    }

    if (hasShortSlurSymbol) {
        std::vector<Slur*> nextCRSlurs;
        if (chordRest->segment()->next1()) {
            ChordRest* nextCR = chordRest->segment()->next1()->nextChordRest(chordRest->track());
            nextCRSlurs = slurs(nextCR);
        }

        // 13.4 Page 98. Music Braille Code 2015.
        if (isShortShortSlurConvergence(nextCRSlurs)) {
            shortSlurBraille = BRAILLE_SLUR_SHORT_CONVERGENCE;
        }
        // 13.2. Page 94. Braille Music Code 2015.
        else {
            shortSlurBraille = BRAILLE_SLUR_SHORT;
        }
    }
    // TODO Implement 13.6 - 13.10.  Page 98. Music Braille Code 2015.

    return shortSlurBraille + longSlurBraille;
}
 } // namespace
} // namespace mu::engraving

namespace muse::android {
ByteArray ScoreSession::exportBraille() const
{
    if (!m_score || !m_score->firstMeasure() || m_score->nstaves() == 0) return {};
    String result;
    return mu::engraving::Braille(m_score).write(result) ? result.toUtf8() : ByteArray();
}
}
