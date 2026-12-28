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
    // Nominal desktop units: one staff space at 100% palette scale, 96 DPI.
    static constexpr double paletteSpatium = 1.764 * 96. / 25.4;
    static SizeF previewGrid(const std::vector<CellPtr>& cells, SizeF minimum = SizeF(0., 0.));
    static double previewSpatium(const Cell& cell, const RectF& bounds);
    static bool paint(draw::Painter& painter, const Cell& cell, const RectF& bounds, bool drawStaff = true, bool dragGhost = false);
    static bool paintDragGhost(draw::Painter& painter, const Cell& cell, const PointF& anchor, double unitsPerScreen = 1.);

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
