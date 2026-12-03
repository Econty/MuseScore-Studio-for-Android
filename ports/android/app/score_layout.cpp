// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "engraving/dom/capo.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/harppedaldiagram.h"
#include "engraving/dom/interval.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/stringtunings.h"
#include "engraving/dom/tuplet.h"
#include "engraving/editing/editstaff.h"
#include "engraving/editing/editstyle.h"
#include "engraving/editing/editsystemlocks.h"
#include "engraving/editing/transpose.h"
#include "engraving/rw/xmlreader.h"
#include "engraving/style/defaultstyle.h"
#include "global/io/buffer.h"

namespace muse::android {
namespace {
using namespace mu::engraving;
using draw::Color;

struct StyleBinding {
    Sid sid;
    StyleFieldSpec control;
};

constexpr StyleBinding styleBindings[] {
    { Sid::staffDistance, { u"Staff distance", StyleKind::Number, .5, 0., 50. } },
    { Sid::minSystemDistance, { u"System distance (min.)", StyleKind::Number, .5, 0., 80. } },
    { Sid::maxSystemDistance, { u"System distance (max.)", StyleKind::Number, .5, 0., 80. } },
    { Sid::enableVerticalSpread, { u"Spread systems vertically", StyleKind::Toggle } },
    { Sid::hideEmptyStaves, { u"Hide empty staves", StyleKind::Toggle } },
    { Sid::createMultiMeasureRests, { u"Multi-measure rests", StyleKind::Toggle } },
    { Sid::concertPitch, { u"Concert pitch", StyleKind::Toggle } },
    { Sid::measureSpacing, { u"Measure spacing", StyleKind::Number, .1, .1, 5. } },
    { Sid::minMeasureWidth, { u"Minimum measure width (sp)", StyleKind::Number, .5, 1., 60. } },
    { Sid::minNoteDistance, { u"Minimum note distance (sp)", StyleKind::Number, .05, 0., 8. } },
    { Sid::staffLineWidth, { u"Staff line width (sp)", StyleKind::Number, .01, .01, 2. } },
    { Sid::stemWidth, { u"Stem width (sp)", StyleKind::Number, .01, .01, 2. } },
    { Sid::ledgerLineWidth, { u"Ledger line width (sp)", StyleKind::Number, .01, .01, 2. } },
    { Sid::ledgerLineLength, { u"Ledger line extension", StyleKind::Number, .05, 0., 4. } },
    { Sid::beamWidth, { u"Beam thickness (sp)", StyleKind::Number, .05, .05, 3. } },
    { Sid::beamMinLen, { u"Minimum beam length (sp)", StyleKind::Number, .1, .1, 8. } },
    { Sid::barWidth, { u"Barline width (sp)", StyleKind::Number, .01, .01, 3. } },
    { Sid::endBarWidth, { u"Final barline width (sp)", StyleKind::Number, .05, .05, 4. } },
    { Sid::bracketWidth, { u"Bracket width (sp)", StyleKind::Number, .05, .05, 4. } },
    { Sid::hairpinLineWidth, { u"Hairpin line width (sp)", StyleKind::Number, .01, .01, 2. } },
    { Sid::slurEndWidth, { u"Slur end width (sp)", StyleKind::Number, .01, .01, 2. } },
    { Sid::slurMidWidth, { u"Slur middle width (sp)", StyleKind::Number, .01, .01, 3. } },
    { Sid::genCourtesyClef, { u"Courtesy clefs", StyleKind::Toggle } },
    { Sid::genCourtesyKeysig, { u"Courtesy key signatures", StyleKind::Toggle } },
    { Sid::genCourtesyTimesig, { u"Courtesy time signatures", StyleKind::Toggle } },
    { Sid::smallStaffMag, { u"Small staff scale", StyleKind::Number, .05, .25, 1. } },
    { Sid::showPageNumber, { u"Show page numbers", StyleKind::Toggle } },
    { Sid::showPageNumberOne, { u"Show first page number", StyleKind::Toggle } },
    { Sid::showMeasureNumber, { u"Show measure numbers", StyleKind::Toggle } },
    { Sid::showMeasureNumberOne, { u"Show first measure number", StyleKind::Toggle } },
    { Sid::measureNumberInterval, { u"Measure number interval", StyleKind::Number, 1., 1., 100. } },
    { Sid::measureNumberSystem, { u"Number at start of system", StyleKind::Toggle } },
    { Sid::showHeader, { u"Show header", StyleKind::Toggle } },
    { Sid::headerFirstPage, { u"Header on first page", StyleKind::Toggle } },
    { Sid::headerOddEven, { u"Separate odd / even headers", StyleKind::Toggle } },
    { Sid::showFooter, { u"Show footer", StyleKind::Toggle } },
    { Sid::footerFirstPage, { u"Footer on first page", StyleKind::Toggle } },
    { Sid::footerOddEven, { u"Separate odd / even footers", StyleKind::Toggle } },
    { Sid::oddHeaderL, { u"Odd header · Left", StyleKind::Text } },
    { Sid::oddHeaderC, { u"Odd header · Center", StyleKind::Text } },
    { Sid::oddHeaderR, { u"Odd header · Right", StyleKind::Text } },
    { Sid::evenHeaderL, { u"Even header · Left", StyleKind::Text } },
    { Sid::evenHeaderC, { u"Even header · Center", StyleKind::Text } },
    { Sid::evenHeaderR, { u"Even header · Right", StyleKind::Text } },
    { Sid::oddFooterL, { u"Odd footer · Left", StyleKind::Text } },
    { Sid::oddFooterC, { u"Odd footer · Center", StyleKind::Text } },
    { Sid::oddFooterR, { u"Odd footer · Right", StyleKind::Text } },
    { Sid::evenFooterL, { u"Even footer · Left", StyleKind::Text } },
    { Sid::evenFooterC, { u"Even footer · Center", StyleKind::Text } },
    { Sid::evenFooterR, { u"Even footer · Right", StyleKind::Text } },
    { Sid::musicalSymbolFont, { u"Engraving font", StyleKind::MusicFont } },
    { Sid::titleFontSize, { u"Title size (pt)", StyleKind::Number, 1., 4., 80. } },
    { Sid::subTitleFontSize, { u"Subtitle size (pt)", StyleKind::Number, 1., 4., 80. } },
    { Sid::composerFontSize, { u"Composer size (pt)", StyleKind::Number, 1., 4., 80. } },
    { Sid::lyricsOddFontSize, { u"Lyrics size (pt)", StyleKind::Number, 1., 4., 80. } },
};
static_assert(std::size(styleBindings) == static_cast<size_t>(StyleField::Count));

StyleSettings readStyleSettings(const MStyle& style)
{
    StyleSettings result;
    for (size_t index = 0; index < std::size(styleBindings); ++index) {
        const auto sid = styleBindings[index].sid;
        const auto& value = style.value(sid);
        auto& setting = result[index];
        switch (MStyle::valueType(sid)) {
        case P_TYPE::STRING: setting.text = value.value<String>(); break;
        case P_TYPE::SPATIUM: setting.number = value.value<Spatium>().val(); break;
        case P_TYPE::BOOL: setting.number = value.toBool(); break;
        default: setting.number = value.toReal(); break;
        }
    }
    return result;
}

PageSettings readPageSettings(const MStyle& style, int firstPage)
{
    const double width = style.styleD(Sid::pageWidth) * INCH;
    const double left = style.styleD(Sid::pageOddLeftMargin) * INCH;
    return {
        width, style.styleD(Sid::pageHeight) * INCH, left, width - style.styleD(Sid::pagePrintableWidth) * INCH - left,
        style.styleD(Sid::pageOddTopMargin) * INCH, style.styleD(Sid::pageOddBottomMargin) * INCH,
        style.styleD(Sid::pageEvenLeftMargin) * INCH, style.styleD(Sid::pageEvenTopMargin) * INCH,
        style.styleD(Sid::pageEvenBottomMargin) * INCH, style.spatium() / DPMM, firstPage, style.styleB(Sid::pageTwosided)
    };
}

bool validPage(const PageSettings& page)
{
    const double horizontal = page.left + page.right;
    return std::isfinite(horizontal) && std::isfinite(page.top + page.bottom) && std::isfinite(page.evenTop + page.evenBottom)
           && page.width >= 30. && page.width <= 2000. && page.height >= 30. && page.height <= 2000.
           && page.staffSpace >= .3 && page.staffSpace <= 12.
           && page.left >= 0. && page.right >= 0. && horizontal + 5. <= page.width
           && page.top >= 0. && page.bottom >= 0. && page.top + page.bottom + 5. <= page.height
           && (!page.twoSided || (page.evenLeft >= 0. && page.evenLeft <= horizontal + 1e-6
                                 && page.evenTop >= 0. && page.evenBottom >= 0. && page.evenTop + page.evenBottom + 5. <= page.height));
}

Pid itemPid(ItemProperty property)
{
    switch (property) {
    case ItemProperty::Visible: return Pid::VISIBLE;
    case ItemProperty::Autoplace: return Pid::AUTOPLACE;
    case ItemProperty::OffsetX: case ItemProperty::OffsetY: return Pid::OFFSET;
    case ItemProperty::MinimumDistance: return Pid::MIN_DISTANCE;
    case ItemProperty::Color: return Pid::COLOR;
    case ItemProperty::Play: return Pid::PLAY;
    case ItemProperty::Small: return Pid::SMALL;
    case ItemProperty::LeadingSpace: return Pid::LEADING_SPACE;
    case ItemProperty::FontSize: return Pid::FONT_SIZE;
    case ItemProperty::Velocity: return Pid::VELOCITY;
    case ItemProperty::VelocityChange: return Pid::VELO_CHANGE;
    case ItemProperty::CapoFret: return Pid::CAPO_FRET_POSITION;
    case ItemProperty::TupletNumber: return Pid::NUMBER_TYPE;
    case ItemProperty::TupletBracket: return Pid::BRACKET_TYPE;
    case ItemProperty::Reset: return Pid::END;
    }
    return Pid::END;
}

std::vector<EngravingItem*> editableItems(Score* score)
{
    std::vector<EngravingItem*> result;
    if (!score || score->readOnly()) {
        return result;
    }
    for (auto* item : score->selection().elements()) {
        if (item && !item->generated() && !item->isMeasure() && !item->isBox()) {
            result.push_back(item);
        }
    }
    return result;
}

Staff* selectedStaff(Score* score)
{
    if (!score || score->selection().isNone()) {
        return nullptr;
    }
    if (score->selection().isRange()) {
        const auto& selection = score->selection();
        return selection.staffEnd() == selection.staffStart() + 1 ? score->staff(selection.staffStart()) : nullptr;
    }
    for (const auto* item : score->selection().elements()) {
        if (item && item->staff()) {
            return item->staff();
        }
    }
    return nullptr;
}

HarpPedalDiagram* selectedHarp(Score* score)
{
    auto* item = score ? score->selection().element() : nullptr;
    return item && item->type() == ElementType::HARP_DIAGRAM ? toHarpPedalDiagram(item) : nullptr;
}

StringTunings* selectedTuning(Score* score)
{
    auto* item = score ? score->selection().element() : nullptr;
    return item && item->isStringTunings() ? toStringTunings(item) : nullptr;
}

Capo* selectedCapo(Score* score)
{
    auto* item = score ? score->selection().element() : nullptr;
    return item && item->isCapo() ? toCapo(item) : nullptr;
}

Measure* selectedMeasure(Score* score)
{
    if (!score) {
        return nullptr;
    }
    auto* base = score->selection().startMeasureBase();
    if (!base || !base->isMeasure()) {
        return nullptr;
    }
    auto* measure = toMeasure(base);
    return measure->isMMRest() ? measure->mmRestFirst() : measure;
}
}

const StyleFieldSpec& styleFieldSpec(StyleField field)
{
    return styleBindings[static_cast<size_t>(field)].control;
}

bool ScoreSession::canChangeLayout() const
{
    return m_score && !m_score->readOnly();
}

PageSettings ScoreSession::pageSettings() const
{
    return readPageSettings(m_score ? m_score->style() : DefaultStyle::baseStyle(),
                            m_score ? m_score->pageNumberOffset() + 1 : 1);
}

bool ScoreSession::applyPageSettings(const PageSettings& page)
{
    if (!canChangeLayout() || !validPage(page) || page.firstPage < 1 || page.firstPage > 9999) {
        return false;
    }
    const std::pair<Sid, PropertyValue> values[] {
        { Sid::pageWidth, page.width / INCH }, { Sid::pageHeight, page.height / INCH },
        { Sid::pagePrintableWidth, (page.width - page.left - page.right) / INCH },
        { Sid::pageOddLeftMargin, page.left / INCH }, { Sid::pageOddTopMargin, page.top / INCH },
        { Sid::pageOddBottomMargin, page.bottom / INCH }, { Sid::pageEvenLeftMargin, page.evenLeft / INCH },
        { Sid::pageEvenTopMargin, page.evenTop / INCH }, { Sid::pageEvenBottomMargin, page.evenBottom / INCH },
        { Sid::pageTwosided, page.twoSided }, { Sid::spatium, page.staffSpace * DPMM },
    };
    std::unordered_map<Sid, PropertyValue> changes;
    for (const auto& [sid, value] : values) {
        if (m_score->style().value(sid) != value) {
            changes.emplace(sid, value);
        }
    }
    if (changes.empty() && page.firstPage == m_score->pageNumberOffset() + 1) {
        return true;
    }
    edit("Page settings", [&] {
        if (!changes.empty()) {
            m_score->undoChangeStyleValues(std::move(changes));
        }
        if (page.firstPage != m_score->pageNumberOffset() + 1) {
            m_score->undoChangePageNumberOffset(page.firstPage - 1);
        }
    });
    return true;
}

StyleSettings ScoreSession::layoutStyle(bool defaults) const
{
    if (!m_score) {
        return readStyleSettings(DefaultStyle::baseStyle());
    }
    return readStyleSettings(defaults ? DefaultStyle::resolveStyleDefaults(m_score->style().defaultStyleVersion()) : m_score->style());
}

bool ScoreSession::applyLayoutStyle(const StyleSettings& settings)
{
    if (!canChangeLayout()) {
        return false;
    }
    const auto current = layoutStyle();
    const auto minimum = static_cast<size_t>(StyleField::SystemDistance);
    const auto maximum = static_cast<size_t>(StyleField::MaxSystemDistance);
    if ((settings[minimum] != current[minimum] || settings[maximum] != current[maximum])
        && settings[minimum].number > settings[maximum].number) {
        return false;
    }
    std::unordered_map<Sid, PropertyValue> changes;
    const double lyricsPointSize = settings[static_cast<size_t>(StyleField::LyricSize)].number;
    for (size_t index = 0; index < std::size(styleBindings); ++index) {
        if (settings[index] == current[index]) {
            continue;
        }
        const auto& [sid, control] = styleBindings[index];
        const auto& [number, text] = settings[index];
        if (control.kind == StyleKind::Number && (!std::isfinite(number) || number < control.minimum || number > control.maximum)) {
            return false;
        }
        switch (MStyle::valueType(sid)) {
        case P_TYPE::STRING: changes.emplace(sid, text); break;
        case P_TYPE::SPATIUM: changes.emplace(sid, Spatium(number)); break;
        case P_TYPE::BOOL: changes.emplace(sid, number != 0.); break;
        case P_TYPE::INT: changes.emplace(sid, static_cast<int>(number)); break;
        default: changes.emplace(sid, number); break;
        }
    }
    if (changes.empty()) {
        return true;
    }
    if (changes.contains(Sid::lyricsOddFontSize)) {
        changes.emplace(Sid::lyricsEvenFontSize, lyricsPointSize);
    }
    if (const auto font = changes.find(Sid::musicalSymbolFont); font != changes.end()) {
        const auto name = font->second.value<String>();
        const String textFont = name == u"Emmentaler" ? u"MScore Text" : name == u"Gonville" ? u"Gootville Text" : name + u" Text";
        changes.emplace(Sid::musicalTextFont, textFont);
        auto style = m_score->style();
        for (const auto& [id, value] : changes) {
            style.set(id, value);
        }
        edit("Edit score style", [&] { m_score->undo(new ChangeStyle(m_score, style)); });
        return true;
    }
    const auto pitch = changes.extract(Sid::concertPitch);
    edit("Edit score style", [&] {
        if (!changes.empty()) {
            m_score->undoChangeStyleValues(std::move(changes));
        }
        if (!pitch.empty()) {
            m_score->cmdConcertPitchChanged(pitch.mapped().toBool());
        }
    });
    return true;
}

ByteArray ScoreSession::exportStyle() const
{
    ByteArray data;
    if (m_score) {
        io::Buffer buffer(&data);
        if (buffer.open(io::IODevice::WriteOnly)) {
            auto style = m_score->style();
            style.write(&buffer);
        }
    }
    return data;
}

bool ScoreSession::importStyle(const ByteArray& data)
{
    if (!canChangeLayout() || data.empty() || data.size() > 2 * 1024 * 1024) {
        return false;
    }
    ByteArray bytes = data;
    io::Buffer buffer(&bytes);
    if (!buffer.open(io::IODevice::ReadOnly)) {
        return false;
    }
    XmlReader xml(&buffer);
    if (xml.isError() || !xml.readNextStartElement() || xml.name() != "museScore") {
        return false;
    }
    bool hasStyle = false;
    while (xml.readNextStartElement()) {
        if (xml.name() == "Style") {
            hasStyle = true;
        }
        xml.skipCurrentElement();
    }
    if (xml.isError() || !hasStyle) {
        return false;
    }
    buffer.seek(0);
    MStyle preview = m_score->style();
    if (!preview.read(&buffer, true) || !validPage(readPageSettings(preview, 1))) {
        return false;
    }
    buffer.seek(0);
    bool loaded = false;
    edit("Load score style", [&] { loaded = m_score->loadStyle(buffer, true); });
    return loaded;
}

bool ScoreSession::canRunLayoutCommand(LayoutCommand command) const
{
    if (!canChangeLayout()) {
        return false;
    }
    const auto& selection = m_score->selection();
    switch (command) {
    case LayoutCommand::LineBreak: case LayoutCommand::PageBreak: case LayoutCommand::SectionBreak:
        return selection.startMeasureBase() && selection.endMeasureBase();
    case LayoutCommand::LockSelectedSystems: case LayoutCommand::MakeSystem:
    case LayoutCommand::PreviousSystem: case LayoutCommand::NextSystem:
        return (layoutMode() == LayoutMode::PAGE || layoutMode() == LayoutMode::SYSTEM)
               && selection.startMeasureBase() && selection.endMeasureBase() && selection.startMeasureBase()->system()
               && selection.endMeasureBase()->system()
               && (command != LayoutCommand::PreviousSystem || selection.endMeasureBase()->prevNonVBoxSystem())
               && (command != LayoutCommand::NextSystem || selection.startMeasureBase()->nextNonVBoxSystem());
    case LayoutCommand::LockAllSystems:
        return layoutMode() == LayoutMode::PAGE || layoutMode() == LayoutMode::SYSTEM;
    default:
        return true;
    }
}

bool ScoreSession::runLayoutCommand(LayoutCommand command)
{
    if (!canRunLayoutCommand(command)) {
        return false;
    }
    const auto& selection = m_score->selection();
    const auto before = m_score->undoStack()->currentIndex();
    edit("Edit layout", [&] {
        switch (command) {
        case LayoutCommand::LineBreak: m_score->cmdToggleLayoutBreak(LayoutBreakType::LINE); break;
        case LayoutCommand::PageBreak: m_score->cmdToggleLayoutBreak(LayoutBreakType::PAGE); break;
        case LayoutCommand::SectionBreak: m_score->cmdToggleLayoutBreak(LayoutBreakType::SECTION); break;
        case LayoutCommand::HorizontalFrame: m_score->insertBox(ElementType::HBOX, selection.startMeasureBase()); break;
        case LayoutCommand::VerticalFrame: m_score->insertBox(ElementType::VBOX, selection.startMeasureBase()); break;
        case LayoutCommand::TextFrame: m_score->insertBox(ElementType::TBOX, selection.startMeasureBase()); break;
        case LayoutCommand::FretFrame: m_score->insertBox(ElementType::FBOX, selection.startMeasureBase()); break;
        case LayoutCommand::LockSelectedSystems: EditSystemLocks::toggleSystemLock(m_score, selection.selectedSystems()); break;
        case LayoutCommand::LockAllSystems: EditSystemLocks::toggleScoreLock(m_score); break;
        case LayoutCommand::MakeSystem: EditSystemLocks::makeIntoSystem(m_score, selection.startMeasureBase(), selection.endMeasureBase()); break;
        case LayoutCommand::PreviousSystem: EditSystemLocks::moveMeasureToPrevSystem(m_score, selection.endMeasureBase()); break;
        case LayoutCommand::NextSystem: EditSystemLocks::moveMeasureToNextSystem(m_score, selection.startMeasureBase()); break;
        case LayoutCommand::ResetPositions: m_score->cmdResetAllPositions(false); break;
        }
    });
    return m_score->undoStack()->currentIndex() != before;
}

bool ScoreSession::setMeasuresPerSystem(int interval)
{
    if (!canRunLayoutCommand(LayoutCommand::LockAllSystems) || interval < 0 || interval > 64) {
        return false;
    }
    const bool selectAllTemporarily = !hasSelection();
    if (selectAllTemporarily) {
        m_score->cmdSelectAll();
    }
    edit("Set measures per system", [&] { EditSystemLocks::addRemoveSystemLocks(m_score, interval, false); });
    if (selectAllTemporarily) {
        m_score->deselectAll();
    }
    return true;
}

std::optional<MeasureSettings> ScoreSession::measureSettings() const
{
    const Measure* measure = selectedMeasure(m_score);
    if (!measure || !canChangeLayout()) {
        return std::nullopt;
    }
    return MeasureSettings { measure->no() + 1, measure->userStretch(), measure->repeatCount(),
                            static_cast<MeasureNumber>(measure->getProperty(Pid::MEASURE_NUMBER_MODE).toInt()),
                            measure->repeatEnd(), measure->getProperty(Pid::BREAK_MMR).toBool(), measure->irregular() };
}

bool ScoreSession::applyMeasureSettings(const MeasureSettings& settings)
{
    if (!canChangeLayout() || !std::isfinite(settings.stretch) || settings.stretch < 0. || settings.stretch > 20.
        || settings.repeatCount < 2 || settings.repeatCount > 99) {
        return false;
    }
    auto* measure = selectedMeasure(m_score);
    if (!measure) {
        return false;
    }
    const auto change = [&](Pid pid, const PropertyValue& value) {
        if (measure->getProperty(pid) != value) {
            measure->undoChangeProperty(pid, value);
        }
    };
    edit("Measure properties", [&] {
        change(Pid::USER_STRETCH, settings.stretch);
        if (measure->repeatEnd()) {
            change(Pid::REPEAT_COUNT, settings.repeatCount);
        }
        change(Pid::MEASURE_NUMBER_MODE, static_cast<int>(settings.numbering));
        change(Pid::BREAK_MMR, settings.breakMultiRest);
        change(Pid::IRREGULAR, settings.excludeFromNumbering);
    });
    return true;
}

std::optional<StaffSettings> ScoreSession::staffSettings() const
{
    auto* staff = selectedStaff(m_score);
    if (!staff || !canChangeLayout()) {
        return std::nullopt;
    }
    const auto* type = staff->staffType(Fraction(0, 1));
    return StaffSettings { static_cast<int>(staff->idx()) + 1, type->userMag() * 100., staff->userDist().val(),
                           type->isSmall(), type->invisible(), staff->barLineSpan() != 0, type->lines(), type->lineDistance().val() };
}

bool ScoreSession::applyStaffSettings(const StaffSettings& settings)
{
    auto* staff = selectedStaff(m_score);
    if (!staff || !canChangeLayout() || !std::isfinite(settings.scale) || !std::isfinite(settings.extraDistance)
        || settings.lines < 1 || settings.lines > 12 || !std::isfinite(settings.lineDistance)
        || settings.lineDistance < .25 || settings.lineDistance > 4.
        || settings.scale < 25. || settings.scale > 250. || settings.extraDistance < 0. || settings.extraDistance > 30.) {
        return false;
    }
    const auto previous = staffSettings();
    edit("Staff properties", [&] {
        if (settings.small != previous->small || settings.invisible != previous->invisible || settings.scale != previous->scale
            || settings.lines != previous->lines || settings.lineDistance != previous->lineDistance) {
            StaffType type = *staff->staffType(Fraction(0, 1));
            type.setSmall(settings.small);
            type.setInvisible(settings.invisible);
            type.setUserMag(settings.scale / 100.);
            type.setLines(settings.lines);
            type.setLineDistance(Spatium(settings.lineDistance));
            m_score->undo(new ChangeStaffType(staff, type));
        }
        if (settings.extraDistance != previous->extraDistance) {
            staff->undoChangeProperty(Pid::STAFF_USERDIST, Spatium(settings.extraDistance));
        }
        if (settings.spanBarlines != previous->spanBarlines) {
            staff->undoChangeProperty(Pid::STAFF_BARLINE_SPAN, int(settings.spanBarlines));
        }
    });
    return true;
}

std::optional<CapoSettings> ScoreSession::capoSettings() const
{
    const auto* capo = selectedCapo(m_score);
    if (!capo || !canChangeLayout()) {
        return std::nullopt;
    }
    const auto& params = capo->params();
    const auto* part = capo->part();
    const auto* strings = part ? part->stringData(capo->tick(), capo->staffIdx()) : nullptr;
    CapoSettings settings;
    settings.fret = params.fretPosition;
    settings.transposeMode = static_cast<int>(params.transposeMode);
    settings.stringCount = strings ? strings->stringList().size() : 0;
    settings.active = params.active;
    settings.automaticLabel = capo->shouldAutomaticallyGenerateText();
    settings.aboveStaff = capo->getProperty(Pid::PLACEMENT).value<PlacementV>() == PlacementV::ABOVE;
    for (auto index : params.ignoredStrings) {
        settings.ignoredStrings.push_back(static_cast<int>(index));
    }
    std::sort(settings.ignoredStrings.begin(), settings.ignoredStrings.end());
    settings.label = capo->plainText();
    return settings;
}

bool ScoreSession::applyCapoSettings(const CapoSettings& settings)
{
    auto* capo = selectedCapo(m_score);
    const auto current = capoSettings();
    if (!capo || !current || settings.fret < 0 || settings.fret > 24 || settings.transposeMode < 0 || settings.transposeMode > 2
        || settings.label.size() > 1024 || (settings.ignoredStrings != current->ignoredStrings
            && std::any_of(settings.ignoredStrings.begin(), settings.ignoredStrings.end(), [&](int index) {
                return index < 0 || (static_cast<size_t>(index) >= current->stringCount
                    && std::find(current->ignoredStrings.begin(), current->ignoredStrings.end(), index) == current->ignoredStrings.end());
            }))) {
        return false;
    }
    auto change = [&](Pid pid, const PropertyValue& value) {
        if (capo->getProperty(pid) != value) {
            const auto flags = capo->propertyFlags(pid);
            capo->undoChangeProperty(pid, value, flags == PropertyFlags::STYLED ? PropertyFlags::UNSTYLED : flags);
        }
    };
    edit("Capo settings", [&] {
        change(Pid::ACTIVE, settings.active);
        change(Pid::CAPO_FRET_POSITION, settings.fret);
        change(Pid::CAPO_TRANSPOSE_MODE, PropertyValue::fromValue(static_cast<CapoParams::TransposeMode>(settings.transposeMode)));
        if (settings.ignoredStrings != current->ignoredStrings) {
            change(Pid::CAPO_IGNORED_STRINGS, settings.ignoredStrings);
        }
        change(Pid::PLACEMENT, PropertyValue::fromValue(settings.aboveStaff ? PlacementV::ABOVE : PlacementV::BELOW));
        change(Pid::CAPO_GENERATE_TEXT, settings.automaticLabel);
        if (!settings.automaticLabel && (settings.label != current->label || current->automaticLabel)) {
            change(Pid::TEXT, TextBase::plainToXmlText(settings.label));
        }
    });
    return true;
}

std::optional<std::array<int, 7>> ScoreSession::harpPedals() const
{
    auto* harp = selectedHarp(m_score);
    if (!harp || !canChangeLayout()) {
        return std::nullopt;
    }
    std::array<int, 7> values;
    const auto current = harp->getPedalState();
    std::transform(current.begin(), current.end(), values.begin(), [](auto pedal) { return static_cast<int>(pedal); });
    return values;
}

bool ScoreSession::applyHarpPedals(const std::array<int, 7>& settings)
{
    auto* harp = selectedHarp(m_score);
    if (!harp || !canChangeLayout() || std::any_of(settings.begin(), settings.end(), [](int p) { return p < 0 || p > 2; })) {
        return false;
    }
    std::array<PedalPosition, HARP_STRING_NO> desired;
    std::transform(settings.begin(), settings.end(), desired.begin(), [](int pedal) { return static_cast<PedalPosition>(pedal); });
    if (desired != harp->getPedalState()) {
        edit("Harp pedal settings", [&] { harp->undoChangePedalState(desired); });
    }
    return true;
}

std::optional<StringTuningSettings> ScoreSession::stringTuningSettings() const
{
    const auto* tuning = selectedTuning(m_score);
    if (!canChangeLayout() || !tuning || tuning->stringData()->stringList().empty()) {
        return std::nullopt;
    }
    const auto* strings = tuning->stringData();
    StringTuningSettings settings { strings->frets(), {} };
    for (const auto& string : strings->stringList()) {
        settings.pitches.push_back(string.pitch);
    }
    return settings;
}

bool ScoreSession::applyStringTuningSettings(const StringTuningSettings& settings)
{
    auto* tuning = selectedTuning(m_score);
    if (!canChangeLayout() || !tuning || settings.frets < 0 || settings.frets > 40
        || settings.pitches.size() != tuning->stringData()->stringList().size()
        || std::any_of(settings.pitches.begin(), settings.pitches.end(), [](int pitch) { return pitch < 0 || pitch > 127; })) {
        return false;
    }
    auto strings = *tuning->stringData();
    strings.setFrets(settings.frets);
    for (size_t i = 0; i < settings.pitches.size(); ++i) {
        strings.stringList()[i].pitch = settings.pitches[i];
    }
    if (strings != *tuning->stringData()) {
        edit("Edit string tuning", [&] {
            for (auto* linked : tuning->linkList()) {
                if (linked->isStringTunings()) {
                    auto* linkedTuning = toStringTunings(linked);
                    linkedTuning->undoStringData(strings);
                    linkedTuning->updateText();
                }
            }
        });
    }
    return true;
}

ItemPropertyValue ScoreSession::itemProperty(ItemProperty property) const
{
    ItemPropertyValue result;
    const auto pid = itemPid(property);
    if (pid == Pid::END) {
        return result;
    }
    for (const auto* item : editableItems(m_score)) {
        const auto value = item->getProperty(pid);
        if (!value.isValid()) {
            continue;
        }
        double number = 0.;
        switch (property) {
        case ItemProperty::OffsetX: number = value.value<PointF>().x() / item->spatium(); break;
        case ItemProperty::OffsetY: number = value.value<PointF>().y() / item->spatium(); break;
        case ItemProperty::MinimumDistance: case ItemProperty::LeadingSpace: number = value.value<Spatium>().val(); break;
        case ItemProperty::FontSize: number = value.toReal(); break;
        case ItemProperty::Velocity: case ItemProperty::VelocityChange: case ItemProperty::CapoFret:
        case ItemProperty::TupletNumber: case ItemProperty::TupletBracket: number = value.toInt(); break;
        case ItemProperty::Color: {
            const auto color = value.value<Color>();
            number = (color.red() << 16) | (color.green() << 8) | color.blue();
            break;
        }
        default: number = value.toBool(); break;
        }
        if (!result.supported) {
            result = { true, false, number };
        } else if (std::abs(result.number - number) > 1e-6) {
            result.mixed = true;
        }
    }
    return result;
}

void ScoreSession::changeItemProperty(ItemProperty property, double change)
{
    const auto items = editableItems(m_score);
    if (items.empty()) {
        return;
    }
    const auto pid = itemPid(property);
    const auto aggregate = itemProperty(property);
    edit("Edit element properties", [&] {
        for (auto* item : items) {
            if (property == ItemProperty::Reset) {
                for (const auto supported : { Pid::VISIBLE, Pid::AUTOPLACE, Pid::OFFSET, Pid::MIN_DISTANCE, Pid::COLOR, Pid::PLAY,
                                              Pid::SMALL, Pid::LEADING_SPACE, Pid::FONT_SIZE, Pid::VELOCITY, Pid::VELO_CHANGE,
                                              Pid::CAPO_FRET_POSITION, Pid::NUMBER_TYPE, Pid::BRACKET_TYPE }) {
                    if (item->getProperty(supported).isValid() && item->propertyDefault(supported).isValid()) {
                        item->undoResetProperty(supported);
                    }
                }
                continue;
            }
            const auto before = item->getProperty(pid);
            if (!before.isValid()) {
                continue;
            }
            PropertyValue after;
            switch (property) {
            case ItemProperty::OffsetX: case ItemProperty::OffsetY: {
                auto offset = before.value<PointF>();
                const double amount = change * item->spatium();
                offset += property == ItemProperty::OffsetX ? PointF(amount, 0.) : PointF(0., amount);
                after = offset;
                break;
            }
            case ItemProperty::MinimumDistance: case ItemProperty::LeadingSpace:
                after = Spatium(std::clamp(before.value<Spatium>().val() + change, 0., 20.));
                break;
            case ItemProperty::FontSize: after = std::clamp(before.toReal() + change, 4., 160.); break;
            case ItemProperty::Velocity: after = std::clamp(before.toInt() + static_cast<int>(change), 1, 127); break;
            case ItemProperty::VelocityChange: after = std::clamp(before.toInt() + static_cast<int>(change), -127, 127); break;
            case ItemProperty::CapoFret: after = std::clamp(before.toInt() + static_cast<int>(change), 0, 24); break;
            case ItemProperty::TupletNumber: case ItemProperty::TupletBracket:
                after = aggregate.mixed ? 0 : (before.toInt() + 1) % 3;
                break;
            case ItemProperty::Color: {
                const auto rgb = static_cast<unsigned>(change);
                after = Color((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u);
                break;
            }
            default: after = aggregate.mixed || aggregate.number == 0.; break;
            }
            if (before != after) {
                item->undoChangeProperty(pid, after, item->propertyFlags(pid) == PropertyFlags::STYLED
                                         ? PropertyFlags::UNSTYLED : item->propertyFlags(pid));
            }
        }
    });
}

bool ScoreSession::transposeScore(const TransposeSettings& options)
{
    if (!canChangeLayout() || !m_score->nstaves() || options.direction < 0 || options.direction > 2
        || options.fifths < -7 || options.fifths > 7 || options.interval < 0
        || static_cast<size_t>(options.interval) >= Interval::allIntervals.size()) {
        return false;
    }
    const auto direction = options.direction == 0 ? TransposeDirection::UP
                           : options.direction == 1 ? TransposeDirection::DOWN : TransposeDirection::CLOSEST;
    const bool selectAllTemporarily = !hasSelection();
    if (selectAllTemporarily) {
        m_score->cmdSelectAll();
    }
    m_score->startCmd(TranslatableString::untranslatable("Transpose"));
    const bool ok = Transpose::transpose(m_score, options.byKey ? TransposeMode::TO_KEY : TransposeMode::BY_INTERVAL, direction,
                                         static_cast<Key>(options.fifths), options.interval, options.keys, options.chords,
                                         options.doubleAccidentals);
    m_score->endCmd(!ok);
    ++m_paintRevision;
    m_playbackEvents.reset();
    if (selectAllTemporarily) {
        m_score->deselectAll();
    }
    return ok;
}
}
