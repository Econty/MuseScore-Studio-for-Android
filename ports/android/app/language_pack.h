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
constexpr bool v67NewInterfaceId(MessageId id)
{
    return std::binary_search(v67AddedInterfaceIds.begin(),v67AddedInterfaceIds.end(),id);
}
constexpr uint64_t packFingerprint(bool legacyV67=false)
{
    uint64_t hash=14695981039346656037ULL;
    const auto add=[&](uint64_t value) {
        for (int shift=0;shift<64;shift+=8)
            hash=(hash ^ ((value>>shift)&255))*1099511628211ULL;
    };
    for(size_t group=0;group<packOrders.size();++group) {
        auto order=packOrders[group];
        const bool exclude=legacyV67&&group==0;
        add(order.size()-(exclude?v67AddedInterfaceIds.size():0));
        for(auto id:order)if(!exclude||!v67NewInterfaceId(id))add(id);
    }
    return hash;
}
inline constexpr uint64_t v67PackFingerprint=0xf337dc0294c5b010ULL;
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
        if(fingerprint!=packFingerprint()&&!legacyV67)return {};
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
        for(size_t group=0;group<packOrders.size();++group) {
            const auto expected=packOrders[group].size()-
                (legacyV67&&group==0?v67AddedInterfaceIds.size():0);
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
                auto value=text();if(!value)return {};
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
