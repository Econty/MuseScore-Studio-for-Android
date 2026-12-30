// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include <fstream>
#include <iterator>
#include <cassert>
#include <iostream>
using namespace muse::android;
constexpr std::pair<std::u16string_view, std::u16string_view> expectedInterface[] {
#include "../app/interface_ru.inc"
};
constexpr std::pair<std::u16string_view, std::u16string_view> expectedInstruments[] {
#include "../app/instrument_names_ru.inc"
};
int main(int argc, char** argv)
{
    using namespace localization;
    static_assert(int(InterfaceLanguage::Russian) == 2);
    assert(argc == 2);
    assert(locales[2].interface.empty() && locales[2].instruments.empty() && locales[2].upstream.empty() && locales[2].plural.empty());
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<uint8_t> data{std::istreambuf_iterator<char>(input),{}};
    const auto pack = LanguagePack::decode(data,"ru");
    assert(pack);
    assert(lookup(InterfaceLanguage::Russian,u"Cancel")==u"Cancel");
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
        assert(pack->text(entry.first,TranslationDomain::Interface) == entry.second);
        assert(lookup(InterfaceLanguage::English, entry.first) == entry.first);
    }
    for (const auto& entry : expectedInstruments) {
        assert(pack->text(entry.first, TranslationDomain::Instrument) == entry.second);
    }
    for(size_t group=0;group<3;++group) for(auto id:packOrders[group]) assert(!pack->value(group,id).empty());
    for(auto id:packPluralIds) {
        const auto forms=pack->pluralForms(id); assert(!forms.empty());
        for(auto form:forms)assert(!form.empty());
    }
    assert(pack->original(u"musescore", u"project", u"File “%1” is corrupted")==u"Файл «%1» повреждён");
    assert(pack->original(u"instruments", u"engraving/instruments", u"Acoustic Bass Guitar", u"acoustic-bass-guitar trackName")==u"Акустическая бас-гитара");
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
    assert(pack->value(2, bb) == u"Басовый кларнет (басовый ключ)");
    assert(pack->value(2, a) == u"Басовый кларнет (басовый ключ)");
    assert(pack->original(u"instruments", u"engraving/instruments", u"B. Cl.", u"bb-bass-clarinet-bass-clef shortName") == u"Бас. кл.");
    assert(pack->original(u"instruments", u"engraving/instruments", u"B. Cl.", u"a-bass-clarinet-bass-clef) shortName") == u"Б. кл.");
    assert(pack->original(u"musescore", u"palette", u"harmonics") == u"флажолеты");
    assert(pack->original(u"musescore", u"palette", u"normal") == u"обычный");
    assert(sourceId(u"Cloud scores", TranslationDomain::Interface) != 0);
    assert(pack->original(u"instruments", u"engraving/instruments", u"Winds", u"winds trackName") == u"Духовые");
    assert(pack->original(u"musescore", u"AlignSelect", u"Left-align text within its bounding box") == u"Выровнять текст по левому краю внутри рамки");
    assert(lookupOriginal(InterfaceLanguage::English, u"instruments", u"engraving/instruments", u"Winds", u"winds trackName") == u"Winds");
    assert(pack->plural(u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 1) == u"Точка на ладу %1");
    assert(pack->plural(u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 22) == u"%n точки на лад(у/ах) %1");
    assert(pack->plural(u"musescore", u"engraving", u"%n dot(s) on fret(s) %1", u"", 11) == u"%n точек на лад(у/ах) %1");
    assert(pack->text(u"Cloud scores",TranslationDomain::Interface) == u"Облачные партитуры");
    assert(pack->text(u"Could not open MuseScore.com",TranslationDomain::Interface) == u"Не удалось открыть MuseScore.com");
    assert(pack->text(u"%1 in %2",TranslationDomain::Interface) == u"%1 (%2)");
    assert(lookup(InterfaceLanguage::English, u"%1 in %2") == u"%1 in %2");
    assert(pack->text(u"unregistered key",TranslationDomain::Interface) == u"unregistered key");
    std::cout << std::size(packInterfaceIds) << " UI keys and " << std::size(packInstrumentIds) << " instrument keys, " << std::size(packUpstreamIds) << " upstream context keys verified\n";
}
