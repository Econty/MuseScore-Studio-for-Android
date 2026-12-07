// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>
#include <vector>

#include "engraving/dom/actionicon.h"
#include "global/modularity/ioc.h"
#include "global/types/translatablestring.h"

namespace mu::palette {
struct PaletteCell {
    std::shared_ptr<engraving::EngravingItem> element;
    muse::String name;
    double mag = 1.;
    double xoffset = 0.;
    double yoffset = 0.;
    muse::String tag;
    bool drawStaff = false;
    mutable bool laidOut = false;
    void setElementTranslated(bool translated) { translateElement = translated; }
    bool translateElement = false;
};
using PaletteCellPtr = std::shared_ptr<PaletteCell>;

struct Palette {
    enum class Type {
        Clef, KeySig, TimeSig, Bracket, Accidental, Articulation, Ornament, Breath, GraceNote, NoteHead, Line, BarLine,
        Arpeggio, Tremolo, Text, Tempo, Dynamic, Fingering, Repeat, FretboardDiagram, Accordion, BagpipeEmbellishment,
        Layout, Beam, Guitar, Keyboard, Pitch, Harp, Handbells, Custom
    };

    Palette(const muse::modularity::ContextPtr&, Type type) : type(type) {}
    void setName(const char* text) { name = muse::String::fromUtf8(text); }
    void setGridSize(double width, double height) { grid = { width, height }; }
    void setDrawGrid(bool enabled) { drawGrid = enabled; }
    void setVisible(bool enabled) { visible = enabled; }
    void setMag(double scale) { mag = scale; }
    void setYOffset(double offset) { yoffset = offset; }

    PaletteCellPtr appendElement(std::shared_ptr<engraving::EngravingItem> element, const muse::String& text,
                                 double scale = 1., const muse::PointF& offset = {}, const muse::String& tag = {})
    {
        auto cell = std::make_shared<PaletteCell>();
        cell->element = std::move(element);
        cell->name = text;
        cell->mag = scale;
        cell->xoffset = offset.x();
        cell->yoffset = offset.y();
        cell->tag = tag;
        cells.push_back(cell);
        return cell;
    }

    template<typename Text, typename Tag = const char*>
    PaletteCellPtr appendElement(std::shared_ptr<engraving::EngravingItem> element, const Text& text,
                                 double scale = 1., const muse::PointF& offset = {}, const Tag& tag = "")
    {
        return appendElement(std::move(element), asString(text), scale, offset, asString(tag));
    }

    PaletteCellPtr appendActionIcon(engraving::ActionIconType kind, const char* code, double scale = 1.);

    Type type;
    muse::String name;
    muse::SizeF grid;
    std::vector<PaletteCellPtr> cells;
    bool drawGrid = false;
    bool visible = true;
    double mag = 1.;
    double yoffset = 0.;

private:
    static muse::String asString(const muse::String& text) { return text; }
    static muse::String asString(const char* text) { return muse::String::fromUtf8(text); }
    static muse::String asString(const muse::TranslatableString& text) { return text.translated(); }
};
using PalettePtr = std::shared_ptr<Palette>;

struct PaletteTree {
    void append(PalettePtr palette) { groups.push_back(std::move(palette)); }
    std::vector<PalettePtr> groups;
};
using PaletteTreePtr = std::shared_ptr<PaletteTree>;
}
