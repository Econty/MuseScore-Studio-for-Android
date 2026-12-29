// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include "interface_language.h"

namespace muse::android {
enum class TranslationDomain { Interface, Instrument };

namespace localization {
using MessageId = uint64_t;
struct SourceKey { std::u16string_view source; MessageId id; };
struct Entry { MessageId id; std::u16string_view text; };
using Dictionary = std::span<const Entry>;
struct PluralEntry {
    MessageId id;
    std::array<std::u16string_view, 6> forms;
    size_t count;
};
using PluralDictionary = std::span<const PluralEntry>;
inline constexpr SourceKey interfaceKeys[] {
#include "localization_generated/source_interface_ids.inc"
};
inline constexpr SourceKey instrumentKeys[] {
#include "localization_generated/source_instrument_ids.inc"
};
constexpr bool sortedUnique(Dictionary entries)
{
    for (size_t i = 1; i < entries.size(); ++i)
        if (entries[i - 1].id >= entries[i].id) return false;
    return true;
}
constexpr bool sortedUniqueSources(std::span<const SourceKey> entries)
{
    for (size_t i = 1; i < entries.size(); ++i)
        if (entries[i - 1].source >= entries[i].source) return false;
    return true;
}
constexpr bool sortedUniquePlural(PluralDictionary entries)
{
    for (size_t i = 1; i < entries.size(); ++i)
        if (entries[i - 1].id >= entries[i].id) return false;
    return true;
}
static_assert(sortedUniqueSources(interfaceKeys));
static_assert(sortedUniqueSources(instrumentKeys));
#include "localization_generated/enabled_packs.inc"

// Must remain identical to localization/import_catalogs.py. TS message
// identity is resource/context/source/disambiguation (or explicit TS id).
constexpr MessageId messageId(std::span<const std::u16string_view> parts)
{
    MessageId hash = 14695981039346656037ULL;
    for (auto part : parts) {
        for (char16_t c : part) hash = (hash ^ c) * 1099511628211ULL;
        hash *= 1099511628211ULL; // separator: NUL code unit
    }
    return hash;
}
constexpr MessageId originalId(std::u16string_view resource, std::u16string_view context,
                               std::u16string_view source, std::u16string_view comment = {})
{
    const std::array parts { resource, context, source, comment };
    return messageId(parts);
}
constexpr MessageId explicitOriginalId(std::u16string_view resource, std::u16string_view id)
{
    const std::array parts { resource, std::u16string_view(u"@id"), id };
    return messageId(parts);
}

struct Locale {
    std::string_view code;
    std::u16string_view name;
    Dictionary interface;
    Dictionary instruments;
    Dictionary upstream;
    PluralDictionary plural;
};
inline constexpr std::array<Locale, interfaceLanguageCount> locales {{
    { "", u"System default", {}, {}, {}, {} },
    { "en", u"English", {}, {}, {}, {} },
#define MUSE_LOCALE(symbol, code, name, prefix) { code, name, prefix##Interface, prefix##Instruments, prefix##Upstream, prefix##Plural },
#define MUSE_ASSET_LOCALE(symbol, code, name) { code, name, {}, {}, {}, {} },
#include "localization_generated/enabled_languages.inc"
#undef MUSE_LOCALE
#undef MUSE_ASSET_LOCALE
}};

constexpr InterfaceLanguage resolve(InterfaceLanguage requested, std::string_view system)
{
    if (requested != InterfaceLanguage::System) {
        const int index = static_cast<int>(requested);
        return index > 0 && index < interfaceLanguageCount ? requested : InterfaceLanguage::English;
    }
    auto equivalent = [](std::string_view a, std::string_view b) {
        if (a.size() != b.size()) return false;
        const auto fold = [](char c) {
            return c == '-' ? '_' : c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c;
        };
        for (size_t i = 0; i < a.size(); ++i) if (fold(a[i]) != fold(b[i])) return false;
        return true;
    };
    auto match = [&](std::string_view code) {
        for (int i = 1; i < interfaceLanguageCount; ++i)
            if (equivalent(locales[i].code, code)) return static_cast<InterfaceLanguage>(i);
        return InterfaceLanguage::System;
    };
    system = system.substr(0, system.find('.'));
    if (const auto exact = match(system); exact != InterfaceLanguage::System) return exact;
    if (const auto base = match(system.substr(0, system.find_first_of("-_@"))); base != InterfaceLanguage::System) return base;
    return InterfaceLanguage::English;
}

constexpr MessageId sourceId(std::u16string_view key, TranslationDomain domain)
{
    const auto keys = domain == TranslationDomain::Interface
        ? std::span<const SourceKey>(interfaceKeys) : std::span<const SourceKey>(instrumentKeys);
    const auto match = std::lower_bound(keys.begin(), keys.end(), key,
        [](const SourceKey& item, std::u16string_view query) { return item.source < query; });
    return match != keys.end() && match->source == key ? match->id : 0;
}

constexpr std::u16string_view lookupId(Dictionary dictionary, MessageId id)
{
    const auto match = std::lower_bound(dictionary.begin(), dictionary.end(), id,
        [](const Entry& item, MessageId query) { return item.id < query; });
    return match != dictionary.end() && match->id == id ? match->text : std::u16string_view{};
}

constexpr std::u16string_view lookup(InterfaceLanguage lang, std::u16string_view key,
                                    TranslationDomain domain = TranslationDomain::Interface)
{
    const auto& locale = locales[static_cast<size_t>(resolve(lang, {}))];
    const auto dictionary = domain == TranslationDomain::Interface ? locale.interface : locale.instruments;
    const auto text = lookupId(dictionary, sourceId(key, domain));
    return text.empty() ? key : text;
}

constexpr std::u16string_view lookupOriginal(InterfaceLanguage lang, std::u16string_view resource,
                                            std::u16string_view context, std::u16string_view source,
                                            std::u16string_view comment = {})
{
    const auto& locale = locales[static_cast<size_t>(resolve(lang, {}))];
    const auto text = lookupId(locale.upstream, originalId(resource, context, source, comment));
    return text.empty() ? source : text;
}
// Integer CLDR-style order used by the original TS catalogs. Unsupported
// plural rule sets safely fall back to the English source, not a guessed form.
// Substitute both Qt numerus spellings in the Qt-free runtime. %Ln uses
// ungrouped decimal digits until locale-aware numeric formatting is available.
inline std::u16string substituteNumerus(std::u16string_view text, int n)
{
    std::u16string result(text);
    if (n < 0) return result;
    const auto digits = std::to_string(n);
    const std::u16string count(digits.begin(), digits.end());
    for (const std::u16string_view token : {std::u16string_view(u"%Ln"), std::u16string_view(u"%n")}) {
        for (size_t offset = 0; (offset = result.find(token, offset)) != std::u16string::npos; offset += count.size())
            result.replace(offset, token.size(), count);
    }
    return result;
}

constexpr int pluralIndex(std::string_view locale, int n, size_t count)
{
    if (n < 0 || !count) return -1;
    if (count == 1) return 0;
#include "localization_generated/plural_rules.inc"
    return -1;
}

constexpr std::u16string_view lookupPluralValue(const Locale& locale, MessageId id, int n)
{
    const auto found = std::lower_bound(locale.plural.begin(), locale.plural.end(), id,
        [](const PluralEntry& item, MessageId query) { return item.id < query; });
    if (found == locale.plural.end() || found->id != id) return {};
    const int form = pluralIndex(locale.code, n, found->count);
    return form >= 0 && size_t(form) < found->count && !found->forms[form].empty() ? found->forms[form] : std::u16string_view{};
}

constexpr std::u16string_view lookupOriginalPlural(InterfaceLanguage lang, std::u16string_view resource,
                                                  std::u16string_view context, std::u16string_view source,
                                                  std::u16string_view comment, int n)
{
    const auto& locale = locales[static_cast<size_t>(resolve(lang, {}))];
    const auto value = lookupPluralValue(locale, originalId(resource, context, source, comment), n);
    return value.empty() ? source : value;
}
} // namespace localization
} // namespace muse::android
