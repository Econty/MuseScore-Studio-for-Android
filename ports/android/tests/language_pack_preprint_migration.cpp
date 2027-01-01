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
    assert(argc==2);
    assert(std::size(prePrintMigrationRows)==70);
    assert(packFingerprint(false,false,false,false,true)==preTouchWizardPackFingerprint);
    assert(std::size(touchWizardMigrationRows)==70);
    assert(packFingerprint(false,false,false,true)==preComponentsPackFingerprint);
    assert(std::size(componentsMigrationRows)==70);
    assert(packFingerprint(false,false,true)==prePrintPackFingerprint);
    assert(packFingerprint(false,true)==v68PackFingerprint&&packFingerprint(true)==v67PackFingerprint);
    size_t checked=0;
    for(const auto& row:prePrintMigrationRows){
        const auto name=std::string(row.locale)+".mlp";
        auto read=[&](const char* schema){return bytes(std::filesystem::path(argv[1])/schema/name);};
        auto current=read("current"),beforeTouchWizard=read("v24"),beforeComponents=read("precomponents"),previous=read("preprint"),v68=read("v68"),v67=read("v67");
        auto a=LanguagePack::decode(current,row.locale),b=LanguagePack::decode(previous,row.locale),
             c=LanguagePack::decode(v68,row.locale),d=LanguagePack::decode(v67,row.locale);
        auto e=LanguagePack::decode(beforeComponents,row.locale);
        auto f=LanguagePack::decode(beforeTouchWizard,row.locale);
        assert(a&&b&&c&&d&&e&&f);
        for(auto id:touchWizardAddedInterfaceIds)assert(!a->value(0,id).empty()&&a->value(0,id)==f->value(0,id));
        constexpr MessageId exposedOriginals[]{ 0x03ce1a8159c6202fULL, 0x049b119622279b2dULL, 0x14d80b4e0f40056eULL, 0x23b3e8ca70e5ca9fULL, 0x256a45e3a4787652ULL, 0x29ce6d6a039f3ed5ULL, 0x2cb205417a188c6aULL, 0x2fbbfe7c77fc7b8dULL, 0x323425a65183bf6fULL, 0x3625465d0972e7d8ULL, 0x374f7c6be0b7e24aULL, 0x3fc6eeb598df58acULL, 0x4b018be44d61bf7aULL, 0x5846d9d7124eac66ULL, 0x591782a290c26a06ULL, 0x59877bb25836ab47ULL, 0x6027913cf93c4007ULL, 0x60402f68b2a4daa4ULL, 0x63e2a67dc6dc637dULL, 0x65e2bbe846931b09ULL, 0x6788c81c8b3a8d38ULL, 0x699dcd869ced69abULL, 0x6f79b279e696ecf2ULL, 0x7bb022990b3fb9c4ULL, 0x90a20a2950a64a77ULL, 0x923816cfafca4bbfULL, 0x94fa732c2081e036ULL, 0x963e19eff2ee0620ULL, 0x9daf858859d12cb4ULL, 0x9e95e4346c31cdd4ULL, 0x9ec531b5647daddaULL, 0xa3708ca59987aad3ULL, 0xa5e4a7b5232413e6ULL, 0xa8e2d0159345a7fdULL, 0xb07dc4a41b71e200ULL, 0xbcc3f9b082d686ceULL, 0xc4988ca4b2787a51ULL, 0xc6ff640119ade803ULL, 0xc7cae35210c75efbULL, 0xc88fda914d8aefa7ULL, 0xc91f69ae8603fdb4ULL, 0xc981ab86fcc2241dULL, 0xd658cf09b67695e1ULL, 0xe40351828417957aULL, 0xe85301f2a24b889aULL, 0xec6141c8f0736e2cULL, 0xefdf7e6c158480d0ULL, 0xf0688cf3a0a166c5ULL, 0xf1d7c53d467e61acULL, 0xfb33542d9dadb3c2ULL };
        for(auto id:exposedOriginals)assert(!a->value(2,id).empty()&&a->value(2,id)==f->value(2,id));
        const auto& components=*std::find_if(std::begin(componentsMigrationRows),std::end(componentsMigrationRows),[&](const auto& item){return item.locale==row.locale;});
        assert(a->value(0,componentsInterfaceId)==components.value&&e->value(0,componentsInterfaceId)==components.value);
        for(size_t i=0;i<prePrintAddedInterfaceIds.size();++i){
            const auto id=prePrintAddedInterfaceIds[i];
            assert(!row.values[i].empty()&&a->value(0,id)==row.values[i]&&b->value(0,id)==row.values[i]
                &&c->value(0,id)==row.values[i]&&d->value(0,id)==row.values[i]);
        }
        for(size_t g=0;g<3;++g)for(auto id:packOrders[g]){
            const auto expected=a->value(g,id);assert(expected==b->value(g,id)&&expected==c->value(g,id)&&expected==d->value(g,id)&&expected==e->value(g,id)&&expected==f->value(g,id));
        }
        for(auto id:packPluralIds){
            const auto av=a->pluralForms(id);for(auto* other:{&*b,&*c,&*d,&*e,&*f}){
                const auto ov=other->pluralForms(id);assert(std::equal(av.begin(),av.end(),ov.begin(),ov.end()));
            }
        }
        assert(!LanguagePack::decode(v68,"wrong_locale"));
        auto bad=v68;bad.back()^=1;assert(!LanguagePack::decode(bad,row.locale));
        bad=previous;bad[8]^=1;assert(!LanguagePack::decode(bad,row.locale));
        ++checked;
    }
    std::cout<<"Native decoder PASS: "<<checked<<" locales × 6 schemas, all logical values + reviewed print/components/touch/wizard overlays; wrong locale/CRC/schema rejected\n";
}
