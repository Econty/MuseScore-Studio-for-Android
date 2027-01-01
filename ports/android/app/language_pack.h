// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "interface_localization.h"
#include <optional>
#include <string>
#include <vector>

namespace muse::android::localization {
inline constexpr MessageId packInterfaceIds[] {
#include "localization_generated/pack_interface_ids.inc"
};
inline constexpr MessageId packInstrumentIds[] {
#include "localization_generated/pack_instrument_ids.inc"
};
inline constexpr MessageId packUpstreamIds[] {
#include "localization_generated/pack_upstream_ids.inc"
};
inline constexpr MessageId packPluralIds[] {
#include "localization_generated/pack_plural_ids.inc"
};

inline constexpr std::array<std::span<const MessageId>,4> packOrders {{
    packInterfaceIds, packInstrumentIds, packUpstreamIds, packPluralIds
}};
// A migration is tied to an exact previous stable-ID ordering, not an arbitrary
// older pack. The generated overlay contains reviewed translations for every
// newly added key, sourced from the same localization supplements.
#include "localization_generated/v67_pack_migration.inc"
#include "localization_generated/v68_pack_migration.inc"
#include "localization_generated/preprint_pack_migration.inc"
#include "localization_generated/components_pack_migration.inc"
#include "localization_generated/touch_wizard_pack_migration.inc"
constexpr bool touchWizardNewInterfaceId(MessageId id)
{ for(auto added:touchWizardAddedInterfaceIds)if(id==added)return true;return false; }
constexpr bool v67NewInterfaceId(MessageId id)
{
    for (const auto added : v67AddedInterfaceIds) if (id == added) return true;
    return false;
}
constexpr bool v68NewInterfaceId(MessageId id)
{
    for (const auto added : v68AddedInterfaceIds) if (id == added) return true;
    return false;
}
constexpr bool prePrintNewInterfaceId(MessageId id)
{
    for (const auto added : prePrintAddedInterfaceIds) if (id == added) return true;
    return false;
}
constexpr size_t legacyInterfaceCount(bool legacyV67,bool legacyV68,bool legacyPrePrint=false,bool legacyPreComponents=false,bool legacyPreTouchWizard=false)
{
    return (legacyV67?v67AddedInterfaceIds.size():0)+
           (legacyV67||legacyV68?v68AddedInterfaceIds.size():0)+
           (legacyV67||legacyV68||legacyPrePrint?prePrintAddedInterfaceIds.size():0)+
           (legacyV67||legacyV68||legacyPrePrint||legacyPreComponents?1:0)+
           (legacyV67||legacyV68||legacyPrePrint||legacyPreComponents||legacyPreTouchWizard?touchWizardAddedInterfaceIds.size():0);
}
constexpr bool excludedInterfaceId(MessageId id,bool legacyV67,bool legacyV68,bool legacyPrePrint=false,bool legacyPreComponents=false,bool legacyPreTouchWizard=false)
{
    return (legacyV67&&v67NewInterfaceId(id))||((legacyV67||legacyV68)&&v68NewInterfaceId(id))
        ||((legacyV67||legacyV68||legacyPrePrint)&&prePrintNewInterfaceId(id))
        ||((legacyV67||legacyV68||legacyPrePrint||legacyPreComponents)&&id==componentsInterfaceId)
        ||((legacyV67||legacyV68||legacyPrePrint||legacyPreComponents||legacyPreTouchWizard)&&touchWizardNewInterfaceId(id));
}
constexpr uint64_t packFingerprint(bool legacyV67=false,bool legacyV68=false,bool legacyPrePrint=false,bool legacyPreComponents=false,bool legacyPreTouchWizard=false)
{
    uint64_t hash=14695981039346656037ULL;
    const auto add=[&](uint64_t value) {
        for (int shift=0;shift<64;shift+=8)
            hash=(hash ^ ((value>>shift)&255))*1099511628211ULL;
    };
    for(size_t group=0;group<packOrders.size();++group) {
        auto order=packOrders[group];
        const bool exclude=group==0;
        add(order.size()-(exclude?legacyInterfaceCount(legacyV67,legacyV68,legacyPrePrint,legacyPreComponents,legacyPreTouchWizard):0));
        for(auto id:order)if(!exclude||!excludedInterfaceId(id,legacyV67,legacyV68,legacyPrePrint,legacyPreComponents,legacyPreTouchWizard))add(id);
    }
    return hash;
}
inline constexpr uint64_t preTouchWizardPackFingerprint=0xb290c9aed13f37abULL;
static_assert(packFingerprint(false,false,false,false,true)==preTouchWizardPackFingerprint,
    "Preserve private v19–v24 language schema.");
inline constexpr uint64_t v67PackFingerprint=0xf337dc0294c5b010ULL;
inline constexpr uint64_t v68PackFingerprint=0x288f0c3734e93691ULL;
inline constexpr uint64_t prePrintPackFingerprint=0x5bdd484df08a529dULL;
inline constexpr uint64_t preComponentsPackFingerprint=0x6e957022a4084a29ULL;
static_assert(packFingerprint(false,false,false,true)==preComponentsPackFingerprint,
    "Preserve the already-distributed private v17/v18 language schema.");
static_assert(packFingerprint(false,false,true)==prePrintPackFingerprint,
    "The pre-print private language schema changed; preserve its reviewed migration.");
static_assert(packFingerprint(false,true)==v68PackFingerprint,
    "The published v68 language schema changed; preserve its verified migration.");
static_assert(packFingerprint(true)==v67PackFingerprint,
    "The previous language schema changed; regenerate its reviewed migration and packages.");
constexpr bool validPackOrders()
{
    for(auto order:packOrders)
        for(size_t i=1;i<order.size();++i) if(order[i-1]>=order[i])return false;
    return true;
}
static_assert(validPackOrders());

inline uint32_t packCrc32(std::span<const uint8_t> bytes)
{
    static constexpr auto table=[] {
        std::array<uint32_t,256> values {};
        for (uint32_t i=0;i<256;++i) {
            uint32_t c=i;
            for(int k=0;k<8;++k)c=(c>>1)^((c&1)?0xedb88320U:0);
            values[i]=c;
        }
        return values;
    }();
    uint32_t crc=0xffffffffU;
    for (auto b: bytes) crc=(crc>>8)^table[(crc^b)&255];
    return crc^0xffffffffU;
}

class LanguagePack
{
public:
    static std::optional<LanguagePack> decode(std::span<const uint8_t> bytes, std::string_view expectedLocale)
    {
        // Asset data is bounded and validated before replacing active locale.
        if (bytes.size() < 42 || bytes.size() > 4*1024*1024) return {};
        constexpr std::array<uint8_t,8> magic{'M','S','L','P','2',0,0,0};
        if (!std::equal(magic.begin(),magic.end(),bytes.begin())) return {};
        size_t offset=magic.size();
        auto read=[&](size_t n)->std::optional<uint64_t> {
            if(n>bytes.size()-offset)return {};
            uint64_t v=0;for(size_t i=0;i<n;++i)v|=uint64_t(bytes[offset++])<<(8*i);
            return v;
        };
        const auto fingerprint=read(8);
        const bool legacyV67=fingerprint==v67PackFingerprint;
        const bool legacyV68=fingerprint==v68PackFingerprint;
        const bool legacyPrePrint=fingerprint==prePrintPackFingerprint;
        const bool legacyPreComponents=fingerprint==preComponentsPackFingerprint;
        const bool legacyPreTouchWizard=fingerprint==preTouchWizardPackFingerprint;
        if(fingerprint!=packFingerprint()&&!legacyV67&&!legacyV68&&!legacyPrePrint&&!legacyPreComponents&&!legacyPreTouchWizard)return {};
        auto codeLength=read(1);
        if(!codeLength || *codeLength>31 || *codeLength>bytes.size()-offset)return {};
        std::string code(reinterpret_cast<const char*>(bytes.data()+offset),size_t(*codeLength));
        offset+=size_t(*codeLength);
        if(code!=expectedLocale)return {};
        const V67MigrationRow* migration=nullptr;
        if(legacyV67) {
            for(const auto& row:v67MigrationRows)if(row.locale==code){migration=&row;break;}
            if(!migration)return {};
        }
        const V68MigrationRow* migration68=nullptr;
        if(legacyV67||legacyV68){
            for(const auto& row:v68MigrationRows)if(row.locale==code){migration68=&row;break;}
            if(!migration68)return {};
        }
        const PrePrintMigrationRow* migrationPrint=nullptr;
        if(legacyV67||legacyV68||legacyPrePrint){
            for(const auto& row:prePrintMigrationRows)if(row.locale==code){migrationPrint=&row;break;}
            if(!migrationPrint)return {};
        }
        const ComponentsMigrationRow* migrationComponents=nullptr;
        if(legacyV67||legacyV68||legacyPrePrint||legacyPreComponents){
            for(const auto& row:componentsMigrationRows)if(row.locale==code){migrationComponents=&row;break;}
            if(!migrationComponents||migrationComponents->value.empty())return {};
        }
        const TouchWizardMigrationRow* migrationTouchWizard=nullptr;
        if(legacyV67||legacyV68||legacyPrePrint||legacyPreComponents||legacyPreTouchWizard){
            for(const auto& row:touchWizardMigrationRows)if(row.locale==code){migrationTouchWizard=&row;break;}
            if(!migrationTouchWizard)return {};
        }
        // Local reviewed additions are applied only to empty slots in older
        // external packages (and never replace a nonempty installed value).
        const auto fallbackBegin=std::lower_bound(std::begin(wizardFallbackRows),std::end(wizardFallbackRows),code,
            [](const auto& row, std::string_view locale){return row.locale<locale;});
        const auto fallbackEnd=std::upper_bound(fallbackBegin,std::end(wizardFallbackRows),code,
            [](std::string_view locale,const auto& row){return locale<row.locale;});
        for(size_t group=0;group<packOrders.size();++group) {
            const auto expected=packOrders[group].size()-
                (group==0?legacyInterfaceCount(legacyV67,legacyV68,legacyPrePrint,legacyPreComponents,legacyPreTouchWizard):0);
            if(read(4)!=expected)return {};
        }
        const auto size=read(4),crc=read(4);
        if(!size||!crc||*size!=bytes.size()-offset||*crc!=packCrc32(bytes.subspan(offset)))return {};
        auto text=[&]()->std::optional<std::u16string>{
            auto count=read(2);
            if(!count||*count>(bytes.size()-offset)/2)return {};
            std::u16string result;
            result.reserve(size_t(*count));
            for(size_t i=0;i<*count;++i)result.push_back(char16_t(*read(2)));
            return result;
        };
        LanguagePack pack;
        pack.m_locale=std::move(code);
        for(size_t group=0;group<3;++group) {
            auto& values=pack.m_values[group];
            values.reserve(packOrders[group].size());
            for(size_t i=0;i<packOrders[group].size();++i) {
                if(migration&&group==0) {
                    const auto id=packOrders[group][i];
                    const auto it=std::lower_bound(v67AddedInterfaceIds.begin(),v67AddedInterfaceIds.end(),id);
                    if(it!=v67AddedInterfaceIds.end()&&*it==id) {
                        const auto value=migration->values[size_t(it-v67AddedInterfaceIds.begin())];
                        if(value.empty())return {};
                        values.emplace_back(value);
                        continue;
                    }
                }
                if(migration68&&group==0){
                    const auto id=packOrders[group][i];
                    const auto it=std::lower_bound(v68AddedInterfaceIds.begin(),v68AddedInterfaceIds.end(),id);
                    if(it!=v68AddedInterfaceIds.end()&&*it==id){
                        const auto value=migration68->values[size_t(it-v68AddedInterfaceIds.begin())];
                        if(value.empty())return {};
                        values.emplace_back(value);continue;
                    }
                }
                if(migrationPrint&&group==0){
                    const auto id=packOrders[group][i];
                    const auto it=std::lower_bound(prePrintAddedInterfaceIds.begin(),prePrintAddedInterfaceIds.end(),id);
                    if(it!=prePrintAddedInterfaceIds.end()&&*it==id){
                        const auto value=migrationPrint->values[size_t(it-prePrintAddedInterfaceIds.begin())];
                        if(value.empty())return {};
                        values.emplace_back(value);continue;
                    }
                }
                if(migrationComponents&&group==0&&packOrders[group][i]==componentsInterfaceId){
                    values.emplace_back(migrationComponents->value);continue;
                }
                if(migrationTouchWizard&&group==0){
                    const auto id=packOrders[group][i];
                    const auto it=std::lower_bound(touchWizardAddedInterfaceIds.begin(),touchWizardAddedInterfaceIds.end(),id);
                    if(it!=touchWizardAddedInterfaceIds.end()&&*it==id){
                        const auto value=migrationTouchWizard->values[size_t(it-touchWizardAddedInterfaceIds.begin())];
                        if(value.empty())return {};
                        values.emplace_back(value);continue;
                    }
                }
                auto value=text();if(!value)return {};
                if(value->empty()) {
                    const auto id=packOrders[group][i];
                    const auto item=std::lower_bound(fallbackBegin,fallbackEnd,std::pair<size_t,MessageId>{group,id},
                        [](const auto& row,const auto& key){return std::pair<size_t,MessageId>{row.group,row.id}<key;});
                    if(item!=fallbackEnd&&item->group==group&&item->id==id)value->assign(item->value);
                }
                values.push_back(std::move(*value));
            }
        }
        pack.m_plurals.reserve(packOrders[3].size());
        for(size_t i=0;i<packOrders[3].size();++i) {
            auto count=read(1);
            if(!count||*count>6)return {};
            std::vector<std::u16string> values;
            for(size_t j=0;j<*count;++j) {
                auto value=text();if(!value)return {};
                values.push_back(std::move(*value));
            }
            // New reviewed wizard numerus data overlays absent slots only.
            // Older valid packages keep every original nonempty plural group.
            if(values.empty()) {
                auto row=std::lower_bound(std::begin(wizardPluralFallbackRows),
                    std::end(wizardPluralFallbackRows),std::pair<std::string_view,MessageId>{pack.m_locale, packPluralIds[i]},
                    [](const auto& item,const auto& key){return std::pair<std::string_view,MessageId>{item.locale,item.id}<key;});
                if(row!=std::end(wizardPluralFallbackRows)&&row->locale==pack.m_locale&&row->id==packPluralIds[i])
                    for(size_t j=0;j<row->count;++j)values.emplace_back(row->forms[j]);
            }
            pack.m_plurals.push_back(std::move(values));
        }
        if(offset!=bytes.size())return {};
        return pack;
    }

