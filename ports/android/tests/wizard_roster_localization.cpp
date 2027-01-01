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
    constexpr MessageId ids[]{0xb50582d0e33cbea6ULL,0x6ce459f59f015977ULL,0x7cd6b82b14cf1991ULL,0xf22453fbf08a78bbULL,0x1acb1ce8fa82ff6dULL,0xaeece0f19d1258b2ULL};
    constexpr auto source=u"%Ln measure(s),";
    constexpr auto resource=u"musescore",context=u"project/newscore";
    const auto id=originalId(resource,context,source,{});assert(id==0x39ec792bf3bf8236ULL);
    constexpr std::array<int,18> numbers{0,1,2,3,4,6,7,9,10,11,12,19,20,21,22,102,1000000,2000000};
    int locales=0,checked=0;
    for(const auto& row:touchWizardMigrationRows){
        const auto code=std::string(row.locale),name=code+".mlp";
        auto read=[&](const char* folder){return file(std::filesystem::path(argv[1])/folder/name);};
        auto current=read("current"),prior=read("prior"),legacy=read("v68");
        auto a=LanguagePack::decode(current,code),b=LanguagePack::decode(prior,code),c=LanguagePack::decode(legacy,code);
        assert(a&&b&&c);
        for(auto k:ids)assert(!a->value(2,k).empty()&&a->value(2,k)==b->value(2,k)&&a->value(2,k)==c->value(2,k));
        for(size_t g=0;g<3;++g)for(auto k:packOrders[g])assert(a->value(g,k)==b->value(g,k)&&a->value(g,k)==c->value(g,k));
        for(auto k:packPluralIds){
            const auto av=a->pluralForms(k);
            for(auto* other:{&*b,&*c}){const auto ov=other->pluralForms(k);assert(std::equal(av.begin(),av.end(),ov.begin(),ov.end()));}
        }
        auto forms=a->pluralForms(id);assert(!forms.empty());
        for(const auto& f:wizardPluralFallbackRows)if(f.locale==code)for(const auto& v:forms)assert(v.find(u"%Ln")!=std::u16string::npos);
        for(auto n:numbers){
            const int ix=pluralIndex(code,n,forms.size());
            if(ix<0||size_t(ix)>=forms.size()||forms[ix].empty()){
                std::cerr<<"Bad plural selector: "<<code<<" n="<<n<<" forms="<<forms.size()<<"\n";return 2;
            }
            auto v=a->plural(resource,context,source,{},n);
            assert(v==forms[ix]&&v==b->plural(resource,context,source,{},n)&&v==c->plural(resource,context,source,{},n));
            const auto rendered=substituteNumerus(v,n);
            assert(rendered.find(u"%Ln")==std::u16string::npos&&rendered.find(u"%n")==std::u16string::npos);
            const auto digits=std::to_string(n);
            // Existing authoritative titles may spell the count (German "ein"),
            // while newly supplied reviewed forms always retain the token.
            const bool hasToken=v.find(u"%Ln")!=std::u16string::npos||v.find(u"%n")!=std::u16string::npos;
            if(hasToken&&rendered.find(std::u16string(digits.begin(),digits.end()))==std::u16string::npos){
                std::cerr<<"Missing count token: "<<code<<" n="<<n<<"\n";return 3;
            }
            ++checked;
        }
        auto bad=prior;bad.back()^=1;assert(!LanguagePack::decode(bad,code));assert(!LanguagePack::decode(prior,"wrong"));
        ++locales;
    }
    assert(locales==70);
    assert(pluralIndex("cy",0,6)==0&&pluralIndex("cy",1,6)==1&&pluralIndex("cy",2,6)==2&&pluralIndex("cy",3,6)==3&&pluralIndex("cy",6,6)==4&&pluralIndex("cy",4,6)==5&&pluralIndex("cy",1,4)==-1);
    assert(pluralIndex("mt",2,5)==1&&pluralIndex("mt",2,4)==1&&pluralIndex("mt",102,5)==4&&pluralIndex("mt",102,4)==1);
    std::cout<<"Wizard roster localization PASS: "<<locales<<" locales × 3 exact packs, "<<checked<<" actual selected/expanded count cases, full old/current logical values and legacy migration; Welsh CLDR6 and Maltese CLDR5/Qt4, CRC/locale rejection.\n";
}
