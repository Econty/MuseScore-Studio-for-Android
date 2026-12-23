// SPDX-License-Identifier: GPL-3.0-only
#include "score_palettes.h"
#include "interface_preferences.h"
#include "score_session.h"

#include <algorithm>
#include <fstream>
#include <unordered_set>

#include "draw/painter.h"
#include "engraving/dom/actionicon.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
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

namespace muse::android {
namespace {
using namespace mu::engraving;
constexpr size_t maxPaletteCells = 512;
constexpr size_t maxPaletteBytes = 2 * 1024 * 1024;
}

ScorePalettes::ScorePalettes(std::filesystem::path localFile) : m_localFile(std::move(localFile))
{
    mu::palette::PaletteCreator creator(modularity::globalCtx());
    m_default = creator.newDefaultPaletteTree();
    m_master = creator.newMasterPaletteTree();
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
            const auto label = SymNames::userNameForSymId(sym).translated();
            const auto code = String::fromAscii(SymNames::nameForSymId(sym).ascii());
            if ((!query.empty() && !matchesName(label) && !code.contains(query, CaseInsensitive))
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

bool ScorePalettes::paint(draw::Painter& painter, const Cell& cell, const RectF& bounds)
{
    auto* item = cell.element.get();
    if (!item || item->isActionIcon() || item->isMeasure() || item->isBox()) {
        return false;
    }
    const auto renderer = modularity::globalIoc()->resolve<rendering::ISingleRenderer>("android");
    if (!cell.laidOut) {
        renderer->layoutItem(item);
        cell.laidOut = true;
    }
    const RectF shape = item->ldata()->bbox();
    if (!shape.isValid() || shape.width() < .01 || shape.height() < .01) {
        return false;
    }
    const auto scale = std::min({ bounds.width() / shape.width(), bounds.height() / shape.height(), .8 * cell.mag });
    painter.save();
    painter.setClipRect(bounds);
    painter.translate(bounds.center() - (shape.center() + item->pos()) * scale);
    painter.scale(scale, scale);
    mu::notation::EngravingItemPreviewPainter::PaintParams params;
    params.painter = &painter;
    params.useElementColors = true;
    mu::notation::EngravingItemPreviewPainter::paintItem(renderer, item, params);
    painter.restore();
    return !item->isSpanner() || !toSpanner(item)->segmentsEmpty();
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
    std::unordered_set<ElementType> supported { ElementType::SYMBOL };
    for (const auto& group : m_master->groups) {
        for (const auto& cell : group->cells) {
            supported.insert(cell->element->type());
        }
    }
    while (xml.readNextStartElement()) {
        if (xml.name() != "Cell") {
            xml.skipCurrentElement();
            continue;
        }
        if (draft.cells.size() >= maxPaletteCells) {
            return false;
        }
        auto cell = std::make_shared<Cell>();
        cell->name = xml.attribute("name");
        while (xml.readNextStartElement()) {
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
            draft.cells.push_back(std::move(cell));
        }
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
    xml.tag("gridWidth", 44);
    xml.tag("gridHeight", 42);
    for (const auto& cell : m_personal.cells) {
        xml.startElement("Cell", { { "name", cell->name }, { "custom", "1" } });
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

bool ScoreSession::applyPaletteElement(EngravingItem& prototype)
{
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
    return edit("Apply palette element", [&] {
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
                        measure->drop(data);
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
                    target->drop(data);
                }
            }
        }
    });
}
}
