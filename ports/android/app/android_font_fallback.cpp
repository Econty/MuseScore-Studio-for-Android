// SPDX-License-Identifier: GPL-3.0-only
#include "android_font_fallback.h"

#include <array>
#include <memory>
#include <string>

#include <android/configuration.h>
#include <android/font_matcher.h>

#include "draw/internal/fontsengine.h"
#include "global/modularity/ioc.h"

namespace muse::android {
namespace {
bool isEastAsianText(char32_t character)
{
    return (character >= 0x1100 && character <= 0x11ff)       // Hangul Jamo
           || (character >= 0x2e80 && character <= 0x33ff)  // CJK radicals, punctuation, Kana, Bopomofo, enclosed forms
           || (character >= 0x3400 && character <= 0x9fff)  // Han
           || (character >= 0xa960 && character <= 0xa97f)  // Hangul Jamo Extended-A
           || (character >= 0xac00 && character <= 0xd7ff)  // Hangul syllables and Jamo Extended-B
           || (character >= 0xf900 && character <= 0xfaff)  // CJK compatibility ideographs
           || (character >= 0xfe10 && character <= 0xfe6f)  // Vertical and small punctuation
           || (character >= 0xff00 && character <= 0xffef)  // Halfwidth and fullwidth forms
           || (character >= 0x1aff0 && character <= 0x1b16f) // Kana extensions
           || (character >= 0x20000 && character <= 0x323af); // Han extensions and compatibility supplement
}
}

void installSystemFontFallback(AAssetManager* assets)
{
    const auto fonts = std::static_pointer_cast<draw::FontsEngine>(
        modularity::globalIoc()->resolve<draw::IFontsEngine>("android"));
    const std::shared_ptr<AFontMatcher> matcher(AFontMatcher_create(), AFontMatcher_destroy);
    const std::unique_ptr<AConfiguration, decltype(&AConfiguration_delete)> config(AConfiguration_new(), AConfiguration_delete);
    AConfiguration_fromAssetManager(config.get(), assets);
    std::array<char, 2> language {}, country {};
    AConfiguration_getLanguage(config.get(), language.data());
    AConfiguration_getCountry(config.get(), country.data());
    if (language.front()) {
        std::string tag(language.data(), language.size());
        if (country.front()) {
            tag += '-';
            tag.append(country.data(), country.size());
        }
        AFontMatcher_setLocales(matcher.get(), tag.c_str());
    }
    fonts->setSystemFontResolver([matcher](char32_t character, bool bold, bool italic) -> draw::FontsEngine::SystemFont {
        if (!isEastAsianText(character)) {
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
        return { AFont_getFontFilePath(match.get()), static_cast<long>(AFont_getCollectionIndex(match.get())) };
    });
}
}
