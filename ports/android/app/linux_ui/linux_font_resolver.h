// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace muse::android::linux_ui {
// Match an installed system font containing this exact Unicode character.
// Fontconfig also supplies the collection face index, which is essential for
// the Japanese/Korean/Simplified/Traditional Noto CJK faces sharing one file.
inline std::pair<std::string,long> matchSystemFont(FcConfig* config, char32_t character,
                                               bool bold, bool italic, std::string locale)
{
    if (!config || character>0x10ffff || (character>=0xd800 && character<=0xdfff)) return {};
    if (const auto modifier=locale.find('@');modifier!=std::string::npos) locale.resize(modifier);
    std::replace(locale.begin(),locale.end(),'_','-');
    const std::unique_ptr<FcPattern,decltype(&FcPatternDestroy)> query(FcPatternCreate(),FcPatternDestroy);
    const std::unique_ptr<FcCharSet,decltype(&FcCharSetDestroy)> chars(FcCharSetCreate(),FcCharSetDestroy);
    if (!query || !chars || !FcCharSetAddChar(chars.get(),FcChar32(character))) return {};
    FcPatternAddString(query.get(),FC_FAMILY,reinterpret_cast<const FcChar8*>("sans-serif"));
    FcPatternAddCharSet(query.get(),FC_CHARSET,chars.get());
    FcPatternAddInteger(query.get(),FC_WEIGHT,bold?FC_WEIGHT_BOLD:FC_WEIGHT_REGULAR);
    FcPatternAddInteger(query.get(),FC_SLANT,italic?FC_SLANT_ITALIC:FC_SLANT_ROMAN);
    if (!locale.empty()) FcPatternAddString(query.get(),FC_LANG,reinterpret_cast<const FcChar8*>(locale.c_str()));
    FcConfigSubstitute(config,query.get(),FcMatchPattern);
    FcDefaultSubstitute(query.get());
    FcResult status=FcResultNoMatch;
    const std::unique_ptr<FcPattern,decltype(&FcPatternDestroy)> result(FcFontMatch(config,query.get(),&status),FcPatternDestroy);
    if (!result || status!=FcResultMatch) return {};
    FcCharSet* available=nullptr;
    FcChar8* path=nullptr;
    int index=0;
    if (FcPatternGetCharSet(result.get(),FC_CHARSET,0,&available)!=FcResultMatch || !available
        || !FcCharSetHasChar(available,FcChar32(character))
        || FcPatternGetString(result.get(),FC_FILE,0,&path)!=FcResultMatch || !path) return {};
    FcPatternGetInteger(result.get(),FC_INDEX,0,&index);
    return {reinterpret_cast<const char*>(path),long(index)};
}
}
