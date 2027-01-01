// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Data from MuseScore 4.7.8 specialcharactersdialog.cpp; rendering is the
// port's native bounded, scrollable glyph grid (no Qt dependency).
#include "engraving/infrastructure/smufl.h"
#include "engraving/types/symnames.h"
#include <iterator>
namespace muse::android {
using mu::engraving::SymId;
using mu::engraving::Smufl;
inline constexpr SymId commonScoreSymbols[]{
    SymId::accidentalFlat,
    SymId::accidentalNatural,
    SymId::accidentalSharp,
    SymId::accidentalDoubleFlat,
    SymId::accidentalDoubleSharp,
    SymId::metNoteWhole,
    SymId::metNoteHalfUp,
    SymId::metNoteQuarterUp,
    SymId::metNote8thUp,
    SymId::metNote16thUp,
    SymId::metNote32ndUp,
    SymId::metNote64thUp,
    SymId::metNote128thUp,
    SymId::metAugmentationDot,
    SymId::tuplet3,
    SymId::restWholeLegerLine,
    SymId::restHalfLegerLine,
    SymId::restQuarter,
    SymId::rest8th,
    SymId::rest16th,
    SymId::rest32nd,
    SymId::rest64th,
    SymId::rest128th,
    SymId::segno,
    SymId::coda,
    SymId::segnoSerpent1,
    SymId::codaSquare,
    SymId::repeat1Bar,
    SymId::repeat2Bars,
    SymId::repeat4Bars,
    SymId::gClef,
    SymId::fClef,
    SymId::cClef,
    SymId::lyricsElisionNarrow,
    SymId::lyricsElision,
    SymId::lyricsElisionWide,
    SymId::dynamicPiano,
    SymId::dynamicMezzo,
    SymId::dynamicForte,
    SymId::dynamicNiente,
    SymId::dynamicRinforzando,
    SymId::dynamicSforzando,
    SymId::dynamicZ,
    SymId::space
};
inline constexpr char32_t unicodeAccidentals[]{ //better size and alignment, so put these first
    0x1d12b, // double flat
    0x266d, // flat
    0x266e, // natural
    0x266f, // sharp
    0x1d12a // double sharp
};
inline constexpr char32_t commonTextSymbols[]{
    0x00a9,      // &copy;

    // upper case ligatures
    0x00c0,      // &Agrave;
    0x00c1,      // &Aacute;
    0x00c2,      // &Acirc;
    0x00c3,      // &Atilde;
    0x00c4,      // &Auml;
    0x00c5,      // &Aring;
    0x00c6,      // &AElig;
    0x00c7,      // &Ccedil;
    0x00c8,      // &Egrave;
    0x00c9,      // &Eacute;
    0x00ca,      // &Ecirc;
    0x00cb,      // &Euml;
    0x00cc,      // &Igrave;
    0x00cd,      // &Iacute;
    0x00ce,      // &Icirc;
    0x00cf,      // &Iuml

    0x00d0,      // &ETH;
    0x00d1,      // &Ntilde;
    0x00d2,      // &Ograve;
    0x00d3,      // &Oacute;
    0x00d4,      // &Ocirc;
    0x00d5,      // &Otilde;
    0x00d6,      // &Ouml;
    0x00d7,      // &times;
    0x00d8,      // &Oslash;
    0x00d9,      // &Ugrave;
    0x00da,      // &Uacute;
    0x00db,      // &Ucirc;
    0x00dc,      // &Uuml;
    0x00dd,      // &Yacute;
    0x00de,      // &THORN;
    0x00df,      // &szlig;

    // upper case letters esperanto
    0x0108,      // &Ccirc; ?
    0x011c,      // &Gcirc; ?
    0x0124,      // &Hcirc; ?
    0x0134,      // &Jcirc; ?
    0x0152,      // &OElig;
    0x015c,      // &Scirc; ?
    0x0160,      // &Scaron;
    0x016c,      // &Ucaron; ?
    0x0178,      // &Yuml;

    // lower case ligatures
    0x00e0,      // &agrave;
    0x00e1,      // &aacute;
    0x00e2,      // &acirc;
    0x00e3,      // &atilde;
    0x00e4,      // &auml;
    0x00e5,      // &aring;
    0x00e6,      // &aelig;
    0x00e7,      // &ccdil;
    0x00e8,      // &egrave;
    0x00e9,      // &eacute;
    0x00ea,      // &ecirc;
    0x00eb,      // &euml;
    0x00ec,      // igrave;
    0x00ed,      // &iacute;
    0x00ee,      // &icirc;
    0x00ef,      // &iuml;

    0x00f0,      // &eth;
    0x00f1,      // &ntilde;
    0x00f2,      // &ograve;
    0x00f3,      // &oacute;
    0x00f4,      // &ocirc;
    0x00f5,      // &otilde;
    0x00f6,      // &ouml;
    0x00f7,      // &divide;
    0x00f8,      // &oslash;
    0x00f9,      // &ugrave;
    0x00fa,      // &uacute;
    0x00fb,      // &ucirc;
    0x00fc,      // &uuml;
    0x00fd,      // &yacute;
    0x00fe,      // &thorn;
    0x00ff,      // &yuml;

    // lower case letters esperanto
    0x0109,      // &ccirc; ?
    0x011d,      // &gcirc; ?
    0x0125,      // &hcirc; ?
    0x0135,      // &jcirc; ?
    0x0153,      // &oelig;
    0x015d,      // &scirc; ?
    0x0161,      // &scaron;
    0x016d,      // &ucaron; ?

    0x00BC,      // &frac14;
    0x00BD,      // &frac12;
    0x00BE,      // &frac34;
    0x2153,      // &frac13; ?
    0x2154,      // &frac23; ?
    0x2155,      // &frac15; ?
    0x2156,      // &frac25; ?
    0x2157,      // &frac35; ?
    0x2158,      // &frac45; ?
    0x2159,      // &frac16; ?
    0x215A,      // &frac56; ?
    0x215B,      // &frac18; ?
    0x215C,      // &frac38; ?
    0x215D,      // &frac58; ?
    0x215E,      // &frac78; ?

    //0x203F,    // undertie
    0x035c,      // curved ligature to connect two syllables
    //0x2040,    // character tie
    0x0361,      // curved ligature (top)

    0x2013,      // &endash
    0x2014,      // &emdash
    0x2018,      // &rsquo;
    0x2019,      // &lsquo;
    0x201C,      // &ldquo;
    0x201D,      // &rdquo;
    0x2039,      // &lsaquo;
    0x203A,      // &rsaquo;
    0x00AB,      // &laquo;
    0x00BB,      // &raquo;
    0x2020,      // &dagger;
    0x2021,      // &Dagger;
    0x2022,      // &bull;
    0x2026,      // &mldr;
    0x00A7,      // &sect;
    0x00B0,      // &deg;
    0x00B1,      // &pm;
    0x00B9,      // &sup1;
    0x00B2,      // &sup2;
    0x00B3,      // &sup3;

    0x0024,      // &dollar;
    0x20Ac,      // &euro;
    0x00A2,      // &cent;
    0x00A3,      // &pound;
    0x00A5,      // &yen;
};
struct SpecialUnicodeRange { char32_t first,last; const char16_t* name; };
inline constexpr SpecialUnicodeRange specialUnicodeRanges[]{
    { 0x0020, 0x007F, u"Basic Latin" },
    { 0x0080, 0x00FF, u"Latin-1 Supplement" },
    { 0x0100, 0x017F, u"Latin Extended-A" },
    { 0x0180, 0x024F, u"Latin Extended-B" },
    { 0x0250, 0x02AF, u"IPA Extensions" },
    { 0x02B0, 0x02FF, u"Spacing Modifier Letters" },
    { 0x0300, 0x036F, u"Combining Diacritical Marks" },
    { 0x0370, 0x03FF, u"Greek and Coptic" },
    { 0x0400, 0x04FF, u"Cyrillic" },
    { 0x0500, 0x052F, u"Cyrillic Supplement" },
    { 0x0530, 0x058F, u"Armenian" },
    { 0x0590, 0x05FF, u"Hebrew" },
    { 0x0600, 0x06FF, u"Arabic" },
    { 0x0700, 0x074F, u"Syriac" },
    { 0x0750, 0x077F, u"Arabic Supplement" },
    { 0x0780, 0x07BF, u"Thaana" },
    { 0x07C0, 0x07FF, u"NKo" },
    { 0x0800, 0x083F, u"Samaritan" },
    { 0x0840, 0x085F, u"Mandaic" },
    { 0x0860, 0x086F, u"Syriac Supplement" },
    { 0x08A0, 0x08FF, u"Arabic Extended-A" },
    { 0x0900, 0x097F, u"Devanagari" },
    { 0x0980, 0x09FF, u"Bengali" },
    { 0x0A00, 0x0A7F, u"Gurmukhi" },
    { 0x0A80, 0x0AFF, u"Gujarati" },
    { 0x0B00, 0x0B7F, u"Oriya" },
    { 0x0B80, 0x0BFF, u"Tamil" },
    { 0x0C00, 0x0C7F, u"Telugu" },
    { 0x0C80, 0x0CFF, u"Kannada" },
    { 0x0D00, 0x0D7F, u"Malayalam" },
    { 0x0D80, 0x0DFF, u"Sinhala" },
    { 0x0E00, 0x0E7F, u"Thai" },
    { 0x0E80, 0x0EFF, u"Lao" },
    { 0x0F00, 0x0FFF, u"Tibetan" },
    { 0x1000, 0x109F, u"Myanmar" },
    { 0x10A0, 0x10FF, u"Georgian" },
    { 0x1100, 0x11FF, u"Hangul Jamo" },
    { 0x1200, 0x137F, u"Ethiopic" },
    { 0x1380, 0x139F, u"Ethiopic Supplement" },
    { 0x13A0, 0x13FF, u"Cherokee" },
    { 0x1400, 0x167F, u"Unified Canadian Aboriginal Syllabics" },
    { 0x1680, 0x169F, u"Ogham" },
    { 0x16A0, 0x16FF, u"Runic" },
    { 0x1700, 0x171F, u"Tagalog" },
    { 0x1720, 0x173F, u"Hanunoo" },
    { 0x1740, 0x175F, u"Buhid" },
    { 0x1760, 0x177F, u"Tagbanwa" },
    { 0x1780, 0x17FF, u"Khmer" },
    { 0x1800, 0x18AF, u"Mongolian" },
    { 0x18B0, 0x18FF, u"Unified Canadian Aboriginal Syllabics Extended" },
    { 0x1900, 0x194F, u"Limbu" },
    { 0x1950, 0x197F, u"Tai Le" },
    { 0x1980, 0x19DF, u"New Tai Lue" },
    { 0x19E0, 0x19FF, u"Khmer Symbols" },
    { 0x1A00, 0x1A1F, u"Buginese" },
    { 0x1A20, 0x1AAF, u"Tai Tham" },
    { 0x1AB0, 0x1AFF, u"Combining Diacritical Marks Extended" },
    { 0x1B00, 0x1B7F, u"Balinese" },
    { 0x1B80, 0x1BBF, u"Sundanese" },
    { 0x1BC0, 0x1BFF, u"Batak" },
    { 0x1C00, 0x1C4F, u"Lepcha" },
    { 0x1C50, 0x1C7F, u"Ol Chiki" },
    { 0x1C80, 0x1C8F, u"Cyrillic Extended-C" },
    { 0x1C90, 0x1CBF, u"Georgian Extended" },
    { 0x1CC0, 0x1CCF, u"Sundanese Supplement" },
    { 0x1CD0, 0x1CFF, u"Vedic Extensions" },
    { 0x1D00, 0x1D7F, u"Phonetic Extensions" },
    { 0x1D80, 0x1DBF, u"Phonetic Extensions Supplement" },
    { 0x1DC0, 0x1DFF, u"Combining Diacritical Marks Supplement" },
    { 0x1E00, 0x1EFF, u"Latin Extended Additional" },
    { 0x1F00, 0x1FFF, u"Greek Extended" },
    { 0x2000, 0x206F, u"General Punctuation" },
    { 0x2070, 0x209F, u"Superscripts and Subscripts" },
    { 0x20A0, 0x20CF, u"Currency Symbols" },
    { 0x20D0, 0x20FF, u"Combining Diacritical Marks for Symbols" },
    { 0x2100, 0x214F, u"Letterlike Symbols" },
    { 0x2150, 0x218F, u"Number Forms" },
    { 0x2190, 0x21FF, u"Arrows" },
    { 0x2200, 0x22FF, u"Mathematical Operators" },
    { 0x2300, 0x23FF, u"Miscellaneous Technical" },
    { 0x2400, 0x243F, u"Control Pictures" },
    { 0x2440, 0x245F, u"Optical Character Recognition" },
    { 0x2460, 0x24FF, u"Enclosed Alphanumerics" },
    { 0x2500, 0x257F, u"Box Drawing" },
    { 0x2580, 0x259F, u"Block Elements" },
    { 0x25A0, 0x25FF, u"Geometric Shapes" },
    { 0x2600, 0x26FF, u"Miscellaneous Symbols" },
    { 0x2700, 0x27BF, u"Dingbats" },
    { 0x27C0, 0x27EF, u"Miscellaneous Mathematical Symbols-A" },
    { 0x27F0, 0x27FF, u"Supplemental Arrows-A" },
    { 0x2800, 0x28FF, u"Braille Patterns" },
    { 0x2900, 0x297F, u"Supplemental Arrows-B" },
    { 0x2980, 0x29FF, u"Miscellaneous Mathematical Symbols-B" },
    { 0x2A00, 0x2AFF, u"Supplemental Mathematical Operators" },
    { 0x2B00, 0x2BFF, u"Miscellaneous Symbols and Arrows" },
    { 0x2C00, 0x2C5F, u"Glagolitic" },
    { 0x2C60, 0x2C7F, u"Latin Extended-C" },
    { 0x2C80, 0x2CFF, u"Coptic" },
    { 0x2D00, 0x2D2F, u"Georgian Supplement" },
    { 0x2D30, 0x2D7F, u"Tifinagh" },
    { 0x2D80, 0x2DDF, u"Ethiopic Extended" },
    { 0x2DE0, 0x2DFF, u"Cyrillic Extended-A" },
    { 0x2E00, 0x2E7F, u"Supplemental Punctuation" },
    { 0x2E80, 0x2EFF, u"CJK Radicals Supplement" },
    { 0x2F00, 0x2FDF, u"Kangxi Radicals" },
    { 0x2FF0, 0x2FFF, u"Ideographic Description Characters" },
    { 0x3000, 0x303F, u"CJK Symbols and Punctuation" },
    { 0x3040, 0x309F, u"Hiragana" },
    { 0x30A0, 0x30FF, u"Katakana" },
    { 0x3100, 0x312F, u"Bopomofo" },
    { 0x3130, 0x318F, u"Hangul Compatibility Jamo" },
    { 0x3190, 0x319F, u"Kanbun" },
    { 0x31A0, 0x31BF, u"Bopomofo Extended" },
    { 0x31C0, 0x31EF, u"CJK Strokes" },
    { 0x31F0, 0x31FF, u"Katakana Phonetic Extensions" },
    { 0x3200, 0x32FF, u"Enclosed CJK Letters and Months" },
    { 0x3300, 0x33FF, u"CJK Compatibility" },
    { 0x3400, 0x4DB5, u"CJK Unified Ideographs Extension A" },
    { 0x4DC0, 0x4DFF, u"Yijing Hexagram Symbols" },
    { 0x4E00, 0x9FCC, u"CJK Unified Ideographs" },
    { 0xA000, 0xA48F, u"Yi Syllables" },
    { 0xA490, 0xA4CF, u"Yi Radicals" },
    { 0xA4D0, 0xA4FF, u"Lisu" },
    { 0xA500, 0xA63F, u"Vai" },
    { 0xA640, 0xA69F, u"Cyrillic Extended-B" },
    { 0xA6A0, 0xA6FF, u"Bamum" },
    { 0xA700, 0xA71F, u"Modifier Tone Letters" },
    { 0xA720, 0xA7FF, u"Latin Extended-D" },
    { 0xA800, 0xA82F, u"Syloti Nagri" },
    { 0xA830, 0xA83F, u"Common Indic Number Forms" },
    { 0xA840, 0xA87F, u"Phags-pa" },
    { 0xA880, 0xA8DF, u"Saurashtra" },
    { 0xA8E0, 0xA8FF, u"Devanagari Extended" },
    { 0xA900, 0xA92F, u"Kayah Li" },
    { 0xA930, 0xA95F, u"Rejang" },
    { 0xA960, 0xA97F, u"Hangul Jamo Extended-A" },
    { 0xA980, 0xA9DF, u"Javanese" },
    { 0xA9E0, 0xA9FF, u"Myanmar Extended-B" },
    { 0xAA00, 0xAA5F, u"Cham" },
    { 0xAA60, 0xAA7F, u"Myanmar Extended-A" },
    { 0xAA80, 0xAADF, u"Tai Viet" },
    { 0xAAE0, 0xAAFF, u"Meetei Mayek Extensions" },
    { 0xAB00, 0xAB2F, u"Ethiopic Extended-A" },
    { 0xAB30, 0xAB6F, u"Latin Extended-E" },
    { 0xAB70, 0xABBF, u"Cherokee Supplement" },
    { 0xABC0, 0xABFF, u"Meetei Mayek" },
    { 0xAC00, 0xD7A3, u"Hangul Syllables" },
    { 0xD7B0, 0xD7FF, u"Hangul Jamo Extended-B" },
    { 0xD800, 0xDB7F, u"High Surrogates" },
    { 0xDB80, 0xDBFF, u"High Private Use Surrogates" },
    { 0xDC00, 0xDFFF, u"Low Surrogates" },
    { 0x10000, 0x1007F, u"Linear B Syllabary" },
    { 0x10080, 0x100FF, u"Linear B Ideograms" },
    { 0x10100, 0x1013F, u"Aegean Numbers" },
    { 0x10140, 0x1018F, u"Ancient Greek Numbers" },
    { 0x10190, 0x101CF, u"Ancient Symbols" },
    { 0x101D0, 0x101FF, u"Phaistos Disc" },
    { 0x10280, 0x1029F, u"Lycian" },
    { 0x102A0, 0x102DF, u"Carian" },
    { 0x102E0, 0x102FF, u"Coptic Epact Numbers" },
    { 0x10300, 0x1032F, u"Old Italic" },
    { 0x10330, 0x1034F, u"Gothic" },
    { 0x10350, 0x1037F, u"Old Permic" },
    { 0x10380, 0x1039F, u"Ugaritic" },
    { 0x103A0, 0x103DF, u"Old Persian" },
    { 0x10400, 0x1044F, u"Deseret" },
    { 0x10450, 0x1047F, u"Shavian" },
    { 0x10480, 0x104AF, u"Osmanya" },
    { 0x104B0, 0x104FF, u"Osage" },
    { 0x10500, 0x1052F, u"Elbasan" },
    { 0x10530, 0x1056F, u"Caucasian Albanian" },
    { 0x10600, 0x1077F, u"Linear A" },
    { 0x10800, 0x1083F, u"Cypriot Syllabary" },
    { 0x10840, 0x1085F, u"Imperial Aramaic" },
    { 0x10860, 0x1087F, u"Palmyrene" },
    { 0x10880, 0x108AF, u"Nabataean" },
    { 0x108E0, 0x108EF, u"Hatran" },
    { 0x10900, 0x1091F, u"Phoenician" },
    { 0x10920, 0x1093F, u"Lydian" },
    { 0x10980, 0x1099F, u"Meroitic Hieroglyphs" },
    { 0x109A0, 0x109FF, u"Meroitic Cursive" },
    { 0x10A00, 0x10A5F, u"Kharoshthi" },
    { 0x10A60, 0x10A7F, u"Old South Arabian" },
    { 0x10A80, 0x10A9F, u"Old North Arabian" },
    { 0x10AC0, 0x10AFF, u"Manichaean" },
    { 0x10B00, 0x10B3F, u"Avestan" },
    { 0x10B40, 0x10B5F, u"Inscriptional Parthian" },
    { 0x10B60, 0x10B7F, u"Inscriptional Pahlavi" },
    { 0x10B80, 0x10BAF, u"Psalter Pahlavi" },
    { 0x10C00, 0x10C4F, u"Old Turkic" },
    { 0x10C80, 0x10CFF, u"Old Hungarian" },
    { 0x10D00, 0x10D3F, u"Hanifi Rohingya" },
    { 0x10E60, 0x10E7F, u"Rumi Numeral Symbols" },
    { 0x10E80, 0x10EBF, u"Yezidi" },
    { 0x10F00, 0x10F2F, u"Old Sogdian" },
    { 0x10F30, 0x10F6F, u"Sogdian" },
    { 0x10FB0, 0x10FDF, u"Chorasmian" },
    { 0x10FE0, 0x10FFF, u"Elymaic" },
    { 0x11000, 0x1107F, u"Brahmi" },
    { 0x11080, 0x110CF, u"Kaithi" },
    { 0x110D0, 0x110FF, u"Sora Sompeng" },
    { 0x11100, 0x1114F, u"Chakma" },
    { 0x11150, 0x1117F, u"Mahajani" },
    { 0x11180, 0x111DF, u"Sharada" },
    { 0x111E0, 0x111FF, u"Sinhala Archaic Numbers" },
    { 0x11200, 0x1124F, u"Khojki" },
    { 0x11280, 0x112AF, u"Multani" },
    { 0x112B0, 0x112FF, u"Khudawadi" },
    { 0x11300, 0x1137F, u"Grantha" },
    { 0x11400, 0x1147F, u"Newa" },
    { 0x11480, 0x114DF, u"Tirhuta" },
    { 0x11580, 0x115FF, u"Siddham" },
    { 0x11600, 0x1165F, u"Modi" },
    { 0x11660, 0x1167F, u"Mongolian Supplement" },
    { 0x11680, 0x116CF, u"Takri" },
    { 0x11700, 0x1173F, u"Ahom" },
    { 0x11800, 0x1184F, u"Dogra" },
    { 0x118A0, 0x118FF, u"Warang Citi" },
    { 0x11900, 0x1195F, u"Dives Akuru" },
    { 0x116A0, 0x119FF, u"Nandinagari" },
    { 0x11A00, 0x11A4F, u"Zanabazer Square" },
    { 0x11A50, 0x11AAF, u"Soyombo" },
    { 0x11AC0, 0x11AFF, u"Pau Cin Hau" },
    { 0x11C00, 0x11C6F, u"Bhaiksuki" },
    { 0x11C70, 0x11CBF, u"Marchen" },
    { 0x11D00, 0x11D5F, u"Masaram Gondi" },
    { 0x11D60, 0x11DAF, u"Gunjala Gondi" },
    { 0x11EE0, 0x11EFF, u"Makasar" },
    { 0x11FB0, 0x11FBF, u"Lisu Supplement" },
    { 0x11FC0, 0x11FFF, u"Tamil Supplement" },
    { 0x12000, 0x123FF, u"Cuneiform" },
    { 0x12400, 0x1247F, u"Cuneiform Numbers and Punctuation" },
    { 0x12480, 0x1254F, u"Early Dynastic Cuneiform" },
    { 0x13000, 0x1342F, u"Egyptian Hieroglyphs" },
    { 0x13430, 0x1343F, u"Egyptian Hieroglyph Format Controls" },
    { 0x14400, 0x1467F, u"Anatolian Hieroglyphs" },
    { 0x16800, 0x16A3F, u"Bamum Supplement" },
    { 0x16A40, 0x16A6F, u"Mro" },
    { 0x16AD0, 0x16AFF, u"Bassa Vah" },
    { 0x16B00, 0x16B8F, u"Pahawh Hmong" },
    { 0x16E40, 0x16E9F, u"Medefaidrin" },
    { 0x16F00, 0x16F9F, u"Miao" },
    { 0x16FE0, 0x16FFF, u"Ideographic Symbols and Punctuation" },
    { 0x18800, 0x18AFF, u"Tangut Components" },
    { 0x18B00, 0x16CFF, u"Khitan Small Script" },
    { 0x18D00, 0x16D8F, u"Tangut Supplement" },
    { 0x1B000, 0x1B0FF, u"Kana Supplement" },
    { 0x1B100, 0x1B12F, u"Kana Extended-A" },
    { 0x1B130, 0x1B16F, u"Small Kana Extension" },
    { 0x1B170, 0x1B2FF, u"Nushu" },
    { 0x1BC00, 0x1BC9F, u"Duployan" },
    { 0x1BCA0, 0x1BCAF, u"Shorthand Format Controls" },
    { 0x1D000, 0x1D0FF, u"Byzantine Musical Symbols" },
    { 0x1D100, 0x1D1FF, u"Musical Symbols" },
    { 0x1D200, 0x1D24F, u"Ancient Greek Musical Notation" },
    { 0x1D300, 0x1D35F, u"Tai Xuan Jing Symbols" },
    { 0x1D360, 0x1D37F, u"Counting Rod Numerals" },
    { 0x1D400, 0x1D7FF, u"Mathematical Alphanumeric Symbols" },
    { 0x1D800, 0x1DAAF, u"Sutton SignWriting" },
    { 0x1E000, 0x1E02F, u"Glagolitic Supplement" },
    { 0x1E100, 0x1E14F, u"Nyiakeng Puachue Hmong" },
    { 0x1E2C0, 0x1E2FF, u"Wancho" },
    { 0x1E800, 0x1E8DF, u"Mende Kikakui" },
    { 0x1E900, 0x1E95F, u"Adlam" },
    { 0x1EC70, 0x1ECBF, u"Indic Siyaq Numbers" },
    { 0x1ED00, 0x1ED4F, u"Ottoman Siyaq Numbers" },
    { 0x1EE00, 0x1EEFF, u"Arabic Mathematical Alphabetic Symbols" },
    { 0x1F000, 0x1F02F, u"Mahjong Tiles" },
    { 0x1F030, 0x1F09F, u"Domino Tiles" },
    { 0x1F0A0, 0x1F0FF, u"Playing Cards" },
    { 0x1F100, 0x1F1FF, u"Enclosed Alphanumeric Supplement" },
    { 0x1F200, 0x1F2FF, u"Enclosed Ideographic Supplement" },
    { 0x1F300, 0x1F5FF, u"Miscellaneous Symbols and Pictographs" },
    { 0x1F600, 0x1F64F, u"Emoticons (Emoji)" },
    { 0x1F650, 0x1F67F, u"Ornamental Dingbats" },
    { 0x1F680, 0x1F6FF, u"Transport and Map Symbols" },
    { 0x1F700, 0x1F77F, u"Alchemical Symbols" },
    { 0x1F780, 0x1F7FF, u"Geometric Shapes Extended" },
    { 0x1F800, 0x1F8FF, u"Supplemental Arrows-C" },
    { 0x1F900, 0x1F9FF, u"Supplemental Symbols and Pictographs" },
    { 0x1FA00, 0x1FA6F, u"Chess Symbols" },
    { 0x1FA70, 0x1FAFF, u"Symbols and Pictographs Extended-A" },
    { 0x1FB00, 0x1FBFF, u"Symbols for Legacy Computing" },
    { 0x20000, 0x2A6D6, u"CJK Unified Ideographs Extension B" },
    { 0x2A700, 0x2B734, u"CJK Unified Ideographs Extension C" },
    { 0x2B740, 0x2B81D, u"CJK Unified Ideographs Extension D" },
    { 0x2F800, 0x2F81D, u"CJK Compatibility Ideographs Supplement" },
    { 0xE0001, 0xE007F, u"Tags" },
    { 0xE0100, 0xE01EF, u"Variation Selectors Supplement" },
    { 0xF0000, 0xFFFFD, u"Supplementary Private Use Area-A" },
    { 0x100000, 0x10FFFD, u"Supplementary Private Use Area-B" },
};
struct SpecialCharacterCell { int code=0; bool scoreSymbol=false; bool valid=false; };
inline size_t specialCategoryCount(int tab){return tab==1?Smufl::smuflRanges().size():tab==2?std::size(specialUnicodeRanges):0;}
inline size_t specialCharacterCount(int tab,int group){
    if(tab==0)return std::size(unicodeAccidentals)+std::size(commonScoreSymbols)+std::size(commonTextSymbols);
    if(group<0||size_t(group)>=specialCategoryCount(tab))return 0;
    if(tab==1)return std::next(Smufl::smuflRanges().begin(),group)->second.size();
    const auto& range=specialUnicodeRanges[group];return size_t(range.last-range.first)+1;
}
inline SpecialCharacterCell specialCharacterCell(int tab,int group,size_t index){
    if(index>=specialCharacterCount(tab,group))return {};
    if(tab==0){
        if(index<std::size(unicodeAccidentals))return {int(unicodeAccidentals[index]),false,true};
        index-=std::size(unicodeAccidentals);
        if(index<std::size(commonScoreSymbols))return {int(commonScoreSymbols[index]),true,true};
        index-=std::size(commonScoreSymbols);return {int(commonTextSymbols[index]),false,true};
    }
    if(tab==1)return {int(std::next(Smufl::smuflRanges().begin(),group)->second[index]),true,true};
    const auto code=specialUnicodeRanges[group].first+index;
    return {int(code),false,code<=0x10ffff&&!(code>=0xd800&&code<=0xdfff)&&code>=0x20};
}
}
