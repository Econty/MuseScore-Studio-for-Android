// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

namespace muse::android {
struct PackageSortFold {
    char16_t character;
    std::u16string_view folded;
};
inline constexpr PackageSortFold packageSortFolds[] {
#include "localization_generated/package_sort_fold.inc"
};
inline std::u16string packageSortKey(std::u16string_view name)
{
    std::u16string result;
    result.reserve(name.size());
    for(char16_t c:name) {
        const auto it=std::lower_bound(std::begin(packageSortFolds),std::end(packageSortFolds),c,
            [](const auto& fold,char16_t character){return fold.character<character;});
        if(it!=std::end(packageSortFolds)&&it->character==c)result.append(it->folded);
        else if(!(c>=0x0300&&c<=0x036f))result.push_back(c);
    }
    return result;
}
} // namespace muse::android
