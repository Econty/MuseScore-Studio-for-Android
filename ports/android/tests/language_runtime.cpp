// SPDX-License-Identifier: GPL-3.0-only
#include "../app/interface_preferences.h"
#include "global/types/translatablestring.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc,char** argv)
{
    using namespace muse;
    using namespace muse::android;
    assert(argc==2);
    const std::filesystem::path root=argv[1];
    int reads=0;
    LanguageAssetReader reader=[&](const std::string& name) {
        ++reads;
        std::ifstream f(root/name,std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f),{}};
        return bytes.empty()?ByteArray{}:ByteArray(bytes.data(),bytes.size());
    };
    assert(setInterfaceLanguage(InterfaceLanguage::System,"fr_FR",reader));
    assert(activeInterfaceLanguageCode()=="fr");
    assert(reads==1);
    assert(uiText(u"Cancel")==u"Annuler");
    assert(uiOriginal(TranslatableString("engraving/instruments","Winds","winds trackName"))!=u"Winds");
    assert(uiInstrument(u"Winds","winds")!=u"Winds");
    const auto original=uiOriginal(TranslatableString("notation","%1 in %2","Transposing instrument displayed in the UI").arg(String(u"Cor"),String(u"Fa")));
    assert(original.contains(u"Cor")&&original.contains(u"Fa"));
    assert(uiText(u"Cloud scores")==u"Partitions dans le cloud"); // reviewed port translation
    assert(setInterfaceLanguage(InterfaceLanguage::Locale_fr,"en",reader)&&reads==1);
    assert(!setInterfaceLanguage(InterfaceLanguage::Locale_de,"en",{}));
    assert(activeInterfaceLanguageCode()=="fr"&&uiText(u"Cancel")==u"Annuler");
    assert(!setInterfaceLanguage(InterfaceLanguage::Russian,"fr",{}));
    assert(activeInterfaceLanguageCode()=="fr"&&uiText(u"Cancel")==u"Annuler");
    assert(setInterfaceLanguage(InterfaceLanguage::Russian,"fr",reader)&&reads==2);
    assert(uiText(u"Cancel")==u"Отмена");
    assert(uiOriginal(TranslatableString("global","%Ln byte(s)",nullptr,22))==u"22 байта");
    assert(uiOriginal(TranslatableString("palette","harmonics"))==u"флажолеты");
    assert(uiInstrument(u"B. Cl.", "bb-bass-clarinet-bass-clef", u"shortName")==u"Бас. кл.");
    assert(uiInstrument(u"B. Cl.", "a-bass-clarinet-bass-clef)", u"shortName")==u"Б. кл.");
    assert(setInterfaceLanguage(InterfaceLanguage::English,"ru",reader)&&reads==2);
    assert(uiText(u"Cancel")==u"Cancel");
    std::cout<<"Actual native localization controller: French, Russian, English, scoped original context, failed pack rollback and active-pack reuse verified.\n";
}
