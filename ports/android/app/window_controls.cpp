// SPDX-License-Identifier: GPL-3.0-only
#include "window_controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include <unistd.h>

namespace muse::android {
namespace {
using namespace draw;

const Color ink("#111132");
const Color quiet("#536073");
const Color canvas("#F5F5F6");
const Color rule("#DDE1E8");
const Color blue("#365DB6");
constexpr BottomPanelHeights minimumHeights { 49., 62., 39. };

double bottomPanelBudget(double workHeight)
{
    return std::max(0., workHeight - std::min(92., workHeight * .31));
}

BottomPanelHeights visibleMinimums(double budget, const BottomPanelHeights& panels)
{
    BottomPanelHeights minimums {};
    double total = 0.;
    for (size_t index = 0; index < panels.size(); ++index) {
        if (panels[index] > 0.) {
            minimums[index] = minimumHeights[index];
            total += minimums[index];
        }
    }
    const double limit = budget * .85;
    if (total > limit) {
        for (double& minimum : minimums) {
            minimum *= limit / total;
        }
    }
    return minimums;
}

void rounded(Painter& painter, const RectF& rect, double radius, const Color& color)
{
    PainterPath path;
    path.addRoundedRect(rect, radius, radius);
    painter.fillPath(path, Brush(color));
}

void scrollIndicator(Painter& painter, const RectF& viewport, double contentHeight, double scroll)
{
    const double overflow = contentHeight - viewport.height();
    if (overflow <= 0.) {
        return;
    }
    const double height = std::min(viewport.height(), std::max(8., viewport.height() * viewport.height() / contentHeight));
    const double top = viewport.top() + scroll / overflow * (viewport.height() - height);
    painter.fillRect(RectF(viewport.right() - 2., top, 2., height), Color("#939DB0"));
}

RectF openSheet(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, double wantedWidth,
                double wantedHeight, double offset, const String& title, Action dismiss)
{
    const double width = std::min(screen.width() - 18., wantedWidth);
    const double height = std::min(screen.height() - 12., wantedHeight);
    const RectF panel(screen.center().x() - width / 2., screen.center().y() - height / 2. + offset, width, height);
    painter.fillRect(screen, Color(17, 17, 50, 96));
    buttons.clear();
    const RectF outside[] {
        screen.adjusted(0., 0., 0., panel.top() - screen.bottom()),
        screen.adjusted(0., panel.bottom() - screen.top(), 0., 0.),
        screen.adjusted(0., panel.top() - screen.top(), panel.left() - screen.right(), panel.bottom() - screen.bottom()),
        screen.adjusted(panel.right() - screen.left(), panel.top() - screen.top(), 0., panel.bottom() - screen.bottom()),
    };
    for (const auto& area : outside) {
        if (const RectF visible = area.intersected(screen); visible.isValid()) {
            buttons.push_back({ visible, dismiss });
        }
    }
    buttons.push_back({ panel, Action::BlockInput });
    rounded(painter, panel.adjusted(-1., 0., 2., 4.), 9., Color(20, 30, 60, 44));
    rounded(painter, panel, 8., canvas);
    label(painter, RectF(panel.left() + 15., panel.top() + 13., width - 30., 29.), title, 18, ink);
    painter.fillRect(RectF(panel.left(), panel.top() + 44., width, 1.), rule);
    return panel;
}
}

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path)
{
    std::ifstream file(path);
    int version = 0, scale = 0, gestures = 0;
    if (file >> version >> scale >> gestures && version == 1 && scale >= minInterfaceScale && scale <= maxInterfaceScale
        && scale % interfaceScaleStep == 0 && (gestures == 0 || gestures == 1)) {
        return { scale, gestures == 1 };
    }
    return {};
}

bool saveInterfacePreferences(const std::filesystem::path& path, InterfacePreferences preferences)
{
    std::string temporary = path.string() + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) {
        return false;
    }
    FILE* file = fdopen(fd, "w");
    bool written = false;
    if (file) {
        written = std::fprintf(file, "1 %d %d\n", preferences.scale, preferences.windowGestures) > 0;
        written = std::fclose(file) == 0 && written;
    } else {
        close(fd);
    }
    const bool saved = written && std::rename(temporary.c_str(), path.c_str()) == 0;
    if (!saved) {
        unlink(temporary.c_str());
    }
    return saved;
}

int interfaceScaleAt(const RectF& track, double x)
{
    if (!track.isValid()) {
        return defaultInterfaceScale;
    }
    const double position = std::clamp((x - track.left()) / track.width(), 0., 1.);
    const int steps = (maxInterfaceScale - minInterfaceScale) / interfaceScaleStep;
    return minInterfaceScale + static_cast<int>(std::lround(position * steps)) * interfaceScaleStep;
}

