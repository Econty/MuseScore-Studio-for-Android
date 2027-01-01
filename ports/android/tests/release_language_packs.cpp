// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include "../app/package_catalog.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android;
using namespace muse::android::localization;
static std::vector<uint8_t> bytes(const std::filesystem::path& p) {
    std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
    assert(argc==3&&packFingerprint()==0x9eeb07a7d6c6309cULL);
    assert(std::size(languagePackages)==45&&std::size(legacyV68LanguagePackages)==43);
    assert(std::string_view(languagePackageRemoteTag)=="lang-v2027.01.01");
    assert(std::string_view(languagePackageFingerprint)=="9eeb07a7d6c6309c");
    assert(std::string_view(legacyV68LanguagePackageFingerprint)=="288f0c3734e93691");
    size_t locales=0,complete=0,schemas=0;
    for(const auto& row:touchWizardMigrationRows){
        const std::string code(row.locale),name=code+".mlp";
        auto cur=bytes(std::filesystem::path(argv[1])/"current/localization"/name);
        auto a=LanguagePack::decode(cur,code);assert(a);++schemas;
        bool filled=true;
        for(int g=0;g<3;++g)for(auto id:packOrders[g])filled&=!a->value(g,id).empty();
        for(auto id:packPluralIds){auto forms=a->pluralForms(id);filled&=!forms.empty();for(auto& value:forms)filled&=!value.empty();}
        const auto iter=std::find_if(std::begin(languagePackages),std::end(languagePackages),[&](const auto& p){return p.locale==code;});
        assert(filled==(iter!=std::end(languagePackages)));
        if(filled){
            ++complete;auto spec=packageSpec({PackageKind::Language,size_t(iter->language)});assert(spec&&validPackage(*spec));
            auto expected=std::string("https://raw.githubusercontent.com/Econty/MuseScore-Studio-for-Android/refs/tags/lang-v2027.01.01/")+name;
            assert(packageUrl(*spec)==expected&&spec->bytes==cur.size());
            assert(bytes(std::filesystem::path(argv[2])/name)==cur);
        }
        for(auto folder:{"prior","v24","precomponents","preprint","v68","v67"}){
            auto old=bytes(std::filesystem::path(argv[1])/folder/name);
            auto b=LanguagePack::decode(old,code);assert(b);++schemas;
            for(int g=0;g<3;++g)for(auto id:packOrders[g]){
                auto v=b->value(g,id);if(!v.empty())assert(v==a->value(g,id));
            }
            for(auto id:packPluralIds) {
                const auto oldForms=b->pluralForms(id),currentForms=a->pluralForms(id);
                if(!oldForms.empty())assert(std::equal(oldForms.begin(),oldForms.end(),currentForms.begin(),currentForms.end()));
            }
            assert(!LanguagePack::decode(old,"wrong_locale"));old.back()^=1;assert(!LanguagePack::decode(old,code));
        }
        ++locales;
    }
    assert(locales==70&&complete==45&&schemas==490);
    for(auto& prev:legacyV68LanguagePackages){
        auto spec=legacyV68LanguagePackageSpec({PackageKind::Language,size_t(prev.language)});assert(spec&&validPackage(*spec));
        assert(packageUrl(*spec)==std::string(packageOrigin)+"lang-v2026.12.68/"+prev.filename);
        assert(legacyV68LanguagePackagePath("/fixture",{PackageKind::Language,size_t(prev.language)})==
            std::filesystem::path("/fixture/localization/288f0c3734e93691")/prev.filename);
    }
    assert(!legacyV68LanguagePackageSpec({PackageKind::Sound,0}));
    std::cout<<"Release localization PASS: 70 locales × 7 schemas = 490 native decodes; 45 only complete downloadable; exact tag URLs, old values retained, CRC/locale rejected, legacy cache paths validated.\n";
}
