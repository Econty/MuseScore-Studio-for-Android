// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace muse::android {
inline std::optional<std::vector<size_t>> parseExportPageRange(std::u16string_view text, size_t pageCount)
{
    const auto skipSpace = [&text] {
        while (!text.empty() && (text.front() == u' ' || text.front() == u'\t' || text.front() == u'\xa0')) {
            text.remove_prefix(1);
        }
    };
    const auto number = [&]() -> size_t {
        size_t value = 0;
        skipSpace();
        while (!text.empty() && text.front() >= u'0' && text.front() <= u'9') {
            const size_t digit = text.front() - u'0';
            if (digit > pageCount || value > (pageCount - digit) / 10) {
                return 0;
            }
            value = value * 10 + digit;
            text.remove_prefix(1);
        }
        skipSpace();
        return value;
    };

    std::vector<std::pair<size_t, size_t>> intervals;
    do {
        const size_t first = number();
        if (!first) {
            return std::nullopt;
        }
        size_t last = first;
        if (!text.empty() && (text.front() == u'-' || text.front() == u'–' || text.front() == u'—')) {
            text.remove_prefix(1);
            last = number();
            if (last < first) {
                return std::nullopt;
            }
        }
        intervals.emplace_back(first - 1, last);
        if (text.empty()) {
            break;
        }
        if (text.front() != u',') {
            return std::nullopt;
        }
        text.remove_prefix(1);
    } while (true);

    std::sort(intervals.begin(), intervals.end());
    std::vector<size_t> pages;
    size_t end = 0;
    for (const auto& [first, last] : intervals) {
        for (size_t index = std::max(first, end); index < last; ++index) {
            pages.push_back(index);
        }
        end = std::max(end, last);
    }
    return pages;
}
}
