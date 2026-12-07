// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <span>

#include "editor_controls.h"

namespace muse::android {
inline constexpr int defaultInterfaceScale = 90;
inline constexpr int minInterfaceScale = 80;
inline constexpr int maxInterfaceScale = 120;
inline constexpr int interfaceScaleStep = 5;
inline constexpr int defaultSplashSeconds = 5;
inline constexpr int maxSplashSeconds = 15;

struct InterfacePreferences {
    int scale = defaultInterfaceScale;
    bool windowGestures = true;
    int splashSeconds = defaultSplashSeconds;

    bool operator==(const InterfacePreferences&) const = default;
};

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path);
bool saveInterfacePreferences(const std::filesystem::path& path, InterfacePreferences preferences);
int interfaceScaleAt(const RectF& track, double x);

bool isUpwardTabSwipe(const PointF& delta, double threshold = 43.);

enum class PreferencesTab { Appearance, Windows, Startup, Sounds, Count };
struct WindowOverviewControls {
    RectF scrollArea;
    RectF panelScrollArea;
};

struct WindowPart {
    String name;
    bool open;
    bool active;
};

struct WindowPanel {
    const char16_t* title;
    Action toggle;
    bool visible;
    int argument = 0;
};

RectF drawPreferences(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                              const RectF& panel, PreferencesTab tab, InterfacePreferences preferences, bool allSoundsInstalled = false);
WindowOverviewControls drawWindowOverview(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, const RectF& panel);
}
