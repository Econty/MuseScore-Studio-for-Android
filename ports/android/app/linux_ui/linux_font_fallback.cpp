// SPDX-License-Identifier: GPL-3.0-only
#include "android_font_fallback.h"
#ifdef MUSE_LINUX_FONTCONFIG
#include "linux_font_resolver.h"
#include "interface_preferences.h"
#include "draw/internal/fontsengine.h"
#include "global/modularity/ioc.h"
#endif

namespace muse::android {
void installSystemFontFallback(AAssetManager*)
{
#ifdef MUSE_LINUX_FONTCONFIG
    const auto fonts=std::static_pointer_cast<draw::FontsEngine>(
        modularity::globalIoc()->resolve<draw::IFontsEngine>("android"));
    if (!fonts) return;
    // Reuse the process's installed font database for language switching.
    static const std::shared_ptr<FcConfig> config(FcInitLoadConfigAndFonts(),FcConfigDestroy);
    if (!config) return;
    const std::string locale(activeInterfaceLanguageCode());
    fonts->setSystemFontResolver([locale](char32_t character,bool bold,bool italic)->draw::FontsEngine::SystemFont {
        const auto [path,index]=linux_ui::matchSystemFont(config.get(),character,bold,italic,locale);
        return {path,index};
    });
#endif
}
}
