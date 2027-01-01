// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "score_palettes.h"
#include "interface_preferences.h"
#include "score_session.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <optional>
#include <unordered_set>

#include "draw/painter.h"
#include "engraving/dom/actionicon.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/guitarbend.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/accidental.h"
#include "engraving/dom/page.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/slur.h"
#include "engraving/dom/spanner.h"
#include "engraving/dom/symbol.h"
#include "engraving/dom/utils.h"
#include "engraving/editing/editdata.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/iengravingfont.h"
#include "engraving/rendering/isinglerenderer.h"
#include "engraving/rendering/paintoptions.h"
#include "engraving/rw/rwregister.h"
#include "engraving/rw/xmlreader.h"
#include "engraving/rw/xmlwriter.h"
#include "engraving/types/constants.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"
#include "global/serialization/zipwriter.h"
#include "palette/internal/palettecreator.h"
#include "notationscene/utilities/engravingitempreviewpainter.h"
#include "ui/view/iconcodes.h"

namespace muse::android {
namespace {
using namespace mu::engraving;
constexpr size_t maxPaletteCells = 512;
constexpr size_t maxPaletteBytes = 2 * 1024 * 1024;

// PaletteCreator in the Qt build gets these glyphs from NotationUiActions.
// The native build has no Qt action registry, but uses the same shipped font.
char16_t actionGlyph(ActionIconType type)
{
    using Icon = ui::IconCode::Code;
    Icon icon = Icon::NONE;
    switch (type) {
    case ActionIconType::ACCIACCATURA: icon = Icon::ACCIACCATURA; break;
    case ActionIconType::APPOGGIATURA: icon = Icon::APPOGGIATURA; break;
    case ActionIconType::GRACE4: icon = Icon::GRACE4; break;
    case ActionIconType::GRACE16: icon = Icon::GRACE16; break;
    case ActionIconType::GRACE32: icon = Icon::GRACE32; break;
    case ActionIconType::GRACE8_AFTER: icon = Icon::GRACE8_AFTER; break;
    case ActionIconType::GRACE16_AFTER: icon = Icon::GRACE16_AFTER; break;
    case ActionIconType::GRACE32_AFTER: icon = Icon::GRACE32_AFTER; break;
    case ActionIconType::BEAM_AUTO: icon = Icon::AUTO_TEXT; break;
    case ActionIconType::BEAM_NONE: icon = Icon::BEAM_NONE; break;
    case ActionIconType::BEAM_BREAK_LEFT: icon = Icon::BEAM_BREAK_LEFT; break;
    case ActionIconType::BEAM_BREAK_INNER_8TH: icon = Icon::BEAM_BREAK_INNER_8TH; break;
    case ActionIconType::BEAM_BREAK_INNER_16TH: icon = Icon::BEAM_BREAK_INNER_16TH; break;
    case ActionIconType::BEAM_JOIN: icon = Icon::BEAM_JOIN; break;
    case ActionIconType::BEAM_FEATHERED_DECELERATE: icon = Icon::BEAM_FEATHERED_DECELERATE; break;
    case ActionIconType::BEAM_FEATHERED_ACCELERATE: icon = Icon::BEAM_FEATHERED_ACCELERATE; break;
    case ActionIconType::VFRAME: icon = Icon::VERTICAL_FRAME; break;
    case ActionIconType::HFRAME: icon = Icon::HORIZONTAL_FRAME; break;
    case ActionIconType::TFRAME: icon = Icon::TEXT_FRAME; break;
    case ActionIconType::FFRAME: icon = Icon::FRET_FRAME; break;
    case ActionIconType::STAFF_TYPE_CHANGE: icon = Icon::STAFF_TYPE_CHANGE; break;
    case ActionIconType::MEASURE: icon = Icon::INSERT_ONE_MEASURE; break;
    case ActionIconType::PARENTHESES: icon = Icon::BRACKET_PARENTHESES; break;
    case ActionIconType::BRACKETS: icon = Icon::BRACKET_PARENTHESES_SQUARE; break;
    case ActionIconType::STANDARD_BEND: icon = Icon::GUITAR_BEND_REGULAR; break;
    case ActionIconType::PRE_BEND: icon = Icon::GUITAR_PRE_BEND; break;
    case ActionIconType::GRACE_NOTE_BEND: icon = Icon::GUITAR_GRACE_NOTE_BEND; break;
    case ActionIconType::SLIGHT_BEND: icon = Icon::GUITAR_SLIGHT_BEND; break;
    case ActionIconType::DIVE: icon = Icon::GUITAR_DIVE_REGULAR; break;
    case ActionIconType::PRE_DIVE: icon = Icon::GUITAR_PRE_DIVE; break;
    case ActionIconType::DIP: icon = Icon::GUITAR_DIP_DOWN; break;
    case ActionIconType::SCOOP: icon = Icon::GUITAR_SCOOP; break;
    case ActionIconType::NOTE_ANCHORED_LINE: icon = Icon::NOTE_ANCHORED_LINE; break;
    case ActionIconType::SYSTEM_LOCK: icon = Icon::SYSTEM_LOCK; break;
    case ActionIconType::UNDEFINED: break;
    }
    return icon == Icon::NONE ? 0 : static_cast<char16_t>(icon);
}

void prepareCell(ScorePalettes::Cell& cell, const ScorePalettes::Group& group)
{
    cell.paletteMag = group.mag;
    cell.previewGrid = group.grid;
    if (cell.element && cell.element->isActionIcon()) {
        auto* icon = toActionIcon(cell.element.get());
        icon->setAction(icon->actionCode(), actionGlyph(icon->actionType()));
    }
}

}

ScorePalettes::ScorePalettes(std::filesystem::path localFile) : m_localFile(std::move(localFile))
{
    mu::palette::PaletteCreator creator(modularity::globalCtx());
    m_default = creator.newDefaultPaletteTree();
    m_master = creator.newMasterPaletteTree();
    for (const auto& tree : { m_default, m_master }) {
        for (const auto& group : tree->groups) {
            for (const auto& cell : group->cells) {
                prepareCell(*cell, *group);
            }
        }
    }
    m_personal.name = u"My palette";
    if (!m_localFile.empty()) {
        std::error_code error;
        const auto size = std::filesystem::file_size(m_localFile, error);
        if (!error && size <= maxPaletteBytes) {
            ByteArray archive(size);
            std::ifstream input(m_localFile, std::ios::binary);
            if (input.read(reinterpret_cast<char*>(archive.data()), size)) {
                read(archive);
            }
        }
    }
}

std::vector<ScorePalettes::CellPtr> ScorePalettes::search(const String& query, bool symbols) const
{
    std::vector<CellPtr> matches;
    const auto fold = [](String text) {
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] >= u'А' && text[i] <= u'Я') { text[i] += 32; }
            if (text[i] == u'Ё') { text[i] = u'ё'; }
        }
        return text;
    };
    const auto key = fold(query);
    const auto matchesName = [&](const String& name) {
        return name.contains(query, CaseInsensitive) || fold(uiMessage(name)).contains(key, CaseInsensitive);
    };
    if (symbols) {
        for (int id = 1; id < static_cast<int>(SymId::lastSym); ++id) {
            const auto sym = static_cast<SymId>(id);
            const auto& original = SymNames::userNameForSymId(sym);
            const auto label = uiOriginal(original);
            const auto code = String::fromAscii(SymNames::nameForSymId(sym).ascii());
            if ((!query.empty() && !matchesName(label) && !matchesName(original.str) && !code.contains(query, CaseInsensitive))
                || !gpaletteScore->engravingFont()->isValid(sym)) {
                continue;
            }
            auto symbol = std::make_shared<Symbol>(gpaletteScore->dummy());
            symbol->setSym(sym);
            auto cell = std::make_shared<Cell>();
            cell->element = std::move(symbol);
            cell->name = label.empty() ? code : label;
            matches.push_back(std::move(cell));
        }
    } else {
        for (const auto& group : m_master->groups) {
            for (const auto& cell : group->cells) {
                if (matchesName(cell->name) || matchesName(group->name)) {
                    matches.push_back(cell);
                }
            }
        }
    }
    return matches;
}

