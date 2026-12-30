// SPDX-License-Identifier: GPL-3.0-only
#include "../app/package_catalog.h"
#include "../app/language_pack.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android;
int main(int argc,char** argv)
{
    assert(argc==2);
    const std::filesystem::path staged(argv[1]);
    auto sounds=allPackages(PackageKind::Sound), languages=allPackages(PackageKind::Language);
    assert(sounds.size()==soundPackCount && sounds.size()==17);
    assert(languages.size()>=34);
    const PackageId ru{PackageKind::Language,size_t(InterfaceLanguage::Russian)};
    assert(packageSpec(ru) && packageSpec(ru)->filename=="ru.mlp");
    assert(std::find(languages.begin(),languages.end(),ru)!=languages.end());
    assert(languageOffered(InterfaceLanguage::System) && languageOffered(InterfaceLanguage::English)
           && languageOffered(InterfaceLanguage::Russian) && languageOffered(InterfaceLanguage::Locale_af));
    assert(!languageOffered(InterfaceLanguage::Locale_ar));
    const auto choices=offeredLanguages(); assert(choices.size()==languages.size()+2);
    for(auto code:choices) assert(languageOffered(code));
    assert(nextOfferedLanguage(choices.back(),1)==choices.front());
    assert(nextOfferedLanguage(choices.front(),-1)==choices.back());
    assert(packagePath("/private",sounds.front())=="/private/sounds/ms-basic-1/ms-basic-pianos.sf3");
    assert(!packageSpec({PackageKind::Sound,9999}) && !packageSpec({PackageKind::Language,9999}));
    assert(!safePackageComponent("../foo") && !safePackageComponent("a/b") && !safePackageComponent(".."));
    const auto s=packageSpec(sounds[0]); assert(s && packageUrl(*s)->ends_with("ms-basic-1/ms-basic-pianos.sf3"));
    auto both=sounds;both.insert(both.end(),languages.begin(),languages.end());both.push_back(sounds[0]);
    auto selection=packageSelection(both);assert(selection && selection->items.size()==sounds.size()+languages.size());
    assert(!packageSelection({{PackageKind::Sound,999}}));
    uint64_t bytes=0;
    for (auto id:languages) {
        auto p=packageSpec(id);
        assert(p && p->locale==localization::locales[id.index].code);
        assert(p->remoteTag.empty() ? !packageUrl(*p) : packageUrl(*p).has_value());
        assert(packagePath("/private",id).parent_path().filename()==languagePackageFingerprint);
        std::ifstream in(staged/std::string(p->filename),std::ios::binary);
        assert(in.good());
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),{});
        assert(data.size()==p->bytes);
        auto pack=localization::LanguagePack::decode(data,p->locale);
        assert(pack);
        for (size_t group=0;group<3;++group) for (auto key:localization::packOrders[group])
            assert(!pack->value(group,key).empty());
        for(const auto& sound:soundPacks) {
            std::u16string label;
            for(const char* c=sound.label;*c;++c)label.push_back(char16_t(static_cast<unsigned char>(*c)));
            const auto key=localization::sourceId(label,TranslationDomain::Instrument);
            assert(key&&!pack->value(1,key).empty());
        }
        for (auto key:localization::packPluralIds) {
            auto forms=pack->pluralForms(key);
            assert(!forms.empty());
            for (auto form:forms) assert(!form.empty());
        }
        bytes+=p->bytes;
        data.back()^=1;
        assert(!localization::LanguagePack::decode(data,p->locale));
    }
    assert(bytes>0);
    std::cout<<"Package catalog: 17 sounds, complete external locale packs (including Russian), stable IDs, paths and decode verified\n";
}
