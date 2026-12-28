// SPDX-License-Identifier: GPL-3.0-only
#include "interface_preferences.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <utility>

#include <unistd.h>

namespace muse::android {
namespace {
bool russian = false;

constexpr std::pair<std::u16string_view, const char16_t*> russianMessages[] {
#include "interface_ru.inc"
};

// uiText uses binary search. An out-of-order addition can hide unrelated labels.
static_assert([] {
    for (size_t i = 1; i < std::size(russianMessages); ++i) {
        if (russianMessages[i - 1].first >= russianMessages[i].first) {
            return false;
        }
    }
    return true;
}(), "Keep Russian interface keys sorted and unique");

int setting(std::istream& input, int minimum, int maximum, int fallback)
{
    int value = fallback;
    return input >> value && value >= minimum && value <= maximum ? value : fallback;
}
}

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path)
{
    std::ifstream file(path);
    const int version = setting(file, 1, 8, 0);
    if (!version) {
        return {};
    }
    InterfacePreferences result;
    result.scale = setting(file, 0, maxInterfaceScale, defaultInterfaceScale);
    if ((result.scale && result.scale < minInterfaceScale) || result.scale % interfaceScaleStep != 0) {
        result.scale = defaultInterfaceScale;
    }
    result.windowGestures = setting(file, 0, 1, 1);
    if (version >= 2) {
        result.splashSeconds = setting(file, 0, maxSplashSeconds, defaultSplashSeconds);
    }
    if (version >= 3) {
        result.language = static_cast<InterfaceLanguage>(setting(file, 0, 2, 0));
        result.theme = static_cast<InterfaceTheme>(setting(file, 0, 2, 0));
        if (version < 5 && setting(file, 0, 1, 0)) {
            result.paper.rgb = warmPaper;
        }
        result.auditionNotes = setting(file, 0, 1, 1);
        result.followPlayback = setting(file, 0, 1, 1);
    }
    if (version >= 4) {
        result.startWithNewScore = setting(file, 0, 1, 0);
        result.accent = setting(file, 0, int(accentColors.size()) - 1, defaultAccent);
        result.defaultZoom = setting(file, 25, 400, 100);
        result.zoomPrecision = setting(file, 1, 20, 6);
        result.previewMs = setting(file, 50, 2000, 230);
        result.recoverySeconds = setting(file, 30, 1800, 30);
    }
    if (version >= 5) {
        result.invertScore = setting(file, 0, 1, 0);
        result.onlyInvertInDarkTheme = setting(file, 0, 1, 0);
        auto readFill = [&](CanvasFill& fill) {
            fill.rgb = setting(file, 0, 0xFFFFFF, fill.rgb);
            fill.wallpaper = setting(file, 0, int(wallpaperFiles.size()) - 1, fill.wallpaper);
            fill.useImage = setting(file, 0, 1, 0);
        };
        readFill(result.paper);
        for (auto& background : result.backgrounds) {
            readFill(background);
        }
    }
    if (version >= 6) {
        result.midiGrid = setting(file, 8, 64, 16);
        if (result.midiGrid & (result.midiGrid - 1)) {
            result.midiGrid = 16;
        }
        result.midiLyrics = setting(file, 0, 1, 1);
        result.askMidi = setting(file, 0, 1, 1);
        result.shortBraille = setting(file, 0, 1, 0);
        result.percussionPreview = setting(file, 0, 1, 1);
        result.showVideo = setting(file, 0, 1, 1);
        result.useBank = setting(file, 0, 1, 0);
        result.pauseUnplugged = setting(file, 0, 1, 1);
        result.midiPreview = setting(file, 0, 1, 1);
    }
    if (version >= 7) {
        auto readCustom = [&](CanvasFill& fill) {
            std::string name;
            if (file >> name && validWallpaperName(name)) fill.customWallpaper = std::move(name);
        };
        readCustom(result.paper);
        for (auto& background : result.backgrounds) readCustom(background);
    }
    if (version >= 8) {
        result.snapToGrid = setting(file, 0, 1, result.snapToGrid);
        result.horizontalGrid = setting(file, 1, 20, 2);
        result.verticalGrid = setting(file, 1, 20, 2);
    }
    return result;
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
        written = std::fprintf(file, "8 %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", preferences.scale, preferences.windowGestures,
                               preferences.splashSeconds, static_cast<int>(preferences.language), static_cast<int>(preferences.theme),
                               preferences.auditionNotes, preferences.followPlayback,
                               preferences.startWithNewScore, preferences.accent, preferences.defaultZoom,
                               preferences.zoomPrecision, preferences.previewMs, preferences.recoverySeconds,
                               preferences.invertScore, preferences.onlyInvertInDarkTheme) > 0;
        auto writeFill = [&](const CanvasFill& fill) {
            return std::fprintf(file, " %d %d %d", fill.rgb, fill.wallpaper, fill.useImage) > 0;
        };
        written = written && writeFill(preferences.paper);
        for (const auto& background : preferences.backgrounds) {
            written = written && writeFill(background);
        }
        written = written && std::fprintf(file, " %d %d %d %d %d %d %d %d %d", preferences.midiGrid, preferences.midiLyrics,
            preferences.askMidi, preferences.shortBraille, preferences.percussionPreview, preferences.showVideo,
            preferences.useBank, preferences.pauseUnplugged, preferences.midiPreview) > 0;
        auto writeCustom = [&](const CanvasFill& fill) {
            return std::fprintf(file, " %s", validWallpaperName(fill.customWallpaper) ? fill.customWallpaper.c_str() : "-") > 0;
        };
        written = written && writeCustom(preferences.paper);
        for (const auto& background : preferences.backgrounds) written = written && writeCustom(background);
        written = written && std::fprintf(file, " %d %d %d", preferences.snapToGrid, preferences.horizontalGrid, preferences.verticalGrid) > 0;
        written = written && std::fputc('\n', file) != EOF;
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

void setInterfaceLanguage(InterfaceLanguage language, bool systemRussian)
{
    russian = language == InterfaceLanguage::Russian || (language == InterfaceLanguage::System && systemRussian);
}

bool russianInterface()
{
    return russian;
}

String uiText(std::u16string_view text)
{
    if (russian) {
        const auto match = std::lower_bound(std::begin(russianMessages), std::end(russianMessages), text,
                                           [](const auto& entry, auto query) { return entry.first < query; });
        if (match != std::end(russianMessages) && match->first == text) {
            return String(match->second);
        }
    }
    return String(std::u16string(text).c_str());
}

String uiMessage(const String& source)
{
    if (!russian || source.empty()) {
        return source;
    }
    return uiText(source.toStdU16String());
}

draw::Color interfaceColor(const draw::Color& color, InterfaceTheme theme)
{
    using draw::Color;
    if (theme == InterfaceTheme::Light) {
        return color;
    }
    const double luminance = .2126 * color.red() + .7152 * color.green() + .0722 * color.blue();
    const int alpha = color.alpha();
    if (theme == InterfaceTheme::HighContrast) {
        if (luminance < 110.) {
            return Color(0, 0, 0, alpha);
        }
        if (luminance < 174.) {
            return Color(72, 79, 91, alpha);
        }
        return color.blue() - color.red() >= 30 ? Color(164, 211, 255, alpha) : Color(255, 255, 255, alpha);
    }
    if (luminance < 93.) {
        return Color(236, 239, 246, alpha);
    }
    if (luminance < 181.) {
        if (color.blue() - color.red() >= 40 && luminance < 145.) {
            return Color(136, 190, 255, alpha);
        }
        return Color(176, 185, 200, alpha);
    }
    if (color.blue() - color.red() >= 30) {
        return Color(49, 81, 114, alpha);
    }
    const int shade = static_cast<int>(std::clamp(253. - luminance, 22., 66.));
    return Color(shade, shade + 3, shade + 9, alpha);
}
}