SizeF ScorePalettes::previewGrid(const std::vector<CellPtr>& cells, SizeF minimum)
{
    for (const auto& cell : cells) {
        minimum.setWidth(std::max(minimum.width(), cell->previewGrid.width()));
        minimum.setHeight(std::max(minimum.height(), cell->previewGrid.height()));
        // The desktop cells usually stretch to a slightly wider panel
        // (e.g. 90 px Tempo -> 95 px). With a narrow or exactly multiple
        // viewport, long text can touch the border or clip. Widen a whole
        // group's grid for the longest text; never shrink that one label.
        if (cell->element && cell->element->isTextBase()) {
            if (!cell->laidOut) {
                modularity::globalIoc()->resolve<rendering::ISingleRenderer>("android")->layoutItem(cell->element.get());
                cell->laidOut = true;
            }
            const auto shape = cell->element->ldata()->bbox();
            const double spatium = paletteSpatium * cell->paletteMag * cell->mag;
            const double ratio = spatium / gpaletteScore->style().spatium();
            const double needed = shape.width() * ratio + 2. * std::abs(cell->xoffset * spatium) + 4.;
            if (std::isfinite(needed)) {
                minimum.setWidth(std::max(minimum.width(), std::ceil(needed)));
            }
        }
    }
    return minimum;
}

