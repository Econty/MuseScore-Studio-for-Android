// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <functional>
#include <filesystem>
#include <string_view>
#include <string>

#include "interface_language.h"
#include "global/types/string.h"
#include "draw/types/color.h"

namespace muse { class TranslatableString; }

namespace muse::android {
inline constexpr int defaultInterfaceScale = 90;
inline constexpr int minInterfaceScale = 20;
inline constexpr int maxInterfaceScale = 120;
inline constexpr int interfaceScaleStep = 5;
inline constexpr int defaultSplashSeconds = 5;
inline constexpr int maxSplashSeconds = 15;

// Zero is a persisted 1:1 pixel mode, independent of Android density.
inline constexpr double interfaceDensity(double density, int percent)
{
    return percent == 0 ? 1. : density * percent / 100.;
}

enum class InterfaceTheme { Light, Dark, HighContrast };

inline constexpr std::array accentColors {
    "#F28585", "#F0AE75", "#E1CC86", "#81C6C2", "#70AFEA", "#A29EEF", "#DC9EC6"
};
inline constexpr int defaultAccent = 4;

// Preferences/AppearancePreferencesPage.qml and NotationConfiguration defaults.
inline constexpr int defaultPaper = 0xF9F9F9;
inline constexpr int warmPaper = 0xFFF4DB;
inline constexpr std::array wallpaperFiles {
    "paper1.png", "paper2.png", "paper3.png", "paper4.png", "paper5.png", "paper6.png", "paper7.png", "background1.png"
};

// Only internally generated filenames are accepted; never persist external paths or URIs.
inline bool validWallpaperName(std::string_view name)
{
    if (name.size() != 16 || !name.starts_with("wallpaper-")) return false;
    for (char c : name.substr(10)) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    return true;
}

struct CanvasFill {
    int rgb;
    int wallpaper = 0;
    bool useImage = false;
    std::string customWallpaper {};

    draw::Color color() const { return draw::Color(rgb >> 16, (rgb >> 8) & 255, rgb & 255); }
    bool operator==(const CanvasFill&) const = default;
};

struct InterfacePreferences {
    int scale = defaultInterfaceScale;
    bool windowGestures = true;
    bool disableAnimations = false;
    bool outlineWindowDrag = false;
    bool compactToolbars = true;
    int cutoutMode = 0; // Adaptive (default), decorative margins, classic OS-safe edges
    bool roundScorePages = true; // On-screen paper only; export remains rectangular.
    int effectMode = 0; // Novice, Amateur, Professional
    int splashSeconds = defaultSplashSeconds;
    InterfaceLanguage language = InterfaceLanguage::System;
    InterfaceTheme theme = InterfaceTheme::Light;
    bool invertScore = false;
    bool onlyInvertInDarkTheme = false;
    CanvasFill paper { defaultPaper };
    std::array<CanvasFill, 3> backgrounds {{ { 0xBCC1CC, 7 }, { 0x27272B, 7 }, { 0x000000, 7 } }};

    bool shouldInvertScore() const
    {
        return invertScore && (!onlyInvertInDarkTheme || theme == InterfaceTheme::Dark);
    }
    CanvasFill& fill(bool background) { return background ? backgrounds[size_t(theme)] : paper; }
    const CanvasFill& fill(bool background) const { return background ? backgrounds[size_t(theme)] : paper; }

    bool auditionNotes = true;
    bool followPlayback = true;
    bool startWithNewScore = false;
    int accent = defaultAccent;
    int defaultZoom = 100;
    int zoomPrecision = 6;
    int previewMs = 230;
    int recoverySeconds = 30;
    int midiGrid = 16;
    bool midiLyrics = true;
    bool askMidi = true;
    bool shortBraille = false;
    bool percussionPreview = true;
    bool showVideo = true;
    bool useBank = false;
    bool pauseUnplugged = true;
    bool midiPreview = true;
    bool snapToGrid = true;
    int horizontalGrid = 2;
    int verticalGrid = 2;

    bool operator==(const InterfacePreferences&) const = default;
};

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path);
bool saveInterfacePreferences(const std::filesystem::path& path, InterfacePreferences preferences);

using LanguageAssetReader = std::function<ByteArray(const std::string&)>;
bool setInterfaceLanguage(InterfaceLanguage language, std::string_view systemLocale,
                          const LanguageAssetReader& reader = {});
std::string_view activeInterfaceLanguageCode();
String uiInstrument(const String& name);
String uiInstrument(const String& name, const std::string& instrumentId, std::u16string_view role = u"trackName");
String uiOriginal(const muse::TranslatableString& source);
String uiOriginal(std::u16string_view resource, std::u16string_view context,
                  std::u16string_view source, std::u16string_view comment = {});
double localizedWidth(std::u16string_view key, int fontSize);
String uiText(std::u16string_view text);
// Language names are autonyms, except the localized system-default option.
String interfaceLanguageDisplayName(InterfaceLanguage language);
String uiMessage(const String& source);
inline const draw::Color interfaceLearningViewport("#DDE2E8");
draw::Color interfaceColor(const draw::Color& color, InterfaceTheme theme);
}
