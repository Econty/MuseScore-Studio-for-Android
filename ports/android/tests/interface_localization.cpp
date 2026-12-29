// SPDX-License-Identifier: GPL-3.0-only
#include "../app/interface_localization.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
constexpr std::pair<std::u16string_view, std::u16string_view> expectedInterface[] {
#include "../app/interface_ru.inc"
};
constexpr std::pair<std::u16string_view, std::u16string_view> expectedInstruments[] {
#include "../app/instrument_names_ru.inc"
};
int main()
{
    using namespace localization;
    assert(substituteNumerus(u"%Ln bytes; %n items, %1; %Ln again", 12) == u"12 bytes; 12 items, %1; 12 again");
    assert(substituteNumerus(u"%Ln byte(s)", -1) == u"%Ln byte(s)");
    assert(substituteNumerus(u"%n notes", 0) == u"0 notes");

    static_assert(resolve(InterfaceLanguage::System, "ru_RU.UTF-8") == InterfaceLanguage::Russian);
    static_assert(resolve(InterfaceLanguage::System, "ru-RU") == InterfaceLanguage::Russian);
    static_assert(resolve(InterfaceLanguage::System, "ja") == InterfaceLanguage::Locale_ja);
    static_assert(resolve(InterfaceLanguage::System, "xx") == InterfaceLanguage::English);
    static_assert(resolve(InterfaceLanguage::English, "ru") == InterfaceLanguage::English);
    static_assert(resolve(InterfaceLanguage::Russian, "en") == InterfaceLanguage::Russian);
    static_assert(resolve(static_cast<InterfaceLanguage>(99), "ru") == InterfaceLanguage::English);
    for (const auto& entry : expectedInterface) {
        assert(lookup(InterfaceLanguage::Russian, entry.first) == entry.second);
        assert(lookup(InterfaceLanguage::English, entry.first) == entry.first);
    }
    for (const auto& entry : expectedInstruments) {
        assert(lookup(InterfaceLanguage::Russian, entry.first, TranslationDomain::Instrument) == entry.second);
    }
    // Russian should never fall back due to an empty upstream record.
    for (const auto& entry : ru_Upstream)
        if (entry.id != 0xffffffffffffffffULL) assert(!entry.text.empty());
    for (const auto& entry : ru_Plural)
        if (entry.id != 0xffffffffffffffffULL) assert(entry.count && !entry.forms[0].empty());
    assert(lookupOriginal(InterfaceLanguage::Russian, u"musescore", u"project", u"File “%1” is corrupted") == u"Файл «%1» повреждён");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"instruments", u"engraving/instruments", u"Acoustic Bass Guitar", u"acoustic-bass-guitar trackName") == u"Акустическая бас-гитара");
    // The pinned TS files use CLDR slots (including categories unused by
    // integers). Do not apply Qt's legacy two/three-slot numbering to them.
    constexpr std::array counts {0, 1, 2, 5, 11, 21, 22, 25};
    constexpr std::array english {1, 0, 1, 1, 1, 1, 1, 1};
    constexpr std::array french {0, 0, 2, 2, 2, 2, 2, 2};
    constexpr std::array russian {2, 0, 1, 2, 2, 0, 1, 2};
    constexpr std::array polish {2, 0, 1, 2, 2, 2, 1, 2};
    for (size_t i = 0; i < counts.size(); ++i) {
        assert(pluralIndex("en", counts[i], 2) == english[i]);
        assert(pluralIndex("fr", counts[i], 3) == french[i]);
        assert(pluralIndex("ru", counts[i], 4) == russian[i]);
        assert(pluralIndex("pl", counts[i], 4) == polish[i]);
        assert(pluralIndex("ja", counts[i], 1) == 0);
    }
    assert(pluralIndex("fr", 1000000, 3) == 1);
    constexpr auto bb = originalId(u"instruments", u"engraving/instruments", u"Bass Clarinet (bass clef)", u"bb-bass-clarinet-bass-clef trackName");
    constexpr auto a = originalId(u"instruments", u"engraving/instruments", u"Bass Clarinet (bass clef)", u"a-bass-clarinet-bass-clef) trackName");
    static_assert(bb != a);
    assert(lookupId(ru_Upstream, bb) == u"Басовый кларнет (басовый ключ)");
    assert(lookupId(ru_Upstream, a) == u"Басовый кларнет (басовый ключ)");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"instruments", u"engraving/instruments", u"B. Cl.", u"bb-bass-clarinet-bass-clef shortName") == u"Бас. кл.");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"instruments", u"engraving/instruments", u"B. Cl.", u"a-bass-clarinet-bass-clef) shortName") == u"Б. кл.");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"musescore", u"palette", u"harmonics") == u"флажолеты");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"musescore", u"palette", u"normal") == u"обычный");
    assert(sourceId(u"Cloud scores", TranslationDomain::Interface) != 0);
    assert(lookupOriginal(InterfaceLanguage::Russian, u"instruments", u"engraving/instruments", u"Winds", u"winds trackName") == u"Духовые");
    assert(lookupOriginal(InterfaceLanguage::Russian, u"musescore", u"AlignSelect", u"Left-align text within its bounding box") == u"Выровнять текст по левому краю внутри рамки");
    assert(lookupOriginal(InterfaceLanguage::English, u"instruments", u"engraving/instruments", u"Winds", u"winds trackName") == u"Winds");
    assert(lookupOriginalPlural(InterfaceLanguage::Russian, u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 1) == u"Точка на ладу %1");
    assert(lookupOriginalPlural(InterfaceLanguage::Russian, u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 22) == u"%n точки на лад(у/ах) %1");
    assert(lookupOriginalPlural(InterfaceLanguage::Russian, u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 11) == u"%n точек на лад(у/ах) %1");
    assert(lookup(InterfaceLanguage::Russian, u"Cloud scores") == u"Облачные партитуры");
    assert(lookup(InterfaceLanguage::Russian, u"Could not open MuseScore.com") == u"Не удалось открыть MuseScore.com");
    assert(lookup(InterfaceLanguage::Russian, u"%1 in %2") == u"%1 (%2)");
    assert(lookup(InterfaceLanguage::English, u"%1 in %2") == u"%1 in %2");
    assert(lookup(InterfaceLanguage::Russian, u"unregistered key") == u"unregistered key");
    std::cout << std::size(ru_Interface) - 1 << " UI keys and " << std::size(ru_Instruments) - 1 << " instrument keys, " << std::size(ru_Upstream) - 1 << " upstream context keys verified\n";
}