double ScorePalettes::previewSpatium(const Cell& cell, const RectF& bounds)
{
    // Never fit to an individual item's bbox: that shrinks wide time/key
    // signatures while enlarging narrow ones. Only adapt uniformly to a
    // viewport narrower/shorter than the *designed cell*, e.g. on phones.
    const double gridScale = std::min({ 1., bounds.width() / cell.previewGrid.width(),
                                       bounds.height() / cell.previewGrid.height() });
    return paletteSpatium * cell.paletteMag * cell.mag * gridScale;
}

bool ScorePalettes::paint(draw::Painter& painter, const Cell& cell, const RectF& bounds, bool drawStaff, bool dragGhost)
{
    auto* item = cell.element.get();
    if (!bounds.isValid() || !item || item->isMeasure() || item->isBox()
        || (item->isActionIcon() && !toActionIcon(item)->icon())) {
        return false;
    }
    const auto renderer = modularity::globalIoc()->resolve<rendering::ISingleRenderer>("android");
    if (!cell.laidOut) {
        renderer->layoutItem(item);
        cell.laidOut = true;
    }
    const bool showStaff = cell.drawStaff && drawStaff;
    if (item->isKeySig() && !showStaff) {
        const auto shape = item->ldata()->bbox();
        if (!shape.isValid() || shape.width() < .01 || shape.height() < .01) {
            // C major has no printed glyph: ask a ghost caller to retry
            // with the staff, rather than report a successful empty image.
            return false;
        }
    }
    // Some valid desktop previews, notably Glissando, only have a bbox
    // on the first segment. C-major key signatures have no glyph at all.
    // Don't infer graphical availability from the parent bbox.
    if (item->isSpanner() && toSpanner(item)->segmentsEmpty()) {
        return false;
    }

    painter.save();
    painter.setClipRect(bounds);
    mu::notation::EngravingItemPreviewPainter::PaintParams params;
    params.painter = &painter;
    params.color = Color(dragGhost ? windowTheme::link : windowTheme::title);
    params.mag = cell.paletteMag * cell.mag;
    params.xoffset = dragGhost ? 0. : cell.xoffset;
    params.yoffset = dragGhost ? 0. : cell.yoffset;
    params.rect = bounds;
    params.spatium = previewSpatium(cell, bounds);
    params.numStaffLines = showStaff ? 5 : 0;
    params.layoutItem = false;
    mu::notation::EngravingItemPreviewPainter::paintPreview(renderer, item, params);
    painter.restore();
    return true;
}

