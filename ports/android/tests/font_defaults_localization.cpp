// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android::localization;
static std::vector<uint8_t> file(const std::filesystem::path& p) {
    std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};
}
int main(int argc,char** argv){
    assert(argc==2&&packFingerprint()==0x9eeb07a7d6c6309cULL);
    constexpr auto resource=u"musescore",context=u"EditStyleBase",
                    source=u"Automatically load style settings based on font";
    const auto id=originalId(resource,context,source,{});assert(id==0xff44394eba00d421ULL);
    int locales=0;
    for(const auto& row:touchWizardMigrationRows){
        const auto code=std::string(row.locale),name=code+".mlp";
        auto read=[&](const char* folder){return file(std::filesystem::path(argv[1])/folder/name);};
        auto current=read("current"),prior=read("prior"),legacy=read("v68");
        auto a=LanguagePack::decode(current,code),b=LanguagePack::decode(prior,code),c=LanguagePack::decode(legacy,code);
        assert(a&&b&&c);
        const auto v=a->original(resource,context,source);
        assert(!v.empty()&&v==a->value(2,id)&&v==b->original(resource,context,source)&&v==c->original(resource,context,source));
        if(code=="ru")assert(v==u"Автоматически загружать настройки стиля на основании шрифта");
        for(size_t g=0;g<3;++g)for(auto k:packOrders[g])assert(a->value(g,k)==b->value(g,k)&&a->value(g,k)==c->value(g,k));
        for(auto k:packPluralIds){
            const auto av=a->pluralForms(k);
            for(auto* other:{&*b,&*c}){const auto ov=other->pluralForms(k);assert(std::equal(av.begin(),av.end(),ov.begin(),ov.end()));}
        }
        auto bad=prior;bad.back()^=1;assert(!LanguagePack::decode(bad,code));assert(!LanguagePack::decode(prior,"wrong"));
        ++locales;
    }
    assert(locales==70);
    std::cout<<"Font Defaults localization PASS: 70 locales × 3 pack generations, exact original key, all logical current/old values match after empty-only fallback; CRC/locale rejection.\n";
}
