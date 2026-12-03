// SPDX-License-Identifier: GPL-3.0-only
#include "score_text_styles.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "engraving/dom/score.h"
#include "engraving/style/defaultstyle.h"
#include "engraving/style/textstyle.h"
#include "engraving/types/typesconv.h"
#include "score_session.h"

namespace muse::android {
namespace {
using namespace mu::engraving;
using Section = TextStyleSection;
using Control = TextStyleControl;
using Property = TextStylePropertyType;

struct TextBinding {
    Property property;
    TextStyleFieldSpec control;
};

constexpr TextBinding fields[] {
    { Property::FontFace, { u"Font family", Section::Font, Control::Text } },
    { Property::FontSize, { u"Size (pt)", Section::Font, Control::Number, 3., 240., 1. } },
    { Property::LineSpacing, { u"Line spacing", Section::Font, Control::Number, .25, 8., .1 } },
    { Property::SizeSpatiumDependent, { u"Scale with staff", Section::Font, Control::Toggle } },
    { Property::FontStyle, { u"Bold", Section::Font, Control::Toggle } },
    { Property::FontStyle, { u"Italic", Section::Font, Control::Toggle } },
    { Property::FontStyle, { u"Underline", Section::Font, Control::Toggle } },
    { Property::FontStyle, { u"Strikeout", Section::Font, Control::Toggle } },
    { Property::Color, { u"Text color", Section::Font, Control::Text } },
    { Property::TextAlign, { u"Horizontal alignment", Section::Placement, Control::Choice, 0., 3. } },
    { Property::TextAlign, { u"Vertical alignment", Section::Placement, Control::Choice, 0., 3. } },
    { Property::Offset, { u"Horizontal offset", Section::Placement, Control::Number, -200., 200., .25 } },
    { Property::Offset, { u"Vertical offset", Section::Placement, Control::Number, -200., 200., .25 } },
    { Property::FrameType, { u"Frame shape", Section::Frame, Control::Choice, 0., 2. } },
    { Property::FramePadding, { u"Padding (sp)", Section::Frame, Control::Number, 0., 20., .1 } },
    { Property::FrameWidth, { u"Border width (sp)", Section::Frame, Control::Number, 0., 5., .05 } },
    { Property::FrameRound, { u"Corner rounding", Section::Frame, Control::Number, 0., 100., 1. } },
    { Property::FrameBorderColor, { u"Border color", Section::Frame, Control::Text } },
    { Property::FrameFillColor, { u"Fill color", Section::Frame, Control::Text } },
};
static_assert(std::size(fields) == static_cast<size_t>(TextStyleField::Count));

Sid styleId(const TextStyle& style, Property property)
{
    const auto it = std::find_if(style.begin(), style.end(), [&](const auto& entry) { return entry.type == property; });
    return it == style.end() ? Sid::NOSTYLE : it->sid;
}

const TextStyle* styleDefinition(int id)
{
    const auto& styles = editableTextStyles();
    const auto it = std::find_if(styles.begin(), styles.end(), [&](auto style) { return static_cast<int>(style) == id; });
    return it == styles.end() ? nullptr : textStyle(*it);
}

StyleSetting readField(TextStyleField field, Sid sid, const PropertyValue& value)
{
    if (field >= TextStyleField::Bold && field <= TextStyleField::Strike) {
        const int bit = 1 << (static_cast<int>(field) - static_cast<int>(TextStyleField::Bold));
        return { double((value.toInt() & bit) != 0), {} };
    }
    switch (MStyle::valueType(sid)) {
    case P_TYPE::STRING: return { 0., value.value<String>() };
    case P_TYPE::COLOR: return { 0., String::fromStdString(value.value<Color>().toString()) };
    case P_TYPE::SPATIUM: return { value.value<Spatium>().val(), {} };
    case P_TYPE::ALIGN: {
        const auto alignment = value.value<Align>();
        return { double(field == TextStyleField::HorizontalAlign ? int(alignment.horizontal) : int(alignment.vertical)), {} };
    }
    case P_TYPE::POINT: {
        const auto point = value.value<PointF>();
        return { field == TextStyleField::OffsetX ? point.x() : point.y(), {} };
    }
    case P_TYPE::BOOL: return { double(value.toBool()), {} };
    case P_TYPE::INT: return { double(value.toInt()), {} };
    default: return { value.toReal(), {} };
    }
}

PropertyValue writeField(TextStyleField field, Sid sid, const PropertyValue& current, const StyleSetting& edit)
{
    if (field >= TextStyleField::Bold && field <= TextStyleField::Strike) {
        const int bit = 1 << (static_cast<int>(field) - static_cast<int>(TextStyleField::Bold));
        return edit.number != 0. ? current.toInt() | bit : current.toInt() & ~bit;
    }
    switch (MStyle::valueType(sid)) {
    case P_TYPE::STRING: return edit.text.trimmed().empty() ? PropertyValue() : PropertyValue(edit.text.trimmed());
    case P_TYPE::COLOR: {
        const auto color = Color::fromString(edit.text);
        return color.isValid() ? PropertyValue::fromValue(color) : PropertyValue();
    }
    case P_TYPE::ALIGN: {
        auto alignment = current.value<Align>();
        if (field == TextStyleField::HorizontalAlign) {
            alignment.horizontal = static_cast<AlignH>(edit.number);
        } else {
            alignment.vertical = static_cast<AlignV>(edit.number);
        }
        return PropertyValue::fromValue(alignment);
    }
    case P_TYPE::POINT: {
        auto point = current.value<PointF>();
        if (field == TextStyleField::OffsetX) {
            point.setX(edit.number);
        } else {
            point.setY(edit.number);
        }
        return PropertyValue::fromValue(point);
    }
    case P_TYPE::SPATIUM: return Spatium(edit.number);
    case P_TYPE::BOOL: return edit.number != 0.;
    case P_TYPE::INT: return static_cast<int>(edit.number);
    default: return edit.number;
    }
}
}

const TextStyleFieldSpec& textStyleFieldSpec(TextStyleField field)
{
    return fields[static_cast<size_t>(field)].control;
}

const std::vector<TextStyleEntry>& scoreTextStyles()
{
    static const std::vector<TextStyleEntry> entries = [] {
        std::vector<TextStyleEntry> list;
        for (const auto style : editableTextStyles()) {
            list.push_back({ static_cast<int>(style), TConv::userName(style).translated() });
        }
        return list;
    }();
    return entries;
}

std::optional<TextStyleSettings> ScoreSession::textStyleSettings(int id, bool defaults) const
{
    const auto* style = styleDefinition(id);
    if (!m_score || !style) {
        return std::nullopt;
    }
    const auto& values = defaults ? DefaultStyle::resolveStyleDefaults(m_score->style().defaultStyleVersion()) : m_score->style();
    TextStyleSettings result { id, {} };
    for (size_t index = 0; index < std::size(fields); ++index) {
        const auto sid = styleId(*style, fields[index].property);
        if (sid != Sid::NOSTYLE) {
            result.fields[index] = readField(static_cast<TextStyleField>(index), sid, values.value(sid));
        }
    }
    return result;
}

bool ScoreSession::applyTextStyle(const TextStyleSettings& settings)
{
    const auto current = textStyleSettings(settings.id);
    const auto definition = styleDefinition(settings.id);
    if (!canChangeLayout() || !current || !definition) {
        return false;
    }
    std::unordered_map<Sid, PropertyValue> changes;
    for (size_t index = 0; index < std::size(fields); ++index) {
        const auto& value = settings.fields[index];
        if (!value || value == current->fields[index]) {
            continue;
        }
        const auto& [property, control] = fields[index];
        const auto sid = styleId(*definition, property);
        if (sid == Sid::NOSTYLE) {
            return false;
        }
        if ((control.control == Control::Number || control.control == Control::Choice)
            && (!std::isfinite(value->number) || value->number < control.minimum || value->number > control.maximum)) {
            return false;
        }
        const auto existing = changes.find(sid);
        const auto& currentValue = existing == changes.end() ? m_score->style().value(sid) : existing->second;
        const auto replacement = writeField(static_cast<TextStyleField>(index), sid, currentValue, *value);
        if (!replacement.isValid()) {
            return false;
        }
        changes.insert_or_assign(sid, replacement);
    }
    if (!changes.empty()) {
        edit("Edit text style", [&] { m_score->undoChangeStyleValues(std::move(changes)); });
    }
    return true;
}
}
