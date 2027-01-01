// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <span>

#include "editor_controls.h"
#include "editor_shortcuts.h"
#include "interface_preferences.h"

namespace muse::android {
int interfaceScaleAt(const RectF& track, double x);

bool isUpwardTabSwipe(const PointF& delta, double threshold = 43.);

enum class PreferencesTab { General, Appearance, Canvas, Save, NoteInput, Score, Audio, Midi, Percussion, Import, Folders, Braille, Video, Shortcuts, Advanced, Count };

struct PreferencesView {
    PreferencesTab tab = PreferencesTab::General;
    RectF sidebar;
    RectF body;
    double sidebarScroll = 0.;
    double scroll = 0.;
    double maxScroll = 0.;
    bool revealTab = true;
    bool revealInterfaceScale = false;
    int languageCursor = -1;
    RectF languageMenu;
    double languageScroll = 0.;
    bool revealLanguage = true;
    int colorEditor = -1;
    int imageEditor = -1;
    std::array<const draw::Pixmap*, wallpaperFiles.size()> previews {};
    std::array<RectF, 3> colorTracks {};
    int channelDrag = -1;
    EditorShortcuts shortcuts = defaultEditorShortcuts;
    std::optional<size_t> capture;
    std::optional<size_t> shortcutSelected;
    bool shortcutAppend=false;
    String shortcutQuery;
    bool shortcutError = false;
    bool saveError = false;
    bool languageError = false;
};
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

void drawInterfaceScaleControl(draw::Painter& painter,const RectF& track,const InterfacePreferences& preferences,bool isolated=false);
RectF drawPreferences(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                              const RectF& panel, PreferencesView& view, const InterfacePreferences& preferences, bool allSoundsInstalled);
WindowOverviewControls drawWindowOverview(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                                 const String& title, std::span<const WindowPart> parts, std::span<const WindowPanel> panels,
                                 double& scroll, double& panelScroll, const RectF& panel);
}
