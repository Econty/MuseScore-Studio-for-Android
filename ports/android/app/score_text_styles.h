// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "score_layout.h"

namespace muse::android {
enum class TextStyleField {
    Family, Size, LineSpacing, RelativeSize, Bold, Italic, Underline, Strike, Color,
    HorizontalAlign, VerticalAlign, OffsetX, OffsetY, FrameShape, FramePadding, FrameWidth, FrameRound, FrameBorder, FrameFill, Count
};

enum class TextStyleSection { Font, Placement, Frame };
enum class TextStyleControl { Text, Number, Toggle, Choice };

struct TextStyleFieldSpec {
    const char16_t* label;
    TextStyleSection section;
    TextStyleControl control;
    double minimum = 0.;
    double maximum = 0.;
    double step = 0.;
};

struct TextStyleEntry {
    int id;
    String name;
};

struct TextStyleSettings {
    int id;
    std::array<std::optional<StyleSetting>, static_cast<size_t>(TextStyleField::Count)> fields;
};

const TextStyleFieldSpec& textStyleFieldSpec(TextStyleField field);
const std::vector<TextStyleEntry>& scoreTextStyles();
}
