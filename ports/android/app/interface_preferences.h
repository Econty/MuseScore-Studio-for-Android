// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <filesystem>
#include <string_view>

#include "global/types/string.h"
#include "draw/types/color.h"

namespace muse::android {
inline constexpr int defaultInterfaceScale = 90;
inline constexpr int minInterfaceScale = 80;
inline constexpr int maxInterfaceScale = 120;
inline constexpr int interfaceScaleStep = 5;
inline constexpr int defaultSplashSeconds = 5;
inline constexpr int maxSplashSeconds = 15;

enum class InterfaceLanguage { System, English, Russian };
enum class InterfaceTheme { Light, Dark, HighContrast };

inline constexpr std::array accentColors {
    "#F28585", "#F0AE75", "#E1CC86", "#81C6C2", "#70AFEA", "#A29EEF", "#DC9EC6"
};
inline constexpr int defaultAccent = 4;

struct InterfacePreferences {
    int scale = defaultInterfaceScale;
    bool windowGestures = true;
    int splashSeconds = defaultSplashSeconds;
    InterfaceLanguage language = InterfaceLanguage::System;
    InterfaceTheme theme = InterfaceTheme::Light;
    bool warmPaper = false;
    bool auditionNotes = true;
    bool followPlayback = true;
    bool startWithNewScore = false;
    int accent = defaultAccent;
    int defaultZoom = 100;
    int zoomPrecision = 6;
    int previewMs = 230;
    int recoverySeconds = 30;

    bool operator==(const InterfacePreferences&) const = default;
};

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path);
bool saveInterfacePreferences(const std::filesystem::path& path, InterfacePreferences preferences);

void setInterfaceLanguage(InterfaceLanguage language, bool systemRussian);
bool russianInterface();
String uiText(std::u16string_view text);
String uiMessage(const String& source);
draw::Color interfaceColor(const draw::Color& color, InterfaceTheme theme);
}
