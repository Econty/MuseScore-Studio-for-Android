// SPDX-License-Identifier: GPL-3.0-only
#include "window_controls.h"
#include "window_theme.h"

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

const auto& ink = windowTheme::title;
const Color quiet("#536073");
const auto& rule = windowTheme::stroke;
const auto& blue = windowTheme::link;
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

void openDialog(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const RectF& panel, const String& title, Action dismiss)
{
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
    windowTheme::frame(painter, panel);
    label(painter, RectF(panel.left() + 15., panel.top() + 1., panel.width() - 30., 31.), title, 18, ink);
    painter.fillRect(RectF(panel.left() + 1., panel.top() + 31., panel.width() - 2., 1.), rule);
}
}

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path)
{
    std::ifstream file(path);
    int version = 0, scale = 0, gestures = 0;
    int splash = defaultSplashSeconds;
    if (file >> version >> scale >> gestures && (version == 1 || version == 2) && scale >= minInterfaceScale && scale <= maxInterfaceScale
        && scale % interfaceScaleStep == 0 && (gestures == 0 || gestures == 1)) {
        int savedSplash = 0;
        if (version == 2 && file >> savedSplash && savedSplash >= 0 && savedSplash <= maxSplashSeconds) {
            splash = savedSplash;
        }
        return { scale, gestures == 1, splash };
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
        written = std::fprintf(file, "2 %d %d %d\n", preferences.scale, preferences.windowGestures, preferences.splashSeconds) > 0;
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

bool isUpwardTabSwipe(const PointF& delta, double threshold)
{
    const double travel = -delta.y();
    return travel >= threshold && travel > std::abs(delta.x()) * 1.25;
}

RectF drawPreferences(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                              const RectF& panel, PreferencesTab tab, InterfacePreferences preferences, bool allSoundsInstalled)
{
    openDialog(painter, buttons, screen, panel, u"Preferences", Action::PreferencesDone);
    const double menuWidth = std::clamp(panel.width() * .30, 133., 154.);
    const double mainTop = panel.top() + 45., footerTop = panel.bottom() - 43.;
    painter.fillRect(RectF(panel.left() + 1., mainTop, menuWidth, footerTop - mainTop), Color("#E9EDF3"));
    painter.fillRect(RectF(panel.left() + menuWidth, mainTop, 1., footerTop - mainTop), rule);
    constexpr const char16_t* tabs[] { u"Appearance", u"Windows & tabs", u"Startup", u"Sounds" };
    const double rowHeight = std::clamp((footerTop - mainTop - 14.) / std::size(tabs), 16., 32.);
    static_assert(std::size(tabs) == static_cast<size_t>(PreferencesTab::Count));
    for (size_t i = 0; i < std::size(tabs); ++i) {
        const RectF menu(panel.left() + 8., mainTop + 6. + i * (rowHeight + 2.), menuWidth - 16., rowHeight);
        textButton(painter, buttons, menu, tabs[i], Action::PreferencesPage, static_cast<int>(i), tab == static_cast<PreferencesTab>(i), true, true);
    }

    RectF slider;
    const double left = panel.left() + menuWidth + 15., right = panel.right() - 16.;
    const double content = right - left;
    const bool compact = footerTop - mainTop < 106.;
    if (tab == PreferencesTab::Appearance) {
        label(painter, RectF(left, mainTop + 9., content - 45., 28.), u"Interface scale", 15, ink);
        label(painter, RectF(right - 49., mainTop + 9., 49., 28.), String::number(preferences.scale) + u"%", 15, blue,
              AlignVCenter | AlignRight);
        slider = RectF(left + 7., mainTop + (compact ? 33. : 43.), content - 14., 35.);
        const double fraction = static_cast<double>(preferences.scale - minInterfaceScale) / (maxInterfaceScale - minInterfaceScale);
        const double x = slider.left() + slider.width() * fraction;
        const RectF track(slider.left(), slider.center().y() - 2., slider.width(), 4.);
        rounded(painter, track, 2., Color("#C8D0E0"));
        if (x > track.left()) {
            rounded(painter, RectF(track.left(), track.top(), x - track.left(), 4.), 2., blue);
        }
        rounded(painter, RectF(x - 8., track.center().y() - 8., 16., 16.), 8., blue);
        if (footerTop - mainTop >= 87.) {
            const double ends = slider.bottom();
            label(painter, RectF(left, ends, 42., 19.), String::number(minInterfaceScale) + u"%", 11, quiet);
            label(painter, RectF(right - 43., ends, 43., 19.), String::number(maxInterfaceScale) + u"%", 11, quiet,
                  AlignVCenter | AlignRight);
        }
        if (footerTop - mainTop > 117.) {
            label(painter, RectF(left, mainTop + 102., content, 19.), u"Score zoom has its own control.", 12, quiet);
        }
    } else if (tab == PreferencesTab::Startup) {
        label(painter, RectF(left, mainTop + 3., content, 24.), u"Splash screen", 15, ink);
        const double top = mainTop + 32.;
        const double step = std::min(38., content * .23);
        const String duration = preferences.splashSeconds == 0 ? String(u"Off") : String::number(preferences.splashSeconds) + u" s";
        textButton(painter, buttons, RectF(left, top, step, 29.), u"−", Action::SplashDuration, -1, false, preferences.splashSeconds > 0);
        label(painter, RectF(left + step, top, content - 2. * step, 29.), duration, 16, blue, AlignCenter);
        textButton(painter, buttons, RectF(right - step, top, step, 29.), u"+", Action::SplashDuration, 1, false,
                   preferences.splashSeconds < maxSplashSeconds);
        if (preferences.splashSeconds > 0) {
            textButton(painter, buttons, RectF(left, top + 32., content, 26.), u"Turn off", Action::SplashDuration, 0);
        }
    } else if (tab == PreferencesTab::Sounds) {
        textButton(painter, buttons, RectF(left, mainTop + 8., content, 30.),
                   allSoundsInstalled ? u"All sounds installed" : u"Download all sounds", Action::SoundLibraryAll, 0, false, !allSoundsInstalled);
        textButton(painter, buttons, RectF(left, mainTop + 43., content, 30.), u"Choose instruments…", Action::SoundLibrary);
    } else {
        textButton(painter, buttons, RectF(left, mainTop + 9., content, 32.),
                   preferences.windowGestures ? u"Swipe tabs to close  ·  On" : u"Swipe tabs to close  ·  Off",
                   Action::ToggleWindowGestures, 0, preferences.windowGestures, true, true);
        const double helpY = mainTop + (compact ? 43. : 49.);
        label(painter, RectF(left, helpY, content, 20.), u"Double-tap title to close", 12, quiet);
        label(painter, RectF(left, helpY + 20., content, 20.), u"Pinch or drag an edge", 12, quiet);
        if (footerTop - mainTop > 117. && content >= 185.) {
            label(painter, RectF(left, mainTop + 93., content, 22.), u"Drag title to an edge or corner to dock", 12, quiet);
        }
    }
    painter.fillRect(RectF(panel.left(), footerTop, panel.width(), 1.), rule);
    const double y = footerTop + 6.;
    textButton(painter, buttons, RectF(panel.left() + 8., y, 84., 31.), u"Reset", Action::PreferencesReset);
    textButton(painter, buttons, RectF(panel.right() - 158., y, 72., 31.), u"Cancel", Action::PreferencesCancel);
    textButton(painter, buttons, RectF(panel.right() - 79., y, 69., 31.), u"Done", Action::PreferencesDone, 0, true);
    return slider;
}

WindowOverviewControls drawWindowOverview(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, const RectF& panel)
{
    openDialog(painter, buttons, screen, panel, u"Windows & Tabs", Action::WindowOverviewClose);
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
    WindowOverviewControls controls;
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
            textButton(painter, buttons, row, entry.title, entry.toggle, entry.argument, entry.visible, true, true, viewport);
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
    return controls;
}
}
