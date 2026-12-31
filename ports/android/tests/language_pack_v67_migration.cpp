// SPDX-License-Identifier: GPL-3.0-only
#include "../app/language_pack.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android::localization;
int main(int argc,char** argv) {
    assert(argc>=2);
    size_t checked=0;
    assert(std::size(v67MigrationRows)==70);
    for(int i=1;i<argc;++i) {
        std::string path(argv[i]);
        std::string locale=path.substr(path.find_last_of('/')+1);
        locale.resize(locale.size()-4);
        std::ifstream file(path,std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),{});
        auto pack=LanguagePack::decode(bytes,locale);
        assert(pack);
        const V67MigrationRow* row=nullptr;
        for(auto& r:v67MigrationRows)if(r.locale==locale)row=&r;
        assert(row);
        for(size_t j=0;j<v67AddedInterfaceIds.size();++j)
            assert(pack->value(0,v67AddedInterfaceIds[j])==row->values[j]);
        for(size_t g=0;g<3;++g)
            for(auto id:packOrders[g])assert(!pack->value(g,id).empty());
        for(auto id:packPluralIds) {
            auto forms=pack->pluralForms(id);
            assert(!forms.empty());
            for(const auto& v:forms)assert(!v.empty());
        }
        assert(!LanguagePack::decode(bytes,"not_the_locale"));
        auto corrupt=bytes;
        corrupt.back()^=1;
        assert(!LanguagePack::decode(corrupt,locale));
        corrupt=bytes;corrupt[8]^=1;
        assert(!LanguagePack::decode(corrupt,locale));
        // Re-encode the same complete logical map under the current schema.
        // A fresh release pack must still decode without invoking migration.
        std::vector<uint8_t> current{'M','S','L','P','2',0,0,0};
        auto append=[&](uint64_t n,size_t width) {
            for(size_t j=0;j<width;++j)current.push_back(uint8_t(n>>(8*j)));
        };
        auto appendText=[&](std::u16string_view v) {
            assert(v.size()<65536);append(v.size(),2);
            for(auto c:v)append(c,2);
        };
        append(packFingerprint(),8);append(locale.size(),1);
        current.insert(current.end(),locale.begin(),locale.end());
        for(auto group:packOrders)append(group.size(),4);
        size_t header=current.size();append(0,4);append(0,4);
        size_t payload=current.size();
        for(size_t g=0;g<3;++g)
            for(auto id:packOrders[g])appendText(pack->value(g,id));
        for(auto id:packPluralIds) {
            auto forms=pack->pluralForms(id);
            append(forms.size(),1);
            for(auto& form:forms)appendText(form);
        }
        auto fill=[&](size_t at,uint32_t n) {
            for(size_t j=0;j<4;++j)current[at+j]=uint8_t(n>>(8*j));
        };
        fill(header,uint32_t(current.size()-payload));
        fill(header+4,packCrc32(std::span<const uint8_t>(current).subspan(payload)));
        auto fresh=LanguagePack::decode(current,locale);
        assert(fresh);
        for(size_t g=0;g<3;++g)
            for(auto id:packOrders[g])assert(fresh->value(g,id)==pack->value(g,id));
        for(auto id:packPluralIds) {
            auto a=fresh->pluralForms(id),b=pack->pluralForms(id);
            assert(std::equal(a.begin(),a.end(),b.begin(),b.end()));
        }
        ++checked;
        std::cout << locale << " OK\n";
    }
    std::cout << "Validated full values and rejected corrupt/wrong-locale/wrong-schema packs: "<<checked<<"\n";
}