bool isWindowSwipe(const PointF& delta, SwipeDirection direction, double threshold)
{
    const double travel = direction == SwipeDirection::Down ? delta.y() : -delta.y();
    return travel >= threshold && travel > std::abs(delta.x()) * 1.25;
}

RectF drawPanelCloseGrip(Painter& painter, const RectF& panel, double displacement)
{
    const double height = std::min(panel.height(), panelGripHeight);
    const double width = std::min(panel.width() * .55, 76.);
    const RectF hit(panel.center().x() - width / 2., panel.top(), width, height);
    const double travel = std::min(displacement * .14, 4.);
    const double pillWidth = std::min(34., width);
    rounded(painter, RectF(hit.center().x() - pillWidth / 2., hit.center().y() - 2. + travel, pillWidth, 4.),
            2., displacement > 0. ? blue : Color("#858EA3"));
    return hit;
}

RectF drawPanelResizeGrip(Painter& painter, const RectF& panel, PanelResize edge)
{
    const Color grip("#758196");
    if (edge == PanelResize::Corner) {
        const RectF hit(panel.right() - 19., panel.bottom() - 19., 19., 19.);
        painter.save();
        painter.setPen(Pen(grip, 1.5));
        for (const double length : { 10., 5. }) {
            painter.drawLine(PointF(panel.right() - length - 3., panel.bottom() - 3.),
                             PointF(panel.right() - 3., panel.bottom() - length - 3.));
        }
        painter.restore();
        return hit;
    }
    if (edge == PanelResize::Left || edge == PanelResize::Right) {
        const double x = edge == PanelResize::Left ? panel.left() : panel.right();
        const double y = panel.center().y();
        rounded(painter, RectF(x - 1.5, y - 15., 3., 30.), 1.5, grip);
        return RectF(x - 8., y - 25., 16., 50.);
    }
    const double x = panel.right() - 40.;
    const double y = panel.top() + panelGripHeight / 2.;
    for (const double offset : { -2.5, 2.5 }) {
        rounded(painter, RectF(x - 13., y + offset - 1., 26., 2.), 1., grip);
    }
    return RectF(x - 28., y - panelGripHeight / 2., 56., panelGripHeight);
}

BottomPanelHeights fitBottomPanels(double workHeight, BottomPanelHeights wanted)
{
    const double budget = bottomPanelBudget(workHeight);
    const auto minimums = visibleMinimums(budget, wanted);
    double minimumTotal = 0., extra = 0.;
    for (size_t index = 0; index < wanted.size(); ++index) {
        wanted[index] = std::max(wanted[index], minimums[index]);
        minimumTotal += minimums[index];
        extra += wanted[index] - minimums[index];
    }
    const double remaining = std::max(0., budget - minimumTotal);
    if (extra > remaining) {
        for (size_t index = 0; index < wanted.size(); ++index) {
            wanted[index] = minimums[index] + (wanted[index] - minimums[index]) * remaining / extra;
        }
    }
    return wanted;
}

BottomPanelHeights resizeBottomPanel(double workHeight, BottomPanelHeights current, BottomPanel panel, double height)
{
    const double budget = bottomPanelBudget(workHeight);
    const auto minimums = visibleMinimums(budget, current);
    double siblingMinimum = 0., siblingExtra = 0.;
    for (size_t index = 0; index < current.size(); ++index) {
        if (index != panel) {
            siblingMinimum += minimums[index];
            siblingExtra += std::max(0., current[index] - minimums[index]);
        }
    }
    current[panel] = std::clamp(height, minimums[panel], std::max(minimums[panel], budget - siblingMinimum));
    const double remaining = std::max(0., budget - current[panel] - siblingMinimum);
    if (siblingExtra > remaining) {
        for (size_t index = 0; index < current.size(); ++index) {
            if (index != panel) {
                current[index] = minimums[index] + (current[index] - minimums[index]) * remaining / siblingExtra;
            }
        }
    }
    return current;
}

RectF drawSheetHandle(Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel, Action close)
{
    const RectF hit(panel.center().x() - 37., panel.top(), 74., 29.);
    rounded(painter, RectF(hit.center().x() - 18., panel.top() + 6., 36., 4.), 2., Color("#858EA3"));
    buttons.push_back({ hit, close });
    return hit;
}