bool ScorePalettes::paintDragGhost(draw::Painter& painter, const Cell& cell, const PointF& anchor, double unitsPerScreen)
{
    if (!std::isfinite(unitsPerScreen) || unitsPerScreen <= 0.) return false;
    const SizeF size(std::clamp(cell.previewGrid.width() + 8., 48., 240.),
                     std::clamp(cell.previewGrid.height() + 8., 42., 116.));
    // Work in uniform logical preview units. Transform, rather than scaling
    // the bounding rectangle: the nominal palette spatium must be identical
    // for the pointer and the 2x magnifier.
    painter.save();
    painter.translate(anchor);
    painter.scale(unitsPerScreen, unitsPerScreen);
    const RectF bounds(PointF(-size.width() / 2., -size.height() / 2.), size);
    const bool painted = paint(painter, cell, bounds, false, true) || paint(painter, cell, bounds, true, true);
    painter.restore();
    return painted;
}

bool ScorePalettes::add(const CellPtr& cell)
{
    if (!cell || m_personal.cells.size() >= maxPaletteCells
        || std::find(m_personal.cells.begin(), m_personal.cells.end(), cell) != m_personal.cells.end()) {
        return false;
    }
    m_personal.cells.push_back(cell);
    if (persist()) {
        return true;
    }
    m_personal.cells.pop_back();
    return false;
}

bool ScorePalettes::remove(size_t index)
{
    if (index >= m_personal.cells.size()) {
        return false;
    }
    const auto cell = m_personal.cells[index];
    m_personal.cells.erase(m_personal.cells.begin() + index);
    if (persist()) {
        return true;
    }
    m_personal.cells.insert(m_personal.cells.begin() + index, cell);
    return false;
}

bool ScorePalettes::read(const ByteArray& archive)
{
    if (archive.empty() || archive.size() > maxPaletteBytes) {
        return false;
    }
    io::Buffer data(archive.constData(), archive.size());
    data.open(io::IODevice::ReadOnly);
    ZipReader zip(&data);
    const auto entries = zip.fileInfoList();
    const auto entry = std::find_if(entries.begin(), entries.end(), [](const auto& info) { return info.filePath == "palette.xml"; });
    if (entry == entries.end() || !entry->isFile || entry->size > maxPaletteBytes) {
        return false;
    }
    XmlReader xml(zip.fileData("palette.xml"));
    if (!xml.readNextStartElement() || xml.name() != "museScore" || !xml.readNextStartElement() || xml.name() != "Palette") {
        return false;
    }
    Group draft({}, Group::Type::Custom);
    draft.name = xml.attribute("name");
    const auto finiteNumber = [](double value, double fallback, double min, double max) {
        return std::isfinite(value) ? std::clamp(value, min, max) : fallback;
    };
    std::unordered_set<ElementType> supported { ElementType::SYMBOL };
    for (const auto& group : m_master->groups) {
        for (const auto& cell : group->cells) {
            supported.insert(cell->element->type());
        }
    }
    while (xml.readNextStartElement()) {
        if (xml.name() == "gridWidth") {
            draft.grid.setWidth(finiteNumber(xml.readDouble(), 64., 20., 200.));
            continue;
        }
        if (xml.name() == "gridHeight") {
            draft.grid.setHeight(finiteNumber(xml.readDouble(), 64., 20., 200.));
            continue;
        }
        if (xml.name() == "mag") {
            draft.mag = finiteNumber(xml.readDouble(), 1., .1, 8.);
            continue;
        }
        if (xml.name() != "Cell") {
            xml.skipCurrentElement();
            continue;
        }
        if (draft.cells.size() >= maxPaletteCells) {
            return false;
        }
        auto cell = std::make_shared<Cell>();
        cell->name = xml.attribute("name");
        std::optional<bool> drawStaff;
        while (xml.readNextStartElement()) {
            if (xml.name() == "staff") {
                drawStaff = xml.readBool();
                continue;
            }
            if (xml.name() == "mag") {
                cell->mag = finiteNumber(xml.readDouble(), 1., .1, 8.);
                continue;
            }
            if (xml.name() == "xoffset") {
                cell->xoffset = finiteNumber(xml.readDouble(), 0., -20., 20.);
                continue;
            }
            if (xml.name() == "yoffset") {
                cell->yoffset = finiteNumber(xml.readDouble(), 0., -20., 20.);
                continue;
            }
            if (xml.name() == "tag") {
                cell->tag = xml.readText();
                continue;
            }
            const auto type = TConv::fromXml(AsciiStringView(xml.name()), ElementType::INVALID);
            if (!supported.contains(type) || cell->element) {
                xml.skipCurrentElement();
                continue;
            }
            cell->element.reset(Factory::createItem(type, gpaletteScore->dummy(), false));
            if (cell->element) {
                rw::RWRegister::reader()->readItem(cell->element.get(), xml);
                cell->element->styleChanged();
            } else {
                xml.skipCurrentElement();
            }
        }
        if (cell->element) {
            cell->drawStaff = drawStaff.value_or(cell->needsStaff(cell->element.get()));
            draft.cells.push_back(std::move(cell));
        }
    }
    for (const auto& cell : draft.cells) {
        prepareCell(*cell, draft);
    }
    if (xml.isError() || draft.cells.empty()) {
        return false;
    }
    if (draft.name.empty()) {
        draft.name = u"My palette";
    }
    m_personal = std::move(draft);
    return true;
}

