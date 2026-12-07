// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <string_view>
#include "score_session.h"

namespace muse::android {
struct ScoreExtension {
    String name;
    // The color command uses its own undoable score operation.
    std::optional<ScoreUtility> utility;
};

inline constexpr size_t maxExtensionBytes = 512;

inline std::optional<ScoreExtension> readScoreExtension(std::string_view contents)
{
    if (contents.size() > maxExtensionBytes) {
        return std::nullopt;
    }
    const auto line = [&contents]() {
        const auto end = contents.find('\n');
        auto value = contents.substr(0, end);
        contents.remove_prefix(end == std::string_view::npos ? contents.size() : end + 1);
        if (value.ends_with('\r')) {
            value.remove_suffix(1);
        }
        return value;
    };
    if (line() != "MuseScore Android Extension 1") {
        return std::nullopt;
    }
    const auto name = line();
    const auto command = line();
    const size_t control = name.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_().");
    if (name.empty() || name.size() > 32 || name.front() == ' ' || name.back() == ' '
        || control != std::string_view::npos || !contents.empty()) {
        return std::nullopt;
    }
    constexpr std::pair<std::string_view, ScoreUtility> commands[] {
        { "reset-beams", ScoreUtility::ResetBeams },
        { "regroup-rhythms", ScoreUtility::RegroupRhythms },
        { "resequence-rehearsal-marks", ScoreUtility::ResequenceRehearsalMarks },
        { "spell-pitches", ScoreUtility::SpellPitches },
    };
    const auto title = String::fromUtf8(std::string(name));
    for (const auto& [id, utility] : commands) {
        if (command == id) {
            return ScoreExtension { title, utility };
        }
    }
    if (command == "color-notes-by-pitch") {
        return ScoreExtension { title, std::nullopt };
    }
    return std::nullopt;
}
}
