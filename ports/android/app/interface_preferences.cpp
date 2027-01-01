// SPDX-License-Identifier: GPL-3.0-only
#include "interface_preferences.h"
#include "interface_localization.h"
#include "language_pack.h"
#include "global/types/translatablestring.h"
#include "global/translation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#ifdef MUSE_I18N_TRACE
#include <cstdlib>
#include <set>
#include <tuple>
#endif
#include <fstream>
#include <utility>

#include <unistd.h>

namespace muse::android {
namespace {
InterfaceLanguage activeLanguage = InterfaceLanguage::English;
std::optional<localization::LanguagePack> activePack;

// Diagnostic builds only. Never log arbitrary source strings, user-entered
// text, score contents or filenames; use stable catalog IDs and deduplicate.
#ifdef MUSE_I18N_TRACE
void traceLookup(const char* group, localization::MessageId id, std::u16string_view value,
                 std::u16string_view source)
{
    if (!std::getenv("MUSE_I18N_TRACE")) return;
    const auto code = localization::locales[size_t(activeLanguage)].code;
    const char* outcome = activeLanguage == InterfaceLanguage::English ? "source_language"
        : !id ? "unregistered" : value.empty() ? "missing_value"
        : value == source ? "same_as_source" : "translated";
    static std::set<std::tuple<std::string_view, std::string_view, localization::MessageId, std::string_view>> seen;
    if (seen.emplace(code, group, id, outcome).second)
        std::fprintf(stderr, "I18N_LOOKUP\t%.*s\t%s\t%016llx\t%s\n",
            int(code.size()), code.data(), group, static_cast<unsigned long long>(id), outcome);
}
#endif

std::u16string_view localized(std::u16string_view source, TranslationDomain domain)
{
    const auto& locale = localization::locales[size_t(activeLanguage)];
    const auto id = localization::sourceId(source, domain);
    const auto group = domain == TranslationDomain::Interface ? 0 : 1;
    const auto value = activePack ? activePack->value(group, id)
        : localization::lookupId(group == 0 ? locale.interface : locale.instruments, id);
#ifdef MUSE_I18N_TRACE
    traceLookup(group == 0 ? "interface" : "instrument", id, value, source);
#endif
    return value.empty() ? source : value;
}

std::u16string_view localizedOriginalValue(std::u16string_view resource, std::u16string_view context,
                                           std::u16string_view source, std::u16string_view comment, int n = -1)
{
    const auto& locale = localization::locales[size_t(activeLanguage)];
    const auto id = localization::originalId(resource, context, source, comment);
    std::u16string_view value;
    if (n < 0) {
        value = activePack ? activePack->value(2, id) : localization::lookupId(locale.upstream, id);
    } else if (activePack) {
        const auto forms = activePack->pluralForms(id);
        const int form = localization::pluralIndex(locale.code, n, forms.size());
        if (form >= 0 && size_t(form) < forms.size()) value = forms[form];
    } else {
        value = localization::lookupPluralValue(locale, id, n);
    }
#ifdef MUSE_I18N_TRACE
    const auto order = localization::packOrders[n < 0 ? 2 : 3];
    traceLookup(n < 0 ? "original" : "plural",
        std::binary_search(order.begin(), order.end(), id) ? id : 0, value, source);
#endif
    return value;
}

std::u16string_view localizedOriginal(std::u16string_view resource, std::u16string_view context,
                                      std::u16string_view source, std::u16string_view comment)
{
    const auto value = localizedOriginalValue(resource, context, source, comment);
    return value.empty() ? source : value;
}

int setting(std::istream& input, int minimum, int maximum, int fallback)
{
    int value = fallback;
    return input >> value && value >= minimum && value <= maximum ? value : fallback;
}
}

InterfacePreferences loadInterfacePreferences(const std::filesystem::path& path)
{
    std::ifstream file(path);
    const int version = setting(file, 1, 14, 0);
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
        result.language = static_cast<InterfaceLanguage>(setting(file, 0, interfaceLanguageCount - 1, 0));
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
    if (version >= 9) result.disableAnimations = setting(file, 0, 1, 0);
    if (version >= 10) result.outlineWindowDrag = setting(file, 0, 1, 0);
    if (version >= 11) result.compactToolbars = setting(file, 0, 1, 1);
    if (version >= 12) result.effectMode = setting(file, 0, 2, 0);
    if (version >= 13) result.roundScorePages = setting(file, 0, 1, 1);
    if (version >= 14) result.cutoutMode = setting(file, 0, 2, result.cutoutMode);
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
        written = std::fprintf(file, "14 %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", preferences.scale, preferences.windowGestures,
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
        written = written && std::fprintf(file, " %d %d %d %d", preferences.disableAnimations, preferences.outlineWindowDrag, preferences.compactToolbars,preferences.effectMode) > 0;
        written = written && std::fprintf(file, " %d %d", preferences.roundScorePages, preferences.cutoutMode) > 0;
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

std::u16string_view interfaceLanguageName(InterfaceLanguage language)
{
    const int index = static_cast<int>(language);
    return localization::locales[index >= 0 && index < interfaceLanguageCount ? index : 1].name;
}

bool setInterfaceLanguage(InterfaceLanguage language, std::string_view systemLocale, const LanguageAssetReader& reader, bool forceReload)
{
    const auto selected = localization::resolve(language, systemLocale);
    // A successfully downloaded newer package must replace the active old
    // dictionary even when the selected locale did not change.
    if (selected == activeLanguage && !forceReload) return true;
    if (selected == InterfaceLanguage::English) {
        activePack.reset();
    } else {
        if (!reader) return false;
        const auto code = localization::locales[size_t(selected)].code;
        const auto bytes = reader("localization/" + std::string(code) + ".mlp");
        auto pack = localization::LanguagePack::decode({ bytes.constData(), bytes.size() }, code);
        if (!pack) return false;
        activePack = std::move(pack);
    }
    activeLanguage = selected;
    return true;
}

std::string_view activeInterfaceLanguageCode()
{
    return localization::locales[size_t(activeLanguage)].code;
}

String uiText(std::u16string_view text)
{
    return String(std::u16string(localized(text, TranslationDomain::Interface)).c_str());
}

String interfaceLanguageDisplayName(InterfaceLanguage language)
{
    const auto name = interfaceLanguageName(language);
    return language == InterfaceLanguage::System ? uiText(name) : String(std::u16string(name).c_str());
}

String uiMessage(const String& source)
{
    return source.empty() ? source : uiText(source.toStdU16String());
}

String uiInstrument(const String& name)
{
    const auto key = name.toStdU16String();
    return String(std::u16string(localized(key, TranslationDomain::Instrument)).c_str());
}

String uiOriginal(std::u16string_view resource, std::u16string_view context,
                  std::u16string_view source, std::u16string_view comment)
{
    return String(std::u16string(localizedOriginal(resource, context, source, comment)).c_str());
}

String uiOriginal(const muse::TranslatableString& source)
{
#ifdef NO_QT_SUPPORT
    struct Scope {
        NativeTranslationProvider previous;
        Scope() : previous(exchangeNativeTranslationProvider(
            +[](const char* context, const char* key, const char* comment, int n) -> String {
                auto text = String::fromUtf8(key).toStdU16String();
                auto ctx = String::fromUtf8(context ? context : "").toStdU16String();
                auto disambiguation = String::fromUtf8(comment ? comment : "").toStdU16String();
                const bool instrumentResource = ctx.starts_with(u"engraving/instruments") || ctx == u"engraving/scoreorder"
                                                || ctx == u"project/template" || ctx == u"project/templatecategory";
                const auto resource = instrumentResource ? u"instruments" : u"musescore";
                const auto original = localizedOriginalValue(resource, ctx, text, disambiguation, n);
                // A present original translation may deliberately equal the English
                // source (e.g. a pitch or proper name). Never overwrite it.
                auto result = original.empty() ? uiText(text) : String(std::u16string(original).c_str());
                // Substitute the number after selecting the original TS form.
                if (n >= 0) result = String(localization::substituteNumerus(result.toStdU16String(), n).c_str());
                return result;
            })) {}
        ~Scope() { exchangeNativeTranslationProvider(previous); }
    } scope;
#endif
    return source.translated(); // applies original TranslatableString arguments
}

String uiInstrument(const String& name, const std::string& instrumentId, std::u16string_view role)
{
    const auto source = name.toStdU16String();
    const auto comment = (String::fromStdString(instrumentId) + u" " + String(std::u16string(role).c_str())).toStdU16String();
    const auto original = localizedOriginalValue(u"instruments", u"engraving/instruments", source, comment);
    return !original.empty() ? String(std::u16string(original).c_str()) : uiInstrument(name);
}

draw::Color interfaceColor(const draw::Color& color, InterfaceTheme theme, int accent)
{
    return resolveUiColor(color,theme,accent);
}
}
