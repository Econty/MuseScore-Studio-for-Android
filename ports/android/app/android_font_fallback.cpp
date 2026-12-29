// SPDX-License-Identifier: GPL-3.0-only
#include "android_font_fallback.h"
#include "interface_preferences.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>

#include <android/configuration.h>
#include <android/font_matcher.h>

#include "draw/internal/fontsengine.h"
#include "global/modularity/ioc.h"

namespace muse::android {
void installSystemFontFallback(AAssetManager* assets)
{
    const auto fonts = std::static_pointer_cast<draw::FontsEngine>(
        modularity::globalIoc()->resolve<draw::IFontsEngine>("android"));
    const std::shared_ptr<AFontMatcher> matcher(AFontMatcher_create(), AFontMatcher_destroy);
    (void)assets;
    if (!fonts || !matcher) return;
    std::string tag(activeInterfaceLanguageCode());
    if (const auto modifier = tag.find('@'); modifier != std::string::npos) tag.resize(modifier);
    std::replace(tag.begin(), tag.end(), '_', '-');
    if (!tag.empty()) AFontMatcher_setLocales(matcher.get(), tag.c_str());
    fonts->setSystemFontResolver([matcher](char32_t character, bool bold, bool italic) -> draw::FontsEngine::SystemFont {
        if (character > 0x10ffff || (character >= 0xd800 && character <= 0xdfff)) {
            return {};
        }
        std::array<uint16_t, 2> text { static_cast<uint16_t>(character), 0 };
        size_t length = 1;
        if (character > 0xffff) {
            text[0] = Char::highSurrogate(character);
            text[1] = Char::lowSurrogate(character);
            length = 2;
        }
        AFontMatcher_setStyle(matcher.get(), bold ? AFONT_WEIGHT_BOLD : AFONT_WEIGHT_NORMAL, italic);
        const std::unique_ptr<AFont, decltype(&AFont_close)> match(
            AFontMatcher_match(matcher.get(), "sans-serif", text.data(), length, nullptr), AFont_close);
        if (!match) return {};
        return { AFont_getFontFilePath(match.get()), static_cast<long>(AFont_getCollectionIndex(match.get())) };
    });
}
}
