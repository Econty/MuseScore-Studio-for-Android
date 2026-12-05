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

struct InterfacePreferences {
    int scale = defaultInterfaceScale;
    bool windowGestures = true;

    bool operator==(const InterfacePreferences&) const = default;
};

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path);
bool saveInterfacePreferences(const std::filesystem::path& path, InterfacePreferences preferences);
int interfaceScaleAt(const RectF& track, double x);

enum class SwipeDirection { Up, Down };
bool isWindowSwipe(const PointF& delta, SwipeDirection direction, double threshold = 43.);

RectF drawResizeCorner(draw::Painter& painter, const RectF& panel, bool dotted = false);

enum class PreferencesTab { Appearance, Windows };
struct SheetControls {
    RectF bounds;
    RectF handle;
    RectF slider;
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

RectF drawSheetHandle(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel, Action close);
SheetControls drawPreferences(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                              PreferencesTab tab, InterfacePreferences preferences, double offset);
SheetControls drawWindowOverview(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, double offset, bool windowGestures,
                                 const SizeF& size = SizeF(590., 274.));
}