    std::u16string_view value(size_t group, MessageId id) const
    {
        if(group>=3)return {};
        const auto index=indexFor(group,id);
        return index ? std::u16string_view(m_values[group][*index]) : std::u16string_view{};
    }

    std::u16string_view text(std::u16string_view source,TranslationDomain domain) const
    {
        const auto value_=value(domain==TranslationDomain::Interface?0:1,sourceId(source,domain));
        return value_.empty()?source:value_;
    }

    std::u16string_view original(std::u16string_view resource,std::u16string_view context,
                                std::u16string_view source,std::u16string_view comment={}) const
    {
        auto v=value(2,originalId(resource,context,source,comment));
        return v.empty()?source:v;
    }

    std::u16string_view plural(std::u16string_view resource,std::u16string_view context,
                              std::u16string_view source,std::u16string_view comment,int n) const
    {
        const auto index=indexFor(3,originalId(resource,context,source,comment));
        if(!index)return source;
        const auto& forms=m_plurals[*index];
        const int form=pluralIndex(m_locale,n,forms.size());
        return form>=0&&size_t(form)<forms.size()&&!forms[form].empty()?std::u16string_view(forms[form]):source;
    }

    const std::string& code() const {return m_locale;}
    std::span<const std::u16string> pluralForms(MessageId id) const
    {
        const auto index=indexFor(3,id);
        return index?std::span<const std::u16string>(m_plurals[*index]):std::span<const std::u16string>{};
    }
private:
    static std::optional<size_t> indexFor(size_t group,MessageId id)
    {
        const auto order=packOrders[group];
        auto i=std::lower_bound(order.begin(),order.end(),id);
        if(i==order.end()||*i!=id)return {};
        return size_t(i-order.begin());
    }
    std::string m_locale;
    std::array<std::vector<std::u16string>,3> m_values;
    std::vector<std::vector<std::u16string>> m_plurals;
};
} // namespace muse::android::localization
