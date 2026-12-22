// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"
#include "engraving/dom/system.h"
#include "engraving/rendering/score/systemlayout.h"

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
    { Sid::dontHideStavesInFirstSystem, { u"Don’t hide empty staves in first system", StyleKind::Toggle } },
    { Sid::alwaysShowBracketsWhenEmptyStavesAreHidden, { u"Show brackets when spanning a single staff", StyleKind::Toggle } },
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

const StaffType* compatibleStaffPreset(const Staff& staff, int index)
{
    if (index < 0 || index >= int(StaffTypes::STAFF_TYPES)) {
        return nullptr;
    }
    const auto* preset = StaffType::preset(static_cast<StaffTypes>(index));
    if (preset->group() != staff.staffType(Fraction(0, 1))->group()) {
        return nullptr;
    }
    if (preset->isTabStaff() && static_cast<size_t>(preset->lines()) != staff.part()->instrument()->stringData()->strings()) {
        return nullptr;
    }
    return preset;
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

bool ScoreSession::selectedSystemsLocked() const
{
    if (!hasRangeSelection()) {
        return false;
    }
    const auto systems = m_score->selection().selectedSystems();
    return !systems.empty() && std::all_of(systems.begin(), systems.end(), [](const System* system) { return system->isLocked(); });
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
    // EmptyStavesVisibilitySettingsModel checks the selected staves for hiding
    // and every staff in the selected systems for showing and resetting.
    case LayoutCommand::HideEmpty: case LayoutCommand::ShowEmpty: case LayoutCommand::ResetEmpty: {
        if (!hasRangeSelection()) {
            return false;
        }
        const bool hide = command == LayoutCommand::HideEmpty;
        for (const auto* system : selection.selectedSystems()) {
            for (staff_idx_t i = hide ? selection.staffStart() : 0; i < (hide ? selection.staffEnd() : m_score->nstaves()); ++i) {
                if (command == LayoutCommand::ResetEmpty) {
                    for (const auto* mb : system->measures()) {
                        if (mb->isMeasure() && toMeasure(mb)->hideStaffIfEmpty(i) != AutoOnOff::AUTO) {
                            return true;
                        }
                    }
                } else if (system->staff(i)->show() == hide && mu::engraving::rendering::score::SystemLayout::canChangeSysStaffVisibility(system, i)) {
                    return true;
                }
            }
        }
        return false;
    }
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
        case LayoutCommand::FretFrame:
            if (auto* frame = m_score->insertBox(ElementType::FBOX, selection.startMeasureBase())) {
                m_score->select(frame, SelectType::SINGLE);
            }
            break;
        case LayoutCommand::LockSelectedSystems: EditSystemLocks::toggleSystemLock(m_score, selection.selectedSystems()); break;
        case LayoutCommand::LockAllSystems: EditSystemLocks::toggleScoreLock(m_score); break;
        case LayoutCommand::MakeSystem: EditSystemLocks::makeIntoSystem(m_score, selection.startMeasureBase(), selection.endMeasureBase()); break;
        case LayoutCommand::PreviousSystem: EditSystemLocks::moveMeasureToPrevSystem(m_score, selection.endMeasureBase()); break;
        case LayoutCommand::NextSystem: EditSystemLocks::moveMeasureToNextSystem(m_score, selection.startMeasureBase()); break;
        case LayoutCommand::HideEmpty: case LayoutCommand::ShowEmpty: case LayoutCommand::ResetEmpty: {
            const bool hide = command == LayoutCommand::HideEmpty;
            const auto mode = hide ? AutoOnOff::ON : command == LayoutCommand::ShowEmpty ? AutoOnOff::OFF : AutoOnOff::AUTO;
            const auto first = hide ? selection.staffStart() : 0;
            const auto end = hide ? selection.staffEnd() : m_score->nstaves();
            for (auto* system : selection.selectedSystems()) {
                for (staff_idx_t i = first; i < end; ++i) {
                    m_score->cmdSetHideStaffIfEmptyOverride(i, system, mode);
                }
            }
            break;
        }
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

bool validMeasureLength(int numerator, int denominator)
{
    return numerator >= 1 && numerator <= 10000 && denominator >= 1 && denominator <= 128
           && (denominator & (denominator - 1)) == 0;
}

std::optional<MeasureSettings> ScoreSession::measureSettings(std::optional<int> startTick) const
{
    if (!canChangeLayout() || (startTick && *startTick < 0)) {
        return std::nullopt;
    }
    const auto* measure = startTick ? m_score->tick2measure(Fraction::fromTicks(*startTick)) : selectedMeasure(m_score);
    if (!measure || (startTick && measure->tick().ticks() != *startTick)) {
        return std::nullopt;
    }
    MeasureSettings settings;
    settings.startTick = measure->tick().ticks();
    settings.number = measure->no() + 1;
    settings.stretch = measure->userStretch();
    settings.repeatCount = measure->repeatCount();
    settings.numbering = static_cast<MeasureNumber>(measure->measureNumberMode());
    settings.repeatEnd = measure->repeatEnd();
    settings.breakMultiRest = measure->breakMultiMeasureRest();
    settings.excludeFromNumbering = measure->irregular();
    settings.actualNumerator = measure->ticks().numerator();
    settings.actualDenominator = measure->ticks().denominator();
    settings.nominalNumerator = measure->timesig().numerator();
    settings.nominalDenominator = measure->timesig().denominator();
    settings.numberOffset = measure->noOffset();
    settings.hasPrevious = measure->prevMeasure();
    settings.hasNext = measure->nextMeasure();
    settings.staves.reserve(measure->mstaves().size());
    for (size_t index = 0; index < measure->mstaves().size(); ++index) {
        const auto* staff = measure->mstaves()[index];
        settings.staves.push_back({ staff->visible(), staff->stemless(), static_cast<SettingOverride>(measure->hideStaffIfEmpty(index)) });
    }
    return settings;
}

bool ScoreSession::applyMeasureSettings(const MeasureSettings& settings)
{
    const auto previous = measureSettings(settings.startTick);
    if (!previous || settings.staves.size() != previous->staves.size()
        || !std::isfinite(settings.stretch) || settings.stretch < 0. || settings.stretch > 20.
        || (previous->repeatEnd && settings.repeatCount != previous->repeatCount && (settings.repeatCount < 2 || settings.repeatCount > 99))
        || (settings.numberOffset != previous->numberOffset && (settings.numberOffset < -9999 || settings.numberOffset > 9999))
        || settings.numbering < MeasureNumber::Auto || settings.numbering > MeasureNumber::Hide) {
        return false;
    }
    auto* measure = m_score->tick2measure(Fraction::fromTicks(settings.startTick));
    const bool durationEdited = settings.actualNumerator != previous->actualNumerator || settings.actualDenominator != previous->actualDenominator;
    if (durationEdited && !validMeasureLength(settings.actualNumerator, settings.actualDenominator)) {
        return false;
    }
    const Fraction length(settings.actualNumerator, settings.actualDenominator);
    bool visibilityChanged = false;
    for (size_t i = 0; i < settings.staves.size(); ++i) {
        const auto& staff = settings.staves[i];
        if (staff.hideWhenEmpty < SettingOverride::Auto || staff.hideWhenEmpty > SettingOverride::Off) {
            return false;
        }
        visibilityChanged |= staff.visible != previous->staves[i].visible;
    }
    if (visibilityChanged && std::none_of(settings.staves.begin(), settings.staves.end(), [](const auto& staff) { return staff.visible; })) {
        return false;
    }
    const auto change = [&](Pid pid, const PropertyValue& value) {
        if (measure->getProperty(pid) != value) {
            measure->undoChangeProperty(pid, value);
        }
    };
    edit("Measure properties", [&] {
        for (size_t i = 0; i < settings.staves.size(); ++i) {
            const auto& staff = settings.staves[i];
            const auto& old = previous->staves[i];
            if (staff.visible != old.visible || staff.stemless != old.stemless) {
                m_score->undo(new ChangeMStaffProperties(measure, i, staff.visible, staff.stemless));
            }
            if (staff.hideWhenEmpty != old.hideWhenEmpty) {
                m_score->undo(new ChangeMStaffHideIfEmpty(measure, i, static_cast<AutoOnOff>(staff.hideWhenEmpty)));
            }
        }
        change(Pid::USER_STRETCH, settings.stretch);
        if (measure->repeatEnd()) {
            change(Pid::REPEAT_COUNT, settings.repeatCount);
        }
        change(Pid::MEASURE_NUMBER_MODE, static_cast<int>(settings.numbering));
        change(Pid::NO_OFFSET, settings.numberOffset);
        change(Pid::BREAK_MMR, settings.breakMultiRest);
        change(Pid::IRREGULAR, settings.excludeFromNumbering);
        if (durationEdited && length != measure->ticks()) {
            measure->adjustToLen(length);
            m_score->select(measure, SelectType::SINGLE);
        }
    });
    return true;
}

std::optional<MeasureSettings> ScoreSession::selectAdjacentMeasure(int startTick, int direction)
{
    if (!canChangeLayout() || m_score->selection().isLocked() || startTick < 0 || !direction) {
        return std::nullopt;
    }
    const auto* measure = m_score->tick2measure(Fraction::fromTicks(startTick));
    if (!measure || measure->tick().ticks() != startTick) {
        return std::nullopt;
    }
    auto* adjacent = direction < 0 ? measure->prevMeasure() : measure->nextMeasure();
    if (!adjacent) {
        return std::nullopt;
    }
    m_score->select(adjacent, SelectType::SINGLE);
    ++m_paintRevision;
    return measureSettings(adjacent->tick().ticks());
}

std::vector<String> tablatureFontNames(bool duration)
{
    return StaffType::tabFontNames(duration);
}

std::vector<std::pair<int, String>> ScoreSession::staffPresetOptions() const
{
    std::vector<std::pair<int, String>> options;
    const auto* staff = selectedStaff(m_score);
    if (staff && canChangeLayout()) {
        for (int index = 0; index < int(StaffTypes::STAFF_TYPES); ++index) {
            if (const auto* preset = compatibleStaffPreset(*staff, index)) {
                options.emplace_back(index, preset->name());
            }
        }
    }
    return options;
}

std::optional<int> ScoreSession::staffResetPreset() const
{
    const auto* staff = selectedStaff(m_score);
    if (!staff || !canChangeLayout()) {
        return std::nullopt;
    }
    const auto* type = staff->staffType(Fraction(0, 1));
    const auto* standard = StaffType::getDefaultPreset(type->group());
    std::optional<int> fallback;
    for (int index = 0; index < int(StaffTypes::STAFF_TYPES); ++index) {
        if (const auto* preset = compatibleStaffPreset(*staff, index)) {
            if (preset->xmlName() == type->xmlName()) {
                return index;
            }
            if (!fallback || preset == standard) {
                fallback = index;
            }
        }
    }
    return fallback;
}

std::optional<StaffSettings> ScoreSession::staffSettings(std::optional<int> presetId) const
{
    const auto* staff = selectedStaff(m_score);
    if (!staff || !canChangeLayout()) {
        return std::nullopt;
    }
    const auto* type = presetId ? compatibleStaffPreset(*staff, *presetId) : staff->staffType(Fraction(0, 1));
    if (!type) {
        return std::nullopt;
    }
    StaffSettings settings;
    settings.number = static_cast<int>(staff->idx()) + 1;
    settings.scale = type->userMag() * 100.;
    settings.extraDistance = staff->userDist().val();
    settings.small = type->isSmall();
    settings.invisible = type->invisible();
    settings.spanBarlines = staff->barLineSpan() != 0;
    settings.lines = type->lines();
    settings.lineDistance = type->lineDistance().val();
    settings.showClef = type->genClef();
    settings.showTime = type->genTimesig();
    settings.showKey = type->genKeysig();
    settings.showBarlines = type->showBarlines();
    settings.showLedgerLines = type->showLedgerLines();
    settings.stemless = type->stemless();
    settings.hideInitialBarline = staff->hideSystemBarLine();
    settings.cutaway = staff->cutaway();
    settings.reflectTransposition = staff->reflectTranspositionInLinkedTab();
    settings.mergeRests = static_cast<SettingOverride>(staff->mergeMatchingRests());
    if (type->group() == StaffGroup::STANDARD) {
        settings.noteHeadScheme = static_cast<int>(type->noteHeadScheme());
    }
    settings.barlineFrom = staff->barLineFrom();
    settings.barlineTo = staff->barLineTo();
    const auto* preset = type->xmlName().isEmpty() ? nullptr : StaffType::presetFromXmlName(type->xmlName());
    settings.typeName = type->name().isEmpty() && preset ? preset->name() : type->name();
    settings.lineColor = String::fromStdString(type->color().toString());
    if (type->isTabStaff()) {
        auto& tab = settings.tablature.emplace();
        tab.noteValues = type->genDurations() ? TabNoteValues::Symbols : type->stemless() ? TabNoteValues::None : TabNoteValues::Stems;
        tab.halfNoteStyle = static_cast<int>(type->minimStyle());
        tab.repeatSymbols = static_cast<int>(type->symRepeat());
        tab.useNumbers = type->useNumbers();
        tab.onLines = type->onLines();
        tab.linesThrough = type->linesThrough();
        tab.upsideDown = type->upsideDown();
        tab.showRests = type->showRests();
        tab.showFingerings = type->showTabFingering();
        tab.showTiedNotes = type->showBackTied();
        tab.stemsDown = type->stemsDown();
        tab.stemsThrough = type->stemThrough();
        tab.fretTextStyle = type->fretUseTextStyle();
        tab.fretPreset = type->fretPresetIdx();
        tab.fretFontSize = type->fretFontSize();
        tab.fretOffset = type->fretFontUserY();
        tab.durationFont = type->durationFontName();
        tab.durationFontSize = type->durationFontSize();
        tab.durationOffset = type->durationFontUserY();
    }
    return settings;
}

bool ScoreSession::applyStaffSettings(const StaffSettings& settings, std::optional<int> preset)
{
    auto* staff = selectedStaff(m_score);
    if (!staff || !canChangeLayout()) {
        return false;
    }
    const auto previous = staffSettings(preset);
    if (!previous) {
        return false;
    }
    const auto inRange = [](double current, double old, double min, double max) {
        return current == old || (std::isfinite(current) && current >= min && current <= max);
    };
    if (!inRange(settings.scale, previous->scale, 25., 250.) || !inRange(settings.extraDistance, previous->extraDistance, 0., 30.)
        || !inRange(settings.lines, previous->lines, 1, 12) || !inRange(settings.lineDistance, previous->lineDistance, .25, 4.)
        || !inRange(settings.barlineFrom, previous->barlineFrom, -32, 32) || !inRange(settings.barlineTo, previous->barlineTo, -32, 32)
        || settings.mergeRests < SettingOverride::Auto || settings.mergeRests > SettingOverride::Off
        || settings.typeName.size() > 160 || settings.noteHeadScheme.has_value() != previous->noteHeadScheme.has_value()
        || (settings.noteHeadScheme && (*settings.noteHeadScheme < int(NoteHeadScheme::HEAD_AUTO)
                                        || *settings.noteHeadScheme >= int(NoteHeadScheme::HEAD_SCHEMES)))
        || settings.tablature.has_value() != previous->tablature.has_value()) {
        return false;
    }
    const auto color = Color::fromString(settings.lineColor);
    if (!color.isValid()) {
        return false;
    }

    const auto* oldType = staff->staffType(Fraction(0, 1));
    StaffType type = preset ? *compatibleStaffPreset(*staff, *preset) : *oldType;
    if (settings.typeName != previous->typeName) {
        type.setName(settings.typeName);
    }
    type.setColor(color);
    type.setUserMag(settings.scale / 100.);
    type.setSmall(settings.small);
    type.setInvisible(settings.invisible);
    type.setLines(settings.lines);
    type.setLineDistance(Spatium(settings.lineDistance));
    type.setGenClef(settings.showClef);
    type.setGenTimesig(settings.showTime);
    type.setShowBarlines(settings.showBarlines);
    if (!type.isTabStaff()) {
        type.setGenKeysig(settings.showKey);
        type.setShowLedgerLines(settings.showLedgerLines);
        type.setStemless(settings.stemless);
        if (settings.noteHeadScheme) {
            type.setNoteHeadScheme(static_cast<NoteHeadScheme>(*settings.noteHeadScheme));
        }
    } else if (settings.tablature != previous->tablature) {
        const auto& tab = *settings.tablature;
        const auto& old = *previous->tablature;
        const auto fretFonts = tablatureFontNames(false);
        const auto durationFonts = tablatureFontNames(true);
        if (tab.noteValues < TabNoteValues::None || tab.noteValues > TabNoteValues::Stems
            || tab.halfNoteStyle < 0 || tab.halfNoteStyle > 2 || tab.repeatSymbols < 0 || tab.repeatSymbols > 3
            || (tab.fretPreset != old.fretPreset && tab.fretPreset >= fretFonts.size())
            || (tab.durationFont != old.durationFont && std::find(durationFonts.begin(), durationFonts.end(), tab.durationFont) == durationFonts.end())
            || !inRange(tab.fretFontSize, old.fretFontSize, 3., 48.) || !inRange(tab.fretOffset, old.fretOffset, -8., 8.)
            || !inRange(tab.durationFontSize, old.durationFontSize, 3., 48.) || !inRange(tab.durationOffset, old.durationOffset, -8., 8.)
            || ((tab.stemsThrough != old.stemsThrough || tab.halfNoteStyle != old.halfNoteStyle)
                && tab.stemsThrough && tab.halfNoteStyle == static_cast<int>(TablatureMinimStyle::SHORTER))) {
            return false;
        }
        type.setGenKeysig(false);
        if (tab.noteValues != old.noteValues) {
            type.setGenDurations(tab.noteValues == TabNoteValues::Symbols);
            type.setStemless(tab.noteValues != TabNoteValues::Stems);
        }
        type.setMinimStyle(static_cast<TablatureMinimStyle>(tab.halfNoteStyle));
        type.setSymbolRepeat(static_cast<TablatureSymbolRepeat>(tab.repeatSymbols));
        type.setLinesThrough(tab.linesThrough);
        type.setUpsideDown(tab.upsideDown);
        type.setShowRests(tab.showRests);
        type.setShowTabFingering(tab.showFingerings);
        type.setShowBackTied(tab.showTiedNotes);
        type.setStemsDown(tab.stemsDown);
        type.setStemsThrough(tab.stemsThrough);
        if (tab.durationFont != old.durationFont) {
            type.setDurationFontName(tab.durationFont);
        }
        if (tab.onLines != old.onLines) {
            type.setOnLines(tab.onLines);
        }
        if (tab.useNumbers != old.useNumbers) {
            type.setUseNumbers(tab.useNumbers);
        }
        if (tab.durationFont != old.durationFont || tab.durationFontSize != old.durationFontSize) {
            type.setDurationFontSize(tab.durationFontSize);
        }
        type.setDurationFontUserY(tab.durationOffset);
        if (tab.fretTextStyle != old.fretTextStyle) {
            type.setFretUseTextStyle(tab.fretTextStyle);
            if (tab.fretTextStyle) {
                type.setFretTextStyle(type.fretTextStyle());
            }
        }
        if (!tab.fretTextStyle) {
            if (tab.fretTextStyle != old.fretTextStyle || tab.fretPreset != old.fretPreset) {
                type.setFretPresetIdx(tab.fretPreset);
            }
            type.setFretFontSize(tab.fretFontSize);
            type.setFretFontUserY(tab.fretOffset);
        }
    }

    const auto change = [&](Pid pid, const PropertyValue& value) {
        if (staff->getProperty(pid) != value) {
            staff->undoChangeProperty(pid, value);
        }
    };
    edit("Staff properties", [&] {
        if (type != *oldType) {
            m_score->undo(new ChangeStaffType(staff, type));
        }
        change(Pid::STAFF_USERDIST, Spatium(settings.extraDistance));
        if (settings.spanBarlines != previous->spanBarlines) {
            change(Pid::STAFF_BARLINE_SPAN, int(settings.spanBarlines));
        }
        change(Pid::STAFF_BARLINE_SPAN_FROM, settings.barlineFrom);
        change(Pid::STAFF_BARLINE_SPAN_TO, settings.barlineTo);
        change(Pid::STAFF_HIDE_SYSTEM_BARLINE, settings.hideInitialBarline);
        change(Pid::STAFF_CUTAWAY, settings.cutaway);
        change(Pid::STAFF_MERGE_MATCHING_RESTS, static_cast<int>(settings.mergeRests));
        change(Pid::STAFF_REFLECT_TRANSPOSITION, settings.reflectTransposition);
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

bool ScoreSession::transposeScore(const TransposeSettings& options)
{
    if (!canChangeLayout() || !m_score->nstaves() || options.direction < 0 || options.direction > 2
        || options.fifths < -7 || options.fifths > 7 || options.interval < 0
        || static_cast<size_t>(options.interval) >= Interval::allIntervals.size()) {
        return false;
    }
    const auto direction = options.direction == 0 ? TransposeDirection::UP
                           : options.direction == 1 ? TransposeDirection::DOWN : TransposeDirection::CLOSEST;
    const bool selectAllTemporarily = options.wholeScore || !hasSelection();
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