SheetControls drawPreferences(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                              PreferencesTab tab, InterfacePreferences preferences, double offset)
{
    const RectF panel = openSheet(painter, buttons, screen, 548., 228., offset, u"Preferences", Action::PreferencesDone);
    const double menuWidth = std::clamp(panel.width() * .30, 133., 154.);
    const double mainTop = panel.top() + 45., footerTop = panel.bottom() - 43.;
    painter.fillRect(RectF(panel.left() + 1., mainTop, menuWidth, footerTop - mainTop), Color("#E9EDF3"));
    painter.fillRect(RectF(panel.left() + menuWidth, mainTop, 1., footerTop - mainTop), rule);
    const RectF menu(panel.left() + 8., mainTop + 9., menuWidth - 16., 32.);
    textButton(painter, buttons, menu, u"Appearance", Action::PreferencesPage, static_cast<int>(PreferencesTab::Appearance),
               tab == PreferencesTab::Appearance, true, true);
    textButton(painter, buttons, menu.translated(0., 37.), u"Windows & tabs", Action::PreferencesPage, static_cast<int>(PreferencesTab::Windows),
               tab == PreferencesTab::Windows, true, true);

    SheetControls controls;
    const double left = panel.left() + menuWidth + 15., right = panel.right() - 16.;
    const double content = right - left;
    const bool compact = footerTop - mainTop < 106.;
    if (tab == PreferencesTab::Appearance) {
        label(painter, RectF(left, mainTop + 9., content - 45., 28.), u"Interface scale", 15, ink);
        label(painter, RectF(right - 49., mainTop + 9., 49., 28.), String::number(preferences.scale) + u"%", 15, blue,
              AlignVCenter | AlignRight);
        controls.slider = RectF(left + 7., mainTop + (compact ? 33. : 43.), content - 14., 35.);
        const double fraction = static_cast<double>(preferences.scale - minInterfaceScale) / (maxInterfaceScale - minInterfaceScale);
        const double x = controls.slider.left() + controls.slider.width() * fraction;
        const RectF track(controls.slider.left(), controls.slider.center().y() - 2., controls.slider.width(), 4.);
        rounded(painter, track, 2., Color("#C8D0E0"));
        if (x > track.left()) {
            rounded(painter, RectF(track.left(), track.top(), x - track.left(), 4.), 2., blue);
        }
        rounded(painter, RectF(x - 8., track.center().y() - 8., 16., 16.), 8., blue);
        if (footerTop - mainTop >= 87.) {
            const double ends = controls.slider.bottom();
            label(painter, RectF(left, ends, 42., 19.), String::number(minInterfaceScale) + u"%", 11, quiet);
            label(painter, RectF(right - 43., ends, 43., 19.), String::number(maxInterfaceScale) + u"%", 11, quiet,
                  AlignVCenter | AlignRight);
        }
        if (footerTop - mainTop > 117.) {
            label(painter, RectF(left, mainTop + 102., content, 19.), u"Score zoom has its own control.", 12, quiet);
        }
    } else {
        textButton(painter, buttons, RectF(left, mainTop + 9., content, 32.),
                   preferences.windowGestures ? u"Swipe to close  ·  On" : u"Swipe to close  ·  Off",
                   Action::ToggleWindowGestures, 0, preferences.windowGestures, true, true);
        const double helpY = mainTop + (compact ? 40. : 46.);
        label(painter, RectF(left, helpY, content, 21.), u"Pull a window down by its handle.", 12, quiet);
        label(painter, RectF(left, helpY + 21., content, 21.), u"Swipe a score or part tab up to close it.", 12, quiet);
        if (footerTop - mainTop > 117.) {
            label(painter, RectF(left, mainTop + 94., content, 22.), u"Find closed part tabs in Windows & Tabs.", 12, quiet);
        }
    }
    painter.fillRect(RectF(panel.left(), footerTop, panel.width(), 1.), rule);
    const double y = footerTop + 6.;
    textButton(painter, buttons, RectF(panel.left() + 8., y, 84., 31.), u"Reset", Action::PreferencesReset);
    textButton(painter, buttons, RectF(panel.right() - 158., y, 72., 31.), u"Cancel", Action::PreferencesCancel);
    textButton(painter, buttons, RectF(panel.right() - 79., y, 69., 31.), u"Done", Action::PreferencesDone, 0, true);
    if (preferences.windowGestures) {
        controls.handle = drawSheetHandle(painter, buttons, panel, Action::PreferencesDone);
    }
    return controls;
}

