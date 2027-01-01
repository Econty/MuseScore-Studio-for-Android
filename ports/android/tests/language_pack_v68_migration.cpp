// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android::localization;
static std::vector<uint8_t> bytes(const std::filesystem::path& p){
    std::ifstream file(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),{}};
}
int main(int argc,char** argv){
    assert(argc==4);
    assert(std::size(v68MigrationRows)==70);
    assert(packFingerprint(false,true)==v68PackFingerprint&&packFingerprint(true)==v67PackFingerprint);
    size_t checked=0;
    for(const auto& row:v68MigrationRows){
        const auto name=std::string(row.locale)+".mlp";
        const auto current=bytes(std::filesystem::path(argv[1])/name);
        const auto old68=bytes(std::filesystem::path(argv[2])/name);
        const auto old67=bytes(std::filesystem::path(argv[3])/name);
        auto a=LanguagePack::decode(current,row.locale);
        auto b=LanguagePack::decode(old68,row.locale);
        auto c=LanguagePack::decode(old67,row.locale);
        assert(a&&b&&c);
        for(size_t i=0;i<v68AddedInterfaceIds.size();++i){
            const auto id=v68AddedInterfaceIds[i];
            assert(!row.values[i].empty()&&a->value(0,id)==row.values[i]&&b->value(0,id)==row.values[i]&&c->value(0,id)==row.values[i]);
        }
        // Compare every logical value, including deliberate English fallbacks
        // of incomplete locales. Migration must change only the new fields.
        for(size_t g=0;g<3;++g)for(auto id:packOrders[g])
            assert(a->value(g,id)==b->value(g,id)&&a->value(g,id)==c->value(g,id));
        for(auto id:packPluralIds){
            auto av=a->pluralForms(id),bv=b->pluralForms(id),cv=c->pluralForms(id);
            assert(std::equal(av.begin(),av.end(),bv.begin(),bv.end()));
            assert(std::equal(av.begin(),av.end(),cv.begin(),cv.end()));
        }
        assert(!LanguagePack::decode(old68,"wrong_locale"));
        auto corrupt=old68;corrupt.back()^=1;assert(!LanguagePack::decode(corrupt,row.locale));
        corrupt=old68;corrupt[8]^=1;assert(!LanguagePack::decode(corrupt,row.locale));
        ++checked;
    }
    std::cout<<"Native decoder: 70 current packs + 70 v68 packs + 70 v67 migrations matched all logical values; bad CRC/schema/locale rejected ("<<checked<<" locales)\n";
}
