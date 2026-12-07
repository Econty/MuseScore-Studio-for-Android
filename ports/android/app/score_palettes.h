// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>

#include "draw/types/geometry.h"
#include "global/types/bytearray.h"
#include "palette/internal/headlesspalette.h"

namespace muse::draw {
class Painter;
}

namespace muse::android {
class ScorePalettes
{
public:
    explicit ScorePalettes(std::filesystem::path localFile = {});
    using Group = mu::palette::Palette;
    using Cell = mu::palette::PaletteCell;
    using CellPtr = mu::palette::PaletteCellPtr;

    const auto& groups(bool master) const { return (master ? m_master : m_default)->groups; }
    const Group& personal() const { return m_personal; }
    std::vector<CellPtr> search(const String& query, bool symbols) const;
    static bool paint(draw::Painter& painter, const Cell& cell, const RectF& bounds);

    bool add(const CellPtr& cell);
    bool remove(size_t index);
    bool read(const ByteArray& archive);
    ByteArray write() const;
    bool persist() const;

private:
    std::filesystem::path m_localFile;
    mu::palette::PaletteTreePtr m_default;
    mu::palette::PaletteTreePtr m_master;
    Group m_personal { {}, Group::Type::Custom };
};
}