SheetControls drawWindowOverview(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, double offset, bool windowGestures, const SizeF& size)
{
    const RectF panel = openSheet(painter, buttons, screen, size.width(), size.height(), offset, u"Windows & Tabs", Action::WindowOverviewClose);
    const double split = panel.left() + panel.width() * .56;
    const double footerTop = panel.bottom() - 43.;
    const double left = panel.left() + 12.;
    const double tabsWidth = split - left - 9.;
    const double panelLeft = split + 11.;
    const double panelWidth = panel.right() - panelLeft - 10.;
    const double bodyTop = panel.top() + 48.;
    painter.fillRect(RectF(split, panel.top() + 45., 1., footerTop - panel.top() - 45.), rule);
    label(painter, RectF(left, bodyTop, tabsWidth, 24.), u"Score & parts", 13, quiet);
    label(painter, RectF(panelLeft, bodyTop, panelWidth, 24.), u"Panels", 13, quiet);

    const double y = bodyTop + 25.;
    textButton(painter, buttons, RectF(left, y, tabsWidth, 32.), title.empty() ? String(u"Full score") : title,
               Action::WindowPartOpen, -1, false, true, true);
    SheetControls controls;
    controls.bounds = panel;
    const double scrollTop = y + 37.;
    const double scrollBottom = footerTop - 6.;
    controls.scrollArea = RectF(left, scrollTop, tabsWidth, std::max(0., scrollBottom - scrollTop));
    constexpr double rowHeight = 32.;
    scroll = std::clamp(scroll, 0., std::max(0., parts.size() * rowHeight - controls.scrollArea.height()));
    if (controls.scrollArea.isValid()) {
        painter.save();
        painter.setClipRect(controls.scrollArea);
        const auto first = static_cast<size_t>(scroll / rowHeight);
        for (size_t index = first; index < parts.size(); ++index) {
            const double rowTop = scrollTop + index * rowHeight - scroll;
            if (rowTop >= scrollBottom) {
                break;
            }
            const auto& part = parts[index];
            const RectF row(left, rowTop, tabsWidth, rowHeight - 2.);
            textButton(painter, buttons, row.adjusted(0., 0., -64., 0.), part.name, Action::WindowPartOpen,
                       static_cast<int>(index), part.active, true, true, controls.scrollArea);
            textButton(painter, buttons, RectF(row.right() - 62., row.top(), 62., row.height()), part.open ? u"Close" : u"Open",
                       part.open ? Action::PartTabClose : Action::WindowPartOpen, static_cast<int>(index),
                       false, true, false, controls.scrollArea);
        }
        scrollIndicator(painter, controls.scrollArea, parts.size() * rowHeight, scroll);
        painter.restore();
    }
    controls.panelScrollArea = RectF(panelLeft, y, panelWidth, std::max(0., scrollBottom - y));
    constexpr double panelRowHeight = 29.;
    if (controls.panelScrollArea.isValid()) {
        const RectF& viewport = controls.panelScrollArea;
        const double contentHeight = panels.size() * panelRowHeight;
        panelScroll = std::clamp(panelScroll, 0., std::max(0., contentHeight - viewport.height()));
        painter.save();
        painter.setClipRect(viewport);
        for (size_t index = static_cast<size_t>(panelScroll / panelRowHeight); index < panels.size(); ++index) {
            const double top = y + index * panelRowHeight - panelScroll;
            if (top >= viewport.bottom()) {
                break;
            }
            const auto& entry = panels[index];
            const RectF row(panelLeft, top, panelWidth, panelRowHeight);
            textButton(painter, buttons, row, entry.title, entry.toggle, 0, entry.visible, true, true, viewport);
            if (entry.visible) {
                const PointF center(row.right() - 13., row.center().y());
                PainterPath tick;
                tick.moveTo(center.x() - 4., center.y());
                tick.lineTo(center.x() - 1., center.y() + 3.);
                tick.lineTo(center.x() + 4., center.y() - 3.);
                painter.strokePath(tick, Pen(blue, 1.5));
            }
        }
        scrollIndicator(painter, viewport, contentHeight, panelScroll);
        painter.restore();
    }
    painter.fillRect(RectF(panel.left(), footerTop, panel.width(), 1.), rule);
    textButton(painter, buttons, RectF(panel.left() + 11., footerTop + 6., 114., 31.), u"Close score…", Action::WindowScoreClose);
    textButton(painter, buttons, RectF(panel.right() - 90., footerTop + 6., 68., 31.), u"Done", Action::WindowOverviewClose, 0, true);
    if (windowGestures) {
        controls.handle = drawSheetHandle(painter, buttons, panel, Action::WindowOverviewClose);
    }
    return controls;
}
}