ByteArray ScorePalettes::write() const
{
    ByteArray xmlBytes;
    io::Buffer buffer(&xmlBytes);
    buffer.open(io::IODevice::WriteOnly);
    XmlWriter xml(&buffer);
    xml.startDocument();
    xml.startElement("museScore", { { "version", Constants::MSC_VERSION_STR } });
    xml.startElement("Palette", { { "name", m_personal.name } });
    xml.tag("type", "Custom");
    // Preserve the actual preview scale on round trip. A personal palette
    // can hold cells coming from groups with different magnifications, so
    // flatten the product into the desktop per-cell mag field.
    const auto grid = previewGrid(m_personal.cells, m_personal.grid);
    xml.tag("gridWidth", int(std::ceil(grid.width())));
    xml.tag("gridHeight", int(std::ceil(grid.height())));
    for (const auto& cell : m_personal.cells) {
        xml.startElement("Cell", { { "name", cell->name }, { "custom", "1" } });
        xml.tag("staff", int(cell->drawStaff));
        if (cell->xoffset) { xml.tag("xoffset", cell->xoffset); }
        if (cell->yoffset) { xml.tag("yoffset", cell->yoffset); }
        if (!cell->tag.empty()) { xml.tag("tag", cell->tag); }
        xml.tag("mag", cell->mag * cell->paletteMag);
        rw::RWRegister::writer(cell->element->iocContext())->writeItem(cell->element.get(), xml);
        xml.endElement();
    }
    xml.endElement();
    xml.endElement();
    xml.flush();
    ByteArray data;
    io::Buffer archive(&data);
    archive.open(io::IODevice::WriteOnly);
    ZipWriter zip(&archive);
    zip.addFile("META-INF/container.xml", ByteArray(
        "<container><rootfiles><rootfile full-path=\"palette.xml\"/></rootfiles></container>"));
    zip.addFile("palette.xml", xmlBytes);
    zip.close();
    return zip.hasError() ? ByteArray() : data;
}

