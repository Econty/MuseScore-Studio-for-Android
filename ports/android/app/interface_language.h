// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string_view>
namespace muse::android {
// Existing persisted values must not change. The importer only appends locales.
enum class InterfaceLanguage { System, English,
#define MUSE_LOCALE(symbol, code, name, prefix) symbol,
#define MUSE_ASSET_LOCALE(symbol, code, name) symbol,
#include "localization_generated/enabled_languages.inc"
#undef MUSE_LOCALE
#undef MUSE_ASSET_LOCALE
    Count
};
inline constexpr int interfaceLanguageCount = static_cast<int>(InterfaceLanguage::Count);
std::u16string_view interfaceLanguageName(InterfaceLanguage language);
}
