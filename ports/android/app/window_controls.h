// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <span>

#include "editor_controls.h"
#include "interface_preferences.h"

namespace muse::android {
int interfaceScaleAt(const RectF& track, double x);

bool isUpwardTabSwipe(const PointF& delta, double threshold = 43.);

enum class PreferencesTab { Appearance, Windows, Startup, Sounds, Editing, Services, Count };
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
