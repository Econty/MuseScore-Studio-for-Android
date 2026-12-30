// SPDX-License-Identifier: GPL-3.0-only
#include "linux_font_resolver.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cassert>
#include <iostream>

int main()
{
    using namespace muse::android::linux_ui;
    const std::unique_ptr<FcConfig,decltype(&FcConfigDestroy)> config(FcInitLoadConfigAndFonts(),FcConfigDestroy);
    assert(config);
    FT_Library ft=nullptr;
    assert(FT_Init_FreeType(&ft)==0);
    size_t tested=0,unavailable=0;
    // These glyphs intentionally require the distribution's fonts rather
    // than a bundled application font. Missing optional CJK fonts are
    // reported as unavailable; installed fonts must have the actual glyph.
    for (auto [character,locale]: {std::pair{U'A',"en_US"},std::pair{U'谱',"zh_CN"},
                                  std::pair{U'譜',"zh_TW"},std::pair{U'あ',"ja"},
                                  std::pair{U'악',"ko"},std::pair{U'𠮷',"ja"}}) {
        for (bool bold:{false,true}) {
            const auto [path,index]=matchSystemFont(config.get(),character,bold,false,locale);
            if (path.empty()) {assert(character!=U'A');++unavailable;continue;}
            FT_Face face=nullptr;
            assert(FT_New_Face(ft,path.c_str(),index,&face)==0);
            assert(FT_Get_Char_Index(face,character)>0);
            FT_Done_Face(face);
            ++tested;
        }
    }
    assert(matchSystemFont(config.get(),0x110000,false,false,"zh_CN").first.empty());
    assert(matchSystemFont(config.get(),0xd800,false,false,"zh_CN").first.empty());
    FT_Done_FreeType(ft);
    std::cout << "Linux font resolver: " << tested << " actual file/face/glyph matches, " << unavailable
              << " optional CJK system-font cases unavailable\n";
}