bool ScorePalettes::persist() const
{
    if (m_localFile.empty()) {
        return true;
    }
    const auto bytes = write();
    const auto temporary = m_localFile.string() + ".tmp";
    std::ofstream output(temporary, std::ios::binary);
    output.write(bytes.constChar(), bytes.size());
    output.close();
    std::error_code error;
    if (!bytes.empty() && output) {
        std::filesystem::rename(temporary, m_localFile, error);
        if (!error) {
            return true;
        }
    }
    std::filesystem::remove(temporary, error);
    return false;
}

bool ScoreSession::applyPaletteElement(EngravingItem& prototype, std::optional<MeasureLocation>* placement)
{
    if (placement) placement->reset();
    if (!canChangeLayout() || !hasSelection() || (m_score->selection().isRange() && !hasRangeSelection())) {
        return false;
    }
    const Selection selection = m_score->selection();
    auto* first = selection.firstChordRest();
    auto* last = selection.lastChordRest();
    if (prototype.isLayoutBreak()) {
        return edit("Apply layout break", [&] { m_score->cmdToggleLayoutBreak(toLayoutBreak(&prototype)->layoutBreakType()); });
    }
    if (prototype.isSlur() || prototype.isHammerOnPullOff()) {
        return first && first->isChord() && edit("Add slur", [&] {
            m_score->addSlur(first, last && last->tick() > first->tick() ? last : nullptr, toSlur(&prototype));
        });
    }
    if (prototype.isActionIcon()) {
        switch (toActionIcon(&prototype)->actionType()) {
        case ActionIconType::SYSTEM_LOCK:
            return canRunLayoutCommand(LayoutCommand::LockSelectedSystems) && edit("Lock systems", [&] {
                EditSystemLocks::applyLockToSelection(m_score);
            });
        case ActionIconType::PARENTHESES:
            return edit("Add parentheses", [&] { m_score->cmdAddParenthesesToNotes(); });
        case ActionIconType::NOTE_ANCHORED_LINE:
            return edit("Add note line", [&] { m_score->addNoteLine(); });
        default: break;
        }
    }
    // Desktop NotationInteraction::applyLineNoteToNote uses both explicitly
    // selected notes. Dropping a separate bend/slide on each endpoint loses
    // the intended interval and can create an unwanted third note.
    const bool bendBetweenNotes = prototype.isActionIcon()
        && (toActionIcon(&prototype)->actionType() == ActionIconType::STANDARD_BEND
            || toActionIcon(&prototype)->actionType() == ActionIconType::DIVE);
    const auto& elements = selection.elements();
    if ((bendBetweenNotes || prototype.isGlissando()) && selection.isList()
        && elements.size() == 2 && elements[0]->isNote() && elements[1]->isNote()
        && elements[0]->tick() != elements[1]->tick()) {
        auto* start = toNote(elements[0]);
        auto* end = toNote(elements[1]);
        if (end->tick() < start->tick()) std::swap(start, end);
        EngravingItem* created = nullptr;
        const bool changed = edit(bendBetweenNotes ? "Enter guitar bend" : "Apply palette element", [&] {
            if (bendBetweenNotes) {
                created = m_score->addGuitarBend(GuitarBend::bendTypeFromActionIcon(toActionIcon(&prototype)->actionType()), start, end);
                return;
            }
            EditData drop;
            drop.track = start->track();
            drop.pos = start->canvasPos();
            drop.dropElement = &prototype;
            if (start->acceptDrop(drop)) {
                auto* line = toSpanner(prototype.clone());
                line->setScore(m_score);
                line->setEndElement(end);
                line->styleChanged();
                drop.dropElement = line;
                created = start->drop(drop);
            }
        });
        if (changed && created) {
            if (!m_score->noteEntryMode()) m_score->select(created, SelectType::SINGLE);
            if (placement) {
                for (size_t page = 0; page < pageCount(); ++page) {
                    const auto* visible = selectedItemOnPage(page);
                    if (visible) {
                        *placement = MeasureLocation { page, visible->pageBoundingRect().center() };
                        break;
                    }
                }
            }
        }
        return changed;
    }
    if (prototype.isSLine() && !prototype.isGlissando() && !prototype.isGuitarBend()) {
        if (!first || !last || first->isGrace() || last->isGrace()) {
            return false;
        }
        return edit("Add notation line", [&] {
            auto* end = selection.isRange() ? selection.endSegment()
                        : last->nextSegmentAfterCR(SegmentType::ChordRest | SegmentType::EndBarLine | SegmentType::Clef);
            const auto staff = selection.isRange() ? selection.staffStart() : first->staffIdx();
            const auto lastStaff = selection.isRange() ? selection.staffEnd() : staff + 1;
            for (auto index = staff; index < lastStaff; ++index) {
                auto* line = toSpanner(prototype.clone());
                line->setScore(m_score);
                line->styleChanged();
                m_score->cmdAddSpanner(line, index, selection.isRange() ? selection.startSegment() : first->segment(), end);
                if (line->systemFlag()) {
                    break;
                }
            }
        });
    }
    bool unique = false;
    auto targets = filterTargetElements(selection, &prototype, unique);
    if ((prototype.isTimeSig() || prototype.isKeySig() || prototype.isClef()) && first && targets.size() > 1) {
        targets = { first };
    }
    const auto bytes = prototype.mimeData();
    EngravingItem* placed = nullptr;
    const bool changed = edit("Apply palette element", [&] {
        std::unordered_set<const EngravingItem*> chordTargets;
        for (auto* target : targets) {
            if (!target || !target->findMeasure() || target->staffIdx() >= m_score->nstaves()) {
                continue;
            }
            if (target->isChord() && !toChord(target)->notes().empty()) {
                target = toChord(target)->upNote();
            }
            if (target->isNote() && !prototype.isAccidental() && !prototype.isNoteHead() && !prototype.isFingering()
                && !prototype.isChordLine() && !prototype.isGlissando() && !chordTargets.insert(toNote(target)->chord()).second) {
                continue;
            }
            if (prototype.isBarLine() && selection.isRange()) {
                auto* measure = target->findMeasure();
                const auto track = target->track();
                EditData data;
                data.track = track;
                data.pos = target->canvasPos();
                data.dropElement = &prototype;
                if (measure->acceptDrop(data)) {
                    PointF offset;
                    Fraction duration;
                    data.dropElement = EngravingItem::readMimeData(m_score, bytes, &offset, &duration);
                    if (data.dropElement) {
                        placed = measure->drop(data);
                    }
                }
                continue;
            }
            EditData data;
            data.track = target->track();
            data.pos = target->canvasPos();
            data.dropElement = &prototype;
            if (target->acceptDrop(data)) {
                PointF offset;
                Fraction duration;
                data.dropElement = EngravingItem::readMimeData(m_score, bytes, &offset, &duration);
                if (data.dropElement) {
                    data.dropElement->styleChanged();
                    placed = target->drop(data);
                    // Changing an accidental alters the note rather than
                    // returning the new accidental from Note::drop().
                    if (placement && prototype.isAccidental() && target->isNote()) {
                        placed = toNote(target)->accidental();
                    }
                }
            }
        }
    });
    if (changed && placement) {
        // Resolve only items which still exist in the laid-out preview after
        // the command. Some drop handlers delete/reuse their input.
        for (size_t page = 0; page < pageCount() && !*placement; ++page) {
            auto* sheet = m_score->pages().at(page);
            if (placed) {
                const auto items = sheet->items(RectF(PointF(), pageSize(page)));
                if (std::find(items.begin(), items.end(), placed) != items.end()) {
                    *placement = MeasureLocation { page, placed->pageBoundingRect().center() };
                }
            }
        }
        if (!*placement) {
            for (size_t page = 0; page < pageCount(); ++page) {
                if (const auto* selected = selectedItemOnPage(page)) {
                    *placement = MeasureLocation {page, selected->pageBoundingRect().center()};
                    break;
                }
            }
        }
    }
    return changed;
}
}
