// SPDX-License-Identifier: GPL-3.0-only
#include <tuple>
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <future>
#include "global/serialization/zipwriter.h"
#include "soundfont_synth.h"
#include "midi_import.h"
#include <fstream>
#include <iterator>
#include <numeric>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <EGL/egl.h>
#include <android/asset_manager.h>
#include <android/api-level.h>
#include <android/configuration.h>
#include <android/choreographer.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <fcntl.h>

#include "android_documents.h"
#include "mixer_panel.h"
#include "mixer_cascade_geometry.h"
#ifdef MUSE_VST3_HOST
#include "vst3_host.h"
#endif
#include "mixer_reset_gesture.h"
#include "engraving/infrastructure/mscreader.h"
#include "global/io/buffer.h"
#include "global/serialization/xmlstreamreader.h"
#include "android_font_fallback.h"
#include "braille_music.h"
#include "multiline_text.h"
#include "draw/painter.h"
#include "draw/types/pixmap.h"
#include "draw/types/fontstypes.h"
#include <set>
#include "engraving/dom/drumset.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/score.h"
#include "engraving/dom/mscore.h"

#include "editor_controls.h"
#include "effect_knob_controls.h"
#include "reset_arrow.h"
#include "desktop_header_layout.h"
#include "workspace_dock_cue.h"
#include "compact_toolbar_layout.h"
#include "horizontal_overflow_painter.h"
#include "score_controls_layout.h"
#include "history_step_style.h"
#include "editor_text_entry.h"
#include "ime_viewport.h"
#include "cutout_layout.h"
#include "splash_cutout_layout.h"
#if defined(MUSE_LINUX_UI) && defined(MUSE_PACKAGE_FIXTURE_TEST)
#include "cutout_fixture_shapes.h"
#endif
#include "system_bars_viewport.h"
#include "ui_cutout_controls.h"
#include "editor_navigation.h"
#include "timeline_pane.h"
#include "editor_menus.h"
#include "editor_shortcuts.h"
#include "export_page_range.h"
#include "export_dialog_geometry.h"
#include "layout_dialog.h"
#include "inspector_panel.h"
#include "midi_input.h"
#include "catalog_picker.h"

#include "gles_image_provider.h"
#include "gles_painter.h"
#include "home_screen.h"
#include "kinetic_scroll.h"
#include "list_scrollbar.h"
#include "openal_playback.h"
#include "page_export.h"
#include "score_session.h"
#include "native_extensions.h"
#include "score_palettes.h"
#include "palette_drag.h"
#include "palette_drag_preview.h"
#include "reader_page_layout.h"
#include "playback_follow_geometry.h"
#include "splash_renderer.h"
#include "splash_audio.h"
#include "score_touch_drag.h"
#include "score_page_cache.h"
#include "sound_download.h"
#include "package_batch_progress.h"
#include "interface_localization.h"
#include "package_sort.h"
#include "audio_export.h"
#include "video_export.h"
#include "dialog_window.h"
#include "window_controls.h"
#include "scale_preview_fade.h"
#include "panel_deck.h"
#include "window_theme.h"
#include "form_controls.h"

#ifdef MUSE_LINUX_UI
#include "linux_ui/platform.h"
#endif

namespace muse::android {
namespace {
using namespace draw;
using namespace mu::engraving;
using Icon = ui::IconCode::Code;
constexpr auto logTag = "MuseScoreAndroid";
constexpr auto portVersion = ANDROID_PORT_VERSION;
constexpr auto releasePage = "https://github.com/Econty/MuseScore-Studio-for-Android/releases";

constexpr std::array repeatFieldTitles {
    u"Repeat display text", u"Marker label", u"Jump to label", u"Play until label", u"Continue at label", u"Ending numbers (1,2…)"
};

struct MidiRemoteCommand {
    const char16_t* title;
    Action action;
    int argument = 0;
};

constexpr auto midiRemoteCommands = std::to_array<MidiRemoteCommand>({
    { u"Play / Pause", Action::Play }, { u"Stop", Action::PlaybackStop }, { u"Advance real-time input", Action::RealtimeAdvance },
    { u"Start note input", Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME) },
    { u"Undo", Action::Undo }, { u"Redo", Action::Redo }, { u"Delete selection", Action::Delete },
    { u"Whole note", Action::Pad, int(Pad::NOTE1) }, { u"Half note", Action::Pad, int(Pad::NOTE2) },
    { u"Quarter note", Action::Pad, int(Pad::NOTE4) }, { u"Eighth note", Action::Pad, int(Pad::NOTE8) },
    { u"Sixteenth note", Action::Pad, int(Pad::NOTE16) }, { u"Dot", Action::Pad, int(Pad::DOT) }, { u"Rest", Action::Pad, int(Pad::REST) },
    { u"Toggle tie", Action::Tie }, { u"Play from selection", Action::PlayFromSelection },
});

constexpr std::array<const char16_t*, panelIndex(Panel::Count)> panelTitles {
    u"Palettes", u"Instruments", u"Navigator", u"Properties", u"Layout", u"Selection Filter", u"History",
    u"Mixer", u"Timeline", u"Piano Keyboard", u"Drumset Tools", u"Percussion", u"Playback Controls", u"Note Input Toolbar", u"Extensions Toolbar", u"Score Controls Toolbar",
};

double windowClock()
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}


ByteArray readAsset(AAssetManager* manager, const std::string& path)
{
    const std::unique_ptr<AAsset, decltype(&AAsset_close)> asset(AAssetManager_open(manager, path.c_str(), AASSET_MODE_BUFFER), AAsset_close);
    if (!asset) {
        return {};
    }
    const void* bytes = AAsset_getBuffer(asset.get());
    return bytes ? ByteArray(static_cast<const uint8_t*>(bytes), static_cast<size_t>(AAsset_getLength64(asset.get()))) : ByteArray();
}

char32_t unicodeKey(ANativeActivity* activity, AInputEvent* event)
{
#ifdef MUSE_LINUX_UI
    (void)activity;
    return linux_ui::unicodeKey(event);
#else
    auto* env = activity->env;
    const JniFrame frame(env);
    const auto mapClass = frame.ready() ? env->FindClass("android/view/KeyCharacterMap") : nullptr;
    if (!mapClass) {
        return 0;
    }
    const auto load = env->GetStaticMethodID(mapClass, "load", "(I)Landroid/view/KeyCharacterMap;");
    const auto get = env->GetMethodID(mapClass, "get", "(II)I");
    const auto map = load && get ? env->CallStaticObjectMethod(mapClass, load, AInputEvent_getDeviceId(event)) : nullptr;
    if (!map || env->ExceptionCheck()) {
        return 0;
    }
    const auto value = env->CallIntMethod(map, get, AKeyEvent_getKeyCode(event), AKeyEvent_getMetaState(event));
    return env->ExceptionCheck() || value < 0 ? 0 : static_cast<char32_t>(value);
#endif
}

bool openWebPage(ANativeActivity* activity, const char* address)
{
#ifdef MUSE_LINUX_UI
    (void)activity;
    return SDL_OpenURL(address) == 0;
#else
    auto* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready()) {
        return false;
    }
    const auto uriClass = env->FindClass("android/net/Uri");
    if (!uriClass || env->ExceptionCheck()) {
        return false;
    }
    const auto parse = env->GetStaticMethodID(uriClass, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    const auto url = env->NewStringUTF(address);
    if (!parse || !url || env->ExceptionCheck()) {
        return false;
    }
    const auto uri = env->CallStaticObjectMethod(uriClass, parse, url);
    if (!uri || env->ExceptionCheck()) {
        return false;
    }
    const auto intentClass = env->FindClass("android/content/Intent");
    const auto constructor = intentClass ? env->GetMethodID(intentClass, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V") : nullptr;
    const auto view = constructor ? env->NewStringUTF("android.intent.action.VIEW") : nullptr;
    const auto intent = view ? env->NewObject(intentClass, constructor, view, uri) : nullptr;
    if (!intent || env->ExceptionCheck()) {
        return false;
    }
    const auto activityClass = env->GetObjectClass(activity->clazz);
    const auto start = activityClass ? env->GetMethodID(activityClass, "startActivity", "(Landroid/content/Intent;)V") : nullptr;
    if (!start || env->ExceptionCheck()) {
        return false;
    }
    env->CallVoidMethod(activity->clazz, start, intent);
    return !env->ExceptionCheck();
#endif
}

jobject contentResolver(ANativeActivity* activity)
{
    return muse::android::contentResolver(activity->env, activity->clazz);
}

jobject downloadsCollection(JNIEnv* env)
{
    const auto provider = env->FindClass("android/provider/MediaStore$Downloads");
    const auto uri = provider ? env->GetStaticMethodID(provider, "getContentUri", "(Ljava/lang/String;)Landroid/net/Uri;") : nullptr;
    const auto volume = uri ? env->NewStringUTF("external_primary") : nullptr;
    return volume ? env->CallStaticObjectMethod(provider, uri, volume) : nullptr;
}

ByteArray readScoreUri(JNIEnv* env, jobject resolver, jobject uri, std::string& origin, size_t limit = maxRecentScoreSize, std::string* source = nullptr)
{
    if (!resolver || !uri || env->ExceptionCheck()) {
        return {};
    }
    const int fd = openDocumentFd(env, resolver, uri, "r");
    if (fd < 0) {
        return {};
    }

    const auto uriText = env->GetMethodID(env->GetObjectClass(uri), "toString", "()Ljava/lang/String;");
    if (const auto value = static_cast<jstring>(env->CallObjectMethod(uri, uriText))) {
        if (const char* text = env->GetStringUTFChars(value, nullptr)) {
            origin = RecentScores::importedId(text);
            if (source) { *source = text; }
            env->ReleaseStringUTFChars(value, text);
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    ByteArray result;
    std::array<uint8_t, 32768> chunk;
    for (;;) {
        const ssize_t count = read(fd, chunk.data(), chunk.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            if (count < 0) {
                result.clear();
            }
            break;
        }
        if (result.size() + static_cast<size_t>(count) > limit) {
            result.clear();
            break;
        }
        result.push_back(chunk.data(), static_cast<size_t>(count));
    }
    close(fd);
    return result;
}

// NativeActivity hands us the launch intent on the Android UI thread.
ByteArray readLaunchScore(ANativeActivity* activity, bool& hasUri, std::string& origin, std::string& source)
{
#ifdef MUSE_LINUX_UI
    (void)activity;
    const auto& path = linux_ui::launchScore();
    hasUri = !path.empty();
    if (!hasUri) {
        return {};
    }
    source = path;
    origin = RecentScores::importedId(path);
    return linux_ui::readFile(path, maxRecentScoreSize);
#else
    JNIEnv* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready()) {
        return {};
    }
    const jclass activityClass = env->GetObjectClass(activity->clazz);
    const jmethodID launchUri = env->GetMethodID(activityClass, "launchScoreUri", "()Landroid/net/Uri;");
    const jobject uri = launchUri ? env->CallObjectMethod(activity->clazz, launchUri) : nullptr;
    hasUri = uri != nullptr;
    if (!hasUri || env->ExceptionCheck()) {
        return {};
    }
    return readScoreUri(env, contentResolver(activity), uri, origin, maxRecentScoreSize, &source);
#endif
}

struct DownloadedScore {
    int64_t id;
    String title;
};

std::vector<DownloadedScore> downloadedScores(ANativeActivity* activity)
{
    auto* env = activity->env;
    const JniFrame frame(env);
    const auto resolver = frame.ready() ? contentResolver(activity) : nullptr;
    if (!resolver || env->ExceptionCheck()) {
        return {};
    }
    const auto collection = downloadsCollection(env);
    if (!collection || env->ExceptionCheck()) {
        return {};
    }
    const auto resolverClass = env->GetObjectClass(resolver);
    const auto query = env->GetMethodID(resolverClass, "query",
                                      "(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;)Landroid/database/Cursor;");
    const auto strings = env->FindClass("java/lang/String");
    if (!query || !strings || env->ExceptionCheck()) {
        return {};
    }
    const auto projection = env->NewObjectArray(2, strings, nullptr);
    if (!projection || env->ExceptionCheck()) {
        return {};
    }
    env->SetObjectArrayElement(projection, 0, env->NewStringUTF("_id"));
    env->SetObjectArrayElement(projection, 1, env->NewStringUTF("_display_name"));
    const auto where = env->NewStringUTF("relative_path = 'Download/MuseScore/' AND is_pending = 0");
    const auto order = env->NewStringUTF("date_modified DESC, _id DESC");
    if (!where || !order || env->ExceptionCheck()) {
        return {};
    }
    const auto cursor = env->CallObjectMethod(resolver, query, collection, projection, where, nullptr, order);
    if (!cursor || env->ExceptionCheck()) {
        return {};
    }
    const auto cursorClass = env->GetObjectClass(cursor);
    const auto next = env->GetMethodID(cursorClass, "moveToNext", "()Z");
    const auto getId = env->GetMethodID(cursorClass, "getLong", "(I)J");
    const auto getName = env->GetMethodID(cursorClass, "getString", "(I)Ljava/lang/String;");
    const auto closeCursor = env->GetMethodID(cursorClass, "close", "()V");
    std::vector<DownloadedScore> scores;
    if (next && getId && getName && !env->ExceptionCheck()) {
        while (scores.size() < 512 && env->CallBooleanMethod(cursor, next) && !env->ExceptionCheck()) {
            const auto id = env->CallLongMethod(cursor, getId, 0);
            if (env->ExceptionCheck()) {
                break;
            }
            const auto name = static_cast<jstring>(env->CallObjectMethod(cursor, getName, 1));
            if (env->ExceptionCheck()) {
                break;
            }
            if (name) {
                const auto length = env->GetStringLength(name);
                const jchar* chars = env->GetStringChars(name, nullptr);
                if (chars) {
                    const std::u16string decoded(chars, chars + length);
                    env->ReleaseStringChars(name, chars);
                    const String title(decoded.c_str());
                    if (title.endsWith(u".mscz", CaseInsensitive) || title.endsWith(u".mscx", CaseInsensitive)
                        || title.endsWith(u".mxl", CaseInsensitive) || title.endsWith(u".musicxml", CaseInsensitive)
                        || title.endsWith(u".mei", CaseInsensitive) || title.endsWith(u".mid", CaseInsensitive)
                        || title.endsWith(u".midi", CaseInsensitive) || title.endsWith(u".kar", CaseInsensitive)
                        || title.endsWith(u".gtp", CaseInsensitive) || title.endsWith(u".gp3", CaseInsensitive)
                        || title.endsWith(u".gp4", CaseInsensitive) || title.endsWith(u".gp5", CaseInsensitive)
                        || title.endsWith(u".gpx", CaseInsensitive) || title.endsWith(u".gp", CaseInsensitive)
                        || title.endsWith(u".ptb", CaseInsensitive) || title.endsWith(u".tef", CaseInsensitive)) {
                        scores.push_back({ static_cast<int64_t>(id), title });
                    }
                }
                env->DeleteLocalRef(name);
                if (env->ExceptionCheck()) {
                    break;
                }
            }
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    if (closeCursor) {
        env->CallVoidMethod(cursor, closeCursor);
    }
    return scores;
}

ByteArray readDownloadedScore(ANativeActivity* activity, int64_t id, std::string& origin, std::string& source)
{
    auto* env = activity->env;
    const JniFrame frame(env);
    const auto resolver = frame.ready() ? contentResolver(activity) : nullptr;
    if (!resolver || env->ExceptionCheck()) {
        return {};
    }
    const auto collection = downloadsCollection(env);
    if (!collection || env->ExceptionCheck()) {
        return {};
    }
    const auto uris = env->FindClass("android/content/ContentUris");
    const auto append = uris ? env->GetStaticMethodID(uris, "withAppendedId", "(Landroid/net/Uri;J)Landroid/net/Uri;") : nullptr;
    const auto uri = append ? env->CallStaticObjectMethod(uris, append, collection, static_cast<jlong>(id)) : nullptr;
    return readScoreUri(env, resolver, uri, origin, maxRecentScoreSize, &source);
}

class Surface
{
public:
    ~Surface() { close(); }

    bool open(ANativeWindow* window)
    {
        close();
#ifdef MUSE_LINUX_UI
        m_window = window->window;
        m_context = SDL_GL_CreateContext(m_window);
        return m_context && makeCurrent();
#else
        m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (m_display == EGL_NO_DISPLAY || !eglInitialize(m_display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_ES_API)) {
            close();
            return false;
        }

        EGLConfig config = nullptr;
        EGLint count = 0;
        for (EGLint samples : { 4, 2, 0 }) {
            const EGLint attributes[] = {
                EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_STENCIL_SIZE, 8,
                EGL_SAMPLE_BUFFERS, samples ? 1 : 0, EGL_SAMPLES, samples, EGL_NONE
            };
            if (eglChooseConfig(m_display, attributes, &config, 1, &count) && count) {
                break;
            }
        }
        if (!count) {
            close();
            return false;
        }
        EGLint visual = 0;
        eglGetConfigAttrib(m_display, config, EGL_NATIVE_VISUAL_ID, &visual);
        ANativeWindow_setBuffersGeometry(window, 0, 0, visual);
        const EGLint contextAttributes[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        m_context = eglCreateContext(m_display, config, EGL_NO_CONTEXT, contextAttributes);
        m_surface = eglCreateWindowSurface(m_display, config, window, nullptr);
        if (m_context == EGL_NO_CONTEXT || m_surface == EGL_NO_SURFACE || !makeCurrent()) {
            close();
            return false;
        }
        return true;
#endif
    }

    bool makeCurrent() const
    {
#ifdef MUSE_LINUX_UI
        return m_context && SDL_GL_MakeCurrent(m_window, m_context) == 0;
#else
        return m_context != EGL_NO_CONTEXT && m_surface != EGL_NO_SURFACE
               && eglMakeCurrent(m_display, m_surface, m_surface, m_context);
#endif
    }

    Size size() const
    {
        EGLint width = 0, height = 0;
#ifdef MUSE_LINUX_UI
        if (m_window) {
            SDL_GL_GetDrawableSize(m_window, &width, &height);
        }
#else
        if (m_surface != EGL_NO_SURFACE) {
            eglQuerySurface(m_display, m_surface, EGL_WIDTH, &width);
            eglQuerySurface(m_display, m_surface, EGL_HEIGHT, &height);
        }
#endif
        return Size(width, height);
    }

    bool swap() const
    {
#ifdef MUSE_LINUX_UI
        SDL_GL_SwapWindow(m_window);
        return true;
#else
        return eglSwapBuffers(m_display, m_surface);
#endif
    }

    void close()
    {
#ifdef MUSE_LINUX_UI
        if (m_context) {
            SDL_GL_DeleteContext(m_context);
            m_context = nullptr;
        }
        m_window = nullptr;
#else
        if (m_display == EGL_NO_DISPLAY) {
            return;
        }
        if (eglGetCurrentContext() == m_context && m_context != EGL_NO_CONTEXT) {
            eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        }
        if (m_surface != EGL_NO_SURFACE) {
            eglDestroySurface(m_display, m_surface);
            m_surface = EGL_NO_SURFACE;
        }
        if (m_context != EGL_NO_CONTEXT) {
            eglDestroyContext(m_display, m_context);
            m_context = EGL_NO_CONTEXT;
        }
        eglTerminate(m_display);
        m_display = EGL_NO_DISPLAY;
#endif
    }

private:
#ifdef MUSE_LINUX_UI
    SDL_Window* m_window = nullptr;
    SDL_GLContext m_context = nullptr;
#else
    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLContext m_context = EGL_NO_CONTEXT;
    EGLSurface m_surface = EGL_NO_SURFACE;
#endif
};

class ScoreActivity
{
public:
    explicit ScoreActivity(ANativeActivity* activity)
        : m_activity(activity),
        m_soundCache(std::filesystem::path(activity->internalDataPath) / "sounds" / soundPackRelease),
        m_audio(m_soundCache),
        m_audition(m_soundCache),
        m_recovery((std::filesystem::path(activity->internalDataPath) / "recovery").c_str(), RecentScores::Storage::Library),
        m_backups((std::filesystem::path(activity->internalDataPath) / "backups").c_str(), RecentScores::Storage::Backups),
        m_recentScores(activity->internalDataPath),
        m_scoreLibrary(activity->internalDataPath, RecentScores::Storage::Library),
        m_workspaces(std::filesystem::path(activity->internalDataPath) / "workspaces.cfg"),
        m_interfacePreferencesPath(std::filesystem::path(activity->internalDataPath) / "interface.cfg"),
        m_shortcutPath(std::filesystem::path(activity->internalDataPath) / "editor-shortcuts.cfg"),
        m_midiRemotePath(std::filesystem::path(activity->internalDataPath) / "midi-remote.cfg"),
        m_colorNotesDisabledPath(std::filesystem::path(activity->internalDataPath) / "color-notes.disabled"),
        m_extensions(std::filesystem::path(activity->internalDataPath) / "extensions.cfg")
    {
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        if(std::getenv("MUSE_LINUX_UI_VERIFY_PACKAGES"))m_uiTestStarted=windowClock();
#endif
        const std::unique_ptr<AConfiguration, decltype(&AConfiguration_delete)> config(AConfiguration_new(), AConfiguration_delete);
        AConfiguration_fromAssetManager(config.get(), activity->assetManager);
        m_systemDensity = std::clamp(AConfiguration_getDensity(config.get()) / 160., 1., 4.);
        m_preferences = loadInterfacePreferences(m_interfacePreferencesPath);
        refreshSystemMotionPreference();
        applySnapPreferences();
        pruneCustomWallpapers(false);
        m_zoom = m_preferences.defaultZoom / 100.;
#ifdef MUSE_LINUX_UI
        if (!std::filesystem::exists(m_interfacePreferencesPath)) {
            m_preferences.scale = 100;
        }
#endif
        char language[2] {};
        AConfiguration_getLanguage(config.get(), language);
        m_systemLanguage.assign(language, sizeof(language));
        char country[2] {};
        AConfiguration_getCountry(config.get(), country);
        if (country[0] && country[1]) {
            m_systemLanguage += '_';
            m_systemLanguage.append(country, sizeof(country));
        }
        // Preserve the saved choice on upgrade. If a previously built-in or
        // downloaded language is missing, start safely in English and offer
        // its normal downloadable package without starting network activity.
        if (!applyLanguage(m_preferences.language)) {
            m_notice = u"Language pack unavailable";
        }
        const auto desiredLanguage = localization::resolve(m_preferences.language, m_systemLanguage);
        const PackageId desiredId{PackageKind::Language, size_t(desiredLanguage)};
        if (std::filesystem::exists(m_interfacePreferencesPath)
            && desiredLanguage != InterfaceLanguage::English && packageSpec(desiredId)
            && activeInterfaceLanguageCode() != localization::locales[size_t(desiredLanguage)].code) {
            openPackageLibrary(PackageKind::Language);
            m_packageSelection = { desiredId };
            m_packageActivate = desiredLanguage;
            m_restoreSystemLanguage = m_preferences.language == InterfaceLanguage::System;
        }
        m_followPlayback = m_preferences.followPlayback;
        m_brailleShortValues = m_preferences.shortBraille;
        m_shortcuts = readEditorShortcuts(m_shortcutPath);
        std::ifstream bindings(m_midiRemotePath);
        m_midiRemote.fill(-1);
        for (auto& binding : m_midiRemote) {
            int value = -1;
            if (bindings >> value && value >= 0 && value < 4096) {
                binding = value;
            }
        }
        m_density = interfaceDensity(m_systemDensity, m_preferences.scale);
        m_looper = ALooper_forThread();
        if (m_looper) {
            m_audioNotification = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
            if (m_audioNotification >= 0) {
                ALooper_addFd(m_looper, m_audioNotification, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT,
                              [](int fd, int, void* data) {
                    uint64_t count = 0;
                    if (read(fd, &count, sizeof(count)) == sizeof(count)) {
                        static_cast<ScoreActivity*>(data)->requestFrame();
                    }
                    return 1;
                }, this);
            }
        }
        registerImageProvider();
    }

    bool applyLanguage(InterfaceLanguage language)
    {
        const auto selected = localization::resolve(language, m_systemLanguage);
        const bool offered = languageOffered(selected);
        if (!offered && language != InterfaceLanguage::System) return false;
        bool changed = offered && setInterfaceLanguage(language, m_systemLanguage, [this, selected](const std::string& path) {
            auto bytes = PackageDownload::readLanguage(m_activity->vm, m_activity->internalDataPath, selected);
            if (!bytes.empty()) return ByteArray(bytes.data(), bytes.size());
            // Explicit developer/test bundled packs only; ordinary APKs
            // retain only English without network or optional assets.
            return readAsset(m_activity->assetManager, path);
        });
        if (!changed && language == InterfaceLanguage::System) {
            changed = setInterfaceLanguage(InterfaceLanguage::English, m_systemLanguage, {});
        }
        if (changed && m_engravingStarted && m_initError) {
            installSystemFontFallback(m_activity->assetManager);
            if (m_provider) m_provider->clearUiTextCache();
        }
        return changed;
    }

    void restoreStartupWorkspace()
    {
        auto* activity = m_activity;
        installSystemFontFallback(activity->assetManager);
        if (m_provider) m_provider->clearUiTextCache();
        applyWorkspace(m_workspaces.current());
        std::error_code pluginStatus;
        m_colorNotesEnabled = !std::filesystem::exists(m_colorNotesDisabledPath, pluginStatus);
        if (!m_extensions.load(std::filesystem::path(activity->internalDataPath) / "imported.msplugin")) {
            m_notice = u"Could not load extension settings";
        }
        if (!m_recovery.entries().empty()) {
            m_notice = u"Unsaved scores available in File";
        }
    }

    void openStartupDocument()
    {
        auto* activity = m_activity;
        bool external = false;
        std::string origin;
        std::string source;
        auto bytes = readLaunchScore(activity, external, origin, source);
        if (external && isMidiFile(bytes)) {
            beginMidi({ { origin, {} }, std::move(bytes), source });
        } else if (external) {
#ifdef MUSE_LINUX_UI
            const Ret opened = m_score.openScore(std::filesystem::path(linux_ui::launchScore()).filename().string(), bytes);
#else
            const Ret opened = m_score.openSharedScore(bytes);
#endif
            report(opened);
            if (opened) {
                m_mixerSettings = readProjectMixer(m_score.savedMixer());
                setOriginal(source, bytes);
                m_recentId = m_recentScores.remember(bytes, m_score.title(), origin);
                m_home = false;
                if (panelOpen(Panel::Mixer)) {
                    updateMixerScore(m_score.mixerOverview());
                }
            } else {
                m_notice = m_error;
            }
        } else if (m_preferences.startWithNewScore && m_recovery.entries().empty()) {
            m_catalog.open(CatalogPicker::Mode::NewScore);
        }
        __android_log_print(ANDROID_LOG_INFO, logTag, "Loaded score with %zu pages", m_score.pageCount());
    }

    ~ScoreActivity()
    {
        // AssetManager and progress state belong to this activity. Finish
        // the CPU-only worker before destroying either (no GL held).
        if (m_startupWorker.valid()) m_startupWorker.wait();
        if (m_installBank.valid()) {
            m_installBank.wait();
        }
        if (m_audioExport) {
            m_audioExport->stopAndJoin();
            if (m_audioExport->status != AudioExportJob::Status::Saved) {
                discardOutput(m_audioExport->destination);
            }
        }
        m_audioExport.reset();
        if(m_videoExport && m_videoExport->status!=VideoExportJob::Status::Saved){
            m_videoExport->cancelled=true;
            if(m_videoExport->worker.joinable())m_videoExport->worker.join();
            discardOutput(m_videoExport->destination);
        }
        m_videoExport.reset();
        if (m_pageExport) {
            discardOutput(m_pageExport->destination);
        }
        cancelPendingSounds();
        if (m_packageJob) m_packageJob->cancel();
        m_audio.shutdown();
        if (m_audioNotification >= 0) {
            ALooper_removeFd(m_looper, m_audioNotification);
            close(m_audioNotification);
        }
        if (m_input) {
            AInputQueue_detachLooper(m_input);
        }
        releaseWindow();
    }

    void onWindowFocusChanged()
    {
        if (!m_launchFinished && !m_paused) {
            cancelFrame();
            requestFrame();
        }
    }

    void createWindow(ANativeWindow* window)
    {
        releaseWindow();
        if (!m_surface.open(window)) {
            __android_log_print(ANDROID_LOG_ERROR, logTag, "EGL setup failed");
            return;
        }
        // Engraving/font initialization and the splash animation have different
        // lifetimes. A browser or file picker can destroy the native surface
        // after engraving has initialized, but before the splash has finished.
        // Restore fonts on every new GL painter as soon as the engine is ready.
        m_provider = std::make_shared<GlesPainter>(m_engravingStarted && bool(m_initError));
        render();
    }

    void releaseWindow()
    {
        cancelFrame();
        m_splashFrameAt.reset();
        m_frozenSplashFrame.reset();
        m_splashAudio.close();
        if (m_splashFocus) { mediaFocus(false); m_splashFocus=false; }
        if (m_provider) {
            m_surface.makeCurrent();
            m_splashRenderer.release();
            for (auto& cache : m_pageCaches) {
                cache.release();
            }
            m_pageNavigator.release();
            m_windowReadback = false;
            clearDialogFrames();
            releaseOutlineBackground();
            for (auto& image : m_closingPanels) {
                releasePanelImage(image);
            }
            m_provider.reset();
        }
        m_surface.close();
    }

    void setInputQueue(AInputQueue* queue)
    {
        if (m_input) {
            AInputQueue_detachLooper(m_input);
        }
        m_input = queue;
        if (queue) {
            ALooper* looper = ALooper_forThread();
            if (looper) {
                AInputQueue_attachLooper(queue, looper, ALOOPER_POLL_CALLBACK, [](int, int, void* data) {
                    return static_cast<ScoreActivity*>(data)->readInput();
                }, this);
            }
        }
    }

    void pause()
    {
        m_paused = true;
        m_splashAudio.close();
        if (m_splashFocus) { mediaFocus(false); m_splashFocus=false; }
        m_splashFrameAt.reset();
        m_splashPress.reset();
        m_splashScene.release();
        m_readerOverlay.held = false;
        m_readerTempoDrag.reset();
        m_realtimeDue.reset();
        m_score.clearMidiNotes();
        m_midiControllerHigh.fill(false);
        m_brailleHeld = m_braillePattern = 0;
        m_audition.stop();
        cancelScoreGesture();
        m_score.finishScoreText(true);
        closeAndroidKeyboard();
        endInterfaceScalePreview(false);
        m_preferencesView.channelDrag = -1;
        m_partTabDrag.reset();
        cancelDialogInput();
        m_deck.cancel();
        m_scroll.stop();
        cancelFrame();
        stopAudio();
        checkpoint();
    }

    // System accessibility is respected in addition to the app checkbox.
    // One effective policy is used by the editor, menus and modal decks,
    // startup, scrolling, magnifier and package loader.
    void applyMotionPreference()
    {
        const bool reduced=m_preferences.disableAnimations || m_systemReducedMotion;
        const bool changed=m_deck.reducedMotion()!=reduced;
        m_deck.setReducedMotion(reduced);
        m_deck.setOutlineDrag(m_preferences.outlineWindowDrag);
        if(changed) m_frozenSplashFrame.reset();
        if (reduced) {
            m_scroll.stop();
            m_closingMenus={};
        }
    }

    void refreshSystemMotionPreference()
    {
#ifndef MUSE_LINUX_UI
        auto* env=m_activity->env;
        const JniFrame frame(env);
        const auto type=frame.ready()?env->GetObjectClass(m_activity->clazz):nullptr;
        const auto method=type?env->GetMethodID(type,"reduceWindowMotion","()Z"):nullptr;
        if (method) {
            const bool enabled=env->CallBooleanMethod(m_activity->clazz, method);
            if (!env->ExceptionCheck()) m_systemReducedMotion=enabled;
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
#endif
        applyMotionPreference();
    }

    void resume()
    {
        m_paused = false;
        if (m_reader) m_readerOverlay.show(windowClock());
        if (!m_launchFinished) { m_splashLastInput=windowClock(); m_splashFrameAt.reset(); }
        refreshSystemMotionPreference();
        render();
    }

    void onExternalScore(jobject intent)
    {
#ifndef MUSE_LINUX_UI
        // Before engine startup, FileActivity.setIntent() has already made the
        // most recently delivered VIEW URI available to openStartupDocument().
        if (!m_engravingStarted || !intent) return;
        auto* env = m_activity->env;
        const JniFrame frame(env);
        if (!frame.ready()) return;
        const auto type = env->GetObjectClass(intent);
        const auto method = type ? env->GetMethodID(type, "getData", "()Landroid/net/Uri;") : nullptr;
        const auto uri = method ? env->CallObjectMethod(intent, method) : nullptr;
        if (!uri || env->ExceptionCheck()) return;
        std::string origin, source;
        auto bytes = readScoreUri(env, contentResolver(m_activity), uri, origin, maxRecentScoreSize, &source);
        if (bytes.empty()) {
            m_notice = uiText(u"Could not read the selected score");
        } else {
            m_externalDocument = RecentDocument { { std::move(origin), {} }, std::move(bytes), std::move(source) };
        }
        requestFrame();
#else
        (void)intent;
#endif
    }

    void onFileResult(int requestCode, int resultCode, jobject data)
    {
        if (!m_filePicker || static_cast<int>(*m_filePicker) != requestCode) {
            return;
        }
        const auto request = *m_filePicker;
        m_filePicker.reset();
        if (resultCode != -1) { // Activity.RESULT_OK
            if (request == FileRequest::ExportFile || request == FileRequest::ExportFolder) {
                m_exportPageSelection.clear();
                m_exportOpen = true;
            }
            requestFrame();
            return;
        }
        auto uri = documentResultUri(m_activity->env, data);
        if (uri.empty()) {
            m_notice = u"Android did not return a document";
            requestFrame();
            return;
        }
        if (request == FileRequest::Open) {
            openPickedScore(uri);
            requestFrame();
            return;
        }
        if (request == FileRequest::ImportWallpaper) {
            std::string origin;
            const auto bytes = readPickedFile(uri, origin, maxWallpaperBytes);
            if (m_preferencesOpen && importWallpaper(bytes, m_wallpaperTarget)) {
                m_notice = uiText(u"Wallpaper imported");
                m_preferencesView.imageEditor = -1;
            } else {
                m_notice = uiText(u"Could not read the selected wallpaper");
            }
            requestFrame();
            return;
        }
        if (request == FileRequest::ImportStyle || request == FileRequest::ImportDrumset
            || request == FileRequest::ImportPalette || request == FileRequest::ImportExtension) {
            size_t limit = 2 * 1024 * 1024;
            if (request == FileRequest::ImportDrumset) {
                limit = maxDrumsetFileSize;
            } else if (request == FileRequest::ImportExtension) {
                limit = maxNativeExtensionBytes;
            }
            std::string origin;
            const auto contents = readPickedFile(uri, origin, limit);
            if (request == FileRequest::ImportExtension) {
                installScoreExtension(contents);
            } else if (request == FileRequest::ImportStyle) {
                stopAudio();
                m_notice = m_score.importStyle(contents) ? u"Style loaded" : u"Could not load the selected style";
            } else if (request == FileRequest::ImportPalette) {
                if (palettes().read(contents) && palettes().persist()) {
                    m_palette = 0;
                    m_paletteQuery.clear();
                    m_paletteSymbols = false;
                    refreshPaletteSearch();
                    m_notice = u"Palette imported";
                } else {
                    m_notice = u"Could not import the selected palette";
                }
            } else if (m_layoutDialog) {
                m_layoutDialog->importDrumset(contents);
            }
            requestFrame();
            return;
        }
        DocumentDestination destination { std::move(uri), request == FileRequest::ExportFolder || request == FileRequest::PartsFolder };
        switch (request) {
        case FileRequest::ImportBank: installBank(destination.uri); break;
        case FileRequest::PartsFolder:
        case FileRequest::PartsArchive: saveParts(destination); break;
        case FileRequest::PartsPdf: startPageExport(std::move(destination), true); break;
        case FileRequest::Save:
        case FileRequest::SaveCopy:
        case FileRequest::SaveBeforeSwitch:
            if (saveScoreTo(destination, request == FileRequest::SaveCopy) && request == FileRequest::SaveBeforeSwitch) {
                finishDocumentDialog(false);
            }
            break;
        case FileRequest::SaveUnrolled:
            m_notice = saveDocument(m_activity, destination, m_score.saveUnrolledScore(true), scoreMime)
                       ? u"Saved an unrolled copy" : u"Could not save the unrolled score";
            break;
        case FileRequest::SaveSelection:
            m_notice = saveDocument(m_activity, destination, m_score.saveSelection(), scoreMime)
                       ? uiText(u"Selection saved") : uiText(u"Could not save the selection");
            break;
        case FileRequest::Part:
            m_notice = saveDocument(m_activity, destination, m_score.exportPart(true), scoreMime)
                       ? u"Part exported" : u"Could not export the part";
            break;
        case FileRequest::ExportFile:
        case FileRequest::ExportFolder:
            exportScore(std::move(destination));
            break;
        case FileRequest::SaveStyle:
            m_notice = saveDocument(m_activity, destination, m_score.exportStyle(), "application/octet-stream")
                       ? u"Style saved" : u"Could not save the style";
            break;
        case FileRequest::SaveDrumset:
            m_notice = m_layoutDialog && saveDocument(m_activity, destination, m_layoutDialog->exportDrumset(), "application/octet-stream")
                       ? u"Drumset saved" : u"Could not save the drumset";
            break;
        case FileRequest::SavePalette:
            m_notice = saveDocument(m_activity, destination, palettes().write(), "application/octet-stream")
                       ? u"Palette exported" : u"Could not export the palette";
            break;
        case FileRequest::ImportWallpaper:
        case FileRequest::ImportExtension:
        case FileRequest::ImportPalette:
        case FileRequest::ImportStyle:
        case FileRequest::ImportDrumset:
        case FileRequest::Open:
            break;
        }
        requestFrame();
    }

    int initialCutoutMode() const { return m_preferences.cutoutMode; }
    void onDisplayCutoutChanged() { m_cutoutDirty=true; m_frozenSplashFrame.reset();requestFrame(); }
    void onSystemBarInsets(int width,int height,int left,int top,int right,int bottom,int phase)
    {
        if(phase<0||phase>2)return;
        const auto next=m_systemBarMotion.report({width,height,left,top,right,bottom},BarInsetsPhase(phase),
                                                windowClock(),m_deck.reducedMotion());
        if(next!=m_systemBarInsets||m_systemBarMotion.running()){m_systemBarInsets=next;requestFrame();}
    }

    void onBackGestureInsets(int width,int height,int edge,int safe,int indicator,float progress,bool active)
    {
        const bool reduced=m_deck.reducedMotion();
        auto target=backGestureInsets(width,height,edge,safe,indicator,progress,active,reduced);
        if(active&&(m_backGestureMotion.target().width!=width||m_backGestureMotion.target().height!=height))
            m_backGestureMotion.report({width,height,0,0,0,0},BarInsetsPhase::Stable,windowClock(),reduced);
        if(!active){
            target.width=m_backGestureMotion.target().width;
            target.height=m_backGestureMotion.target().height;
        }
        const auto next=m_backGestureMotion.report(target,active&&!reduced?BarInsetsPhase::Progress:BarInsetsPhase::Stable,
                                                 windowClock(),reduced);
        if(next!=m_backGestureInsets||m_backGestureMotion.running()){m_backGestureInsets=next;requestFrame();}
    }

    bool onPredictiveBackInvoked()
    {
        onBackGestureInsets(0,0,-1,0,0,0.f,false);
        const bool consumed=handleKey(nullptr,AKEY_EVENT_ACTION_DOWN);
        handleKey(nullptr,AKEY_EVENT_ACTION_UP);
        m_consumedBack=false;
        requestFrame();
        return consumed;
    }

    void onImeOcclusion(int pixels)
    {
        pixels=std::max(0,pixels);
        if(m_imeOccludedPixels!=pixels){m_imeOccludedPixels=pixels;requestFrame();}
    }

    void onTextInput(JNIEnv* env, jlong session, jstring text, int start, int end, bool done)
    {
        if (!m_imeActive || session != m_textSession || !text) {
            return;
        }
        const auto length = env->GetStringLength(text);
        const jchar* characters = env->GetStringChars(text, nullptr);
        if (!characters) {
            return;
        }
        String value;
        value.reserve(length);
        for (jsize index = 0; index < length; ++index) {
            value += static_cast<char16_t>(characters[index]);
        }
        env->ReleaseStringChars(text, characters);
        if (m_score.scoreTextActive()) {
            const auto offset = [length](int index) { return static_cast<size_t>(index < 0 ? length : index); };
            const auto previous = m_score.scoreTextState();
            if(previous && (value!=previous->value||offset(start)!=previous->selectionStart||offset(end)!=previous->selectionEnd))
                m_inlineImeRestored=false;
            if (!done && previous->kind == ScoreTextKind::Lyrics && value.size() == previous->value.size() + 1
                && value.startsWith(previous->value) && offset(start) == value.size() && offset(end) == value.size()) {
                const auto delimiter = value[value.size() - 1];
                if (delimiter == u' ' || delimiter == u'-' || delimiter == u'_') {
                    const auto move = delimiter == u'-' ? ScoreTextAdvance::Hyphen
                                      : delimiter == u'_' ? ScoreTextAdvance::Melisma : ScoreTextAdvance::Next;
                    activate(Action::InlineAdvance, int(move));
                    return;
                }
            }
            m_score.updateScoreText(value, offset(start), offset(end));
            if (done) {
                activate(Action::InlineDone);
            } else {
                requestFrame();
            }
            return;
        }
        m_textEntry.replace(value, static_cast<size_t>(start < 0 ? length : start), static_cast<size_t>(end < 0 ? length : end));
        m_textError.clear();
        if (done) {
            activate(Action::TextConfirm);
        } else {
            requestFrame();
        }
    }

    void onUpdateResult(JNIEnv* env, jlong request, jstring tag)
    {
        if (request != m_updateRequest || !tag) {
            return;
        }
        const auto* value = env->GetStringUTFChars(tag, nullptr);
        if (!value) {
            return;
        }
        m_latestUpdate = value;
        env->ReleaseStringUTFChars(tag, value);
        m_checkingUpdate = false;
        requestFrame();
    }

    void onAccessibilityChanged(bool enabled)
    {
        m_accessibilityEnabled = enabled;
        if (!enabled) {
            m_a11yFocus = -1;
        }
        requestFrame();
    }

    bool onAccessibleAction(int id, bool perform)
    {
        if (!m_accessibilityEnabled || m_imeActive || m_filePicker || !m_launchFinished) {
            return false;
        }
        if (!perform) {
            m_a11yFocus = id;
            requestFrame();
            return true;
        }
        const auto entry = std::find_if(m_semanticControls.begin(), m_semanticControls.end(), [id](const auto& control) {
            return control.id == id;
        });
        if (entry == m_semanticControls.end()) {
            return false;
        }
        const auto button = entry->button;
        activate(button.action, button.argument);
        return true;
    }

    void onMidiBytes(JNIEnv* env, jbyteArray packet)
    {
        if (!packet) {
            m_midiInput = {};
            m_midiControllerHigh.fill(false);
            m_score.clearMidiNotes();
            m_realtimeDue.reset();
            m_audition.stop();
            return;
        }
        if (!m_launchFinished) {
            return;
        }
        const auto length = env->GetArrayLength(packet);
        std::array<uint8_t, 1024> bytes;
        if (length <= 0 || length > static_cast<int>(bytes.size())) {
            return;
        }
        env->GetByteArrayRegion(packet, 0, length, reinterpret_cast<jbyte*>(bytes.data()));
        if (env->ExceptionCheck()) {
            return;
        }
        const bool ready = !m_paused && !m_home && !m_filePicker;
        m_midiInput.read(std::span(bytes.data(), static_cast<size_t>(length)), [&](MidiMessage message) {
            if (ready) {
                receiveMidi(message);
            }
        });
        if (ready) {
            requestFrame();
        }
    }

    void onAudioChange(int change)
    {
        if (!change && !m_preferences.pauseUnplugged) {
            return;
        }
        if (change <= 0) {
            if (!m_launchFinished) { m_splashAudio.stop(); m_splashFocus=false; }
            m_resumeOnGain = change < -1 && m_audio.playing();
            m_audition.stop();
            if (m_audio.playing()) {
                m_audio.setPaused(true);
            }
            if (!change) {
                m_output = 0;
                m_audio.setOutputDevice(0);
                m_audition.setOutputDevice(0);
            }
            if (change == -1) {
                m_hasFocus = false;
            }
        } else if (std::exchange(m_resumeOnGain, false) && !m_paused && m_audio.paused()) {
            m_audio.setPaused(false);
        }
        requestFrame();
    }

    void onMidiStatus(JNIEnv* env, jstring status)
    {
        if (!status) {
            return;
        }
        const auto* chars = env->GetStringChars(status, nullptr);
        if (chars) {
            const auto length = static_cast<size_t>(env->GetStringLength(status));
            m_midiStatus = String(reinterpret_cast<const Char*>(chars), length);
            env->ReleaseStringChars(status, chars);
            if (!m_paused) {
                requestFrame();
            }
        }
    }

    void requestFrame(uint32_t delay = 0)
    {
        if (m_paused || !m_provider) {
            return;
        }
        // A background poll may already be queued for 100ms. An input or
        // animation request must not wait behind it: supersede only when its
        // requested deadline is earlier. The stale callback owns/frees itself.
        const double deadline = windowClock() + delay;
        if (m_pendingFrame) {
            if (m_pendingFrame->deadline <= deadline) return;
            m_pendingFrame->activity = nullptr;
            m_pendingFrame = nullptr;
        }
        if (AChoreographer* choreographer = AChoreographer_getInstance()) {
            m_pendingFrame = new FrameRequest { this, deadline };
            AChoreographer_postFrameCallbackDelayed64(choreographer, [](int64_t, void* data) {
                std::unique_ptr<FrameRequest> request(static_cast<FrameRequest*>(data));
                if (auto* activity = request->activity) {
                    activity->m_pendingFrame = nullptr;
                    activity->render();
                }
            }, m_pendingFrame, delay);
        } else {
            render();
        }
    }

    bool launchArtworkVisible() const
    {
#ifdef MUSE_LINUX_UI
        return true;
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto check = type ? env->GetMethodID(type, "launchArtworkVisible", "()Z") : nullptr;
        return check && env->CallBooleanMethod(m_activity->clazz, check);
#endif
    }

    void startEngraving()
    {
        if (!m_engravingStarted) {
            const auto fail = [&](const Ret& error) {
                m_initError=error;
                m_startupProgress.fail();
                report(error);
                m_engravingStarted=true;
            };
            try {
                if (!m_engineBackgroundReady) {
                    if (!m_startupWorker.valid()) {
                        auto* manager=m_activity->assetManager;
                        const std::string path=m_activity->internalDataPath;
                        auto* progress=&m_startupProgress;
                        // CPU resources, FreeType and the Qt-free engraving
                        // engine are initialized on a worker. No Activity JNI,
                        // EGL, UI or score-session state is accessed here.
                        m_startupWorker=std::async(std::launch::async,[manager,path,progress] {
                            try {
                                return initializeEngraving([manager](const std::string& asset) {
                                    return readAsset(manager,asset);
                                },path,progress);
                            } catch (const std::exception& e) {
                                progress->fail();
                                return make_ret(Ret::Code::UnknownError,e.what());
                            } catch (...) {
                                progress->fail();
                                return make_ret(Ret::Code::UnknownError,"Engraving initialization failed");
                            }
                        });
                        return;
                    }
                    if(m_startupWorker.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
                    m_initError=m_startupWorker.get();
                    if(!m_initError){fail(m_initError);return;}
                    m_engineBackgroundReady=true;
                    m_startupProgress.report(StartupModule::Workspace);
                    return; // show the workspace step before touching UI state
                }
                if (!m_startupWorkspaceReady) {
                    restoreStartupWorkspace();
                    m_startupWorkspaceReady=true;
                    m_startupProgress.report(StartupModule::Score);
                    return; // document import may itself require a layout pass
                }
                openStartupDocument();
                m_engravingStarted=true;
                m_startupProgress.report(StartupModule::Ready,1);
                m_startupReadyAt=windowClock();
            } catch (const std::exception& e) {
                fail(make_ret(Ret::Code::UnknownError,e.what()));
            } catch (...) {
                fail(make_ret(Ret::Code::UnknownError,"Startup initialization failed"));
            }
        }
        // The CPU engine is fully joined and all UI initialization complete.
        // Context loss can replace the GL painter at any later point.
        if (m_provider && m_initError && !m_provider->fontsLoaded()) m_provider->loadFonts();
    }

    void splashPluck(bool flight, int rank, float pan)
    {
        if (m_paused) return;
        if (!m_splashFocus) m_splashFocus=mediaFocus(true);
        if (m_splashFocus) m_splashAudio.pluck(flight,rank,pan);
    }

    void finishSplash()
    {
        m_splashAudio.close();
        if (m_splashFocus) { mediaFocus(false); m_splashFocus=false; }
        m_splashRenderer.release();
        m_splashScene.fan.clear();m_splashScene.parts.clear();m_splashScene.vertices.clear();
        m_splashBrand={};m_splashGithub={};m_splashProgressAtlas={};
        m_splashPress.reset();m_splashTaps.clear();m_splashReplayAt.reset();
        m_launchFinished=true;
    }

    void replaySplash(double now)
    {
        m_splashScene.reset(m_deck.reducedMotion());
        m_splashDepartRequested=false;
        m_splashReplayAt.reset();m_splashTaps.clear();
        m_splashLastInput=now;m_splashFrameAt=now;
    }

    static Color splashColor(unsigned rgb)
    {
        return Color((rgb>>16)&255,(rgb>>8)&255,rgb&255);
    }

    void selectSplashAppearance()
    {
        const auto appearance=m_preferences.theme==InterfaceTheme::Dark?splash::Appearance::Dark:
            m_preferences.theme==InterfaceTheme::HighContrast?splash::Appearance::HighContrast:splash::Appearance::Light;
        if(m_splashScene.appearance!=appearance) {
            m_splashScene.appearance=appearance;
            m_splashBrand={};
        }
        const Color accent(accentColors[m_preferences.accent]);
        m_splashScene.accent={accent.red()/255.f,accent.green()/255.f,accent.blue()/255.f};
    }

    bool splashLinksReady(double now) const
    {
        return m_engravingStarted && m_initError && now-m_startupReadyAt>=180.;
    }

    void drawStartupProgress(Painter& painter)
    {
        if(splashLinksReady(windowClock())||!m_splashForegroundReady)return;
        const auto state=m_startupProgress.snapshot();
        const auto& l=m_splashForeground.layout;
        const auto palette=splash::paletteFor(m_splashScene.appearance);
        const double scale=l.metaScale;
        const double width=l.progress.w;
        const double x=l.progress.x;
        const double y=l.progress.y;
        const RectF track(x,y+27.*scale,width,12.*scale);
        const auto ink=splashColor(palette.buttonText);
        const auto rail=splashColor(palette.webStroke);
        const auto accent=state.failed?Color(205,68,76):Color(accentColors[m_preferences.accent]);
        const double now=windowClock();
        const double target=state.fraction();
        const double elapsed=m_startupVisualAt?std::clamp(now-m_startupVisualAt,0.,200.):0.;
        m_startupVisualAt=now;
        if(m_deck.reducedMotion()||target>=1.||target<m_startupVisualFraction)m_startupVisualFraction=target;
        else m_startupVisualFraction+=(target-m_startupVisualFraction)*(1.-std::exp(-elapsed/90.));
        if(target-m_startupVisualFraction<.003)m_startupVisualFraction=target;
        windowTheme::fill(painter,track,rail,windowTheme::Shape::Track);
        if(m_startupVisualFraction>0.)windowTheme::fill(painter,RectF(track.x(),track.y(),track.width()*m_startupVisualFraction,track.height()),accent,windowTheme::Shape::Track);
        // The currently reported module changes with a short vertical
        // crossfade. It never queues fictitious or completed work.
        if(!m_startupLabelModule) {
            m_startupLabelModule=state.module;
            m_startupLabelPrevious=state.module;
            m_startupLabelAt=now-180.;
        } else if(*m_startupLabelModule!=state.module) {
            m_startupLabelPrevious=*m_startupLabelModule;
            m_startupLabelModule=state.module;
            m_startupLabelAt=now;
        }
        const float transition=m_deck.reducedMotion()?1.f:splash::smooth(0.f,170.f,float(now-m_startupLabelAt));
        constexpr double atlasWidth=512.,row=34.,atlasHeight=374.,digit=30.;
        if(m_splashProgressAtlas.isNull()){
            const auto code=std::string(activeInterfaceLanguageCode());
            auto bytes=readAsset(m_activity->assetManager,"branding/startup/"+code+".png");
            if(bytes.empty())bytes=readAsset(m_activity->assetManager,"branding/startup/en.png");
            if(!bytes.empty())m_splashProgressAtlas=Pixmap(bytes,Size(int(atlasWidth),int(atlasHeight)));
        }
        if(!m_splashProgressAtlas.isNull()) {
            const double glyphHeight=25.*scale;
            const double textWidth=glyphHeight*atlasWidth/row;
            auto module=[&](StartupModule stage,double offset,double opacity) {
                m_provider->setOpacity(opacity);
                m_provider->drawTintedPixmap(RectF(x,y+offset,textWidth,glyphHeight),m_splashProgressAtlas,ink,
                    RectF(0.,size_t(stage)*row/atlasHeight,1.,row/atlasHeight));
            };
            painter.save();
            painter.setClipRect(RectF(x,y,width-58.*scale,glyphHeight));
            if(transition<1.)module(m_startupLabelPrevious,-6.*scale*transition,1.-transition);
            module(state.module,6.*scale*(1.-transition),transition);
            painter.restore();
            m_provider->setOpacity(1.);
            // Atlas slots are 30px wide for packing, but the real Noto Sans
            // tabular digit advance is 13.734375px and % is 19.9375px.
            // Position glyphs at those advances, not at the atlas cell width.
            const auto digits=std::to_string(state.percentage())+"%";
            const double glyphScale=glyphHeight/row,dw=glyphScale*digit;
            auto advance=[&](char c){return (c=='%'?19.9375:13.734375)*glyphScale;};
            double totalWidth=0.;
            for(char c:digits)totalWidth+=advance(c);
            double px=x+width-totalWidth;
            for(char c:digits) {
                const int index=c=='%'?10:c-'0';
                const double step=advance(c);
                m_provider->drawTintedPixmap(RectF(px+(step-dw)*.5,y,dw,glyphHeight),m_splashProgressAtlas,ink,
                    RectF(index*digit/atlasWidth,10.*row/atlasHeight,digit/atlasWidth,row/atlasHeight));
                px+=step;
            }
        }
    }

    void drawSplashOverlay(const Size& size)
    {
        // The native GLES scene is composited directly over the current
        // framebuffer. During flight this framebuffer contains the real editor,
        // not an HTML simulation or a static screenshot.
        const auto palette=splash::paletteFor(m_splashScene.appearance);
        m_splashRenderer.draw(m_splashScene,size.width(),size.height());
        // Draw explicit theme colors verbatim; do not dark-remap them twice.
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        m_provider->startFrame(size.width(),size.height(),splashColor(palette.background),false);
        Painter painter(m_provider,"MuseScore interactive native splash");
        if(!m_splashForegroundReady){painter.endDraw();return;}
        const auto& l=m_splashForeground.layout;
        painter.setClipRect(m_cutoutViewport);
        painter.translate(m_splashForeground.origin);
        painter.scale(l.scale,l.scale);
        const float front=m_splashScene.brandAlpha();
        const float logoFade=m_deck.reducedMotion()?1.f:front*(.36f+.64f*splash::smooth(.03f,.65f,m_splashScene.t));
        if(m_splashBrand.isNull())m_splashBrand=Pixmap(readAsset(m_activity->assetManager,palette.logoAsset),Size(936,164));
        if(!m_splashBrand.isNull()&&logoFade>0){
            painter.save();
            painter.setClipRect(RectF(l.logo.x,l.logo.y,l.logo.w,l.logo.h));
            painter.translate(l.brand.x,l.brand.y+15*(1-logoFade));
            painter.scale(l.brandScale*.5,l.brandScale*.5);
            m_provider->setOpacity(logoFade);
            painter.drawPixmap(PointF(),m_splashBrand);
            painter.restore();
        }
        if(m_engravingStarted&&m_initError&&front>0){
            const float credits=front*splash::smooth(.89f,1.68f,m_splashScene.t);
            m_provider->setOpacity(credits);
            const RectF credit(l.creditBox.x,l.creditBox.y,l.creditBox.w,l.creditBox.h);
            label(painter,credit,u"Android port by Econty",int(18*l.creditScale),splashColor(palette.credit),l.portrait?AlignCenter:AlignVCenter);
            const double now=windowClock();
            const float lower=splashLinksReady(now)?
                front*splash::smooth(1.06f,1.9f,m_splashScene.t)*
                splash::smooth(180.f,360.f,float(now-m_startupReadyAt)):0.f;
            m_provider->setOpacity(lower);
            auto rect=[](splash::Box b){return RectF(b.x,b.y,b.w,b.h);};
            // Preserve the localization key and existing language packs: substitute the
            // engine version into the translated label before displaying it.
            const auto engineVersion=String::fromUtf8(MUSE_ANDROID_ENGINE_VERSION);
            auto version=uiText(u"Engine 4.7.7   |   Port %1").arg(String::fromUtf8(portVersion));
            version.replace(u"4.7.7",engineVersion);
            const auto separator=version.indexOf(u"|");
            const String studio=separator==muse::nidx?engineVersion:version.left(separator).trimmed();
            const String port=separator==muse::nidx?String::fromUtf8(portVersion):version.mid(separator+1).trimmed();
            // Brand marks are original assets, not text glyphs. All card shapes,
            // palette stops and content rectangles scale with the same layout.
            if(m_splashGithub.isNull()) {
                auto bytes=readAsset(m_activity->assetManager,"branding/splash_github.png");
                if(!bytes.empty())m_splashGithub=Pixmap(bytes,Size(128,128));
            }
            const auto links=[&](splash::Box box,const String& name,const String& detail,bool github){
                const auto r=rect(box);
                const auto style=splash::linkPalette(m_splashScene.appearance,github);
                const auto content=splash::linkContent(box,l.linksScale);
                const double radius=content.radius;
                // Subtle themed glass gradient, clipped using the common rounded
                // surface mask. Outline remains at the same radius and never clips
                // icons or text, even at fractional DPI or very small screens.
                for(int depth=3;depth>0;--depth) {
                    Color shadow=splashColor(style.stroke);shadow.setAlpha(palette.light?8:5);
                    windowTheme::fillRadius(painter,r.padded(depth).translated(0.,2.),shadow,radius+depth);
                }
                painter.save();
                m_provider->setRoundedClipRect(r,radius);
                const auto top=splash::rgb(style.top),mid=splash::rgb(style.middle),bottom=splash::rgb(style.bottom);
                constexpr int steps=28;
                for(int i=0;i<steps;++i) {
                    const float f=(i+.5f)/steps;
                    const auto c=f<.58f?splash::mix(top,mid,f/.58f):splash::mix(mid,bottom,(f-.58f)/.42f);
                    painter.fillRect(RectF(r.x(),r.y()+r.height()*i/steps,r.width(),r.height()/steps+.08),
                                     Color(int(c.r*255+.5f),int(c.g*255+.5f),int(c.b*255+.5f)));
                }
                painter.restore();
                windowTheme::outline(painter,r,splashColor(style.stroke),1.2*l.linksScale,radius);
                const auto icon=rect(content.icon);
                if(github) {
                    m_provider->drawTintedPixmap(icon,m_splashGithub,splashColor(style.icon),RectF(0.,0.,1.,1.));
                } else {
                    // The symbol occupies x=6..103, y=16..153 of the official
                    // 936x164 wordmark image. Keep its original aspect ratio.
                    const float w=float(icon.height())*98.f/137.f;
                    const RectF symbol(icon.x()+(icon.width()-w)*.5,icon.y(),w,icon.height());
                    m_provider->drawTintedPixmap(symbol,m_splashBrand,splashColor(style.icon),
                                                 RectF(6./936.,16./164.,98./936.,137./164.));
                }
                // Left alignment, bold titles, regular smaller localized
                // version lines. Fit long translations without truncation.
                auto textLine=[&](const RectF& bounds,const String& text,float requested,bool bold,unsigned ink){
                    Font font(u"Studio UI",Font::Type::Text);font.setBold(bold);
                    font.setPointSizeF(requested*72./draw::DPI);
                    const double measured=FontMetrics(font).horizontalAdvance(text);
                    if(measured>bounds.width()&&measured>0.)
                        font.setPointSizeF(std::max(8.,double(requested)*bounds.width()/measured)*72./draw::DPI);
                    painter.setFont(font);painter.setPen(Pen(splashColor(ink)));painter.drawText(bounds,AlignVCenter|AlignLeft,text);
                };
                textLine(rect(content.title),name,content.titleSize,true,style.title);
                textLine(rect(content.subtitle),detail,content.subtitleSize,false,style.subtitle);
            };
            if(lower>0.f) {
                links(l.web,String(u"MuseScore.org"),studio,false);
                links(l.github,String(u"GitHub"),port,true);
            }
        }
        m_provider->setOpacity(1.);
        drawStartupProgress(painter);
        painter.endDraw();
    }

    bool paintStartup(const Size& size)
    {
        if(m_launchFinished)return false;
        const bool visible=launchArtworkVisible();
        const double now=windowClock();
        selectSplashAppearance();
        m_splashScene.resize(size.width(),size.height());
        if(m_splashForegroundWorkspace!=m_cutoutViewport||m_splashForegroundCuts!=m_adaptiveCutoutBounds
           ||m_splashForegroundDensity!=m_density){
            m_splashForegroundWorkspace=m_cutoutViewport;m_splashForegroundCuts=m_adaptiveCutoutBounds;
            m_splashForegroundDensity=m_density;
            m_splashForegroundPlan=makeSplashForeground(m_cutoutViewport,m_adaptiveCutoutBounds,4.*m_density);
        }
        const auto& foreground=m_splashForegroundPlan;
        // Layout is frozen only when actual physical insets are unchanged.
        if(m_splashForeground.origin!=foreground.origin||m_splashForeground.layout.scale!=foreground.layout.scale
           ||m_splashForeground.physical(m_splashForeground.layout.logo)!=foreground.physical(foreground.layout.logo)
           ||m_splashForeground.physical(m_splashForeground.layout.progress)!=foreground.physical(foreground.layout.progress)
           ||m_splashForeground.physical(m_splashForeground.layout.web)!=foreground.physical(foreground.layout.web)
           ||m_splashForeground.physical(m_splashForeground.layout.github)!=foreground.physical(foreground.layout.github)
           ||m_splashForegroundReady!=(m_cutoutGeometryReady&&foreground.valid)){
            m_frozenSplashFrame.reset();m_splashPress.reset();m_splashScene.release();
        }
        m_splashForeground=foreground;m_splashForegroundReady=m_cutoutGeometryReady&&foreground.valid;
        if(m_deck.reducedMotion()||m_preferences.splashSeconds==0){
            // A static splash holds the real fan at a mature pose while the
            // engine initializes. No pointer motion, plucks, reveal, flight,
            // zoom or crossfade. Only changed real progress is presented.
            const bool reduced=m_deck.reducedMotion();
            startEngraving();
            if(m_engravingStarted){finishSplash();return false;}
            const auto state=m_startupProgress.snapshot();
            const auto key=std::tuple(size.width(),size.height(),int(state.module),state.percentage(),state.failed);
            if(reduced&&m_frozenSplashFrame==key){requestFrame(100);return true;}
            const auto palette=splash::paletteFor(m_splashScene.appearance);
            m_provider->setInterfaceTheme(InterfaceTheme::Light);
            m_provider->startFrame(size.width(),size.height(),splashColor(palette.background));
            if(reduced&&m_preferences.splashSeconds>0) {
                // Reset only on entry/size change; retain the seed on resize.
                if(!m_splashScene.reduced) m_splashScene.reset(true);
                m_splashScene.update(0.f);
                drawSplashOverlay(size);
            } else {
                Painter painter(m_provider,"Startup progress");
                if(m_splashForegroundReady){
                    painter.setClipRect(m_cutoutViewport);
                    painter.translate(m_splashForeground.origin);
                    painter.scale(m_splashForeground.layout.scale,m_splashForeground.layout.scale);
                    drawStartupProgress(painter);
                }
                painter.endDraw();
            }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
            captureUiTestFrame(size);
#endif
            if(m_surface.swap()&&reduced)m_frozenSplashFrame=key;
            requestFrame(reduced?100:0);return true;
        }
        // The Android system splash/focus callback can arrive late. Do not
        // repeatedly reset/freeze ribbons while its overlay is exiting.
        // Earliest successful native frame starts animation and allows CPU
        // initialization; only the idle-departure timer waits for visibility.
        if(!m_introFramePresented){
            m_splashScene.reset(m_deck.reducedMotion());m_splashLastInput=now;
            m_splashFrameAt=now;
        }else if(!m_engravingStarted){startEngraving();}
        if(m_engravingStarted&&!m_initError){finishSplash();return false;}
        if(m_splashReplayAt&&now>=*m_splashReplayAt&&!m_splashScene.flying)replaySplash(now);
        const float dt=m_splashFrameAt?float(std::clamp((now-*m_splashFrameAt)*.001,0.,.1)):0.f;
        m_splashFrameAt=now;
        // The duration preference is an idle timeout; a held/playing pointer
        // cannot be cut off. Triple tap starts the exact same departure.
        if(visible&&m_introStarted&&m_engravingStarted&&now-m_startupReadyAt>=180.&&!m_splashScene.flying&&!m_splashPress
           &&(m_splashDepartRequested || ((!m_splashScene.frozen||m_splashScene.reduced)
           &&now-m_splashLastInput>=m_preferences.splashSeconds*1000.)))m_splashScene.beginFlight();
        m_splashScene.update(dt);
        if(m_splashScene.flying){
            // Play each actual launch once. The rank is musical timing, while
            // pitch/attack vary randomly within a single D-major pentatonic tuning.
            std::sort(m_splashScene.departures.begin(),m_splashScene.departures.end());
            for(int rank:m_splashScene.departures)splashPluck(true,rank,.68f*std::sin(rank*.47f));
            m_splashScene.departures.clear();
            if(m_splashScene.finished()&&m_engravingStarted){finishSplash();return false;}
            if(m_engravingStarted){requestFrame();return false;}
        }
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        m_provider->startFrame(size.width(),size.height(),splashColor(splash::paletteFor(m_splashScene.appearance).background));
        drawSplashOverlay(size);
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        captureUiTestFrame(size);
#endif
        const bool swapped=m_surface.swap();
        if(swapped) {
            m_introFramePresented=true;
            if(visible&&!m_introStarted){m_introStarted=now;m_splashLastInput=now;}
        }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        if(swapped&&m_uiTestStarted) {
            const auto stage=m_startupProgress.snapshot();
            std::fprintf(stderr,"STARTUP_FRAME %.1f %d %d %.3f\n",windowClock()-*m_uiTestStarted,
                int(stage.module),stage.percentage(),double(dt));
        }
#endif
        requestFrame();
        return true;
    }

    bool splashMotion(AInputEvent* event)
    {
        if(m_deck.reducedMotion()||m_splashScene.flying)return true;
        const auto now=windowClock();
        const auto action=AMotionEvent_getAction(event)&AMOTION_EVENT_ACTION_MASK;
        const PointF physical(AMotionEvent_getX(event,0),AMotionEvent_getY(event,0));
        const auto p=m_splashScene.layout.design(float(physical.x()),float(physical.y()));
        const auto ui=m_splashForeground.design(physical);
        const auto& l=m_splashScene.layout;
        const auto& foreground=m_splashForeground.layout;
        const bool blocked=std::any_of(m_adaptiveCutoutBounds.begin(),m_adaptiveCutoutBounds.end(),[&](const RectF& c){return c.contains(physical);});
        if(action==AMOTION_EVENT_ACTION_DOWN&&(!m_cutoutViewport.contains(physical)||blocked))return true;
        const bool mouse=AMotionEvent_getToolType(event,0)==AMOTION_EVENT_TOOL_TYPE_MOUSE;
        if(action==AMOTION_EVENT_ACTION_DOWN){
            m_splashLastInput=now;m_splashReplayAt.reset();
            const bool linksReady=splashLinksReady(now);
            const int target=m_splashForegroundReady?
                (linksReady&&foreground.web.contains(ui)?2:linksReady&&foreground.github.contains(ui)?3:foreground.logo.contains(ui)?4:0):0;
            m_splashPress=SplashPress{p,now,target,false};
            if(target==0){m_splashScene.pointer(p,true);if(m_splashScene.hitRibbon(p)){splashPluck(false,0,(p.x/l.w-.5f)*1.4f);m_splashLastPluck=now;m_splashLastPluckPoint=p;}}
        }else if(action==AMOTION_EVENT_ACTION_MOVE||action==AMOTION_EVENT_ACTION_HOVER_MOVE){
            if(m_splashPress||(mouse&&m_splashScene.hitRibbon(p))){
                m_splashLastInput=now;
                if(m_splashPress&&(p-m_splashPress->point).length()>15/l.scale){m_splashPress->moved=true;m_splashTaps.clear();}
                if(!m_splashPress||m_splashPress->target==0){
                    m_splashScene.move(p);
                    if(m_splashScene.hitRibbon(p)&&now-m_splashLastPluck>65&&(p-m_splashLastPluckPoint).length()>10/l.scale){
                        splashPluck(false,0,(p.x/l.w-.5f)*1.4f);m_splashLastPluck=now;m_splashLastPluckPoint=p;
                    }
                }
            }else m_splashScene.release();
        }else if(action==AMOTION_EVENT_ACTION_UP){
            m_splashLastInput=now;
            if(m_splashPress&&!m_splashPress->moved&&now-m_splashPress->at<320&&(p-m_splashPress->point).length()<15/l.scale){
                const auto which=m_splashPress->target;
                if(which==2||which==3){m_splashTaps.clear();openWebPage(m_activity,which==2?"https://musescore.org/":"https://github.com/Econty/MuseScore-Studio-for-Android");}
                else{
                    if(!m_splashTaps.empty()&&now-m_splashTaps.back()>345)m_splashTaps.clear();
                    std::erase_if(m_splashTaps,[&](double t){return now-t>650;});m_splashTaps.push_back(now);
                    if(m_splashTaps.size()>=3){m_splashDepartRequested=true;m_splashTaps.clear();}
                    else if(which==4&&m_splashTaps.size()==1)m_splashReplayAt=now+360;
                }
            }else m_splashTaps.clear();
            m_splashPress.reset();m_splashScene.release(mouse);
        }else if(action==AMOTION_EVENT_ACTION_CANCEL||action==AMOTION_EVENT_ACTION_POINTER_DOWN||action==AMOTION_EVENT_ACTION_HOVER_EXIT){
            m_splashPress.reset();m_splashTaps.clear();m_splashReplayAt.reset();m_splashScene.release();
        }
        requestFrame();return true;
    }

    void updateCutoutWorkspace(const Size& size)
    {
        const RectF full(0.,0.,size.width(),size.height());
        RectF next=full;
#if defined(MUSE_LINUX_UI) && defined(MUSE_PACKAGE_FIXTURE_TEST)
        if(m_fixtureCutout) {
            m_cutoutGeometryReady=true;
            const int mode=m_preferencesOpen?m_originalPreferences.cutoutMode:m_preferences.cutoutMode;
            const auto& fixture=*m_fixtureCutout;
            next=mode==0?full:fixture.safe;
            m_adaptiveCutoutBounds=mode==0?fixture.bounds:std::vector<RectF>{};
        }
#endif
#ifndef MUSE_LINUX_UI
        // Apply only committed settings: canceling Preferences must not
        // resize the Android window or invalidate the interaction in flight.
        const int mode=m_preferencesOpen?m_originalPreferences.cutoutMode:m_preferences.cutoutMode;
        if(!m_cutoutDirty.exchange(false)&&m_cutoutSurfaceSize==size&&m_appliedCutoutMode==mode)return;
        m_cutoutSurfaceSize=size;
        m_adaptiveCutoutBounds.clear();m_cutoutGeometryReady=mode==2;
        if(mode==2&&m_appliedCutoutMode==2) {
            m_baseCutoutViewport=next;
            return;
        }
        auto* env=m_activity->env;
        const JniFrame frame(env);
        const auto type=frame.ready()?env->GetObjectClass(m_activity->clazz):nullptr;
        if(type&&mode!=m_appliedCutoutMode) {
            const auto method=env->GetMethodID(type,"setDisplayCutoutMode","(I)V");
            if(method){env->CallVoidMethod(m_activity->clazz,method,jint(mode));m_appliedCutoutMode=mode;}
        }
        if(type&&mode!=2) {
            const auto method=env->GetMethodID(type,"displayCutoutGeometry","()[I");
            const auto data=method?static_cast<jintArray>(env->CallObjectMethod(m_activity->clazz,method)):nullptr;
            if(data&&env->GetArrayLength(data)>=6&&env->GetArrayLength(data)<=6+512*4&&(env->GetArrayLength(data)-6)%4==0) {
                const auto count=env->GetArrayLength(data);
                std::vector<jint> v(count);
                env->GetIntArrayRegion(data,0,count,v.data());
                if(v[0]>0&&v[1]>0) {
                    m_cutoutGeometryReady=true;
                    // During surface relayout, retain the conservative
                    // safe insets and scale from the reported decor size.
                    const double sx=double(size.width())/v[0],sy=double(size.height())/v[1];
                    const RectF safe=full.adjusted(v[2]*sx,v[3]*sy,-v[4]*sx,-v[5]*sy);
                    std::vector<RectF> bounds;
                    for(int i=6;i+3<count;i+=4)
                        bounds.emplace_back(v[i]*sx,v[i+1]*sy,(v[i+2]-v[i])*sx,(v[i+3]-v[i+1])*sy);
                    // In adaptive mode only actual control rows avoid the
                    // cutout. Keep the full logical workspace for panels,
                    // scroll content, score and background.
                    const auto planned=mode==0?full:cutoutWorkspace(full,safe,bounds,false);
                    if(planned.isValid())next=planned;
                    if(mode==0)m_adaptiveCutoutBounds=std::move(bounds);
                }
            }else {
                // Insets are not yet ready during initial full-window
                // relayout. Ask again after the next Android layout.
                m_cutoutDirty=true;
                requestFrame(50);
            }
        }
        if(env->ExceptionCheck())env->ExceptionClear();
#endif
        m_baseCutoutViewport=next;
    }

    void updateSystemBarsWorkspace(const Size& size)
    {
        const RectF full(0.,0.,size.width(),size.height());
        const auto base=m_baseCutoutViewport.isValid()?m_baseCutoutViewport:full;
        const auto now=windowClock();const bool reduced=m_deck.reducedMotion();
        m_systemBarInsets=m_systemBarMotion.sample(now,reduced);
        m_backGestureInsets=m_backGestureMotion.sample(now,reduced);
        if(m_systemBarMotion.running()||m_backGestureMotion.running())requestFrame(16);
        const auto next=systemAndBackWorkspace(full,base,m_systemBarInsets,m_backGestureInsets);
        m_systemBarsWindowScale=base.isValid()?SizeF(next.width()/base.width(),next.height()/base.height()):SizeF(1.,1.);
        if(next!=m_cutoutViewport){
            m_cutoutViewport=next;clearDialogFrames();releaseOutlineBackground();
        }
    }

    void render()
    {
        const Size size = m_surface.size();
        if (m_paused || !m_provider || !m_provider->ready() || size.width() <= 0 || size.height() <= 0 || !m_surface.makeCurrent()) {
            return;
        }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        const bool profilePhases = std::getenv("MUSE_LINUX_UI_PROFILE_PHASES") && !m_home
                                   && m_score.inputState() && m_score.inputState()->noteEntryMode();
        using PhaseClock = std::chrono::steady_clock;
        auto phaseStart = PhaseClock::now();
        const auto phase = [&](const char* label, bool drain = false) {
            if (!profilePhases) return;
            if (drain) { m_provider->flush(); glFinish(); }
            const auto end = PhaseClock::now();
            std::fprintf(stderr, "UI_PHASE %s %.3f\n", label,
                         std::chrono::duration<double, std::milli>(end-phaseStart).count());
            phaseStart = end;
        };
#else
        const auto phase = [](const char*, bool = false) {};
#endif
        // The CPU font engine outlives EGL; bind it to the painter before any
        // text or glyph rendering even if a new context arrived mid-splash.
        if (m_engravingStarted && m_initError && !m_provider->fontsLoaded()) {
            m_provider->loadFonts();
        }
        updateCutoutWorkspace(size);
        updateSystemBarsWorkspace(size);
        if (paintStartup(size)) {
            return;
        }
        // Reuse normal document import and tab preservation when VIEW is
        // delivered to a running single-task activity. Never interrupt exports,
        // MIDI import, a picker or a pending document confirmation.
        if (m_externalDocument && m_launchFinished && m_initError && !m_filePicker
            && !m_pendingDocument && !m_midiDocument && !m_audioExport && !m_videoExport
            && !m_pageExport && !m_pendingSounds && !m_exportOpen) {
            auto document = std::move(*m_externalDocument);
            m_externalDocument.reset();
            if (isMidiFile(document.contents)) beginMidi(std::move(document));
            else {
                m_recentDocument = std::move(document);
                openDocument(Action::OpenScore);
            }
        }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        m_uiTestPaintedWorkspaceCue=false;
#endif
        if (renderOutlinePreview(size)) return;
        // Shared, nonblocking prefetch after the splash on every native target.
        // The worker notifies the render thread when decoded covers arrive.
        if (m_launchFinished && m_initError && m_preferences.showVideo) {
            const bool loading = m_homeScreen.prepareLessonCovers(m_activity->vm, m_audioNotification,
                std::filesystem::path(m_activity->internalDataPath)/"lesson-covers",
                m_home && m_homeScreen.tab()==HomeScreen::Tab::Help);
            if (loading && m_audioNotification < 0) requestFrame(100);
        } else if (!m_preferences.showVideo) {
            m_homeScreen.stopLessonPrefetch();
        }
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        if (m_graphicsRenderer.empty()) {
            if (const auto* renderer = glGetString(GL_RENDERER)) {
                m_graphicsRenderer = String::fromUtf8(reinterpret_cast<const char*>(renderer));
            }
        }
        if (m_installBank.valid()) {
            if (m_installBank.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                if (m_installBank.get()) {
                    m_preferences.useBank = m_originalPreferences.useBank = true;
                    saveInterfacePreferences(m_interfacePreferencesPath, m_preferences);
                    m_notice = uiText(u"SoundFont installed");
                } else {
                    m_notice = uiText(u"Could not install SoundFont");
                }
            } else {
                requestFrame(100);
            }
        }
        if (m_hasFocus && !m_audio.active() && !m_splashFocus) {
            mediaFocus(false);
        }
        scheduleRecovery();
        finishPackageDownload();
        resumePendingSounds();
        updateRealtime();
        finishAudioExport();
        advancePageExport();
        advanceVideoExport();
        const double width = m_cutoutViewport.width() / m_density;
        const double height = m_cutoutViewport.height() / m_density;
        const double imeOcclusion=keyboardOcclusion(height);
        m_frameImeOcclusion=imeOcclusion;
        if(imeOcclusion>0. && m_score.scoreTextActive() && !m_imeScoreRestore){
            m_imeScoreRestore=m_imePendingScoreRestore.value_or(ImeScoreRestore{m_pan,m_page,m_updateVisiblePage});
            m_imePendingScoreRestore.reset();
            m_inlineImeRestored=false;
        }else if(imeOcclusion<=0.)restoreImeScoreViewport();
        if (m_reader) {
            m_imePan=0.; // The reader manager computes its own text-entry offset.
            if (m_score.pageCount()) { renderReader(size, width, height); return; }
            clearReader();
        }
        // Place the complete docked transport in the header when it fits,
        // otherwise reserve real wrapped toolbar rows before the score.
        m_compactToolbars = !m_home && m_score.pageCount() && m_preferences.compactToolbars;
        const auto headerLayout = desktopHeaderGeometry(width).second;
        m_playbackExtraHeight = !m_compactToolbars && !m_home && headerPlaybackVisible() && m_score.pageCount() && !headerLayout.playbackInline
                                 ? layoutDockedPlayback(std::max(0.,width-6.)).height+2. : 0.;
        // Reserve additional Score Controls rows independently.
        if (m_compactToolbars || !m_headerScoreControlsGesture || !m_headerScoreControlsGesture->active) {
            m_controlsExtraHeight = !m_compactToolbars && !m_home && !m_publish && m_deck.dockedScoreControls()
                                    && !scoreControlsHeaderSlot(width).isValid() ? scoreControlsCompactHeight(width-scoreControlsHeaderInset, scoreControlItems().size())+2. : 0.;
        }
        m_headerHeight = m_home ? toolbarBottom : partTabTop() + partTabHeight;
        advanceListScroll(windowClock());
        m_drawnDialog.reset();
        m_previousVisibleDialogs = std::move(m_visibleDialogs);
        m_visibleDialogs.clear();
        m_noteToolbar = {};
        m_paletteViewport = {};
        m_paletteHits.clear();
        m_instrumentViewport = {};
        m_partTabs = {};
        m_partViewport = {};
        m_interfaceSlider = {};
        m_windowPartsViewport = {};
        m_windowPanelsViewport = {};
        m_transportTrack = {};
        m_timelineViewport = {};
        m_mixerFaders.clear();
        m_panelBodies.fill({});
        m_scoreControlsScrollViewport = {};
        m_compactToolbarViewport = {};
        const double now = windowClock();
        if (m_scoreDrag && m_dragging) {
            m_score.updateSelectionDrag(m_scoreDrag->delta);
        }
        m_canvas = m_home ? RectF() : RectF(0., toolbarBottom + m_playbackExtraHeight + m_controlsExtraHeight, width,
                                           std::max(0., height - toolbarBottom - m_playbackExtraHeight - m_controlsExtraHeight - statusBarHeight() - (m_brailleOpen && !m_publish ? brailleHeight : 0.)));
        m_scoreCanvas = {};
        if (m_publish) {
            m_scoreCanvas = RectF(0., m_headerHeight, width, std::max(0., height - m_headerHeight - statusBarHeight()));
        } else if (!m_home) {
            m_deck.setTransientScale(m_systemBarsWindowScale);
            m_deck.setStage(m_canvas);
            m_deck.setViewport(RectF(0., 0., width, height));
            m_deck.advance(now);
            if (m_deck.mode() == PanelDeck::Mode::Resize) {
                // A stationary hold may become a resize with no MOVE event.
                // Relinquish any tentative list/palette gesture immediately.
                m_palettePress.reset();
                m_scrollPanel.reset();
                m_scroll.stop();
            }

            const auto left = m_deck.sidebar(DockEdge::Left);
            const auto right = m_deck.sidebar(DockEdge::Right);
            const double leftWidth = left ? m_deck.bounds(*left).width() : 0.;
            const double rightWidth = right ? m_deck.bounds(*right).width() : 0.;
            const auto top = m_deck.sidebar(DockEdge::Top);
            const auto bottom = m_deck.sidebar(DockEdge::Bottom);
            m_scoreCanvas = m_canvas.adjusted(leftWidth, m_headerHeight - m_canvas.top() + (top ? m_deck.bounds(*top).height() : 0.),
                                              -rightWidth, bottom ? -m_deck.bounds(*bottom).height() : 0.);
        }
        // Only the floating transport needs the fully rendered duration.
        // The docked transport can display its existing cue/tempo, and the
        // mixer needs channel metadata only while playback is stopped.
        phase("layout");
        const auto playback = m_home ? nullptr : panelOpen(Panel::Playback)
                              ? m_score.playbackEvents() : m_score.cachedPlaybackEvents();
        if (!m_home && panelOpen(Panel::Mixer) && !m_audio.active()
            && (!m_mixerScore || m_mixerOverviewRevision != m_score.paintRevision())) {
            updateMixerScore(m_score.mixerOverview());
        }
        auto position = m_seekPreview ? m_seekPreview : m_audio.positionSeconds();
        if (!position && playback && playback == m_cuedPlayback) {
            position = m_cuedPosition;
        }
        m_playbackCursor = position && !m_home ? m_score.playbackCursor(*position) : std::nullopt;
        phase("playback-mixer-model");
        if (panelOpen(Panel::Timeline) && !m_home) {
            m_timeline.update(m_score);
            m_timeline.sync(m_score.timelineSelection(), m_playbackCursor ? std::optional(m_playbackCursor->tick) : std::nullopt,
                            followPlaybackCamera(m_followPlayback, bool(m_playbackCursor), true,
                                                 m_scrollPanel == Panel::Timeline || m_scrolling));
        }
        phase("timeline-model");
        const auto paper = scorePaper();
        const auto scorePages = prepareScoreViewport(paper);
        phase("score-prepare", true);

        const RectF screen(0.,0.,width,height);
        std::optional<RectF> textPanel;
        const bool androidTextKeyboard=m_imeActive||imeOcclusion>0.;
        if(m_textPurpose!=TextPurpose::None){
            const auto fieldHeight=m_textEntry.preferredFieldHeight(std::max(60.,std::min(532.,width-18.)-20.));
            const double extra=fieldHeight-30.;
            textPanel=androidTextKeyboard
                ? dialogBounds(screen,Action::TextCancel,{532.,105.+extra},{275.,89.})
                : dialogBounds(screen,Action::TextCancel,{532.,270.+extra},{282.,185.});
            if(androidTextKeyboard)*textPanel=imeFitDialog(*textPanel,height,imeOcclusion);
        }
        const double previousImePan=m_imePan;
        if(imeOcclusion<=0.)m_imePan=0.;
        else if(textPanel)m_imePan=imePanForFocus(height,imeOcclusion,*textPanel);
        else if(const auto text=m_score.scoreTextPosition()){
            const double scale=pageScale();
            const auto offset=pageOffset(text->page,scale);
            const auto caret=RectF(offset.x()+text->caret.left()*scale,offset.y()+text->caret.top()*scale,
                                   std::max(1.,text->caret.width()*scale),std::max(1.,text->caret.height()*scale));
            // Keep the inline edit toolbar pinned at the top and the caret
            // above the IME, without changing the saved score zoom or panels.
            m_imePan=imePanForFocus(height,imeOcclusion,caret,35.);
        }else m_imePan=std::min(previousImePan,imeOcclusion);


        const auto frames = m_home ? std::vector<PanelFrame>() : m_deck.frames(now);
        const auto navigator = std::find_if(frames.begin(), frames.end(), [](const PanelFrame& frame) { return frame.panel == Panel::Navigator; });
        if (navigator == frames.end()) {
            m_pageNavigator.release();
        } else if (!(m_scoreDrag && m_dragging)) {
            const auto body=m_deck.dockedSidebar(Panel::Navigator) ? navigator->bounds.adjusted(5.,partTabHeight,-5.,-5.) : panelContent(navigator->bounds);
            const auto* input=m_score.inputState();
            if(m_pageNavigator.prepare(m_provider,m_score,body,m_density,paper,m_deck.navigatorHorizontalDocked(),m_page,input&&input->noteEntryMode()))requestFrame();
        }

        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
        phase("navigator-prepare", true);
        if(m_adaptiveCutoutBounds.empty())preparePanelImages(frames, playback, position.value_or(0.));
        else for(auto& image:m_closingPanels)releasePanelImage(image);
        phase("panel-images", true);
        m_transportTrack = {};
        m_timelineViewport = {};
        m_mixerFaders.clear();
        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
        if (!m_home) {
            m_provider->setInterfaceTheme(InterfaceTheme::Light);
        }
        if (m_home && m_initError) {
            prepareHomePreview();
        }
        m_provider->startFrame(size.width(), size.height(), m_home ? windowTheme::secondary : m_preferences.fill(true).color());
        m_buttons.clear();
        Painter painter(m_provider, "MuseScore Studio Android");
        m_adaptiveCutoutGear={};
        m_provider->setUiCutouts(m_adaptiveCutoutBounds,4.*m_density,m_preferences.disableAnimations?0.:16.*m_density);
        if(m_cutoutViewport!=RectF(0.,0.,size.width(),size.height())) {
            painter.setClipRect(m_cutoutViewport);
            painter.translate(m_cutoutViewport.topLeft());
        }
        painter.scale(m_density, m_density);
        painter.translate(0.,-m_imePan);
        if (m_home) {
            m_homeScreen.paint(painter, m_buttons, RectF(0., m_headerHeight, width, height - m_headerHeight),
                               m_recentScores.entries(), m_scoreLibrary.entries(), bool(m_initError), m_score.pageCount() != 0,
                               uiMessage(m_notice.empty() ? m_error : m_notice));
        } else {
            if (const auto* image = wallpaper(m_preferences.fill(true))) {
                painter.drawTiledPixmap(m_scoreCanvas, *image);
            }
            renderScore(painter, scorePages, paper);
            phase("score-render", true);
            m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
            if (!m_publish) renderPanelDeck(painter, frames, playback, position.value_or(0.), false);
            if (m_statusBar) {
                renderFooter(painter, width, height);
            }
            if (m_brailleOpen && !m_publish) {
                renderBraille(painter, RectF(0., height - statusBarHeight() - brailleHeight, width, brailleHeight));
            }
        }
        renderHeader(painter, width, position.value_or(0.));
        phase("header-docks", true);
        if (!m_home && !m_publish) {
            renderPanelDeck(painter, frames, playback, position.value_or(0.), true);
            // Both compact and wide headers, plus all deck edges, use the
            // same topmost cue so the dragged window cannot obscure it.
            drawWorkspaceDockCue(painter);
        }
        phase("floating-panels", true);
        renderMenu(painter, width, height);
        renderViewModeMenu(painter, width, height);
        renderPartsDialog(painter, RectF(0., 0., width, height));
        if (m_catalog.isOpen()) {
            const Action close = m_catalog.editingDetails() ? Action::CatalogDetailsBack : Action::CatalogCancel;
            const auto panel = m_catalog.editingDetails()
                               ? dialogBounds(screen, close, { 650., 294. }, { 320., 207. })
                               : m_catalog.addingInstruments() ? dialogBounds(screen, close, { 926., 524. }, { 440., 239. })
                               : m_catalog.pickingInstrument() ? dialogBounds(screen, close, { 624., 524. }, { 330., 239. })
                               : dialogBounds(screen, close, SizeF(screen.width() - 24., screen.height() - 18.), { 440., 239. });
            m_catalog.paint(painter, m_buttons, screen, panel);

        }
        renderExportDialog(painter, RectF(0., 0., width, height));
        if (m_midiDocument) {
            renderMidiImport(painter, screen);
        }
        renderSaveDialog(painter, width, height);
        renderAudioExport(painter, RectF(0., 0., width, height));
        renderPageExport(painter, RectF(0., 0., width, height));
        renderVideoExport(painter, RectF(0., 0., width, height));
        if (m_toolbarOptions) {
            constexpr Action close = Action::ToolbarClose;
            const SizeF minimum(215., 142.);
            const auto panel = dialogBounds(screen, close, SizeF(470., 385.), minimum);
            m_toolbarOptionsViewport = drawNoteToolbarOptions(painter, m_buttons, screen, panel,
                                                               m_toolbarItems, m_toolbarOptionsScroll, m_toolbarOptionsFocus,
                                                               std::exchange(m_revealToolbarOption, false));

        }
        if (m_measureEntry) {
            const auto panel = dialogBounds(screen, Action::MeasureCancel, { 320., 252. }, { 230., 200. });
            renderMeasureDialog(painter, m_buttons, screen, panel, *m_measureEntry,
                                *m_measureEntry > 0 && m_score.measureIndexForNumber(static_cast<int>(*m_measureEntry)).has_value());
        } else if (m_zoomOptions) {
            constexpr Action close = Action::ZoomCancel;
            const SizeF minimum(196., 151.);
            const auto panel = dialogBounds(screen, close, SizeF(310., 189.), minimum);
            renderZoomDialog(painter, m_buttons, screen, panel, pagedView() && m_score.pageCount() >= 2);

        }
        if (m_downloadListOpen) {
            renderDownloadList(painter, RectF(0., 0., width, height));
        }
        if (m_libraryRemoving) {
            renderLibraryRemoval(painter, RectF(0., 0., width, height));
        }
        if (m_pluginManagerOpen) {
            renderPluginManager(painter, RectF(0., 0., width, height));
        }
        if (m_workspaceListOpen) {
            renderWorkspaceList(painter, RectF(0., 0., width, height));
        }
        if (m_projectMetadata) {
            const auto panel = dialogBounds(screen, Action::ProjectPropertiesCancel, { 650., 326. }, { 320., 222. });
            if (m_showCustomMetadata) {
                drawCustomMetadata(painter, m_buttons, screen, panel, m_projectMetadata->custom, m_customMetadataPage);
            } else {
                drawScoreMetadata(painter, m_buttons, screen, m_projectMetadata->basic, false, panel, &m_projectMetadata->details);
            }
        }
        if (m_layoutDialog) {
            const auto panel = dialogBounds(screen, Action::LayoutCancel, m_layoutDialog->preferredSize(), { 370., 215. });
            m_layoutDialog->paint(painter, m_buttons, screen, panel, m_score);

        }
        if (m_soundLibraryOpen) {
            renderSoundLibrary(painter, screen);
        }
        if (m_textPurpose != TextPurpose::None && textPanel) {
            const String title = m_textPurpose == TextPurpose::SearchLibrary ? u"Search library"
                                 : m_textPurpose == TextPurpose::Rehearsal ? u"Find rehearsal mark"
                                 : m_textPurpose == TextPurpose::Metadata ? metadataFieldTitle()
                                 : m_textPurpose == TextPurpose::CustomMetadataName ? uiText(u"Field name…")
                                 : m_textPurpose == TextPurpose::CustomMetadataValue ? m_customMetadataKey.value_or(String())
                                 : m_textPurpose == TextPurpose::Inspector ? uiText(itemPropertySpec(m_inspectorField).label)
                                 : m_textPurpose == TextPurpose::Layout && m_layoutDialog ? uiMessage(m_layoutDialog->textLabel(m_layoutTextField))
                                 : m_textPurpose == TextPurpose::CatalogSearch ? u"Search instruments or templates"
                                 : m_textPurpose == TextPurpose::SoundLibrarySearch ? u"Search"
                                 : m_textPurpose == TextPurpose::PaletteSearch ? u"Search palette elements"
                                 : m_textPurpose == TextPurpose::InstrumentName ? (m_shortInstrumentName ? u"Short instrument name" : u"Long instrument name")
                                 : m_textPurpose == TextPurpose::InstrumentTuning ? u"String pitches (MIDI numbers)"
                                 : m_textPurpose == TextPurpose::NewPart ? u"New part name"
                                 : m_textPurpose == TextPurpose::RenamePart ? u"Rename part"
                                 : m_textPurpose == TextPurpose::CopyPart ? u"Name the part copy"
                                 : m_textPurpose == TextPurpose::MeasureCount ? u"Number of measures"
                                 : m_textPurpose == TextPurpose::EffectParameter ? effectParameterTitle(m_effectParameterInput)
                                 : m_textPurpose == TextPurpose::PlaybackTempo ? uiText(u"Playback tempo (25–200%)")
                                 : m_textPurpose == TextPurpose::ExportResolution ? exportText(u"Resolution:")
                                 : m_textPurpose == TextPurpose::ExportPages ? uiText(u"Pages, e.g. 1,3-5")
                                 : m_textPurpose == TextPurpose::TupletRatio ? u"Tuplet ratio (actual:normal)"
                                 : m_textPurpose == TextPurpose::RehearsalLabel ? u"Rehearsal mark"
                                 : m_textPurpose == TextPurpose::RepeatProperty ? repeatFieldTitles[static_cast<size_t>(m_repeatField)]
                                 : m_textPurpose == TextPurpose::NewWorkspace ? u"New workspace" : u"Rename workspace";
            const auto panel=*textPanel;
            m_textEntry.paint(painter, m_buttons, screen, panel, title,
                              (m_textPurpose == TextPurpose::SearchLibrary || m_textPurpose == TextPurpose::CatalogSearch
                               || m_textPurpose == TextPurpose::SoundLibrarySearch || m_textPurpose == TextPurpose::PaletteSearch) ? u"Search" : u"Done", m_textError, androidTextKeyboard,
                              m_textPurpose == TextPurpose::EffectParameter ? u"1234567890-."
                              : m_textPurpose == TextPurpose::ExportResolution ? u"1234567890"
                              : m_textPurpose == TextPurpose::ExportPages ? u"1234567890,-"
                              : (m_textPurpose == TextPurpose::TupletRatio || m_textPurpose == TextPurpose::InstrumentTuning
                                 || (m_textPurpose == TextPurpose::RepeatProperty && m_repeatField == RepeatField::Endings))
                              ? u"1234567890,:" : u"");
        }
        if (m_editPanel && m_textPurpose == TextPurpose::None) {
            renderEditPanel(painter, screen);
        }
        if (m_fretEditor) {
            renderFretEditor(painter, screen);
        }
        if (m_supportOpen) {
            renderSupport(painter, screen);
        }
        if (m_gridPending) renderInspectorGridDialog(painter, screen);
        if (m_reverbOpen && m_textPurpose!=TextPurpose::EffectParameter) renderReverbDialog(painter, screen);
        if (m_windowOverview) {
            renderWindowOverview(painter, RectF(0., 0., width, height));
        }
        const bool scaleFadeAnimating=m_preferencesOpen&&m_scalePreviewFade.active(now);
        if(m_preferencesOpen) {
            const double opacity=m_scalePreviewFade.value(now);
            if(opacity>.001) {
                painter.save();
                const double scale=m_preferencesDensity/m_density;
                painter.scale(scale,scale);
                m_provider->setOpacity(opacity);
                const RectF preferencesScreen(0.,0.,width/scale,height/scale);
                const auto panel=m_adjustInterfaceScale&&m_scalePreviewPanel.isValid()?m_scalePreviewPanel:
                    dialogBounds(preferencesScreen,Action::PreferencesDone,{880.,672.},{338.,230.});
                const bool allSoundsInstalled=m_preferencesView.tab==PreferencesTab::Audio
                    &&missingSoundPacks(m_soundCache,allSoundPacks()).empty();
                m_provider->setInterfaceTheme(InterfaceTheme::Light);
                if(m_preferencesView.imageEditor>=0) {
                    for(size_t i=0;i<wallpaperFiles.size();++i)
                        m_preferencesView.previews[i]=wallpaper({0,int(i),true});
                }
                if(m_adjustInterfaceScale) {
                    // Render the fading panel at its original physical geometry,
                    // with no live input regions or mutation of the saved scroll.
                    auto view=m_preferencesView;
                    std::vector<EditorButton> ignored;
                    drawPreferences(painter,ignored,preferencesScreen,panel,view,m_preferences,allSoundsInstalled);
                } else {
                    m_interfaceSlider=drawPreferences(painter,m_buttons,preferencesScreen,panel,m_preferencesView,m_preferences,allSoundsInstalled);
                }
                m_provider->setInterfaceTheme(m_preferences.theme,m_preferences.accent);
                m_provider->setOpacity(1.);
                if(!m_adjustInterfaceScale&&!scaleFadeAnimating) {
                    if(const auto* window=activeDialog()) {
                        drawDockCue(painter,window->stage(),window->bounds(),window->candidate());
                        drawResizeCue(painter,window->bounds(),window->resizeHighlight(now));
                    }
                }
                painter.restore();
            }
            if((m_adjustInterfaceScale||scaleFadeAnimating)&&m_interfaceScaleDragTrack.isValid()) {
                painter.save();
                const double scale=m_scalePreviewDragDensity/m_density;
                painter.scale(scale,scale);
                m_provider->setOpacity(1.-opacity);
                m_provider->setInterfaceTheme(InterfaceTheme::Light);
                drawInterfaceScaleControl(painter,m_interfaceScaleDragTrack,m_preferences,true);
                m_provider->setInterfaceTheme(m_preferences.theme,m_preferences.accent);
                m_provider->setOpacity(1.);
                painter.restore();
                // Do not let either background or disappearing modal controls
                // receive a touch while the actual slider owns the pointer.
                m_buttons.clear();
                const double inputScale=m_preferencesDensity/m_density;
                m_buttons.push_back({RectF(0.,0.,width/inputScale,height/inputScale),Action::BlockInput});
                m_visibleDialogs.insert(Action::PreferencesDone);
                if(m_adjustInterfaceScale)m_drawnDialog.reset();
            } else if(!m_adjustInterfaceScale) {
                m_interfaceScaleDragTrack={};
                m_scalePreviewPanel={};
            }
        }
        const auto* dialog = activeDialog();
        if (!m_preferencesOpen && dialog) {
            drawDockCue(painter, dialog->stage(), dialog->bounds(), dialog->candidate());
            drawResizeCue(painter, dialog->bounds(), dialog->resizeHighlight(now));
        }
        if (const auto inlineText = m_score.scoreTextState()) {
            painter.save();
            painter.translate(0.,m_imePan);
            renderInlineToolbar(painter,screen,*inlineText);
            painter.restore();
            // The input inverse still maps physical coordinates to the shifted
            // workspace, so the pinned toolbar's logical hitboxes follow it.
            for(auto& hit:m_buttons)hit.bounds=hit.bounds.translated(0.,m_imePan);
        }
        // The palette drag overlay is intentionally not a button: it must not steal the drop hit test.
        renderPaletteDrag(painter, screen);
        renderScoreLens(painter, screen, now);
        renderSemanticFocus(painter);
        if(m_adjustInterfaceScale||scaleFadeAnimating)clearDialogFrames();
        else animateDialogClose(painter, size, now);
        guardCutoutHits(m_preferencesOpen ? m_preferencesDensity : m_density);
#ifdef MUSE_LINUX_UI
        linux_ui::inspectControls(m_preferencesOpen ? m_preferencesDensity : m_density, m_buttons);
#endif
        painter.endDraw();
        phase("overlays", true);
        if(!m_launchFinished&&m_splashScene.flying)drawSplashOverlay(size);
        captureOutlineBackground(size);
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        captureUiTestFrame(size);
#endif
        if (!m_surface.swap()) {
            __android_log_print(ANDROID_LOG_WARN, logTag, "Unable to swap the EGL surface");
        }
        if (scaleFadeAnimating || m_scroll.active() || (!m_home && m_deck.animating(now)) || (dialog && dialog->animating(now))) {
            requestFrame();
        }
    }

#ifdef MUSE_LINUX_UI
    // The Linux native runner shares these exact Android activity callbacks.
    // Exercise pause, surface destruction, creation and resume while the
    // interactive splash is still visible (as when opening its browser link),
    // then again after it has completed. Verify actual rendered UI font and
    // icon glyph pixels, not just the presence of a font-engine pointer.
    bool verifyContextRecreation(ANativeWindow* window)
    {
        // Pump rendered frames while the worker runs; no synchronous engine
        // call is allowed on the render thread. Keep the intro visible.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        bool recreatedWhileLoading=false;
        while(!m_engravingStarted && std::chrono::steady_clock::now()<deadline) {
            m_splashLastInput=windowClock();
            render();
            if(!recreatedWhileLoading&&m_startupWorker.valid()&&!m_engravingStarted) {
                auto* callbacks=m_activity->callbacks;
                callbacks->onPause(m_activity);
                callbacks->onNativeWindowDestroyed(m_activity,window);
                callbacks->onNativeWindowCreated(m_activity,window);
                callbacks->onResume(m_activity);
                recreatedWhileLoading=true;
                std::fprintf(stderr,"Lifecycle: context replaced during asynchronous initialization\n");
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (m_launchFinished || !m_engravingStarted || !m_initError || !m_provider) {
            std::fprintf(stderr, "Lifecycle test did not reach initialized splash (finished=%d initialized=%d engine=%d painter=%d)\n",
                         m_launchFinished, m_engravingStarted, bool(m_initError), bool(m_provider));
            return false;
        }
        constexpr int width = 320, height = 64;
        const auto raster = [&]() -> std::vector<uint8_t> {
            if (!m_provider || !m_provider->ready() || !m_surface.makeCurrent()) {
                return {};
            }
            m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
            m_provider->startFrame(width, height, Color::WHITE);
            Painter painter(m_provider, "lifecycle glyph probe");
            label(painter, RectF(4., 0., 246., height), String(u"Партитура / Score"), 20, Color("#111132"), AlignCenter);
            drawEditorIcon(painter, RectF(252., 0., 64., height), Icon::PLAY, true);
            painter.endDraw();
            std::vector<uint8_t> pixels(width * height * 4);
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            return pixels;
        };
        const auto initial = raster();
        if (initial.empty()) {
            std::fprintf(stderr, "Lifecycle test could not read initial GL raster\n");
            return false;
        }
        size_t textPixels = 0, iconPixels = 0;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t p = (y * width + x) * 4;
                if (std::abs(int(initial[p]) - int(initial[0])) > 24) {
                    ++(x < 250 ? textPixels : iconPixels);
                }
            }
        }
        if (textPixels < 100 || iconPixels < 15) {
            std::fprintf(stderr, "Lifecycle test glyph probe missing ink (%zu text, %zu icon pixels)\n", textPixels, iconPixels);
            return false;
        }
        // Atlas coordinates and framebuffer dithering can change a few color
        // channels by one 8-bit quantization step on a different context.
        const auto equivalentRaster = [&](const std::vector<uint8_t>& pixels) {
            return pixels.size() == initial.size() && std::equal(initial.begin(), initial.end(), pixels.begin(),
                [](uint8_t a, uint8_t b) { return std::abs(int(a) - int(b)) <= 2; });
        };
        const auto recreate = [&]() {
            auto* callbacks = m_activity->callbacks;
            callbacks->onPause(m_activity);
            callbacks->onNativeWindowDestroyed(m_activity, window);
            callbacks->onNativeWindowCreated(m_activity, window);
            callbacks->onResume(m_activity);
        };
        recreate();
        if (m_launchFinished || !m_provider || !m_provider->fontsLoaded()) {
            std::fprintf(stderr, "Lifecycle test did not restore the initialized splash/font engine\n");
            return false;
        }
        if (!equivalentRaster(raster())) {
            std::fprintf(stderr, "Lifecycle test glyph raster changed after splash context replacement\n");
            return false;
        }
        startEngraving();
        finishSplash();
        render();
        recreate();
        if (!m_launchFinished || !m_provider || !m_provider->fontsLoaded()) {
            std::fprintf(stderr, "Lifecycle test did not restore editor/font engine\n");
            return false;
        }
        if (!equivalentRaster(raster())) {
            std::fprintf(stderr, "Lifecycle test glyph raster changed after editor context replacement\n");
            return false;
        }
        std::fprintf(stderr, "Lifecycle glyphs verified: %zu text pixels, %zu icon pixels, restored after both GL context replacements (within 2 RGB quantization steps)\n",
                     textPixels, iconPixels);
        return true;
    }
#endif

#ifdef MUSE_PACKAGE_FIXTURE_TEST
    // Captures the exact native GLES scene before swap, not a separate mock.
    // Compiled exclusively in the private Linux fixture runner.
    void captureUiTestFrame(const Size& size)
    {
        const bool explicitFrame=!m_uiTestCapture.empty();
        const auto now=windowClock();
        const bool recordFrame=!m_uiTestPromoDir.empty()&&now-m_uiTestPromoAt>=90.;
        if(!explicitFrame&&!recordFrame)return;
        auto path=std::exchange(m_uiTestCapture,{});
        const int w=size.width(),h=size.height();
        if(w<=0||h<=0)return;
        std::vector<uint8_t> pixels(size_t(w)*h*4),row(size_t(w)*3);
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        // Only the black hardware silhouette/OS letterbox are synthesized
        // in cutout fixtures. The entire application is the real GLES scene.
        if(m_fixtureCutout) {
            const int mode=m_preferencesOpen?m_originalPreferences.cutoutMode:m_preferences.cutoutMode;
            const bool contour=m_fixtureCutout->shape.starts_with("contour-");
            if(contour){
                for(const auto& rect:m_fixtureCutout->bounds)
                    for(int y=std::max(0,int(std::ceil(rect.top()-.5)));y<std::min(h,int(std::ceil(rect.bottom()-.5)));++y)
                        for(int x=std::max(0,int(std::ceil(rect.left()-.5)));x<std::min(w,int(std::ceil(rect.right()-.5)));++x){
                            const size_t at=(size_t(h-1-y)*w+x)*4;pixels[at]=pixels[at+1]=pixels[at+2]=0;
                        }
            }
            const bool instantBars=m_fixtureCutout->shape.starts_with("instant-bars-");
            const auto shownBar=instantBars?m_systemBarMotion.target():m_systemBarInsets;
            const RectF fixtureBarViewport=instantBars?systemBarsWorkspace(RectF(0,0,w,h),RectF(0,0,w,h),shownBar):m_cutoutViewport;
            if(!contour)for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
                const PointF point(x+.5,y+.5);
                bool black=mode==2&&!m_fixtureCutout->safe.contains(point);
                for(const auto& rect:m_fixtureCutout->bounds)if(rect.contains(point)) {
                    const auto center=rect.center();const double dx=(point.x()-center.x())/(rect.width()*.5),dy=(point.y()-center.y())/(rect.height()*.5);
                    const bool oval=dx*dx+dy*dy<=1.;
                    if(m_fixtureCutout->shape.starts_with("moving-")||m_fixtureCutout->shape.starts_with("nested-")||m_fixtureCutout->shape.starts_with("bars-")||m_fixtureCutout->shape=="tabs-top")black=true;
                    else if(m_fixtureCutout->shape=="portrait-corner")black=black||oval;
                    else if(m_fixtureCutout->shape=="portrait-center")black=black||dy<=0.||oval;
                    else if(m_fixtureCutout->shape=="landscape-left")black=black||dx<=0.||oval;
                    else black=black||dx>=0.||oval;
                }
                if((m_fixtureCutout->shape.starts_with("bars-")||instantBars)&&!fixtureBarViewport.contains(point)&&!black){
                    const bool vertical=shownBar.left>0||shownBar.right>0;
                    const double thick=vertical?std::max(shownBar.left,shownBar.right):std::max(shownBar.top,shownBar.bottom);
                    const double axis=vertical?point.y():point.x(),total=vertical?h:w;
                    const double cross=vertical?point.x():point.y();
                    const double center=vertical?(shownBar.left>0?thick*.5:w-thick*.5):(shownBar.top>0?thick*.5:h-thick*.5);
                    const double b=std::abs(cross-center),a=axis-total*.25,c=axis-total*.5,d=axis-total*.75;
                    const bool glyph=thick>=25.&&((std::abs(a)<=8.&&b<=8.-std::abs(a)*.65)||(std::abs(std::sqrt(c*c+b*b)-7.)<1.6)||(std::abs(d)<8.&&b<8.&&(std::abs(d)>5.||b>5.)));
                    const size_t off=(size_t(h-1-y)*w+x)*4;const uint8_t color=glyph?230:30;
                    pixels[off]=pixels[off+1]=pixels[off+2]=color;
                }
                if(black){const size_t i=(size_t(h-1-y)*w+x)*4;pixels[i]=pixels[i+1]=pixels[i+2]=0;}
            }
        }
        const auto writeFrame=[&](const std::filesystem::path& target){
            std::ofstream out(target,std::ios::binary);
            out<<"P6\n"<<w<<" "<<h<<"\n255\n";
            for(int y=h-1;y>=0;--y) {
                for(int x=0;x<w;++x)for(int c=0;c<3;++c)row[size_t(x)*3+c]=pixels[(size_t(y)*w+x)*4+c];
                out.write(reinterpret_cast<const char*>(row.data()),row.size());
            }
        };
        if(explicitFrame)writeFrame(path);
        if(recordFrame) {
            m_uiTestPromoAt=now;
            char name[32];std::snprintf(name,sizeof(name),"frame-%06u.ppm",m_uiTestPromoIndex++);
            writeFrame(std::filesystem::path(m_uiTestPromoDir)/name);
        }
    }

    // Real native Linux editor, not a mock layout: enter Learn by the
    // activity input queue, wait for shared startup prefetch, check visible
    // hit-target geometry and capture the exact GLES framebuffer.
    bool verifyLearnUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.splashSeconds = 0;
        m_preferences.theme = InterfaceTheme::Light;
        m_preferences.showVideo = true;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::minutes(3);
        const auto pump=[&](auto ready) {
            while(!ready()&&std::chrono::steady_clock::now()<deadline) {
                render();
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            return ready();
        };
        if(!pump([&]{return m_launchFinished && m_initError && m_homeScreen.loadedLessonCoverCount()>0;})) {
            std::fprintf(stderr,"Learn startup prefetch missing: %zu/%zu covers\n",m_homeScreen.loadedLessonCoverCount(),HomeScreen::lessonVideoCount());
            return false;
        }
        std::fprintf(stderr,"LEARN_STARTUP_PREFETCH PASS: %zu cover(s) before clicking Learn\n",m_homeScreen.loadedLessonCoverCount());
        const auto hit=std::find_if(m_buttons.begin(),m_buttons.end(),[](const auto& button){return button.action==Action::HomeHelp;});
        if(hit==m_buttons.end())return false;
        const auto center=hit->bounds.center()*m_density;
        linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,center.x(),center.y());
        linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,center.x(),center.y());
        if(m_homeScreen.tab()!=HomeScreen::Tab::Help) {
            std::fprintf(stderr,"Learn button did not open the page\n");
            return false;
        }
        if(!pump([&]{return m_homeScreen.loadedLessonCoverCount()==HomeScreen::lessonVideoCount();})) {
            std::fprintf(stderr,"Learn previews incomplete: %zu/%zu\n",m_homeScreen.loadedLessonCoverCount(),HomeScreen::lessonVideoCount());
            return false;
        }
        // Compare framebuffer pixels with the first actual downloaded JPEG,
        // not merely with a cache count or a rendered placeholder.
        const auto url=HomeScreen::videoUrl(0);
        const auto id=url.substr(url.size()-11);
        const auto bytes=linux_ui::readFile(std::filesystem::path(m_activity->internalDataPath)/"lesson-covers"/(id+".jpg"),128*1024);
        const auto expected=decodeRasterImage(bytes,640);
        if(expected.rgba.empty())return false;
        int prior=0;
        for(const auto& [scale,name]:std::array<std::pair<int,const char*>,3>{{{120,"learn-large.ppm"},{0,"learn-desktop.ppm"},{50,"learn-small.ppm"}}}) {
            setInterfaceScale(scale);
            m_uiTestCapture=(output/name).string();
            render();
            if(!std::filesystem::is_regular_file(output/name))return false;
            const auto size=m_surface.size();
            const double width=size.width()/m_density;
            const double height=size.height()/m_density-m_headerHeight;
            const bool compact=width<660.||height<520.;
            const double expectedLeft=(compact?43.+10.:76.+47.);
            const double expectedRight=width-(compact?8.:20.)-scrollRailInset;
            std::vector<RectF> firstRow;
            for(const auto& button:m_buttons)if(button.action==Action::LearnVideo) {
                if(firstRow.empty()||std::abs(button.bounds.top()-firstRow.front().top())<0.01)firstRow.push_back(button.bounds);
            }
            if(firstRow.empty()||std::abs(firstRow.front().left()-expectedLeft)>0.1||
               std::abs(firstRow.back().right()-expectedRight)>0.1||int(firstRow.size())<prior) {
                std::fprintf(stderr,"Learn grid at scale %d does not fill row: %zu cards\n",scale,firstRow.size());
                return false;
            }
            prior=int(firstRow.size());
            std::ifstream frame(output/name,std::ios::binary);
            std::string magic;int fw=0,fh=0,maximum=0;
            frame>>magic>>fw>>fh>>maximum;frame.get();
            if(magic!="P6"||fw!=size.width()||fh!=size.height()||maximum!=255)return false;
            std::vector<uint8_t> pixels(size_t(fw)*fh*3);
            if(!frame.read(reinterpret_cast<char*>(pixels.data()),pixels.size()))return false;
            const RectF cover(firstRow.front().left()*m_density,firstRow.front().top()*m_density,
                              firstRow.front().width()*m_density,firstRow.front().width()*m_density*9./16.);
            double error=0.;
            for(int y=0;y<12;++y)for(int x=0;x<12;++x) {
                const double u=(x+0.5)/12., v=(y+0.5)/12.;
                const int rx=std::clamp(int(cover.left()+u*cover.width()),0,fw-1);
                const int ry=std::clamp(int(cover.top()+v*cover.height()),0,fh-1);
                const int sx=std::clamp(int(u*expected.size.width()),0,expected.size.width()-1);
                const int sy=std::clamp(int(v*expected.size.height()),0,expected.size.height()-1);
                for(int c=0;c<3;++c)error+=std::abs(int(pixels[(size_t(ry)*fw+rx)*3+c])
                                                   -int(expected.rgba[(size_t(sy)*expected.size.width()+sx)*4+c]));
            }
            error/=12.*12.*3.;
            if(error>35.) { std::fprintf(stderr,"Learn rendered thumbnail mismatch scale=%d RGB MAE %.2f\n",scale,error);return false; }
            std::fprintf(stderr,"LEARN_GRID PASS scale=%d density=%.2f columns=%zu edge=%.2f/%.2f actual-thumbnail RGB MAE=%.2f\n",scale,m_density,firstRow.size(),firstRow.back().right(),expectedRight,error);
        }
        std::fprintf(stderr,"LEARN_GUI PASS: %zu/%zu real thumbnails, three rendered scales\n",m_homeScreen.loadedLessonCoverCount(),HomeScreen::lessonVideoCount());
        return true;
    }

    // Real Style UI after opening the bundled test score and Format menu via
    // the Activity touch queue. A fresh profile/window tests initial narrow
    // and desktop placement, common horizontal stepper, checkbox and reset.
    bool verifyStyleUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.splashSeconds=0;
        m_preferences.showVideo=false;
        m_preferences.theme=InterfaceTheme::Light;
        setInterfaceScale(0);
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(40);
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<deadline) {
            render();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError)return false;
        const auto find=[&](Action action,int argument=0)->std::optional<EditorButton> {
            const auto hit=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==action&&b.argument==argument&&b.bounds.isValid();});
            return hit==m_buttons.rend()?std::nullopt:std::optional(*hit);
        };
        const auto click=[&](Action action,int argument=0) {
            const auto hit=find(action,argument);
            if(!hit){std::fprintf(stderr,"STYLE_GUI missing target %d/%d\n",int(action),argument);return false;}
            const auto center=hit->bounds.center()*m_density;
            const auto size=m_surface.size();
            if(center.x()<0||center.y()<0||center.x()>=size.width()||center.y()>=size.height())return false;
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,center.x(),center.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,center.x(),center.y());
            render();
            return true;
        };
        render();
        if(!click(Action::Example)||!m_score.pageCount()||m_home)return false;
        if(!click(Action::Menu,int(EditorMenu::Format)))return false;
        // The animated menu emits actionable rows only once its reveal has
        // progressed; test the actual hit targets after that ordinary wait.
        for(int i=0;i<30 && !find(Action::LayoutDialog,int(LayoutDialogKind::Style));++i) {
            render();std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if(!click(Action::LayoutDialog,int(LayoutDialogKind::Style))||!m_layoutDialog)return false;
        for(int i=0;i<20;++i){render();std::this_thread::sleep_for(std::chrono::milliseconds(20));}
        constexpr int field=int(StyleField::StaffLineWidth);
        const auto minus=find(Action::LayoutAdjust,-field-1), value=find(Action::LayoutText,field), plus=find(Action::LayoutAdjust,field+1);
        if(!minus||!value||!plus||minus->bounds.right()>value->bounds.left()||value->bounds.right()>plus->bounds.left()
           ||minus->bounds.top()!=plus->bounds.top()||minus->bounds.height()!=plus->bounds.height()
           ||minus->title!=uiText(u"Decrease")||plus->title!=uiText(u"Increase")) {
            std::fprintf(stderr,"STYLE_GUI noncanonical or missing Staff line width controls\n");return false;
        }
        auto capture=[&](const char* name){
            m_uiTestCapture=(output/name).string();render();
            return std::filesystem::is_regular_file(output/name);
        };
        if(!capture("style-default.ppm"))return false;
        const auto before=m_layoutDialog->textValue(field);
        const auto original=m_score.layoutStyle()[field].number;
        if(!click(Action::LayoutAdjust,field+1)||m_layoutDialog->textValue(field)==before)return false;
        const auto incremented=m_layoutDialog->textValue(field);
        if(m_score.layoutStyle()[field].number!=original)return false; // draft, not applied yet
        if(!capture("style-incremented.ppm"))return false;
        if(!click(Action::LayoutAdjust,-field-1)||m_layoutDialog->textValue(field)!=before)return false;
        if(!click(Action::LayoutAdjust,field+1)||m_layoutDialog->textValue(field)!=incremented)return false;
        if(!click(Action::LayoutReset,field+1))return false;
        const auto defaults=m_score.layoutStyle(true)[field].number;
        constexpr int checkbox=int(StyleField::ConcertPitch);
        const auto priorCheck=m_score.layoutStyle()[checkbox].number;
        if(!click(Action::LayoutPick,checkbox))return false;
        if(!capture("style-reset-checkbox.ppm"))return false;
        if(!click(Action::LayoutApply,0)||m_layoutDialog)return false;
        const auto actual=m_score.layoutStyle();
        if(std::abs(actual[field].number-defaults)>1e-8||actual[checkbox].number==priorCheck)return false;
        const auto size=m_surface.size();
        std::fprintf(stderr,"STYLE_GUI PASS %dx%d: horizontal stepper %s -> %s -> %s; row reset applied %.4f; checkbox toggled %.0f -> %.0f\n",
                     size.width(),size.height(),before.toStdString().c_str(),incremented.toStdString().c_str(),before.toStdString().c_str(),
                     actual[field].number,priorCheck,actual[checkbox].number);
        // The hamburger remains present at desktop and narrow widths, no
        // quick Save slot; actual translated window opens after RU switch.
        const auto header=[&](Action action){
            return std::any_of(m_buttons.begin(),m_buttons.end(),[&](const auto& b){return b.action==action&&b.bounds.top()<m_headerHeight;});
        };
        if(header(Action::Save)||!header(Action::WindowOverview)) {
            std::fprintf(stderr,"HEADER_GUI unexpected Save or missing Windows button\n");return false;
        }
        if(!capture("header-no-save.ppm")||!applyLanguage(InterfaceLanguage::Russian))return false;
        render();
        if(header(Action::Save)||!header(Action::WindowOverview)||!click(Action::WindowOverview)||!m_windowOverview)return false;
        for(int i=0;i<20;++i){render();std::this_thread::sleep_for(std::chrono::milliseconds(20));}
        if(!capture("window-overview-ru.ppm")||!click(Action::WindowOverviewClose)||m_windowOverview)return false;
        std::fprintf(stderr,"HEADER_GUI PASS %dx%d: no quick Save; actual Windows button and localized overview opened/closed\n",size.width(),size.height());
        return true;
    }

    // Actual export dialog drawing and pointer input, not a mock layout.
    bool verifyExportUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.splashSeconds=0;m_preferences.showVideo=false;
        m_preferences.disableAnimations=true;m_preferences.theme=InterfaceTheme::Light;
        applyMotionPreference();applyLanguage(InterfaceLanguage::English);setInterfaceScale(0);
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<deadline) {
            render();std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError)return false;
        const auto find=[&](Action action,int arg=0)->std::optional<EditorButton> {
            const auto it=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){
                return b.action==action&&b.argument==arg&&b.bounds.isValid();});
            return it==m_buttons.rend()?std::nullopt:std::optional(*it);
        };
        const auto tap=[&](PointF logical) {
            const auto p=logical*m_density;
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,p.x(),p.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,p.x(),p.y());render();
        };
        const auto click=[&](Action a,int arg=0) {
            const auto b=find(a,arg);if(!b)return false;tap(b->bounds.center());return true;
        };
        const auto capture=[&](const char* name) {
            m_uiTestCapture=(output/name).string();render();
            return std::filesystem::is_regular_file(output/name);
        };
        render();if(m_home&&!click(Action::Example))return false;
        if(!m_score.pageCount())return false;
        if(std::getenv("MUSE_VERIFY_IME")){
            const auto baselinePan=m_pan;
            const auto baselineCanvas=m_scoreCanvas;
            const size_t baselinePage=m_page;
            const auto size=m_surface.size();
            const int covered=int(size.height()*.55);
            const auto visible=(size.height()-covered)/m_density;
            // Real shared text-entry paint/hit path, with an injected Android
            // inset in the Linux fixture. No fake Android keyboard UI.
            openTextEntry(TextPurpose::ExportResolution,u"300");
            m_imeActive=true;
            render();
            if(!capture("ime-before.ppm"))return false;
            onImeOcclusion(covered);render();
            const auto field=find(Action::TextAndroidKeyboard),done=find(Action::TextConfirm);
            if(!field||!done||m_imePan<=0.||m_scoreCanvas!=baselineCanvas
                ||field->bounds.bottom()-m_imePan>visible||done->bounds.bottom()-m_imePan>visible
                ||field->bounds.top()-m_imePan<0.||!capture("ime-modal-shifted.ppm"))return false;
            const auto physical=PointF(done->bounds.center().x()*m_density,(done->bounds.center().y()-m_imePan)*m_density);
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,physical.x(),physical.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,physical.x(),physical.y());
            if(m_textPurpose!=TextPurpose::None)return false;
            onImeOcclusion(0);render();
            if(m_imePan!=0.||m_pan!=baselinePan||m_page!=baselinePage||m_scoreCanvas!=baselineCanvas
                ||!capture("ime-restored.ppm"))return false;
            const auto pageSize=m_score.pageSize(m_page);
            if(!m_score.selectItem(m_page,PointF(pageSize.width()/2.,pageSize.height()/2.),
                                   std::max(pageSize.width(),pageSize.height()),true)
                ||!m_score.beginScoreText(ScoreTextKind::Lyrics))return false;
            m_imeActive=true;m_inlineImeRestored=false;
            m_imePendingScoreRestore=ImeScoreRestore{m_pan,m_page,m_updateVisiblePage};
            onImeOcclusion(covered);render();
            const auto text=m_score.scoreTextPosition();
            const auto doneInline=find(Action::InlineDone);
            if(!text||!doneInline||std::abs(doneInline->bounds.top()-m_imePan-3.)>1.)
                return false;
            const auto offset=pageOffset(text->page,pageScale());
            const double caretBottom=offset.y()+text->caret.bottom()*pageScale()-m_imePan;
            if(caretBottom>visible+1.||!capture("ime-inline-shifted.ppm"))return false;
            onImeOcclusion(0);render();
            if(m_imePan!=0.||m_pan!=baselinePan||m_page!=baselinePage||!m_inlineImeRestored)return false;
            m_score.finishScoreText(false);closeAndroidKeyboard();render();
            std::fprintf(stderr,"IME_VIEWPORT_GUI PASS: modal + inline, physical hit, saved workspace restored\n");
        }
        m_exportFormat=ExportFormat::Pdf;activate(Action::Export);render();
        if(!m_exportOpen||!capture("export-pdf.ppm"))return false;
        const auto before=m_exportPdfDpi;
        if(!click(Action::ExportDpi,1)||m_exportPdfDpi!=before+1)return false;
        if(!click(Action::ExportDpi,-1)||m_exportPdfDpi!=before)return false;
        if(!click(Action::ExportPdfCombined,1)||!m_exportPdfCombined)return false;
        if(!click(Action::ExportPdfCombined,0)||m_exportPdfCombined)return false;
        const auto prior=m_exportSettingsScroll;
        if(!click(Action::ExportPicker,int(ExportPicker::Format))
            ||m_exportPicker!=ExportPicker::Format||m_exportSettingsScroll!=prior
            ||!m_exportPickerViewport.isValid()||!capture("export-formats.ppm"))return false;
        if(listAt(m_exportPickerViewport.center()).area!=ListArea::ExportPicker)return false;
        // Scroll the actual popup, never the underlying options viewport.
        m_list=listAt(m_exportPickerViewport.center());
        applyListScroll(PointF(0.,900.));render();m_list={};
        if(m_exportSettingsScroll!=prior||!click(Action::ExportFormat,int(ExportFormat::CompressedMusicXml)))return false;
        if(m_exportPicker!=ExportPicker::None||m_exportFormat!=ExportFormat::CompressedMusicXml)return false;
        if(!click(Action::ExportPicker,int(ExportPicker::MusicXmlType))||!capture("export-xml-types.ppm"))return false;
        if(!click(Action::ExportFormat,int(ExportFormat::LegacyMusicXml))
            ||m_exportFormat!=ExportFormat::LegacyMusicXml||m_exportPicker!=ExportPicker::None)return false;
        if(!click(Action::ExportPicker,int(ExportPicker::Format)))return false;
        tap(PointF(2.,2.));
        if(!m_exportOpen||m_exportPicker!=ExportPicker::None||m_exportFormat!=ExportFormat::LegacyMusicXml)return false;
        if(!click(Action::ExportPicker,int(ExportPicker::Format)))return false;
        // Opening focuses current selection, so scroll back to the first format.
        m_list=listAt(m_exportPickerViewport.center());applyListScroll(PointF(0.,-900.));render();m_list={};
        if(!click(Action::ExportFormat,int(ExportFormat::Pdf)))return false;
        m_list=listAt(m_exportSettingsViewport.center());applyListScroll(PointF(0.,900.));render();m_list={};
        if(!find(Action::ExportPageRange)||!capture("export-page-range.ppm"))return false;
        if(!click(Action::ExportCancel)||m_exportOpen)return false;
        // Optional isolated real encoder regression using a supplied local test SoundFont.
        if (const char* bank = std::getenv("MUSE_EXPORT_BATCH_TEST_BANK"); bank && *bank) {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(bank,ec)) return false;
            if (!std::filesystem::equivalent(bank,bankPath(),ec)) {
                ec.clear();
                std::filesystem::copy_file(bank,bankPath(),std::filesystem::copy_options::none,ec);
                if (ec) return false;
            }
            m_preferences.useBank=true;
            const auto& catalog=instrumentCatalog();
            const auto violin=std::find_if(catalog.begin(),catalog.end(),[](const auto& entry){return entry.identifier=="violin";});
            const auto flute=std::find_if(catalog.begin(),catalog.end(),[](const auto& entry){return entry.identifier=="flute";});
            if(violin==catalog.end()||flute==catalog.end()) return false;
            const std::array chosen{size_t(violin-catalog.begin()),size_t(flute-catalog.begin())};
            if(!m_score.newScoreFromInstruments(chosen,{.measures=1})||!m_score.createParts()) return false;
            for(size_t part=0;part<2;++part) {
                if(!m_score.switchPart(part)||!m_score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME,0)) return false;
                m_score.enterNote(int(part),false,0);m_score.endNoteInput();
            }
            if(!m_score.closePartTab(0)||m_score.activePart()!=1) return false;
            m_exportFormat=ExportFormat::Wave;activate(Action::Export);render();
            if(!click(Action::ExportSelectAll,1)||m_exportSelectedScores.size()!=3||!capture("export-audio-parts.ppm"))return false;
            const auto batch=output/"audio-parts";
            std::filesystem::create_directories(batch);
            const auto mainName=exportFilename(0,".wav");
            // Deliberately pre-existing file: the real batch must not overwrite it.
            {std::ofstream sentinel(batch/mainName);sentinel<<"keep";}
            m_quality.rate=32000;m_quality.bits=16;
            exportScore({batch.string(),true});
            if(!m_audioExport||m_audioExport->totalParts!=3||m_score.activePart()!=1||m_score.isPartTabOpen(0))return false;
            const auto timeout=std::chrono::steady_clock::now()+std::chrono::seconds(90);
            while(m_audioExport->status==AudioExportJob::Status::Running&&std::chrono::steady_clock::now()<timeout)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if(m_audioExport->status!=AudioExportJob::Status::Saved||m_audioExport->completedParts!=3||m_audioExport->progress!=100)return false;
            finishAudioExport();
            if(std::filesystem::file_size(batch/mainName)!=4) return false;
            std::vector<std::filesystem::path> rendered;
            for(const auto& item:std::filesystem::directory_iterator(batch)) {
                if(item.path().filename()==mainName)continue;
                std::ifstream in(item.path(),std::ios::binary);char riff[4];in.read(riff,4);
                if(in.gcount()!=4||std::string(riff,4)!="RIFF"||item.file_size()<1000)return false;
                rendered.push_back(item.path());
            }
            if(rendered.size()!=3)return false;
            std::fprintf(stderr,"AUDIO_BATCH_GUI PASS: main and 2 actual part WAVs, restored closed tab/active part, progress 100, preserved prior file\n");
            if(std::getenv("MUSE_EXPORT_VIDEO_TEST")){
                if(!exportFormatAvailable(ExportFormat::Mp4))return false;
                m_exportFormat=ExportFormat::Mp4;activate(Action::Export);render();
                if(!click(Action::ExportPicker,int(ExportPicker::VideoResolution))||!capture("export-video-resolutions.ppm"))return false;
                if(!click(Action::ExportVideoResolution,1080))return false;
                if(!capture("export-video-settings.ppm"))return false;
                if(!find(Action::ExportVideoViewMode,2)){
                    m_list=listAt(m_exportSettingsViewport.center());applyListScroll(PointF(0.,900.));render();m_list={};
                }
                if(!click(Action::ExportVideoViewMode,2)||m_exportVideoMode!=2||!capture("export-video-width-mode.ppm"))return false;
                m_exportSelectedScores={1};
                const auto before=m_score.exportMusicXml();
                const bool tabWasOpen=m_score.isPartTabOpen(0);
                for(int mode:{0,1,2}){
                    m_exportVideoMode=mode;
                    const auto movie=output/(mode==2?"score-width.mp4":mode==1?"score-reflow.mp4":"score-page.mp4");
                    std::filesystem::remove(movie,ec);
                    exportScore({movie.string(),false});
                    if(!m_videoExport||m_videoExport->waitingSounds)return false;
                    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(180);
                    while(!m_videoExport->worker.joinable() && m_videoExport->status==VideoExportJob::Status::Running
                          && std::chrono::steady_clock::now()<until){
                        advanceVideoExport();
                        if(!m_videoExport)return false;
                    }
                    if(!m_videoExport->worker.joinable())return false;
                    while(m_videoExport->status==VideoExportJob::Status::Running&&std::chrono::steady_clock::now()<until)
                        std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    if(m_videoExport->status!=VideoExportJob::Status::Saved||m_videoExport->progress!=100)return false;
                    advanceVideoExport();
                    if(!std::filesystem::is_regular_file(movie,ec)||std::filesystem::file_size(movie,ec)<1000
                        ||m_score.activePart()!=1||m_score.isPartTabOpen(0)!=tabWasOpen||m_score.exportMusicXml()!=before)return false;
                }
                std::fprintf(stderr,"MP4_GUI PASS: actual 1080p score pages/reflow/full-width camera, AAC + H264, original score unchanged\n");
            }
        }
        std::fprintf(stderr,"EXPORT_GUI PASS: actual format and subtype popup, independent scroll, outside dismissal, PDF unit choices/DPI, page range\n");
        return true;
    }

    // Actual native mixer controls and GLES framebuffer, not generated mockups.
    bool verifyNativeFxUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.splashSeconds=0;
        m_preferences.showVideo=false;
        m_preferences.disableAnimations=true;
        m_preferences.theme=InterfaceTheme::Light;
        applyMotionPreference();
        applyLanguage(InterfaceLanguage::English);
        setInterfaceScale(0);
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<deadline) {
            render();std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError)return false;
        const auto find=[&](Action action,int argument=0)->std::optional<EditorButton> {
            const auto hit=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==action&&b.argument==argument&&b.bounds.isValid();});
            return hit==m_buttons.rend()?std::nullopt:std::optional(*hit);
        };
        const auto click=[&](Action action,int arg=0) {
            const auto hit=find(action,arg);if(!hit)return false;
            const auto center=hit->bounds.center()*m_density;
            const auto size=m_surface.size();
            if(center.x()<0||center.y()<0||center.x()>=size.width()||center.y()>=size.height())return false;
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,center.x(),center.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,center.x(),center.y());
            render();return true;
        };
        render();
        if(m_home) {if(!click(Action::Example))return false;}
        if(!m_score.pageCount())return false;
        if(!panelOpen(Panel::Mixer))activate(Action::Mixer,0);
        render();
        if(m_mixerTracks.empty()||!m_mixerScore)return false;
        const char* names[] {"reverb","equalizer","compressor","limiter","chorus","delay"};
        const char* modes[] {"novice","amateur","professional"};
        const std::array effects{MixerFx::Reverb,MixerFx::Equalizer,MixerFx::Compressor,MixerFx::Limiter,MixerFx::Chorus,MixerFx::Delay};
        m_mixerView.track=0;m_mixerView.slot=0;
        const auto choices=m_mixerView.choices(Menu::MixerNative,*m_mixerScore,m_mixerSettings,m_mixerTracks);
        if(choices.size()!=nativeMixerEffects.size())return false;
        for(size_t n=0;n<effects.size();++n) {
            const auto effect=effects[n];
            if(n&&(choices[n-1].action!=Action::MixerEffect||choices[n-1].argument!=int(effect)))return false;
            activate(Action::MixerEffect,int(effect));
            if(m_mixerTracks[0].fx[0]!=effect)return false;
            activate(Action::MixerReverbOpen,0);render();
            if(!m_reverbOpen||m_reverbTrack!=0||m_reverbSlot!=0)return false;
            for(int mode=0;mode<3;++mode) {
                if(!click(Action::MixerFxMode,mode)||m_preferences.effectMode!=mode)return false;
                const auto params=effectParameters();
                const auto expected=visibleEffectParameters(nativeFxKind(effect),EffectMode(mode),params.size());
                size_t visible=0;
                for(size_t i=0;i<params.size();++i)if(find(Action::MixerFxKnob,int(i))) {
                    if(std::find(expected.begin(),expected.end(),i)==expected.end())return false;
                    ++visible;
                }
                if(!visible||visible>expected.size())return false;
                const auto path=output/(std::string(names[n])+"-"+modes[mode]+".ppm");
                m_uiTestCapture=path.string();render();
                if(!std::filesystem::is_regular_file(path))return false;
                if(visible<expected.size()) {
                    // Capture every scrolled page with one overlapping row,
                    // rather than omitting middle controls of long effects.
                    for(int page=2;page<20;++page) {
                        const double before=m_reverbScroll;
                        m_reverbScroll+=std::max(effectKnobCellHeight,m_reverbViewport.height()-effectKnobCellHeight);
                        render();
                        if(m_reverbScroll<=before+.1)break;
                        const auto more=output/(std::string(names[n])+"-"+modes[mode]+"-page"+std::to_string(page)+".ppm");
                        m_uiTestCapture=more.string();render();
                        if(!std::filesystem::is_regular_file(more))return false;
                    }
                    m_reverbScroll=0.;render();
                }
            }
            const auto original=effectParameters();
            if(original.size()<2)return false;
            const auto drag=[&](size_t index) {
                const auto hit=find(Action::MixerFxKnob,int(index));if(!hit)return false;
                const auto before=effectParameters()[index];
                const PointF c=hit->bounds.center()*m_density;
                const double dy=before.value<before.high? -45.*m_density:45.*m_density;
                linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,c.x(),c.y());
                linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_MOVE,c.x(),c.y()+dy);
                linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,c.x(),c.y()+dy);
                render();return effectParameters()[index].value!=before.value;
            };
            if(find(Action::MixerReverbReset))return false; // every effect starts at its default
            if(!drag(0)||!drag(1)||!find(Action::MixerReverbReset))return false;
            const auto resetActive=output/(std::string(names[n])+"-reset-active.ppm");
            m_uiTestCapture=resetActive.string();render();
            if(!std::filesystem::is_regular_file(resetActive))return false;
            const auto other=effectParameters()[1].value;
            const auto hit=find(Action::MixerFxKnob,0);if(!hit)return false;
            const auto c=hit->bounds.center()*m_density;
            // Two genuine taps, no intermediate synthetic assignment.
            for(int i=0;i<2;++i) {
                linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,c.x(),c.y());
                linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,c.x(),c.y());
            }
            render();
            if(std::abs(effectParameters()[0].value-original[0].initial)>1e-5||effectParameters()[1].value!=other)return false;
            if(!click(Action::MixerReverbReset))return false;
            const auto reset=effectParameters();
            for(size_t i=0;i<reset.size();++i)if(std::abs(reset[i].value-reset[i].initial)>1e-5)return false;
            if(find(Action::MixerReverbReset))return false;
            if(!click(Action::MixerReverbClose)||m_reverbOpen)return false;
            std::fprintf(stderr,"NATIVE_FX_GUI PASS %s: three actual modes, %zu real knobs, drag + independent double-tap reset, framebuffer\n",names[n],original.size());
        }
        return true;
    }

    // Real touchscreen TAB input through the native Activity, captured from
    // the actual GLES framebuffer. All music here is a synthetic test.
    bool verifyGuitarUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.showVideo=false;
        m_preferences.disableAnimations=true;
        m_preferences.outlineWindowDrag=false;
        applyMotionPreference();
        m_preferences.language=InterfaceLanguage::English;
        applyLanguage(InterfaceLanguage::English);
        m_preferences.theme=InterfaceTheme::Light;
        setInterfaceScale(0);
        const auto ready=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        m_preferences.splashSeconds=0;
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<ready) {
            render();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError) return false;
        const ByteArray fixture(R"xml(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60"><Score><Part>
<Staff><StaffType group="tablature"><name>tab6StrSimple</name><lines>6</lines><stemless>1</stemless></StaffType></Staff>
<trackName>Guitar</trackName><Instrument id="classical-guitar"><trackName>Guitar</trackName>
<StringData><frets>24</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData><Channel><program value="24"/></Channel>
</Instrument></Part><Staff id="1"><Measure><voice>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc><fret>0</fret><string>0</string></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots></Rest>
</voice></Measure></Staff></Score></museScore>)xml");
        if(!m_score.openScore("touch-guitar-fixture.mscx", fixture)) return false;
        resetDocumentView(false);
        m_editEnabled=true;
        m_toolbarItems=defaultNoteToolbar;
        m_toolbarScroll=0.;
        PanelPlacements placements{};
        placements[panelIndex(Panel::NoteInput)]={true,DockEdge::Top,.5,.5,0.,0.,1};
        m_deck.restore(placements);
        render();
        const auto find=[&](Action a,int arg=0)->std::optional<EditorButton>{
            const auto b=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==a&&b.argument==arg&&b.bounds.isValid();});
            return b==m_buttons.rend()?std::nullopt:std::optional(*b);
        };
        const auto click=[&](Action a,int arg=0){
            const auto b=find(a,arg);
            if(!b) {
                std::fprintf(stderr,"GUITAR_UI missing rendered action %d arg %d\n",int(a),arg);return false;
            }
            const auto p=b->bounds.center()*m_density;
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,p.x(),p.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,p.x(),p.y());
            render();
            return true;
        };
        const auto capture=[&](const char* name) {
            m_uiTestCapture=(output/name).string();render();
            return std::filesystem::is_regular_file(output/name);
        };
        const auto stateMatches=[&](int str,int fret) {
            const auto state=m_score.tabInput();
            return state&&state->strings==6&&state->string==str&&state->maxFret==24&&state->currentFret==fret;
        };
        if(!click(Action::NoteInput,int(NoteEntryMethod::BY_NOTE_NAME))
            ||!stateMatches(0,0)||!capture("guitar-toolbar.ppm")) return false;
        if(!click(Action::TabFret,-1)||m_editPanel!=EditPanel::TabFrets
            ||!find(Action::TabFret,0)||!find(Action::TabFret,24)
            ||find(Action::TabFret,25)||!capture("guitar-fret-picker.ppm")) return false;
        if(!click(Action::TabFret,12)||m_editPanel||!stateMatches(0,12)
            ||!capture("guitar-fret-12.ppm")) return false;
        if(!click(Action::TabFret,-1)||!click(Action::TabFret,3)||!stateMatches(0,3)) return false;
        if(!click(Action::TabString,1)||!stateMatches(1,-1)||!click(Action::TabFret,-1)
            ||!click(Action::TabFret,2)||!stateMatches(1,2)||!capture("guitar-chord.ppm")) return false;
        const auto pitches=m_score.noteEvents();
        if(!std::any_of(pitches.begin(),pitches.end(),[](const auto& event){return event.pitch==67;})
            ||!std::any_of(pitches.begin(),pitches.end(),[](const auto& event){return event.pitch==61;})) return false;
        const auto* before=m_score.inputState()->segment();
        if(!click(Action::TabAdvance)||m_score.inputState()->segment()==before
            ||!capture("guitar-cursor-next.ppm")) return false;
        std::fprintf(stderr,"GUITAR_UI PASS: 25 frets, full-fret 12 to 3, second string chord 67/61, cursor advance; actual Activity touch and GLES screenshots\n");
        return true;
    }

    // Physical notch shape synthesized for the Linux harness; the real
    // preference controls, viewport, hit routing and GLES renderer execute.
    bool verifyCutoutUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.showVideo=false;m_preferences.disableAnimations=true;
        m_preferences.outlineWindowDrag=false;m_preferences.language=InterfaceLanguage::English;
        m_preferences.theme=InterfaceTheme::Light;applyLanguage(InterfaceLanguage::English);
        applyMotionPreference();setInterfaceScale(100);
        const std::string setupShape=std::getenv("MUSE_CUTOUT_SHAPE")?std::getenv("MUSE_CUTOUT_SHAPE"):"";
        if(setupShape.starts_with("splash-")){
            const auto screen=m_surface.size();
            const RectF full(0,0,screen.width(),screen.height());
            const bool right=setupShape.ends_with("right");
            const RectF camera(right?full.width()-85.:0.,full.height()*.34,85.,155.);
            const bool decorative=setupShape.find("decorative")!=std::string::npos;
            const auto safe=full.adjusted(right?0.:85.,0.,right?-85.:0.,0.);
            const auto pieces=fixtureCutoutContour("teardrop",right?"right":"left",camera);
            m_fixtureCutout=FixtureCutout{"contour-teardrop-"+std::string(right?"right":"left"),safe,pieces};
            m_preferences.cutoutMode=decorative?1:0;
            m_preferences.splashSeconds=12;m_preferences.disableAnimations=false;applyMotionPreference();
            m_splashDepartRequested=false;m_splashLastInput=windowClock();
            auto capture=[&](const char* name){m_uiTestCapture=(output/name).string();render();return std::filesystem::is_regular_file(output/name);};
            if(!capture("splash-first.ppm"))return false;
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
            while(!m_launchFinished&&(!m_engravingStarted||m_splashScene.t<2.15f||windowClock()-m_startupReadyAt<360.)&&std::chrono::steady_clock::now()<deadline){
                m_splashLastInput=windowClock();render();std::this_thread::sleep_for(std::chrono::milliseconds(12));
            }
            if(m_launchFinished||!m_engravingStarted||!m_initError||!m_splashForegroundReady||!capture("splash-ready.ppm"))return false;
            if(m_cutoutViewport!=(decorative?safe:full))return false;
            const auto& plan=m_splashForeground;
            for(const auto& box:{plan.layout.logo,plan.layout.creditBox,plan.layout.progress,plan.layout.web,plan.layout.github})
                for(const auto& cut:pieces)if(cutoutOverlap(plan.physical(box),cut))return false;
            const auto link=plan.physical(plan.layout.web).center();
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,link.x(),link.y());
            if(!m_splashPress||m_splashPress->target!=2)return false;
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_CANCEL,link.x(),link.y());
            if(m_splashPress)return false;
            std::fprintf(stderr,"SPLASH_CUTOUT %s actual startup frames, foreground safe, real adapted link hit without navigation PASS\n",setupShape.c_str());
            return true;
        }
        m_preferences.splashSeconds=0;
        const auto ready=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<ready){
            render();std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError)return false;
        auto find=[&](Action a,int arg=0)->std::optional<EditorButton>{
            const auto b=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==a&&b.argument==arg&&b.bounds.isValid();});
            return b==m_buttons.rend()?std::nullopt:std::optional(*b);
        };
        auto click=[&](Action a,int arg=0){
            auto b=find(a,arg);if(!b)return false;
            const auto density=m_preferencesOpen?m_preferencesDensity:m_density;
            const auto p=b->bounds.center()*density+m_cutoutViewport.topLeft();
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_DOWN,p.x(),p.y());
            linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_UP,p.x(),p.y());render();return true;
        };
        auto capture=[&](const std::string& name){
            m_uiTestCapture=(output/name).string();render();
            return std::filesystem::is_regular_file(output/name);
        };
        render();
        if(!m_score.pageCount()&&!click(Action::Example))return false;
        if(m_home||!m_score.pageCount())return false;
        const auto size=m_surface.size();const RectF full(0.,0.,size.width(),size.height());
        const double w=full.width(),h=full.height();
        const std::string shape=std::getenv("MUSE_CUTOUT_SHAPE")?std::getenv("MUSE_CUTOUT_SHAPE"):"portrait-center";
        if(shape=="tabs-top"){
            m_preferences.cutoutMode=0;m_preferences.disableAnimations=false;applyMotionPreference();
            if(m_score.partNames().size()<2&&!m_score.createParts())return false;
            m_score.openAllParts();m_deck.restore(PanelPlacements{});m_partTabScroll=0.;render();
            std::map<int,RectF> baseline;
            for(const auto& hit:m_buttons)if(hit.action==Action::PartOpen&&hit.bounds.isValid())baseline[hit.argument]=hit.bounds;
            if(baseline.size()<3)return false;
            size_t preserved=0,shifted=0,visible=0;
            for(int i=0;i<32;++i){
                const double t=double(i)/31.,length=106.+60.*std::sin(t*3.14159265),depth=95.;
                const RectF camera(t*(w-length),0.,length,depth);
                m_fixtureCutout=FixtureCutout{shape,full,{camera}};
                char file[48];std::snprintf(file,sizeof(file),"frame-%03d.ppm",i);
                if(!capture(file)||m_cutoutViewport!=full)return false;
                for(const auto& hit:m_buttons)if(hit.action==Action::PartOpen&&hit.bounds.isValid()&&baseline.contains(hit.argument)){
                    ++visible;
                    const auto old=baseline[hit.argument];
                    const auto physical=RectF(old.left(),old.top(),old.width()+25.,old.height()).scaled(SizeF(m_density,m_density));
                    if(!physical.intersects(camera.padded(5.))){
                        if(hit.bounds!=old)return false;
                        ++preserved;
                    }else if(hit.bounds!=old)++shifted;
                }
            }
            m_fixtureCutout=FixtureCutout{shape,full,{}};
            render();if(!click(Action::PartOpen,0)||m_score.activePart()!=size_t(0))return false;
            std::fprintf(stderr,"CUTOUT_TAB multiple=%zu visible=%zu unchanged=%zu moved=%zu real part switch PASS\n",baseline.size(),visible,preserved,shifted);
            return preserved&&shifted;
        }
        if(shape.starts_with("instant-bars-")||shape.starts_with("back-gesture-")){
            const bool back=shape.starts_with("back-gesture-");
            const bool left=shape.ends_with("left"),right=shape.ends_with("right"),top=shape.ends_with("top"),vertical=left||right;
            m_preferences.cutoutMode=0;m_preferences.disableAnimations=false;applyMotionPreference();
            PanelPlacements panels{};
            const double lw=w/m_density,lh=h/m_density;
            panels[panelIndex(Panel::Palettes)]={true,DockEdge::None,0.,110.,300.,lh-150.,4,true};
            panels[panelIndex(Panel::Properties)]={true,DockEdge::None,lw-302.,110.,302.,230.,3,true};
            m_deck.restore(panels);render();std::this_thread::sleep_for(std::chrono::milliseconds(260));render();
            const RectF camera=vertical?RectF(left?0.:w-65.,h*.42,65.,80.):RectF(w*.48,0.,110.,46.);
            m_fixtureCutout=FixtureCutout{shape,full,{camera}};
            auto report=[&](int extent){onSystemBarInsets(int(w),int(h),left?extent:0,top?extent:0,right?extent:0,vertical||top?0:extent,0);};
            auto currentExtent=[&](){return int(std::lround(left?m_cutoutViewport.left():right?w-m_cutoutViewport.right():top?m_cutoutViewport.top():h-m_cutoutViewport.bottom()));};
            report(0);render();
            const auto paletteBaseline=m_deck.bounds(Panel::Palettes),propertiesBaseline=m_deck.bounds(Panel::Properties);
            const auto sameRect=[](const RectF& a,const RectF& b){return std::abs(a.left()-b.left())<.01&&std::abs(a.top()-b.top())<.01&&std::abs(a.width()-b.width())<.01&&std::abs(a.height()-b.height())<.01;};
            auto windows=[&](int e){SizeF scale(vertical?(w-e)/w:1.,vertical?1.:(h-e)/h);return sameRect(m_deck.bounds(Panel::Palettes),paletteBaseline.scaled(scale))&&sameRect(m_deck.bounds(Panel::Properties),propertiesBaseline.scaled(scale));};
            const int maximum=back?110:vertical?86:62;
            size_t intermediate=0;int previous=0;
            auto frame=[&](int i){
                char name[48];std::snprintf(name,sizeof(name),"frame-%03d.ppm",i);
                if(!capture(name))return false;
                const int e=currentExtent();
                if(!windows(e)||m_adaptiveCutoutBounds.size()!=1||m_adaptiveCutoutBounds.front()!=camera)return false;
                if(e>0&&e<maximum)++intermediate;
                if(i<16&&e<previous)return false;
                if(i>=16&&e>previous)return false;
                previous=e;return true;
            };
            // Only one real OEM callback for show, one for hide. No
            // fabricated intermediate input events. The native animation
            // controller itself produces the continuous sequence.
            if(back)onBackGestureInsets(int(w),int(h),left?0:1,65,45,1.f,true);
            else report(maximum);
            for(int i=0;i<16;++i){if(!frame(i))return false;std::this_thread::sleep_for(std::chrono::milliseconds(16));}
            render();if(currentExtent()!=maximum||!windows(maximum))return false;
            if(back)onBackGestureInsets(0,0,-1,0,0,0.f,false);else report(0);
            for(int i=16;i<32;++i){if(!frame(i))return false;std::this_thread::sleep_for(std::chrono::milliseconds(16));}
            render();if(m_cutoutViewport!=full||!windows(0)||intermediate<3)return false;
            m_preferences.disableAnimations=true;applyMotionPreference();
            if(back)onBackGestureInsets(int(w),int(h),left?0:1,65,45,.2f,true);else report(maximum);
            render();if(currentExtent()!=maximum||!windows(maximum))return false;
            if(back)onBackGestureInsets(0,0,-1,0,0,0.f,false);else report(0);
            render();if(m_cutoutViewport!=full||!windows(0))return false;
            if(back){if(!onPredictiveBackInvoked()||!m_home)return false;render();}
            std::fprintf(stderr,"SYSTEM_INSET_FALLBACK %s 32 frames %zu intermediate, windows exact, reduced motion and restoration PASS\n",shape.c_str(),intermediate);
            return true;
        }
        if(shape.starts_with("bars-")){
            const bool left=shape.ends_with("left"),right=shape.ends_with("right"),vertical=left||right;
            m_preferences.cutoutMode=0;m_preferences.disableAnimations=false;applyMotionPreference();
            PanelPlacements panels{};
            const double lw=w/m_density,lh=h/m_density;
            panels[panelIndex(Panel::Palettes)]={true,DockEdge::None,0.,110.,300.,lh-150.,4,true};
            panels[panelIndex(Panel::Properties)]={true,DockEdge::None,lw-302.,110.,302.,230.,3,true};
            m_deck.restore(panels);render();std::this_thread::sleep_for(std::chrono::milliseconds(260));render();
            const RectF camera=vertical?RectF(left?0.:w-65.,h*.09,65.,80.):RectF(w*.48,0.,110.,46.);
            m_fixtureCutout=FixtureCutout{shape,full,{camera}};
            const int maximum=vertical?86:62;
            auto report=[&](int extent,int phase){onSystemBarInsets(int(w),int(h),left?extent:0,0,right?extent:0,vertical?0:extent,phase);};
            auto expected=[&](int extent){return full.adjusted(left?extent:0,0,right?-extent:0,vertical?0:-extent);};
            report(0,0);render();
            const auto paletteBaseline=m_deck.bounds(Panel::Palettes),propertiesBaseline=m_deck.bounds(Panel::Properties);
            const auto sameRect=[](const RectF& a,const RectF& b){return std::abs(a.left()-b.left())<.01&&std::abs(a.top()-b.top())<.01&&std::abs(a.width()-b.width())<.01&&std::abs(a.height()-b.height())<.01;};
            const auto checkWindows=[&](int extent){
                const SizeF scale(vertical?(w-extent)/w:1.,vertical?1.:(h-extent)/h);
                return sameRect(m_deck.bounds(Panel::Palettes),paletteBaseline.scaled(scale))&&sameRect(m_deck.bounds(Panel::Properties),propertiesBaseline.scaled(scale));
            };
            report(maximum,2);
            for(int i=0;i<33;++i){
                const double t=i<=16?double(i)/16.:double(32-i)/16.;
                const int extent=int(std::lround(maximum*t*t*(3.-2.*t)));
                if(i==17)report(0,2);
                report(extent,1);
                char file[48];std::snprintf(file,sizeof(file),"frame-%03d.ppm",i);
                if(!capture(file)||m_cutoutViewport!=expected(extent)||!checkWindows(extent)){std::fprintf(stderr,"SYSTEM_BARS window mismatch frame=%d extent=%d\n",i,extent);return false;}
                if(m_adaptiveCutoutBounds.size()!=1||m_adaptiveCutoutBounds.front()!=camera)return false;
                if(!find(Action::Preferences))return false;
            }
            report(0,0);render();if(m_cutoutViewport!=full||!checkWindows(0))return false;
            m_preferences.disableAnimations=true;applyMotionPreference();
            report(maximum,2);render();if(m_cutoutViewport!=expected(maximum)||!checkWindows(maximum))return false;
            report(maximum/2,1);render();if(m_cutoutViewport!=expected(maximum))return false;
            report(0,2);render();if(m_cutoutViewport!=expected(maximum))return false;
            report(0,0);render();if(m_cutoutViewport!=full||!checkWindows(0))return false;
            std::fprintf(stderr,"SYSTEM_BARS %s 33 frames, viewport and floating windows scale; exact restoration; camera preserved; reduced motion PASS\n",shape.c_str());
            return true;
        }
        if(shape.starts_with("nested-")){
            m_preferences.cutoutMode=0;m_preferences.disableAnimations=false;applyMotionPreference();
            const bool right=shape.ends_with("right");
            const double lw=w/m_density,lh=h/m_density;
            PanelPlacements panels{};
            panels[panelIndex(Panel::Palettes)]={true,DockEdge::None,right?lw-340.:0.,110.,340.,lh-150.,5,true};
            m_deck.restore(panels);render();std::this_thread::sleep_for(std::chrono::milliseconds(270));render();
            const auto group=std::find_if(m_buttons.begin(),m_buttons.end(),[](const auto& hit){return hit.action==Action::PaletteGroup&&hit.title==u"Dynamics";});
            if(group==m_buttons.end())return false;
            const int groupId=group->argument;
            if(!click(Action::PaletteGroup,groupId)||m_palette!=size_t(groupId))return false;
            const auto firstCell=std::find_if(m_buttons.begin(),m_buttons.end(),[](const auto& hit){return hit.action==Action::PaletteApply&&hit.bounds.isValid();});
            if(firstCell==m_buttons.end())return false;
            const double around=firstCell->bounds.center().y()*m_density;
            const auto stable=m_deck.bounds(Panel::Palettes);
            size_t cells=0,shifted=0;
            std::map<String,RectF> original;
            for(const auto& hit:m_buttons)if(hit.action==Action::PaletteApply)original[hit.title]=hit.bounds;
            for(int i=0;i<20;++i){
                const double t=double(i)/19.,depth=55.+45.*std::sin(t*3.14159265),cy=std::clamp(around-120.+240.*t,0.,h-115.);
                const RectF camera(right?w-depth:0.,cy,depth,115.);
                m_fixtureCutout=FixtureCutout{shape,full,{camera}};
                char file[48];std::snprintf(file,sizeof(file),"palette-%03d.ppm",i);
                if(!capture(file)||m_deck.bounds(Panel::Palettes)!=stable)return false;
                for(const auto& hit:m_buttons)if(hit.action==Action::PaletteApply&&hit.bounds.isValid()){
                    ++cells;const auto q=hit.bounds.scaled(SizeF(m_density,m_density)).intersected(camera);
                    if(q.isValid()&&q.width()>.01&&q.height()>.01)return false;
                    if(original.contains(hit.title)&&original[hit.title]!=hit.bounds)++shifted;
                }
            }
            std::fprintf(stderr,"CUTOUT_NESTED palette %s cells=%zu shifted=%zu windows_fixed=1\n",shape.c_str(),cells,shifted);
            if(!cells||!shifted)return false;
            // Same edge; now exercise a real selected note's nested Appearance.
            m_fixtureCutout=FixtureCutout{shape,full,{}};
            panels={};
            panels[panelIndex(Panel::Properties)]={true,DockEdge::None,right?lw-360.:0.,110.,360.,lh-150.,5,true};
            m_deck.restore(panels);
            const auto page=m_score.pageSize(m_page);
            if(!m_score.selectItem(m_page,PointF(page.width()*.5,page.height()*.5),std::max(page.width(),page.height()),true))return false;
            render();std::this_thread::sleep_for(std::chrono::milliseconds(280));render();
            auto popup=std::find_if(m_buttons.begin(),m_buttons.end(),[](const auto& hit){return hit.action==Action::InspectorPopup&&hit.title==u"Appearance";});
            if(popup==m_buttons.end()){
                std::fprintf(stderr,"CUTOUT_NESTED missing Appearance action\n");return false;
            }
            const int popupId=popup->argument;
            if(!click(Action::InspectorPopup,popupId))return false;
            auto back=find(Action::InspectorPopup,popupId);
            if(!back||back->title!=u"Back")return false;
            const auto inspectorStable=m_deck.bounds(Panel::Properties);
            size_t inner=0,backCount=0;
            for(int i=0;i<20;++i){
                const double t=double(i)/19.,depth=50.+55.*std::sin(t*3.14159265),cy=105.+t*(h-245.);
                const RectF camera(right?w-depth:0.,cy,depth,110.);
                m_fixtureCutout=FixtureCutout{shape,full,{camera}};
                char file[48];std::snprintf(file,sizeof(file),"appearance-%03d.ppm",i);
                if(!capture(file)||m_deck.bounds(Panel::Properties)!=inspectorStable)return false;
                for(const auto& hit:m_buttons)if(hit.bounds.isValid()){
                    if(hit.action==Action::InspectorAdjust||hit.action==Action::InspectorChoice||hit.action==Action::InspectorReset||hit.action==Action::InspectorPick)++inner;
                    if(hit.action==Action::InspectorPopup&&hit.title==u"Back")++backCount;
                }
            }
            if(!click(Action::InspectorPopup,popupId)||!inner||backCount!=20)return false;
            std::fprintf(stderr,"CUTOUT_NESTED Appearance %s inner_hits=%zu back_frames=%zu windows_fixed=1\n",shape.c_str(),inner,backCount);
            return true;
        }
        if(shape.starts_with("moving-")||shape.starts_with("contour-")){
            m_preferences.cutoutMode=0;
            m_preferences.disableAnimations=false;applyMotionPreference();
            const auto edge=shape.substr(shape.rfind('-')+1);
            const bool contour=shape.starts_with("contour-");
            const auto kind=contour?shape.substr(8,shape.rfind('-')-8):std::string{};
            const bool side=edge=="left"||edge=="right";
            const bool near=edge=="left"||edge=="top";
            const double lw=w/m_density,lh=h/m_density;
            PanelPlacements many{};
            many[panelIndex(Panel::Palettes)]={true,DockEdge::None,edge=="right"?lw-305.:0.,112.,305.,std::max(220.,lh-150.),6,true};
            many[panelIndex(Panel::Properties)]={true,DockEdge::None,edge=="right"?0.:lw-270.,112.,270.,220.,4,true};
            many[panelIndex(Panel::Mixer)]={true,DockEdge::None,lw*.28,lh-240.,lw*.43,205.,2,true};
            many[panelIndex(Panel::Navigator)]={true,DockEdge::None,lw*.30,120.,lw*.31,140.,3,true};
            m_deck.restore(many);render();
            std::this_thread::sleep_for(std::chrono::milliseconds(260));render();
            const auto initial=m_deck.bounds(Panel::Palettes);
            std::map<int,RectF> original;
            for(const auto& b:m_buttons)if(b.action==Action::PaletteGroup)original[b.argument]=b.bounds;
            size_t shifted=0,unchanged=0,fallback=0;
            for(int i=0;i<32;++i){
                const double t=double(i)/31.,depth=35.+62.*std::sin(t*3.14159265),length=80.+95.*std::sin(t*3.14159265);
                const double total=side?h:w,along=t*(total-length);
                RectF camera=side?RectF(near?0.:w-depth,along,depth,length):RectF(along,near?0.:h-depth,length,depth);
                const auto pieces=contour?fixtureCutoutContour(kind,edge,camera):std::vector<RectF>{camera};
                if(pieces.empty())return false;
                m_fixtureCutout=FixtureCutout{shape,full,pieces};
                char name[40];std::snprintf(name,sizeof(name),"frame-%03d.ppm",i);
                if(!capture(name)||m_cutoutViewport!=full||m_deck.bounds(Panel::Palettes)!=initial)return false;
                fallback+=m_cutoutUnsafeFallbacks;
                for(const auto& b:m_buttons){
                    if(b.action==Action::BlockInput||!b.bounds.isValid())continue;
                    const auto physical=b.bounds.scaled(SizeF(m_density,m_density));
                    for(const auto& piece:pieces){
                        const auto overlap=physical.intersected(piece);
                        if(overlap.isValid()&&overlap.width()>.01&&overlap.height()>.01)return false;
                    }
                    if(b.action==Action::PaletteGroup&&original.contains(b.argument)){
                        if(b.bounds==original[b.argument])++unchanged;else ++shifted;
                    }
                }
            }
            std::fprintf(stderr,"CUTOUT_MOVING %s frames=32 windows_fixed=1 palette_unchanged=%zu palette_shifted=%zu fallback_hits=%zu\n",edge.c_str(),unchanged,shifted,fallback);
            return !side||shifted>0;
        }
        if(shape=="portrait-center")m_fixtureCutout=FixtureCutout{shape,full.adjusted(0.,72.,0.,0.),{{w*.5-60.,0.,120.,72.}}};
        else if(shape=="portrait-corner")m_fixtureCutout=FixtureCutout{shape,full.adjusted(0.,54.,0.,0.),{{12.,12.,38.,38.}}};
        else if(shape=="landscape-left")m_fixtureCutout=FixtureCutout{shape,full.adjusted(76.,0.,0.,0.),{{0.,h*.5-62.,76.,124.}}};
        else if(shape=="landscape-right")m_fixtureCutout=FixtureCutout{shape,full.adjusted(0.,0.,-76.,0.),{{w-76.,h*.5-62.,76.,124.}}};
        else return false;
        const char* names[]{"adaptive","decorative","classic"};
        for(int mode=0;mode<3;++mode) {
            if(!click(Action::Preferences)||!click(Action::PreferencesPage,int(PreferencesTab::Appearance))) return false;
            // Scroll the actual settings content until the three real radio
            // targets are visible; use its own maximum, not fake placement.
            for(int i=0;i<30&&(!find(Action::PreferencesCutout,0)||!find(Action::PreferencesCutout,2));++i){
                m_preferencesView.scroll=std::min(m_preferencesView.maxScroll,m_preferencesView.scroll+30.);render();
            }
            if(!find(Action::PreferencesCutout,mode)||!click(Action::PreferencesCutout,mode))return false;
            if(!capture(std::string(names[mode])+"-settings.ppm")||!click(Action::PreferencesDone))return false;
            if(m_preferences.cutoutMode!=mode||loadInterfacePreferences(m_interfacePreferencesPath).cutoutMode!=mode)return false;
            const auto expected=mode==0?full:mode==2?m_fixtureCutout->safe:cutoutWorkspace(full,m_fixtureCutout->safe,m_fixtureCutout->bounds,false);
            if(m_cutoutViewport!=expected)return false;
            const RectF gear{};
            if(m_adaptiveCutoutGear!=gear)return false;
            // Only the relocated real gear may be outside the safe core.
            size_t settings=0;
            for(const auto& button:m_buttons)if(button.action==Action::Preferences&&button.bounds.isValid()){
                ++settings;
                const auto physical=button.bounds.scaled(SizeF(m_density,m_density)).translated(expected.topLeft());
                for(const auto& cut:m_fixtureCutout->bounds)if(physical.intersects(cut))return false;
                if(gear.isValid()&&physical!=gear)return false;
            }
            if(settings!=1||!capture(std::string(names[mode])+"-workspace.ppm"))return false;
            // Touch the physical relocated gear, exercising the real inverse
            // transform and outside-core hit exception, not a direct action.
            if(!click(Action::Preferences)||!m_preferencesOpen||!click(Action::PreferencesCancel))return false;
            std::fprintf(stderr,"CUTOUT_UI %s mode=%d viewport=%.0f,%.0f %.0fx%.0f gear=%s\n",shape.c_str(),mode,expected.left(),expected.top(),expected.width(),expected.height(),gear.isValid()?"relocated":"header");
        }
        std::ofstream(output/"README.txt")<<"Actual MuseScore GLES workspace and settings. Synthetic camera silhouettes and classic reserved black margins only; not a physical Android device or Android navigation bar capture.\n";
        return true;
    }

    // Real Activity input and GLES framebuffer: no composited/mock UI.
    bool verifyMotionUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        m_preferences.showVideo=false;
        m_preferences.disableAnimations=false;
        m_preferences.outlineWindowDrag=false;
        applyMotionPreference();
        m_preferences.language=InterfaceLanguage::English;
        applyLanguage(InterfaceLanguage::English);
        m_preferences.theme=InterfaceTheme::Light;
        setInterfaceScale(0);
        const auto ready=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        m_preferences.splashSeconds=0;
        while((!m_launchFinished||!m_initError)&&std::chrono::steady_clock::now()<ready) {
            render();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        if(!m_launchFinished||!m_initError)return false;
        auto find=[&](Action a,int arg=0)->std::optional<EditorButton>{
            const auto b=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==a&&b.argument==arg&&b.bounds.isValid();});
            return b==m_buttons.rend()?std::nullopt:std::optional(*b);
        };
        auto input=[&](int action,PointF p){linux_ui::fixtureTouch(m_input,action,p.x()*m_density,p.y()*m_density);};
        auto click=[&](Action a,int arg=0){
            auto b=find(a,arg);if(!b)return false;
            input(AMOTION_EVENT_ACTION_DOWN,b->bounds.center());input(AMOTION_EVENT_ACTION_UP,b->bounds.center());render();return true;
        };
        auto capture=[&](std::string name) {
            m_uiTestCapture=(output/name).string();render();
            return std::filesystem::is_regular_file(output/name);
        };
        render();
        if(!m_score.pageCount()&&!click(Action::Example))return false;
        if(m_home||!m_score.pageCount())return false;
        if(std::getenv("MUSE_LINUX_UI_PROFILE_BIG_SCORE")) {
            // Synthetic stress project, not a user's arrangement. 17 parts,
            // 96 measures, 4 quarter notes per measure, distinct staff IDs.
            std::string xml="<?xml version=\"1.0\" encoding=\"UTF-8\"?><museScore version=\"4.60\"><Score>";
            for(int part=1;part<=17;++part) {
                const auto id=std::to_string(part);
                xml+="<Part><Staff id=\""+id+"\"><StaffType group=\"pitched\"><name>stdNormal</name><lines>5</lines></StaffType></Staff>"
                     "<trackName>Band part "+id+"</trackName><Instrument><trackName>Band part "+id+"</trackName><Channel><program value=\""+std::to_string(part<9?65:56)+"\"/></Channel></Instrument></Part>";
            }
            constexpr int tpc[]={14,16,18,13,15};
            constexpr int pitch[]={60,62,64,65,67};
            for(int part=1;part<=17;++part) {
                xml+="<Staff id=\""+std::to_string(part)+"\">";
                for(int bar=0;bar<96;++bar) {
                    xml+="<Measure><voice>";
                    if(bar==0)xml+="<TimeSig><sigN>4</sigN><sigD>4</sigD></TimeSig>";
                    for(int note=0;note<4;++note) {
                        const auto n=(part+bar+note)%5;
                        xml+="<Chord><durationType>quarter</durationType><Note><pitch>"+std::to_string(pitch[n])+
                             "</pitch><tpc>"+std::to_string(tpc[n])+"</tpc></Note></Chord>";
                    }
                    xml+="</voice></Measure>";
                }
                xml+="</Staff>";
            }
            xml+="</Score></museScore>";
            const ByteArray fixture(reinterpret_cast<const uint8_t*>(xml.data()),xml.size());
            using Clock=std::chrono::steady_clock;
            const auto ms=[](auto begin,auto end){return std::chrono::duration<double,std::milli>(end-begin).count();};
            const auto stats=[](const char* scenario,const char* stage,std::vector<double> samples) {
                std::sort(samples.begin(),samples.end());
                double sum=0.;for(auto sample:samples)sum+=sample;
                std::fprintf(stderr,"BIG_UI %s %s n=%zu mean=%.3f p50=%.3f p95=%.3f max=%.3f\n",scenario,stage,samples.size(),sum/samples.size(),samples[samples.size()/2],samples[(samples.size()*95+99)/100-1],samples.back());
            };
            m_preferences.auditionNotes=false; // isolate engraving/UI from optional sound packs
            for(int scenario=0;scenario<3;++scenario) {
                if(!m_score.openScore("synthetic-big-band.mscx",fixture)) return false;
                resetDocumentView(false);m_editEnabled=true;m_playbackToolbar=true;
                PanelPlacements p{};
                if(scenario>=1)p[panelIndex(Panel::Mixer)]={true,DockEdge::None,680.,530.,520.,250.,4,true};
                if(scenario>=2) {
                    p[panelIndex(Panel::Palettes)]={true,DockEdge::None,36.,156.,310.,310.,6,true};
                    p[panelIndex(Panel::Properties)]={true,DockEdge::None,900.,156.,320.,330.,3,true};
                    p[panelIndex(Panel::Timeline)]={true,DockEdge::None,470.,118.,375.,142.,1,true};
                    p[panelIndex(Panel::Navigator)]={true,DockEdge::None,42.,548.,258.,180.,5,true};
                    p[panelIndex(Panel::History)]={true,DockEdge::None,900.,548.,278.,180.,2,true};
                }
                m_deck.restore(p);render();
                if(!m_score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME,0)||!m_score.noteInputCursor()) return false;
                m_score.padNote(Pad::NOTE4);
                const size_t originalHistory=m_score.historyIndex();
                std::vector<double> edit,paint,total;
                for(int i=0;i<28;++i) {
                    const auto start=Clock::now();
                    linux_ui::fixtureKey(m_input,AKEYCODE_C+i%3);
                    const auto entered=Clock::now();
                    render();glFinish();
                    const auto complete=Clock::now();
                    if(i>=4) {edit.push_back(ms(start,entered));paint.push_back(ms(entered,complete));total.push_back(ms(start,complete));}
                }
                const char* name=scenario==0?"score-only":scenario==1?"mixer":"six-panels";
                if(m_score.historyIndex()<=originalHistory||!m_score.noteInputCursor()) {
                    std::fprintf(stderr,"BIG_UI keyboard input verification failed\n");return false;
                }
                stats(name,"key",edit);stats(name,"render",paint);stats(name,"total",total);
                std::fprintf(stderr,"BIG_UI %s pages=%zu history_delta=%zu\n",name,m_score.pageCount(),m_score.historyIndex()-originalHistory);
                if(!capture(std::string("big-")+name+".ppm")) return false;
                // Painting a stopped score, including a floating mixer, must
                // never regenerate the entire audio event stream.
                if(m_score.cachedPlaybackEvents()) {
                    std::fprintf(stderr,"BIG_UI FAIL eager playback cache after key/render: %s\n",name);return false;
                }
                const auto overview=m_score.mixerOverview();
                if(!overview||overview->trackIds.size()!=17||!overview->events.empty()||m_score.cachedPlaybackEvents())return false;
                const auto start=Clock::now();
                const auto events=m_score.playbackEvents();
                if(!events||events->trackIds.size()!=17||events->events.size()<17*96*4)return false;
                std::fprintf(stderr,"BIG_UI %s playback_build_ms=%.3f events=%zu\n",name,ms(start,Clock::now()),events->events.size());
                const auto channelEqual=[](const PlaybackChannel& a,const PlaybackChannel& b) {
                    return a.bank==b.bank&&a.program==b.program&&a.volume==b.volume&&a.pan==b.pan
                        &&a.reverb==b.reverb&&a.chorus==b.chorus&&a.track==b.track;
                };
                if(overview->trackIds!=events->trackIds||overview->trackNames!=events->trackNames
                    ||!std::equal(overview->channels.begin(),overview->channels.end(),events->channels.begin(),events->channels.end(),channelEqual)
                    ||m_score.cachedPlaybackEvents()!=events||m_score.mixerOverview()!=events) {
                    std::fprintf(stderr,"BIG_UI FAIL mixer metadata mismatch\n");return false;
                }
                if(!m_score.setPlaybackTempo(125)||m_score.cachedPlaybackEvents())return false;
                const auto tempoOverview=m_score.mixerOverview();
                if(!tempoOverview||tempoOverview->trackIds!=events->trackIds||!tempoOverview->events.empty()||m_score.cachedPlaybackEvents())return false;
                const auto faster=m_score.playbackEvents();
                if(!faster||faster->events.size()!=events->events.size()
                   ||std::abs(faster->durationSeconds-events->durationSeconds*.8)>.0001
                   ||std::abs(faster->events.back().seconds-events->events.back().seconds*.8)>.0001)return false;
                if(!m_score.setPlaybackTempo(100)||m_score.cachedPlaybackEvents())return false;
                m_score.endNoteInput();m_score.selectAll();
                togglePlaybackLoop();
                if(!m_score.cachedPlaybackEvents()||!activePlaybackLoop(m_score.cachedPlaybackEvents()))return false;
                togglePlaybackLoop();
                if(m_playbackLoop||activePlaybackLoop(m_score.cachedPlaybackEvents()))return false;
                std::fprintf(stderr,"BIG_UI %s PASS lazy event build, exact channel metadata, playback cache, tempo and actual loop toggle\n",name);
            }
            return true;
        }
        // Optional uncapped render-completion benchmark using actual Activity
        // touch events and the same GLES pipeline as production. No captures,
        // sleep, or readback within timed samples. glFinish includes GPU work.
        if(std::getenv("MUSE_LINUX_UI_PROFILE_FRAMES")) {
            using Clock = std::chrono::steady_clock;
            auto measure=[&](const char* name, auto action) {
                std::vector<double> times;
                for(int i=0;i<132;++i) {
                    auto begin=Clock::now();
                    action(i);
                    render();
                    glFinish();
                    if(i>=12) times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());
                }
                std::sort(times.begin(),times.end());
                double sum=0.;for(auto t:times)sum+=t;
                std::fprintf(stderr,"PERF %s n=%zu mean=%.3f p50=%.3f p95=%.3f p99=%.3f fps_equiv=%.2f\n",
                    name,times.size(),sum/times.size(),times[times.size()/2],times[114],times[118],1000.*times.size()/sum);
            };
            m_deck.restore(PanelPlacements{});render();
            measure("score-only",[](int){});
            PanelPlacements many{};
            many[panelIndex(Panel::Palettes)]={true,DockEdge::None,36.,156.,310.,310.,6,true};
            many[panelIndex(Panel::Properties)]={true,DockEdge::None,900.,156.,320.,330.,4,true};
            many[panelIndex(Panel::Mixer)]={true,DockEdge::None,330.,540.,440.,220.,2,true};
            many[panelIndex(Panel::Timeline)]={true,DockEdge::None,470.,118.,375.,142.,1,true};
            many[panelIndex(Panel::Navigator)]={true,DockEdge::None,42.,548.,258.,180.,5,true};
            many[panelIndex(Panel::History)]={true,DockEdge::None,928.,548.,278.,180.,3,true};
            m_deck.restore(many);render();
            std::this_thread::sleep_for(std::chrono::milliseconds(250));render();
            measure("six-panels",[](int){});
            const auto from=m_deck.grip(Panel::Palettes).center();
            input(AMOTION_EVENT_ACTION_DOWN,from);
            input(AMOTION_EVENT_ACTION_MOVE,from+PointF(16.,0.));
            measure("six-panel-live-drag",[&](int i){
                input(AMOTION_EVENT_ACTION_MOVE,from+PointF(45.+30.*std::sin(i*.13),30.*std::cos(i*.13)));
            });
            input(AMOTION_EVENT_ACTION_UP,from+PointF(45.,30.));
            render();
            return true;
        }
        if(!click(Action::Preferences))return false;
        if(!find(Action::ToggleAnimations))return false;
        if(!click(Action::ToggleAnimations)||!m_deck.reducedMotion())return false;
        if(!capture("animations-off.ppm")||!click(Action::PreferencesDone)||!loadInterfacePreferences(m_interfacePreferencesPath).disableAnimations)return false;
        if(!click(Action::Menu,int(EditorMenu::View)))return false;
        if(!find(Action::ReaderMode)) {std::fprintf(stderr,"MOTION_UI view menu did not reveal immediately\n");return false;}
        activate(Action::Cancel);render();
        if(m_menu!=Menu::None||m_closingMenus[0].menu!=Menu::None)return false;
        if(!click(Action::Preferences)||!click(Action::ToggleOutlineDrag)
          ||!m_preferences.outlineWindowDrag||!click(Action::PreferencesDone)
          ||!loadInterfacePreferences(m_interfacePreferencesPath).outlineWindowDrag)return false;
        // Start with overlapping real score panels, using the same public layout
        // model as workspace restore. The drag itself goes through touch input.
        PanelPlacements placements{};
        placements[panelIndex(Panel::Palettes)]={true,DockEdge::None,36.,156.,310.,310.,3,true};
        placements[panelIndex(Panel::Properties)]={true,DockEdge::None,900.,156.,320.,330.,4,true};
        placements[panelIndex(Panel::Mixer)]={true,DockEdge::None,330.,540.,440.,220.,2,true};
        placements[panelIndex(Panel::Timeline)]={true,DockEdge::None,470.,118.,375.,142.,1,true};
        placements[panelIndex(Panel::Navigator)]={true,DockEdge::None,42.,548.,258.,180.,5,true};
        placements[panelIndex(Panel::History)]={true,DockEdge::None,928.,548.,278.,180.,6,true};
        m_deck.restore(placements);render();
        if(!capture("outline-before.ppm"))return false;
        const auto original=m_deck.bounds(Panel::Palettes);
        const auto anchor=m_deck.grip(Panel::Palettes).center();
        const PointF distance(-130.,0.);
        input(AMOTION_EVENT_ACTION_DOWN,anchor);
        input(AMOTION_EVENT_ACTION_MOVE,anchor+distance);
        if(!m_deck.outlineBounds()||!capture("outline-moving.ppm"))return false;
        input(AMOTION_EVENT_ACTION_UP,anchor+distance);render();
        if(m_deck.outlineBounds()||m_deck.bounds(Panel::Palettes).size()!=original.size()
          ||std::abs(m_deck.bounds(Panel::Palettes).x()-original.x()-distance.x())>2.
          ||!capture("outline-after.ppm"))return false;
        // With animations and live panel rendering both disabled, the
        // real touch gesture must show a candidate and remove it when moved
        // away. The drawing path captures the actual GLES preview frames.
        m_deck.restore(placements);render();
        const auto dockAnchor=m_deck.grip(Panel::Palettes).center();
        const double dockDx=m_deck.panelStage(Panel::Palettes).left()-m_deck.bounds(Panel::Palettes).left();
        const auto dockPoint=dockAnchor+PointF(dockDx,0.);
        input(AMOTION_EVENT_ACTION_DOWN,dockAnchor);
        input(AMOTION_EVENT_ACTION_MOVE,dockPoint);
        if(m_deck.candidate()!=DockEdge::Left||!capture("outline-dock-cue.ppm"))return false;
        input(AMOTION_EVENT_ACTION_MOVE,dockPoint+PointF(-90.,0.));
        if(m_deck.candidate()!=DockEdge::None||!capture("outline-dock-clear.ppm"))return false;
        input(AMOTION_EVENT_ACTION_MOVE,dockPoint);
        if(m_deck.candidate()!=DockEdge::Left)return false;
        input(AMOTION_EVENT_ACTION_UP,dockPoint);render();
        if(m_deck.candidate()!=DockEdge::None||!m_deck.dockedSidebar(Panel::Palettes)
          ||!capture("outline-dock-placed.ppm"))return false;
        if(!click(Action::Preferences)||!click(Action::ToggleOutlineDrag)||m_preferences.outlineWindowDrag
          ||!click(Action::ToggleAnimations)||m_deck.reducedMotion()||!click(Action::PreferencesDone))return false;
        m_deck.restore(placements);render();
        unsigned index=0;
        auto frame=[&] {
            char name[40];std::snprintf(name,sizeof(name),"frame-%04u.ppm",index++);
            return capture(name);
        };
        for(int i=0;i<7;++i)if(!frame())return false;
        auto drag=[&](Panel panel,PointF delta) {
            const auto before=m_deck.bounds(panel);
            const auto from=m_deck.grip(panel).center();
            input(AMOTION_EVENT_ACTION_DOWN,from);
            input(AMOTION_EVENT_ACTION_MOVE,from+delta*.085);
            for(int i=1;i<=22;++i) {
                const double t=i/22.;const double eased=.085+.915*t*t*(3.-2.*t);
                input(AMOTION_EVENT_ACTION_MOVE,from+delta*eased);
                if(!frame())return false;
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
            input(AMOTION_EVENT_ACTION_UP,from+delta);render();
            const auto after=m_deck.bounds(panel);
            if(std::abs(after.x()-before.x()-delta.x())>2.||std::abs(after.y()-before.y()-delta.y())>2.
              ||after.size()!=before.size()||m_deck.layout()[panelIndex(panel)].edge!=DockEdge::None) {
                std::fprintf(stderr,"MOTION_UI drag failed panel %zu, before %.1f %.1f, after %.1f %.1f\n",panelIndex(panel),before.x(),before.y(),after.x(),after.y());
                return false;
            }
            return true;
        };
        if(!drag(Panel::Palettes,PointF(-156.,0.)))return false;
        if(m_deck.bounds(Panel::Palettes).left()>=0.)return false;
        if(!drag(Panel::Properties,PointF(176.,0.)))return false;
        if(m_deck.bounds(Panel::Properties).right()<=m_canvas.right())return false;
        for(int i=0;i<10;++i)if(!frame())return false;
        if(!drag(Panel::Properties,PointF(-176.,0.))||!drag(Panel::Palettes,PointF(156.,0.)))return false;
        for(int i=0;i<7;++i)if(!frame())return false;
        // Verify the hotfix in the painted GLES scene as well as the geometry unit test.
        // These are restored workspace positions, not screenshot overlays.
        m_deck.setReducedMotion(true);
        PanelPlacements hotfix{};
        hotfix[panelIndex(Panel::Properties)]={true,DockEdge::None,240.,-8.,310.,250.,1,true};
        m_deck.restore(hotfix);render();
        if(visiblePanelAt(PointF(340.,12.))!=Panel::Properties||!capture("hotfix-overlap-top.ppm"))return false;
        const auto full=m_deck.panelViewport(Panel::Properties);
        hotfix[panelIndex(Panel::Properties)].y=full.bottom()-30.;
        m_deck.restore(hotfix);render();
        if(visiblePanelAt(PointF(340.,full.bottom()-10.))!=Panel::Properties||!capture("hotfix-overlap-bottom.ppm"))return false;
        const std::array<DockEdge,4> edges{DockEdge::Left,DockEdge::Right,DockEdge::Top,DockEdge::Bottom};
        const std::array<const char*,4> names{"hotfix-navigator-left.ppm","hotfix-navigator-right.ppm","hotfix-navigator-top.ppm","hotfix-navigator-bottom.ppm"};
        for(size_t i=0;i<edges.size();++i) {
            PanelPlacements navigator{};
            navigator[panelIndex(Panel::Navigator)]={true,edges[i],.5,.5,0.,0.,1};
            m_deck.restore(navigator);render();
            if(m_deck.sidebar(edges[i])!=Panel::Navigator||!find(Action::Page,int(m_page))||!capture(names[i]))return false;
        }
        // Enlarging the navigator makes a real multi-lane thumbnail grid.
        PanelPlacements expandedNavigator{};
        expandedNavigator[panelIndex(Panel::Navigator)]={true,DockEdge::Left,.5,.5,300.,0.,1};
        m_deck.restore(expandedNavigator);render();
        auto firstPage=find(Action::Page,0), secondPage=find(Action::Page,1);
        if(!firstPage||!secondPage||firstPage->bounds.top()!=secondPage->bounds.top()||
           firstPage->bounds.left()>=secondPage->bounds.left()||!capture("hotfix-navigator-grid.ppm"))return false;
        expandedNavigator[panelIndex(Panel::Navigator)]={true,DockEdge::Bottom,.5,.5,0.,340.,1};
        m_deck.restore(expandedNavigator);render();
        firstPage=find(Action::Page,0);secondPage=find(Action::Page,1);
        if(!firstPage||!secondPage||firstPage->bounds.left()!=secondPage->bounds.left()||
           firstPage->bounds.top()>=secondPage->bounds.top()||!capture("hotfix-navigator-grid-bottom.ppm"))return false;
        PanelPlacements headerDock{};
        headerDock[panelIndex(Panel::ScoreControls)]={true,DockEdge::None,280.,275.,550.,210.,1,true};
        m_deck.restore(headerDock);render();
        const auto headerFrom=m_deck.grip(Panel::ScoreControls).center();
        const auto headerTo=m_headerScoreControlsDockTarget.center();
        if(!m_headerScoreControlsDockTarget.isValid())return false;
        input(AMOTION_EVENT_ACTION_DOWN,headerFrom);
        input(AMOTION_EVENT_ACTION_MOVE,headerFrom+PointF(0.,-22.));
        input(AMOTION_EVENT_ACTION_MOVE,headerTo);
        if(m_deck.mode()!=PanelDeck::Mode::Move||!capture("hotfix-header-drag.ppm"))return false;
        input(AMOTION_EVENT_ACTION_UP,headerTo);render();
        if(!m_deck.dockedScoreControls()||!capture("hotfix-header-docked.ppm"))return false;
        // Test the shared six-dot playback grip and the same compact/wide
        // control ownership. There must be exactly one usable Play control.
        m_deck.restore(PanelPlacements{});m_playbackToolbar=true;render();
        auto playCount=[&]{return std::count_if(m_buttons.begin(),m_buttons.end(),[](const auto& b){return b.action==Action::Play&&b.bounds.isValid();});};
        const auto groupIsRightmost=[&] {
            const auto play=find(Action::Play),win=find(Action::WindowOverview),parts=find(Action::Parts),mixer=find(Action::Mixer);
            if(!play||!win||!parts||!mixer||!m_headerPlaybackGrip.isValid())return false;
            return m_headerPlaybackGrip.right()<=play->bounds.left()
                &&play->bounds.right()<=win->bounds.left()
                &&win->bounds.right()<=parts->bounds.left()
                &&parts->bounds.right()<=mixer->bounds.left()
                &&mixer->bounds.right()>=m_scoreCanvas.right()-16.;
        };
        if(!m_headerPlaybackGrip.isValid()||!headerPlaybackVisible()||playCount()!=1||!groupIsRightmost()||!capture("hotfix-playback-docked.ppm"))return false;
        const bool savedCompact=m_preferences.compactToolbars;
        m_preferences.compactToolbars=false;render();
        if(!groupIsRightmost()||playCount()!=1||!capture("hotfix-playback-wide.ppm"))return false;
        m_preferences.compactToolbars=savedCompact;render();
        const auto playbackGrip=m_headerPlaybackGrip.center();
        const auto playbackTarget=playbackGrip+PointF(-180.,230.);
        input(AMOTION_EVENT_ACTION_DOWN,playbackGrip);
        input(AMOTION_EVENT_ACTION_MOVE,playbackGrip+PointF(0.,23.));
        input(AMOTION_EVENT_ACTION_MOVE,playbackTarget);
        input(AMOTION_EVENT_ACTION_UP,playbackTarget);render();
        if(!panelOpen(Panel::Playback)||headerPlaybackVisible()||m_headerPlaybackGrip.isValid()||playCount()!=1||!capture("hotfix-playback-floating.ppm"))return false;
        const auto detachedGrip=m_deck.grip(Panel::Playback).center();
        const auto target=m_headerPlaybackDockTarget;
        if(!target.valid())return false;
        const auto destination=PointF((target.left+target.right)*.5,(target.top+target.bottom)*.5);
        input(AMOTION_EVENT_ACTION_DOWN,detachedGrip);
        input(AMOTION_EVENT_ACTION_MOVE,detachedGrip+PointF(0.,-22.));
        input(AMOTION_EVENT_ACTION_MOVE,destination);
        if(!capture("hotfix-playback-returning.ppm"))return false;
        input(AMOTION_EVENT_ACTION_UP,destination);render();
        if(panelOpen(Panel::Playback)||!headerPlaybackVisible()||!m_headerPlaybackGrip.isValid()||playCount()!=1||!capture("hotfix-playback-redocked.ppm"))return false;
        // The actual painter must emit the same cue for fixed header
        // toolbars in compact, wide and E-Ink outline-only modes. The
        // real release gesture must redock only while the same cue is armed.
        for (bool compact : {true,false}) for(bool outline : {false,true}) {
            m_preferences.compactToolbars=compact;
            m_preferences.outlineWindowDrag=outline;
            m_preferences.disableAnimations=outline;
            applyMotionPreference();
            for(auto panel : {Panel::Playback,Panel::ScoreControls}) {
                PanelPlacements layout{};
                layout[panelIndex(panel)]={true,DockEdge::None,280.,275.,505.,180.,1,true};
                m_deck.restore(layout);render();
                const auto from=m_deck.grip(panel).center();
                const auto target=panel==Panel::Playback
                    ? RectF(m_headerPlaybackDockTarget.left,m_headerPlaybackDockTarget.top,
                            m_headerPlaybackDockTarget.right-m_headerPlaybackDockTarget.left,
                            m_headerPlaybackDockTarget.bottom-m_headerPlaybackDockTarget.top)
                    : m_headerScoreControlsDockTarget;
                if(!target.isValid())return false;
                const std::string name=std::string(panel==Panel::Playback?"playback":"score-controls")+
                    (compact?"-compact":"-wide")+(outline?"-outline":"-live");
                const auto to=target.center();
                input(AMOTION_EVENT_ACTION_DOWN,from);
                input(AMOTION_EVENT_ACTION_MOVE,from+PointF(0.,-22.));
                input(AMOTION_EVENT_ACTION_MOVE,to);
                if(!workspaceDockCue(m_deck,m_headerPlaybackDockTarget,m_headerScoreControlsDockTarget).valid()
                    ||!capture(name+"-cue.ppm")||!m_uiTestPaintedWorkspaceCue)return false;
                input(AMOTION_EVENT_ACTION_MOVE,from);
                if(!capture(name+"-clear.ppm")||m_uiTestPaintedWorkspaceCue)return false;
                input(AMOTION_EVENT_ACTION_MOVE,to);
                if(!capture(name+"-cue-again.ppm")||!m_uiTestPaintedWorkspaceCue)return false;
                input(AMOTION_EVENT_ACTION_UP,to);render();
                if(m_uiTestPaintedWorkspaceCue||m_deck.mode()||
                    (panel==Panel::Playback?(panelOpen(panel)||!headerPlaybackVisible()):!m_deck.dockedScoreControls()))return false;
            }
        }
        m_preferences.outlineWindowDrag=false;
        m_preferences.disableAnimations=false;
        m_preferences.compactToolbars=savedCompact;
        applyMotionPreference();
        render();
        // Real touch drag on the Appearance scale slider, including its fade
        // transition. Reduced-motion behavior is checked independently.
        m_deck.setReducedMotion(false);
        if(!click(Action::Preferences)||!click(Action::PreferencesPage,int(PreferencesTab::Appearance)))return false;
        m_preferencesView.scroll=m_preferencesView.maxScroll;render();
        if(!m_interfaceSlider.isValid()||!capture("scale-preferences-before.ppm"))return false;
        const auto scaleTrack=m_interfaceSlider;
        const double scaleDensity=m_preferencesDensity;
        const int scaleBefore=m_preferences.scale;
        const PointF scaleStart(scaleTrack.left()+scaleTrack.width()*.65,scaleTrack.center().y());
        const PointF scaleEnd(scaleTrack.left()+scaleTrack.width()*.3,scaleTrack.center().y());
        auto scaleTouch=[&](int act,const PointF& p){linux_ui::fixtureTouch(m_input,act,p.x()*scaleDensity,p.y()*scaleDensity);};
        scaleTouch(AMOTION_EVENT_ACTION_DOWN,scaleStart);
        if(!m_scalePreviewFade.active(windowClock())||!m_adjustInterfaceScale)return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        if(!capture("scale-fade-out.ppm"))return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(220));render();
        if(!m_adjustInterfaceScale||find(Action::PreferencesDone)||!m_preferencesOpen||
           m_preferencesDensity!=scaleDensity||m_scalePreviewFade.value(windowClock())!=0.||!capture("scale-preview-first.ppm"))return false;
        scaleTouch(AMOTION_EVENT_ACTION_MOVE,scaleEnd);render();
        if(m_preferences.scale!=interfaceScaleAt(scaleTrack,scaleEnd.x())||m_preferencesDensity!=scaleDensity||
           find(Action::PreferencesDone)||!capture("scale-preview-second.ppm"))return false;
        scaleTouch(AMOTION_EVENT_ACTION_UP,scaleEnd);
        if(!m_scalePreviewFade.active(windowClock()))return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        if(!capture("scale-fade-in.ppm"))return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(220));render();
        if(m_adjustInterfaceScale||!m_preferencesOpen||m_preferencesDensity!=m_density||
           !find(Action::PreferencesDone)||!m_interfaceSlider.isValid()||!capture("scale-preferences-after.ppm"))return false;
        activate(Action::PreferencesCancel);render();
        if(m_preferencesOpen||m_preferences.scale!=scaleBefore)return false;
        m_deck.setReducedMotion(true);
        if(!click(Action::Preferences)||!click(Action::PreferencesPage,int(PreferencesTab::Appearance)))return false;
        m_preferencesView.scroll=m_preferencesView.maxScroll;render();
        const PointF instant=m_interfaceSlider.center();
        if(!m_interfaceSlider.isValid())return false;
        input(AMOTION_EVENT_ACTION_DOWN,instant);render();
        if(m_scalePreviewFade.active(windowClock())||m_scalePreviewFade.value(windowClock())!=0.||find(Action::PreferencesDone))return false;
        linux_ui::fixtureTouch(m_input,AMOTION_EVENT_ACTION_CANCEL,instant.x()*m_scalePreviewDragDensity,instant.y()*m_scalePreviewDragDensity);render();
        if(m_adjustInterfaceScale||m_scalePreviewFade.active(windowClock())||m_scalePreviewFade.value(windowClock())!=1.||!find(Action::PreferencesDone))return false;
        activate(Action::PreferencesCancel);render();
        m_deck.setReducedMotion(m_preferences.disableAnimations);
        std::fprintf(stderr,"MOTION_UI PASS: viewport, four navigator docks, header and playback grip docking, live interface scale preview, single transport ownership and earlier motion regressions; %u GLES frames\n",index);
        return true;
    }

    bool verifyPackageUi(const std::filesystem::path& output)
    {
        std::filesystem::create_directories(output);
        const auto sameColor=[](Color a,Color b){return a.red()==b.red()&&a.green()==b.green()&&a.blue()==b.blue()&&a.alpha()==b.alpha();};
        const auto basicCheck=checkboxPalette(InterfaceTheme::Light);
        for(auto theme:{InterfaceTheme::Light,InterfaceTheme::Dark,InterfaceTheme::HighContrast}) {
            const auto actual=checkboxPalette(theme);
            if(!sameColor(interfaceColor(basicCheck.field,theme),actual.field)||
               !sameColor(interfaceColor(basicCheck.mark,theme),actual.mark))return false;
        }
        const auto capture=[&](const char* name){
            m_uiTestCapture=(output/name).string();
            render();
            return std::filesystem::is_regular_file(output/name);
        };
        const auto click=[&](Action action,int argument=0) {
            const auto hit=std::find_if(m_buttons.begin(),m_buttons.end(),[&](const auto& b){return b.action==action&&b.argument==argument;});
            if(hit==m_buttons.end()) {
                std::fprintf(stderr,"Package UI: missing button %d/%d\n",int(action),argument);
                return false;
            }
            activate(action,argument);render();return true;
        };
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        if(!m_uiTestStarted)m_uiTestStarted=windowClock();
        m_splashDepartRequested=false;
        if(!m_launchFinished)capture("startup-first.ppm");
        bool capturedProgress=false;
        // Hold the idle fan visible while real engine initialization runs,
        // then allow the logo and links to finish their existing fade.
        while(!m_launchFinished&&(!m_engravingStarted||m_splashScene.t<2.15f||windowClock()-m_startupReadyAt<360.)&&std::chrono::steady_clock::now()<deadline) {
            m_splashLastInput=windowClock();render();
            const auto stage=m_startupProgress.snapshot();
            if(!capturedProgress&&stage.percentage()>0&&stage.percentage()<100)
                capturedProgress=capture("startup-progress.ppm");
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        if(m_launchFinished||!m_engravingStarted||!m_initError||!m_provider->fontsLoaded())return false;
        if(!capture("startup-ready.ppm"))return false;
        // Exercise the real NativeActivity input queue (finger events), not
        // direct Scene::pointer calls. Pick a visible ribbon away from links.
        const auto& l=m_splashScene.layout;
        std::optional<splash::Vec> touch;
        for(const auto& blade:m_splashScene.fan)for(const auto& sample:blade.edge) {
            const auto p=sample.center;
            if(!touch&&p.x>35&&p.x<l.w-55&&p.y>35&&p.y<l.h-55&&
               !l.logo.contains(p)&&!l.web.contains(p)&&!l.github.contains(p)&&m_splashScene.hitRibbon(p))touch=p;
        }
        if(!touch)return false;
        const auto finger=[&](int action,splash::Vec p){linux_ui::fixtureTouch(m_input,action,p.x*l.scale,p.y*l.scale);};
        const auto priorSound=m_splashAudio.played();
        finger(AMOTION_EVENT_ACTION_DOWN,*touch);
        if(!m_splashScene.down||m_splashAudio.played()<=priorSound)return false;
        finger(AMOTION_EVENT_ACTION_MOVE,*touch+splash::Vec{32.,18.});
        if(!m_splashPress||!m_splashPress->moved)return false;
        capture("startup-touch.ppm");
        finger(AMOTION_EVENT_ACTION_UP,*touch+splash::Vec{32.,18.});
        if(m_splashScene.down||m_splashPress)return false;
        for(int k=0;k<3;++k) {
            finger(AMOTION_EVENT_ACTION_DOWN,*touch);
            finger(AMOTION_EVENT_ACTION_UP,*touch);
        }
        if(!m_splashDepartRequested)return false;
        std::fprintf(stderr,"SPLASH_INTERACTIVE PASS: real finger queue, ribbon hit, pluck, drag, triple tap\n");
        while(!m_launchFinished&&std::chrono::steady_clock::now()<deadline) {
            render();std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        if(!m_launchFinished||!m_initError||!m_provider->fontsLoaded())return false;
        std::fprintf(stderr,"STARTUP_EDITOR %.1f\n",windowClock()-*m_uiTestStarted);
        m_uiTestStarted.reset();
        m_preferences.theme=InterfaceTheme::Light;
        if(std::getenv("MUSE_PACKAGE_PROMO_RECORD")) {
            m_uiTestPromoDir=(output/"promo").string();
            std::filesystem::create_directories(m_uiTestPromoDir);
            m_uiTestPromoIndex=0;m_uiTestPromoAt=0.;
        }
        const auto promoHold=[&](int milliseconds) {
            if(m_uiTestPromoDir.empty())return;
            const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);
            while(std::chrono::steady_clock::now()<end) {
                render();std::this_thread::sleep_for(std::chrono::milliseconds(70));
            }
        };
        openPackageLibrary(PackageKind::Sound);render();promoHold(1200);
        if(!capture("sounds-light.ppm"))return false;
        if(!click(Action::PackageLibrarySelectAll)||!capture("sounds-light-selected.ppm"))return false;
        promoHold(900);
        if(!click(Action::PackageLibrarySelectAll)||!click(Action::PackageLibraryTab,1))return false;
        if(!capture("languages-light.ppm"))return false;
        promoHold(1200);
        if(!click(Action::PackageLibrarySelectAll)||!capture("languages-light-selected.ppm"))return false;
        m_preferences.theme=InterfaceTheme::Dark;
        if(!capture("languages-dark-selected.ppm"))return false;
        promoHold(900);
        if(!click(Action::PackageLibrarySelectAll))return false;
        // Choose two *visible* rows using the actual action metadata emitted
        // by the renderer. This exercises the native selection and action
        // path, not a separate data-store mutation.
        const auto rows=m_buttons;
        std::vector<EditorButton> candidates;
        for(const auto& row:rows)if(row.action==Action::SoundLibraryToggle)candidates.push_back(row);
        if(candidates.size()<4)return false;
        for(size_t index=2;index<4;++index){if(!click(candidates[index].action,candidates[index].argument))return false;promoHold(350);}
        if(m_packageSelection.size()!=2)return false;
        const auto planned=m_packageSelection;
        if(!click(Action::SoundLibrarySelected))return false;
        const auto transferDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        const auto plannedBytes=packageSelection(planned)->bytes;
        while(packageRunning()&&m_packageJob->received()*4<plannedBytes&&std::chrono::steady_clock::now()<transferDeadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));render();
        }
        if(!packageRunning()||!capture("languages-dark-progress.ppm")||!click(Action::PackageLibraryPause))return false;
        while(packageRunning()&&std::chrono::steady_clock::now()<transferDeadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));render();
        }
        if(packageRunning()||m_packageJob->status()!=PackageStatus::Cancelled)return false;
        for(auto id:planned)if(packageInstalled(id))return false;
        render(); // process terminal event before clicking the Resume button
        const auto pausedBatch=m_packageBatch.totals();
        if(pausedBatch.bytes!=plannedBytes||pausedBatch.received==0||pausedBatch.received>=plannedBytes||
           !capture("languages-dark-paused.ppm"))return false;
        if(!click(Action::SoundLibrarySelected))return false;
        if(m_packageBatch.totals().bytes!=plannedBytes||
           m_packageBatch.totals().received!=pausedBatch.received)return false;
        while(packageRunning()&&std::chrono::steady_clock::now()<transferDeadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));render();
        }
        if(packageRunning()||m_packageJob->status()!=PackageStatus::Ready)return false;
        for(auto id:planned)if(!packageInstalled(id))return false;
        render();
        const auto doneBatch=m_packageBatch.totals();
        if(doneBatch.bytes!=plannedBytes||doneBatch.received!=plannedBytes||
           doneBatch.installed!=doneBatch.packages||doneBatch.percent()!=100)return false;
        // Installed rows must now be the first two visible sorted entries.
        std::vector<EditorButton> sortedRows;
        for(const auto& row:m_buttons)if(row.action==Action::PackageLibraryActivate||row.action==Action::SoundLibraryToggle)sortedRows.push_back(row);
        if(sortedRows.size()<3||sortedRows[0].action!=Action::PackageLibraryActivate||
           sortedRows[1].action!=Action::PackageLibraryActivate||sortedRows[2].action!=Action::SoundLibraryToggle||
           packageSortKey(sortedRows[1].title.toStdU16String())<packageSortKey(sortedRows[0].title.toStdU16String()))return false;
        // Wait for the completed fill to settle, then capture the success badges.
        for(int i=0;i<25;++i){render();std::this_thread::sleep_for(std::chrono::milliseconds(20));}
        if(!capture("languages-dark-installed.ppm"))return false;
        promoHold(1100);
        // Verify installed language actually activates and remains readable on
        // restart (private verified bytes, no network or bundled fallback).
        if(!click(Action::PackageLibraryActivate,int(planned.front().index)))return false;
        if(activeInterfaceLanguageCode()!=packageSpec(planned.front())->locale)return false;
        promoHold(1400);m_uiTestPromoDir.clear();
        if(loadInterfacePreferences(m_interfacePreferencesPath).language!=InterfaceLanguage(planned.front().index))return false;
        const auto removed=planned.front();
        if(!click(Action::PackageLibraryRemove,int(removed.index))||!capture("package-remove-confirm.ppm"))return false;
        if(!click(Action::PackageLibraryCancelRemove)||!packageInstalled(removed))return false;
        if(!click(Action::PackageLibraryRemove,int(removed.index))||!click(Action::PackageLibraryConfirmRemove))return false;
        if(packageInstalled(removed)||activeInterfaceLanguageCode()!=std::string_view("en")||
           loadInterfacePreferences(m_interfacePreferencesPath).language!=InterfaceLanguage::English)return false;
        if(!packageInstalled(planned.back()))return false; // adjacent material intact
        if(!applyLanguage(InterfaceLanguage::English))return false;
        m_preferences.language=InterfaceLanguage::English;
        saveInterfacePreferences(m_interfacePreferencesPath,m_preferences);
        if(!click(Action::PackageLibraryTab,0)||!capture("sounds-dark.ppm"))return false;
        if(!click(Action::PackageLibrarySelectAll)||!capture("sounds-dark-selected.ppm"))return false;
        if(!click(Action::SoundLibraryClose))return false;
        activate(Action::Preferences);render();
        activate(Action::PreferencesPage,int(PreferencesTab::Audio));render();
        if(!capture("settings-checkbox-dark.ppm"))return false;
        m_preferences.theme=InterfaceTheme::Light;
        if(!capture("settings-checkbox-light.ppm"))return false;
        std::fprintf(stderr,"PACKAGE_UI PASS: real renders, select all, pause/resume, verified language activation, confirmed safe removal, fallback and persistent preference\n");
        return true;
    }
#endif

private:
    // Choreographer owns the request until its callback runs. Detach when the window disappears.
    struct FrameRequest { ScoreActivity* activity; double deadline = 0.; };
    struct MenuPopup {
        RectF bounds;
        double scroll = 0.;
        std::optional<size_t> focus;
    };
    struct MenuLayer {
        EditorMenu menu = EditorMenu::None;
        MenuPopup popup;
        std::vector<EditorMenuChoice> choices;
        double lastFrame = 0.;
        double elapsed = 0.;
        double from = 0.;
        bool child = false;
        bool above = false;
        bool left = false;

        double reveal(double now, bool closing)
        {
            // A slow first paint (glyph upload, software GL) must not skip the transition.
            elapsed += std::clamp(now - lastFrame, 0., 48.);
            lastFrame = now;
            const double t = std::min(1., elapsed / (closing ? 190. : 230.));
            const double smooth = t * t * (3. - 2. * t);
            return closing ? from * (1. - smooth) : from + (1. - from) * (1. - std::pow(1. - t, 3.));
        }
    };
    std::array<MenuLayer, mixerCascadeCapacity> m_openMenus {};
    std::array<MenuLayer, mixerCascadeCapacity> m_closingMenus {};
    struct VisiblePage {
        size_t index;
        PointF origin;
        RectF clip;
        const ScorePageCache* cache = nullptr;
    };
    struct ScoreDrag {
        size_t page;
        PointF origin;
        PointF delta;
        double scale;
        std::optional<size_t> grip;
    };
    struct ScoreLens {
        size_t page;
        PointF target;
        PointF position;
        double showAfter;
        double lastFrame;
        double expansion = 0.;
    };
    struct EditPanelRow {
        String title;
        Action action;
        int argument = 0;
        bool checked = false;
        bool enabled = true;
        Icon icon = Icon::NONE;
        // A literal/key is localized at construction; a String is already
        // localized or is user content (e.g. an imported extension's name).
        EditPanelRow(const String& display, Action a, int arg = 0, bool check = false,
                     bool enable = true, Icon i = Icon::NONE)
            : title(display), action(a), argument(arg), checked(check), enabled(enable), icon(i) {}
        EditPanelRow(const char16_t* key, Action a, int arg = 0, bool check = false,
                     bool enable = true, Icon i = Icon::NONE)
            : EditPanelRow(key ? uiText(key) : String(), a, arg, check, enable, i) {}
    };
    struct DialogFrame {
        Action key = Action::Cancel;
        RectF pixels;
        double cornerRadiusPixels = 0.;
        GLuint texture = 0;
        double start = 0.;
    };

    static void releaseDialogFrame(DialogFrame& frame)
    {
        if (frame.texture) {
            glDeleteTextures(1, &frame.texture);
        }
        frame = {};
    }

    void clearDialogFrames()
    {
        releaseDialogFrame(m_currentDialogFrame);
        releaseDialogFrame(m_exitingDialogFrame);
    }

    // Capture only the active window from the completed GL scene. The outgoing
    // image is composited after the next capture and is never a hit target.
    // The actual editor framebuffer is frozen during contour dragging. This
    // avoids rerendering or moving the window contents, reflowing dock neighbors,
    // or flashing the score on e-paper. The model still handles real gestures,
    // magnetic candidates and exact final bounds. Normal render resumes on UP.
    void releaseOutlineBackground()
    {
        if(m_outlineTexture) glDeleteTextures(1,&m_outlineTexture);
        m_outlineTexture=0;
        m_outlineTextureSize={};
    }

    void captureOutlineBackground(const Size& size)
    {
        if(!m_preferences.outlineWindowDrag) {
            releaseOutlineBackground();
            return;
        }
        if(!m_outlineTexture||m_outlineTextureSize!=size) {
            releaseOutlineBackground();
            glGenTextures(1,&m_outlineTexture);
            if(!m_outlineTexture) return;
            glBindTexture(GL_TEXTURE_2D,m_outlineTexture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,size.width(),size.height(),0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
        } else glBindTexture(GL_TEXTURE_2D,m_outlineTexture);
        glGetError();
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,size.width(),size.height());
        if(glGetError()!=GL_NO_ERROR) {
            // Multi-sampled default framebuffers on some GLES drivers cannot
            // be copied directly. Use the same readback mechanism as dialogs.
            std::vector<uint8_t> pixels(size_t(size.width())*size.height()*4);
            glReadPixels(0,0,size.width(),size.height(),GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            if(glGetError()!=GL_NO_ERROR) {releaseOutlineBackground();return;}
            for(size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,size.width(),size.height(),0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            if(glGetError()!=GL_NO_ERROR) {releaseOutlineBackground();return;}
        }
        m_outlineTextureSize=size;
    }

    bool renderOutlinePreview(const Size& size)
    {
        if(!m_preferences.outlineWindowDrag||!m_outlineTexture||m_outlineTextureSize!=size)return false;
        std::optional<RectF> rect;
        RectF cueStage;
        DockEdge cueEdge=DockEdge::None;
        double density=m_density;
        if(const auto* dialog=activeDialog()) {
            rect=dialog->outlineBounds();
            cueStage=dialog->stage();
            cueEdge=dialog->candidate();
            if(m_preferencesOpen)density=m_preferencesDensity;
        } else if(!m_home) {
            rect=m_deck.outlineBounds();
            const auto cue=workspaceDockCue(m_deck,m_headerPlaybackDockTarget,m_headerScoreControlsDockTarget);
            cueStage=cue.stage;
            cueEdge=cue.edge;
        }
        if(!rect)return false;
        const RectF pixels(rect->topLeft()*density+m_cutoutViewport.topLeft(),SizeF(rect->width()*density,rect->height()*density));
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        m_provider->startFrame(size.width(),size.height(),Color::BLACK);
        Painter painter(m_provider,"Window outline preview");
        m_provider->drawPanelTexture(RectF(0.,0.,size.width(),size.height()),m_outlineTexture,0.);
        painter.setClipRect(m_cutoutViewport);
        const auto color=Color(accentColors[m_preferences.accent]);
        windowTheme::outline(painter,pixels,Color::BLACK,std::max(3.,4.*density),0.);
        windowTheme::outline(painter,pixels,color,std::max(1.,2.*density),0.);
        // The frozen framebuffer bypasses renderPanelDeck. Paint its same
        // live docking cue over the snapshot, in logical coordinates, without
        // any fade, timer, or animation. The model's actual candidate decides
        // both the cue and the eventual placement on release.
        if(cueEdge!=DockEdge::None && cueStage.isValid()) {
            m_provider->setInterfaceTheme(m_preferences.theme,m_preferences.accent);
            painter.save();
            painter.translate(m_cutoutViewport.topLeft());
            painter.scale(density,density);
            drawDockCue(painter,cueStage,*rect,cueEdge);
#ifdef MUSE_PACKAGE_FIXTURE_TEST
            if(!activeDialog())m_uiTestPaintedWorkspaceCue=true;
#endif
            painter.restore();
        }
        painter.endDraw();
#ifdef MUSE_PACKAGE_FIXTURE_TEST
        captureUiTestFrame(size);
#endif
        m_surface.swap();
        return true;
    }

    void animateDialogClose(Painter& painter, const Size& size, double now)
    {
        if(m_frameImeOcclusion>0.||m_imePan>0.){clearDialogFrames();return;}
        if (m_deck.reducedMotion() || size != m_frameSize) {
            clearDialogFrames();
            m_frameSize = size;
            if (m_deck.reducedMotion()) {
                return;
            }
        }
        auto& current = m_currentDialogFrame;
        auto& outgoing = m_exitingDialogFrame;
        auto key = m_drawnDialog;
        if (key) { key = dialogKey(*key); }
        RectF rect;
        double density = m_density;
        if (auto* dialog = activeDialog()) {
            rect = dialog->bounds();
            if (m_preferencesOpen) {
                density = m_preferencesDensity;
            }
        } else if (m_score.scoreTextActive()) {
            key = Action::InlineDone;
            rect = RectF(0., 0., m_cutoutViewport.width() / density, 35.);
        }
        if (current.texture && current.key != key) {
            if (!m_visibleDialogs.contains(current.key)) {
                releaseDialogFrame(outgoing);
                outgoing = std::exchange(current, DialogFrame {});
                outgoing.start = now;
            } else {
                releaseDialogFrame(current);
            }
        }
        if (key && rect.isValid()) {
            const int x = std::max(int(m_cutoutViewport.left()), int(std::floor(rect.left()*density+m_cutoutViewport.left())));
            const int y = std::max(int(m_cutoutViewport.top()), int(std::floor(rect.top()*density+m_cutoutViewport.top())));
            const int w = std::min(int(m_cutoutViewport.right()), int(std::ceil(rect.right()*density+m_cutoutViewport.left()))) - x;
            const int h = std::min(int(m_cutoutViewport.bottom()), int(std::ceil(rect.bottom()*density+m_cutoutViewport.top()))) - y;
            if (w > 0 && h > 0) {
                m_provider->flush();
                if (!current.texture) {
                    glGenTextures(1, &current.texture);
                }
                glBindTexture(GL_TEXTURE_2D, current.texture);
                const bool resize = w != current.pixels.width() || h != current.pixels.height();
                if (resize) {
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                    // RGBX surfaces need a destination without an alpha channel.
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
                }
                const int bottom = size.height() - y - h;
                if (!m_windowReadback) {
                    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x, bottom, w, h);
                    m_windowReadback = glGetError() != GL_NO_ERROR;
                }
                if (m_windowReadback) {
                    // Some mobile drivers reject a direct copy from the multisampled default framebuffer.
                    std::vector<uint8_t> bytes(size_t(w) * h * 4);
                    glReadPixels(x, bottom, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
                    for (size_t a = 3; a < bytes.size(); a += 4) {
                        bytes[a] = 255;
                    }
                    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
                }
                current.key = *key;
                current.pixels = RectF(x, y, w, h);
                const bool compactPopup = *key == Action::InstrumentSetup || *key == Action::InstrumentStaffSettings;
                current.cornerRadiusPixels = *key == Action::InlineDone ? 0. :
                    windowTheme::radius(rect, compactPopup ? windowTheme::Shape::Menu : windowTheme::Shape::Window) * density;
            }
        }
        if (!outgoing.texture) {
            return;
        }
        const auto& pixels = outgoing.pixels;
        const RectF bounds((pixels.left()-m_cutoutViewport.left())/m_density, (pixels.top()-m_cutoutViewport.top())/m_density, pixels.width()/m_density, pixels.height()/m_density);
        PanelFrame frame { Panel::Properties, bounds, {}, 1., 1., false, false, false };
        PanelDeck::closeFrame(frame, now - outgoing.start);
        if (frame.opacity < .01 || key == outgoing.key) {
            releaseDialogFrame(outgoing);
            return;
        }
        const PointF pivot(bounds.center().x(), bounds.top() + PanelDeck::header / 2.);
        painter.save();
        painter.translate(pivot * (1. - frame.scale));
        painter.scale(frame.scale, frame.scale);
        m_provider->setOpacity(frame.opacity);
        m_provider->drawPanelTexture(bounds, outgoing.texture, frame.blur, outgoing.cornerRadiusPixels / m_density);
        painter.restore();
        requestFrame();
    }

    struct PanelImage {
        GLuint texture = 0;
        bool attempted = false;
    };
    enum class ListArea { None, CompactToolbars, Panel, Home, Settings, Toolbar, MainMenu, Submenu, MixerMenu, Packages, Catalog, Parts, Tabs, Editor, LayoutSidebar, LayoutContent, ExportParts, ExportSettings, ExportPicker, Reverb };
    struct ScrollTarget {
        ListArea area = ListArea::None;
        Panel panel = Panel::Count;
        PointF origin;
        size_t menuLevel=0;
    };
    struct PartTabDrag {
        enum class Axis { Undecided, Scroll, Close, Ignore };
        int index;
        Axis axis = Axis::Undecided;
        double offset = 0.;
    };
    struct RecentDocument {
        RecentScores::Entry entry;
        ByteArray contents;
        std::string source {};
    };
    enum class FileRequest {
        Open = 0x4101, Save, SaveCopy, SaveBeforeSwitch, Part, ExportFile, ExportFolder, ImportStyle, SaveStyle,
        ImportDrumset, SaveDrumset, SaveUnrolled, ImportPalette, SavePalette, ImportExtension, SaveSelection, ImportBank, PartsFolder, PartsArchive, PartsPdf, ImportWallpaper
    };
    static constexpr char scoreMime[] = "application/vnd.musescore.mscz";
    struct SelectedPlaybackLoop {
        std::weak_ptr<const ScorePlayback> playback;
        PlaybackLoop range;
    };
    struct AudioExportPart {
        std::shared_ptr<const ScorePlayback> playback;
        SoundPlan plan;
        std::vector<MixerTrackSettings> tracks;
        std::string filename;
    };
    struct PendingSounds {
        std::shared_ptr<const ScorePlayback> playback;
        SoundPlan plan;
        std::vector<size_t> missing;
        double startSeconds = 0.;
        bool startPaused = false;
        std::optional<PlaybackLoop> loop;
        std::optional<AudioExportFormat> exportFormat;
        DocumentDestination destination;
        std::vector<AudioExportPart> audioParts;
        std::string audioMime;
        bool videoExport=false;
    };
    struct AudioExportJob {
        enum class Status { Running, Saved, Cancelled, Failed };
        ~AudioExportJob() { stopAndJoin(); }
        void stopAndJoin()
        {
            cancelled = true;
            if (worker.joinable()) {
                worker.join();
            }
        }

        std::atomic<unsigned> progress { 0 };
        std::atomic<Status> status { Status::Running };
        std::atomic_bool cancelled { false };
        std::thread worker;
        DocumentDestination destination;
        size_t totalParts = 1;
        std::atomic<size_t> completedParts {0};
    };

    struct VideoPart {
        ~VideoPart(){if(pageFd>=0)::close(pageFd);}
        int pageFd=-1;
        ByteArray archive;
        String title,subtitle;
        std::string filename;
        std::shared_ptr<const ScorePlayback> playback;
        SoundPlan plan;
        std::vector<MixerTrackSettings> tracks;
        std::unique_ptr<VideoFrames> frames;
        std::vector<VideoPosition> positions;
    };
    struct VideoExportJob {
        enum class Status { Running, Saved, Cancelled, Failed };
        ~VideoExportJob(){cancelled=true;if(worker.joinable())worker.join();}
        std::atomic_bool cancelled{false};
        std::atomic<unsigned> progress{0};
        std::atomic<Status> status{Status::Running};
        VideoOptions options;
        DocumentDestination destination;
        std::vector<std::shared_ptr<VideoPart>> parts;
        std::unique_ptr<ScoreSession> snapshot;
        size_t nextPart=0,nextPage=0;
        std::optional<VideoPagePlacement> widthPlacement;
        int nextStrip=0;
        bool intro=false,outro=false,waitingSounds=false;
        std::thread worker;
    };

    void cancelFrame()
    {
        if (m_pendingFrame) {
            m_pendingFrame->activity = nullptr;
            m_pendingFrame = nullptr;
        }
        if (m_recoveryFrame) {
            m_recoveryFrame->activity = nullptr;
            m_recoveryFrame = nullptr;
        }
        if (m_readerHideFrame) {
            m_readerHideFrame->activity = nullptr;
            m_readerHideFrame = nullptr;
        }
        if (m_realtimeFrame) {
            m_realtimeFrame->activity = nullptr;
            m_realtimeFrame = nullptr;
        }
        m_realtimeDue.reset();
    }

    static constexpr double menuHeight = 30.;
    static constexpr double toolbarBottom = 66.;
    static constexpr double publishToolbarHeight = 34.;
    static constexpr double partTabHeight = PanelDeck::tabHeight;
    static constexpr double footerHeight = 33.;
    static constexpr double brailleHeight = 49.;
    double statusBarHeight() const { return m_statusBar ? footerHeight : 0.; }
#ifdef MUSE_LINUX_UI
    static constexpr double pageMargin = 14.;
#else
    static constexpr double pageMargin = 20.;
#endif


    struct SemanticControl {
        int id;
        EditorButton button;
    };

    void collectSemanticControls()
    {
        m_semanticControls.clear();
        if (m_imeActive || m_frameImeOcclusion>0. || m_filePicker) {
            return;
        }
        std::vector<RectF> covering;
        std::unordered_set<int> ids;
        for (auto it = m_buttons.rbegin(); it != m_buttons.rend(); ++it) {
            if (!it->bounds.isValid()) {
                continue;
            }
            if (std::any_of(covering.begin(), covering.end(), [&](const RectF& bounds) { return bounds.contains(it->bounds.center()); })) {
                continue;
            }
            covering.push_back(it->bounds);
            if (it->action == Action::BlockInput) {
                continue;
            }
            EditorButton button = *it;
            if (button.title.empty()) {
                button.title = actionTitle(button.action, button.argument);
            }
            if (button.title.empty()) {
                continue;
            }
            auto key = static_cast<unsigned>(button.action) * 0x100000u + (static_cast<unsigned>(button.argument) & 0xfffffu);
            while (!ids.insert(static_cast<int>(key & 0x7fffffffu)).second) {
                ++key;
            }
            m_semanticControls.push_back({ static_cast<int>(key & 0x7fffffffu), std::move(button) });
        }
        std::stable_sort(m_semanticControls.begin(), m_semanticControls.end(), [](const auto& a, const auto& b) {
            const auto first = a.button.bounds.center(), second = b.button.bounds.center();
            const auto rowA = static_cast<int>(first.y() / 12.), rowB = static_cast<int>(second.y() / 12.);
            return rowA != rowB ? rowA < rowB : first.x() < second.x();
        });
    }

    void renderSemanticFocus(Painter& painter)
    {
        if (!m_accessibilityEnabled && !m_keyboardNavigation) {
            return;
        }
        collectSemanticControls();
        const double density = m_preferencesOpen ? m_preferencesDensity : m_density;
        const auto outline = std::find_if(m_semanticControls.begin(), m_semanticControls.end(), [&](const auto& control) {
            return control.id == (m_keyboardNavigation ? m_keyboardFocus : m_a11yFocus);
        });
        if (outline != m_semanticControls.end()) {
            const auto rect = outline->button.bounds.scaled(SizeF(density / m_density, density / m_density));
            const Color ink("#0076DD");
            windowTheme::outline(painter, rect, ink, 2., windowTheme::controlRadius);
        }
        if (!m_accessibilityEnabled) {
            return;
        }
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto update = type ? env->GetMethodID(type, "updateAccessibleControls", "([I[Ljava/lang/String;)V") : nullptr;
        const auto stringClass = update ? env->FindClass("java/lang/String") : nullptr;
        if (!stringClass) {
            return;
        }
        const auto size = static_cast<jsize>(m_semanticControls.size());
        const auto info = env->NewIntArray(size * 6);
        const auto names = env->NewObjectArray(size, stringClass, nullptr);
        if (!info || !names || env->ExceptionCheck()) {
            return;
        }
        for (jsize i = 0; i < size; ++i) {
            const auto& item = m_semanticControls[i];
            const auto& bounds = item.button.bounds;
            const jint data[] { item.id, static_cast<jint>(std::floor(bounds.left()*density+m_cutoutViewport.left())),
                                static_cast<jint>(std::floor(bounds.top()*density+m_cutoutViewport.top())),
                                static_cast<jint>(std::ceil(bounds.right()*density+m_cutoutViewport.left())),
                                static_cast<jint>(std::ceil(bounds.bottom()*density+m_cutoutViewport.top())), item.button.active };
            env->SetIntArrayRegion(info, i * 6, 6, data);
            const auto text = item.button.title.toStdU16String();
            const auto name = env->NewString(reinterpret_cast<const jchar*>(text.data()), static_cast<jsize>(text.size()));
            if (!name || env->ExceptionCheck()) {
                return;
            }
            env->SetObjectArrayElement(names, i, name);
            env->DeleteLocalRef(name);
        }
        env->CallVoidMethod(m_activity->clazz, update, info, names);
    }

    bool handleControlFocus(int key, int modifiers)
    {
        if (key == AKEYCODE_F6) {
            m_keyboardNavigation = !m_keyboardNavigation;
            m_keyboardFocus = -1;
            if (!m_keyboardNavigation) {
                requestFrame();
                return true;
            }
        } else if (!m_keyboardNavigation) {
            return false;
        }
        if (key == AKEYCODE_ESCAPE) {
            m_keyboardNavigation = false;
            m_keyboardFocus = -1;
            requestFrame();
            return true;
        }
        if (key != AKEYCODE_F6 && key != AKEYCODE_TAB && key != AKEYCODE_ENTER && key != AKEYCODE_NUMPAD_ENTER && key != AKEYCODE_SPACE) {
            return false;
        }
        collectSemanticControls();
        if (m_semanticControls.empty()) {
            return false;
        }
        const auto active = std::find_if(m_semanticControls.begin(), m_semanticControls.end(), [&](const auto& control) {
            return control.id == m_keyboardFocus;
        });
        if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER || key == AKEYCODE_SPACE) {
            if (active != m_semanticControls.end()) {
                const auto button = active->button;
                activate(button.action, button.argument);
                return true;
            }
            return false;
        }
        const auto size = m_semanticControls.size();
        const bool backwards = (modifiers & AMETA_SHIFT_ON) != 0;
        const auto index = active == m_semanticControls.end() ? (backwards ? size - 1 : 0)
                           : (static_cast<size_t>(active - m_semanticControls.begin()) + (backwards ? size - 1 : 1)) % size;
        m_keyboardFocus = m_semanticControls[index].id;
        requestFrame();
        return true;
    }

    double partTabTop() const { return toolbarBottom + m_playbackExtraHeight + m_controlsExtraHeight + (m_publish ? publishToolbarHeight : m_deck.dockedToolbar() ? PanelDeck::toolbarHeight : 0.); }

    void setColorChannel(int channel, int delta, std::optional<double> x = {})
    {
        const auto& view = m_preferencesView;
        if (size_t(channel) >= view.colorTracks.size() || view.colorEditor < 0) {
            return;
        }
        auto& rgb = m_preferences.fill(view.colorEditor).rgb;
        const int shift = 16 - 8 * channel;
        int value = ((rgb >> shift) & 255) + delta;
        const auto& track = view.colorTracks[channel];
        if (x && track.isValid()) {
            value = int(std::lround(255. * (*x - track.left()) / track.width()));
        }
        rgb = (rgb & ~(255 << shift)) | (std::clamp(value, 0, 255) << shift);
        requestFrame();
    }

    void prepareHomePreview()
    {
        if (m_homeScreen.tab() == HomeScreen::Tab::Help) {
            if (m_homeScreen.instructor.isNull()) {
                m_homeScreen.instructor = Pixmap(readAsset(m_activity->assetManager, "branding/marc_sabatella.jpg"), Size(423, 423));
            }
            return;
        }
        const bool recent = m_homeScreen.tab() == HomeScreen::Tab::Recent;
        auto& store = recent ? m_recentScores : m_scoreLibrary;
        for (const auto& entry : store.entries()) {
            if (!entry.preview.isNull()) {
                continue;
            }
            const auto key = (recent ? "R" : "L") + entry.id + ":" + std::to_string(int64_t(entry.modified.time_since_epoch().count()));
            if (!m_previewAttempts.insert(key).second) {
                continue;
            }
            // Import at most one missing cover per frame. Keep the open document,
            // its undo stack and any unsaved edits out of the library thumbnail.
            requestFrame();
            ScoreSession preview;
            if (preview.openSharedScore(store.read(entry), entry.title) && preview.pageCount()) {
                // Match desktop thumbnails: always depict page one, even if
                // the score was last saved in continuous/system view.
                preview.setLayoutMode(LayoutMode::PAGE);
                const auto page = preview.pageSize(0);
                const double longest = std::max(page.width(), page.height());
                if (longest > 0.) {
                    const unsigned dpi = std::clamp(284. * draw::DPI / longest, 1., 300.);
                    auto raster = ScorePageCache::capturePrintedPage(m_provider, preview, 0, dpi, false);
                    if (!raster.rgba.empty()) {
                        store.cachePreview(entry, encodePng(raster, dpi));
                    }
                }
            }
            break;
        }
    }

    void setInterfaceScale(int percent)
    {
        if (m_preferences.scale == percent) {
            return;
        }
        m_preferences.scale = percent;
        const double nextDensity = interfaceDensity(m_systemDensity, percent);
        m_pan = m_pan * (m_density / nextDensity);
        m_density = nextDensity;
        requestFrame();
    }

    void endInterfaceScalePreview(bool cancel)
    {
        if(!m_adjustInterfaceScale)return;
        if(cancel)setInterfaceScale(m_interfaceScaleBeforeDrag);
        m_adjustInterfaceScale=false;
        m_scalePreviewFade.begin(1.,windowClock(),!m_deck.reducedMotion());
        m_preferencesDensity=m_density;
        m_preferencesView.revealInterfaceScale=true;
        m_scroll.stop();
        m_list={};
        requestFrame();
    }

    bool finishPreferences(bool save)
    {
        if (!m_preferencesOpen) {
            return true;
        }
        endInterfaceScalePreview(false);
        if (!save) {
            setInterfaceScale(m_originalPreferences.scale);
            m_preferences = m_originalPreferences;
        } else {
            const auto& proposed = m_preferencesView.shortcuts;
            const bool remapped = !std::equal(proposed.begin(), proposed.end(), m_shortcuts.begin(),
                                              [](const auto& a, const auto& b) { return a.chord == b.chord; });
            if (remapped && !saveEditorShortcuts(m_shortcutPath, proposed)) {
                m_preferencesView.saveError = true;
                return false;
            }
            if (m_preferences != m_originalPreferences && !saveInterfacePreferences(m_interfacePreferencesPath, m_preferences)) {
                if (remapped) {
                    saveEditorShortcuts(m_shortcutPath, m_shortcuts);
                }
                m_preferencesView.saveError = true;
                return false;
            }
            m_shortcuts = proposed;
            if (m_preferences.recoverySeconds != m_originalPreferences.recoverySeconds && m_recoveryFrame) {
                m_recoveryFrame->activity = nullptr;
                m_recoveryFrame = nullptr;
            }
        }
        if (!applyLanguage(m_preferences.language)) m_notice = u"Language pack unavailable";
        m_followPlayback = m_preferences.followPlayback;
        m_brailleShortValues = m_preferences.shortBraille;
        m_preferencesOpen = false;
        m_scalePreviewFade.reset();
        m_interfaceScaleDragTrack={};
        m_scalePreviewPanel={};
        applyMotionPreference();
        applySnapPreferences();
        pruneCustomWallpapers(false);
        return true;
    }

    Action dialogKey(Action close) const
    {
        if (close == Action::EditPanelClose && m_editPanel == EditPanel::InstrumentSetup) return Action::InstrumentSetup;
        if (close == Action::EditPanelClose && m_editPanel == EditPanel::InstrumentStaffSettings) return Action::InstrumentStaffSettings;
        if (close == Action::CatalogCancel && m_catalog.pickingInstrument()) {
            return Action::InstrumentReplace;
        }
        if (close == Action::CatalogCancel && m_catalog.addingInstruments()) {
            return Action::AddInstruments;
        }
        return close == Action::TextCancel && (m_imeActive||m_frameImeOcclusion>0.) ? Action::TextAppKeyboard : close;
    }

    DialogWindow* activeDialog()
    {
        if(m_frameImeOcclusion>0. && m_textPurpose!=TextPurpose::None)return nullptr;
        const auto close = dismissAction();
        if (close && close == m_drawnDialog) {
            const auto window = m_dialogs.find(dialogKey(*close));
            if (window != m_dialogs.end()) {
                return &window->second;
            }
        }
        return nullptr;
    }

    RectF dialogBounds(const RectF& screen, Action close, const SizeF& preferred, const SizeF& minimum,
                       bool alignTop = false)
    {
        m_visibleDialogs.insert(dialogKey(close));
        if (dismissAction() == close) {
            m_drawnDialog = close;
        }
        auto& window = m_dialogs.try_emplace(dialogKey(close), minimum).first->second;
        window.setOutlineDrag(m_preferences.outlineWindowDrag);
        window.setTransientScale(m_systemBarsWindowScale);
        const double margin = std::min(9., std::min(screen.width(), screen.height()) / 4.);
        auto stage = screen.adjusted(margin, margin, -margin, -margin);
        if (!m_home) {
            const double coordinateScale = close == Action::PreferencesDone ? m_density / m_preferencesDensity : 1.;
            const double top = std::max(stage.top(), m_headerHeight * coordinateScale + margin);
            const double bottom = std::min(stage.bottom(), m_canvas.bottom() * coordinateScale - margin);
            const RectF workspace(stage.left(), top, stage.width(), std::max(0., bottom - top));
            // Score dialogs stay in the workspace whenever their minimum
            // responsive controls fit. A true modal in very short landscape
            // or with the IME visible may need the full available screen
            // so text fields and confirmation buttons never become unreachable.
            if (workspace.isValid() && workspace.width() >= minimum.width() && workspace.height() >= minimum.height()) {
                stage = workspace;
            }
        }
        return window.layout(stage, preferred, windowClock(), m_deck.reducedMotion(), alignTop,
                             (dialogKey(close) == Action::InstrumentSetup || dialogKey(close) == Action::InstrumentStaffSettings) ? m_gearAnchor : std::nullopt,
                             !m_previousVisibleDialogs.contains(dialogKey(close)));
    }

    void cancelDialogInput()
    {
        if (m_dialogInput) {
            m_dialogInput->second->cancel();
        }
        m_dialogInput.reset();
        m_ignoreDialogRelease = false;
    }

    bool handleDialogMotion(AInputEvent* event, int action, const PointF& point, size_t count, double density)
    {
        if (m_ignoreDialogRelease) {
            if (action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
                m_ignoreDialogRelease = false;
            }
            if (action != AMOTION_EVENT_ACTION_DOWN) {
                return true;
            }
        }
        if (!m_dialogInput) {
            return false;
        }
        auto [close, window] = *m_dialogInput;
        if ((action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) && count == 1) {
            window->checkEdgeHold(point, windowClock());
        }
        const auto mode = window->mode();
        if (window != activeDialog() || !mode) {
            cancelDialogInput();
            return true;
        }
        const double now = windowClock();
        const bool body = *mode == PanelDeck::Mode::Body;
        if (*mode == PanelDeck::Mode::Resize) {
            m_scroll.stop();
            m_list = {};
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            if (count == 2 && *mode != PanelDeck::Mode::Held) {
                const PointF second=logicalMotionPoint(event,1,density);
                if (window->bounds().contains(point) && window->bounds().contains(second)) {
                    window->beginPinch(point, second);
                } else {
                    cancelDialogInput();
                    m_ignoreDialogRelease = true;
                }
            } else {
                window->hold();
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && !body) {
            if (*mode == PanelDeck::Mode::Pinch && count == 2) {
                window->pinch(point,logicalMotionPoint(event,1,density));
            } else {
                window->move(point, now);
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_POINTER_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            m_dialogInput.reset();
            m_ignoreDialogRelease = action == AMOTION_EVENT_ACTION_POINTER_UP;
            if (window->finish(point, now, action == AMOTION_EVENT_ACTION_CANCEL)) {
                activate(close);
            }
            requestFrame();
            return !body || m_ignoreDialogRelease;
        }
        return false;
    }

    void renderWindowOverview(Painter& painter, const RectF& screen)
    {
        const auto names = m_score.partNames();
        std::vector<WindowPart> parts;
        parts.reserve(names.size());
        const auto active = m_score.activePart();
        for (size_t i = 0; i < names.size(); ++i) {
            parts.push_back({ names[i], m_score.isPartTabOpen(i), active == i });
        }
        std::array<WindowPanel, panelIndex(Panel::Count)> panels {};
        for (size_t i = 0; i < panels.size(); ++i) {
            panels[i] = { panelTitles[i], Action::PanelToggle, panelOpen(static_cast<Panel>(i)), int(i) };
        }
        constexpr Action close = Action::WindowOverviewClose;
        const SizeF minimum(290., 179.);
        const auto panel = dialogBounds(screen, close, SizeF(590., 274.), minimum);
        const auto interaction = drawWindowOverview(painter, m_buttons, screen, m_score.title(), parts, panels,
                                                    m_windowPartScroll, m_windowPanelScroll, panel);
        m_windowPartsViewport = interaction.scrollArea;
        m_windowPanelsViewport = interaction.panelScrollArea;


    }

    void scrollWindowOverview(const PointF& origin, double distance)
    {
        if (m_preferencesOpen) {
            auto& view = m_preferencesView;
            if (view.languageCursor >= 0 && view.languageMenu.contains(origin)) {
                view.languageScroll += distance;
                requestFrame();
                return;
            }
            if (view.sidebar.contains(origin)) {
                view.sidebarScroll += distance;
            } else if (view.body.contains(origin)) {
                view.scroll += distance;
            }
            view.languageCursor = -1;
        } else if (m_windowPartsViewport.contains(origin)) {
            m_windowPartScroll += distance;
        } else if (m_windowPanelsViewport.contains(origin)) {
            m_windowPanelScroll += distance;
        } else {
            return;
        }
        requestFrame();
    }

    enum class TextPurpose { None, NewWorkspace, RenameWorkspace, SearchLibrary, Rehearsal, Metadata, CustomMetadataName, CustomMetadataValue, Layout, Inspector, MeasureCount, ExportPages, ExportResolution, PlaybackTempo, EffectParameter, TupletRatio, RehearsalLabel, RepeatProperty,
                             CatalogSearch, SoundLibrarySearch, PaletteSearch, InstrumentName, InstrumentTuning, NewPart, RenamePart, CopyPart };
    enum class ExportFormat { MusicXml, CompressedMusicXml, Mei, Lrc, Midi, Wave, Flac, Mp3, Ogg, Pdf, Png, Svg, LegacyMusicXml, Mnx, Aac, Brf, Mp4 };
    enum class ExportPicker { None, Format, MusicXmlType, SampleRate, SampleFormat, BitRate, MnxIndent, VideoResolution };
    enum class ExportPageScope { Current, All, Range };
    struct PageExportJob {
        ~PageExportJob()
        {
            if (fd >= 0) {
                close(fd);
            }
        }

        ExportFormat format = ExportFormat::Pdf;
        LayoutMode previousLayout = LayoutMode::PAGE;
        size_t previousPage = 0;
        PointF previousPan;
        std::vector<size_t> pages;
        size_t next = 0;
        unsigned dpi = 300;
        bool transparent = false;
        bool grayscale = false;
        bool legacyParts = false;
        bool selectedPageRange = false;
        int fd = -1;
        std::unique_ptr<PdfWriter> pdf;
        std::vector<std::optional<size_t>> parts;
        std::optional<size_t> originalPart;
        size_t partIndex = 0;
        bool partActive = false;
        bool wasOpen = false;
        DocumentDestination destination;
    };
    struct ExportOption {
        const char16_t* label;
        const char* filename;
        const char* mimeType;
        const char16_t* originalLabel;
        const char16_t* extension;
        Icon icon;
    };
    static constexpr ExportOption exportOptions[] {
        { u"MusicXML (.musicxml)", "MuseScore score.musicxml", "application/vnd.recordare.musicxml+xml", u"MusicXML", u" (.musicxml)", Icon::SCORE },
        { u"MusicXML compressed (.mxl)", "MuseScore score.mxl", "application/vnd.recordare.musicxml", u"MusicXML", u" (.mxl)", Icon::NEW_FILE },
        { u"MEI (.mei)", "MuseScore score.mei", "application/mei+xml", u"MEI", u" (.mei)", Icon::MUSIC_NOTES },
        { u"Lyrics (.lrc)", "MuseScore lyrics.lrc", "text/plain", u"LRC file", u" (.lrc)", Icon::LYRICS },
        { u"MIDI (.mid)", "MuseScore score.mid", "audio/midi", u"MIDI file", u" (.mid)", Icon::MIDI_INPUT },
        { u"WAV audio (.wav)", "MuseScore audio.wav", "audio/wav", u"WAV audio", u" (.wav)", Icon::WAVEFORM },
        { u"FLAC audio (.flac)", "MuseScore audio.flac", "audio/flac", u"FLAC audio", u" (.flac)", Icon::MIXER },
        { u"MP3 audio (.mp3)", "MuseScore audio.mp3", "audio/mpeg", u"MP3 audio", u" (.mp3)", Icon::AUDIO },
        { u"Ogg Opus (.ogg)", "MuseScore audio.ogg", "audio/ogg", u"OGG audio", u" (.ogg, Opus)", Icon::SHARE_AUDIO },
        { u"PDF document (.pdf)", "MuseScore score.pdf", "application/pdf", u"PDF file", u" (.pdf)", Icon::PAGE_VIEW },
        { u"PNG image (.png)", "MuseScore score.png", "image/png", u"PNG images", u" (.png)", Icon::IMAGE_MOUNTAINS },
        { u"SVG vector image (.svg)", "MuseScore score.svg", "image/svg+xml", u"SVG images", u" (.svg)", Icon::FRAME_SQUARE },
        { u"MusicXML (.xml)", "MuseScore score.xml", "application/xml", u"MusicXML", u" (.xml)", Icon::TEXT_FRAME },
        { u"MNX experimental (.mnx)", "MuseScore score.mnx", "application/json", u"MNX (experimental)", u" (.mnx)", Icon::SCORE },
        { u"AAC audio (.aac)", "MuseScore audio.aac", "audio/aac", u"AAC audio", u" (.aac)", Icon::AUDIO },
        { u"Braille (.brf)", "MuseScore score.brf", "text/plain", u"Braille (basic bar-over-bar)", u" (.brf)", Icon::BRAILLE },
        { u"MP4 video (.mp4)", "MuseScore video.mp4", "video/mp4", u"MP4 video", u" (.mp4)", Icon::VIDEO },
    };
    static bool videoHeightAvailable(int height)
    {
        if(height!=1080 && height!=1440 && height!=2160)return false;
        static std::map<int,bool> support;
        if(!support.contains(height)){
            VideoOptions options;options.height=height;options.width=height*16/9;
            support.emplace(height,videoResolutionAvailable(options));
        }
        return support.at(height);
    }
    static bool exportFormatAvailable(ExportFormat format)
    {
        switch (format) {
        case ExportFormat::Mnx:
#ifdef MUSE_PORT_MNX_EXPORT
            return true;
#else
            return false;
#endif
        case ExportFormat::Aac: return aacExportAvailable();
        case ExportFormat::Mp4: return aacExportAvailable() && (videoHeightAvailable(1080)||videoHeightAvailable(1440)||videoHeightAvailable(2160));
        default: return true;
        }
    }
    using Menu = EditorMenu;
    struct ViewModeChoice {
        LayoutMode mode;
        const char16_t* name;
        Icon icon;
    };
    static constexpr ViewModeChoice viewModes[] {
        { LayoutMode::PAGE, u"Page view", Icon::PAGE_VIEW },
        { LayoutMode::LINE, u"Continuous view (horizontal)", Icon::CONTINUOUS_VIEW },
        { LayoutMode::SYSTEM, u"Continuous view (vertical)", Icon::CONTINUOUS_VIEW_VERTICAL },
        { LayoutMode::HORIZONTAL_FIXED, u"Single system (fixed spacing)", Icon::CONTINUOUS_VIEW },
        { LayoutMode::FLOAT, u"Floating", Icon::PAGE_VIEW }
    };

    void report(const Ret& result)
    {
        m_error = result ? String() : result.text().empty() ? uiText(u"Unable to open the score") : String::fromStdString(result.text());
        if (!result) {
            __android_log_print(ANDROID_LOG_WARN, logTag, "Score operation failed (%d): %s", result.code(), result.text().c_str());
        }
    }

    void button(Painter& painter, const RectF& rect, const String& title, Action action, bool active = false,
                int argument = 0, bool enabled = true, bool leftAligned = false, const RectF& clip = {})
    {
        textButton(painter, m_buttons, rect, title, action, argument, active, enabled, leftAligned, clip);
    }

    void button(Painter& painter, const RectF& rect, const char16_t* title, Action action, bool active = false,
                int argument = 0, bool enabled = true, bool leftAligned = false, const RectF& clip = {})
    {
        textButton(painter, m_buttons, rect, title, action, argument, active, enabled, leftAligned, clip);
    }

    template<class Text>
    void modalLabel(Painter& painter,const RectF& bounds,const Text& title,int size,Color color,int align=AlignVCenter)
    {
        const auto r=uiFitRow(painter,bounds,std::min(32.,bounds.width()));
        if(!r.isValid())return;
        if(r==bounds){label(painter,bounds,title,size,color,align);return;}
        painter.save();painter.setClipRect(r);label(painter,r,title,size,color,align);painter.restore();
    }

    struct ModalButton { RectF bounds; String title; Action action; bool active=false; int argument=0; bool enabled=true; };
    void modalButtons(Painter& painter,const RectF& row,std::initializer_list<ModalButton> items)
    {
        std::vector<RectF> preferred;for(const auto& item:items)preferred.push_back(item.bounds);
        const auto plan=uiFitDenseRow(painter,preferred,row,24.);
        size_t i=0;for(const auto& item:items){
            const auto r=plan[i++];if(!r.isValid())continue;
            button(painter,r,item.title,item.action,item.active,item.argument,item.enabled,false,row);
        }
    }

    void tool(Painter& painter, const RectF& rect, Icon icon, Action action, bool active = false, bool enabled = true)
    {
        iconButton(painter, m_buttons, rect, icon, action, 0, active, enabled);
    }

    static void drawDockGrip(Painter& painter, const RectF& rect, const Color& color = windowTheme::title)
    {
        // Shared six-dot glyph: keep the original dot size and touch target,
        // increase pitch, and align the artwork closer to the dock content.
        constexpr double dot=2., pitch=5., rightInset=8.;
        const double glyphWidth=dot+pitch, glyphHeight=dot+2.*pitch;
        if(rect.width()<glyphWidth||rect.height()<glyphHeight)return;
        const double left=std::max(rect.left(),rect.right()-rightInset-glyphWidth);
        const double top=rect.center().y()-glyphHeight*.5;
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 2; ++column) {
                painter.fillRect(RectF(left+pitch*column,top+pitch*row,dot,dot),color);
            }
        }
    }

    bool headerPlaybackVisible() const
    {
        return playbackHeaderVisible(m_playbackToolbar, panelOpen(Panel::Playback));
    }

    std::pair<double,DesktopHeaderLayout> desktopHeaderGeometry(double width) const
    {
        double left = 0.;
        auto add = [&](const char16_t* key, bool selected) {
            auto font = editorMenuFont(14);
            font.setBold(selected);
            left += std::min(std::ceil(FontMetrics(font).width(uiText(key))) + 24.,
                             desktopNavigationTabLimit(width, m_score.pageCount() ? 3 : 2));
        };
        add(u"Home", m_home);
        add(u"Score", !m_home && !m_publish);
        if (m_score.pageCount()) add(u"Publish", m_publish);
        left += 8.;
        const double groupWidth = std::ceil(FontMetrics(editorMenuFont(13)).width(uiText(u"Parts"))) + 40.
                                  + std::ceil(FontMetrics(editorMenuFont(13)).width(uiText(u"Mixer"))) + 40.;
        return {left,desktopHeaderLayout(width,left,groupWidth,headerPlaybackVisible())};
    }

    RectF scoreControlsHeaderSlot(double width) const
    {
        const auto [left,layout]=desktopHeaderGeometry(width);
        const double available = (layout.full?layout.playbackLeft:layout.groupLeft) - left - 4.;
        const auto controls = scoreControlItems();
        const double minimum = controls.size()*scoreControlCell+scoreControlsHeaderInset;
        if (available < minimum) return {};
        double natural = scoreControlsHeaderInset;
        const FontMetrics metrics(editorMenuFont(12));
        for (const auto& control : controls) natural += scoreControlsLabelWidth(metrics.width(control.title));
        const double w = std::min(natural, available);
        return { left, menuHeight, w, toolbarBottom - menuHeight };
    }

    void renderDockedScoreControls(Painter& painter, double width)
    {
        m_headerScoreControlsGrip = {};
        m_headerScoreControlsDockTarget = {};
        if (m_home || m_publish || !m_score.pageCount()) return;
        auto slot = scoreControlsHeaderSlot(width);
        if (!slot.isValid()) slot = m_controlsExtraHeight > 0.
                ? RectF(0., toolbarBottom + m_playbackExtraHeight, width, m_controlsExtraHeight)
                : RectF(0., menuHeight, width, toolbarBottom - menuHeight);
        m_headerScoreControlsDockTarget = slot;
        if (!m_deck.dockedScoreControls()) return;
        if (m_controlsExtraHeight > 0.) {
            painter.fillRect(slot, windowTheme::background);
            painter.fillRect(RectF(slot.left(), slot.bottom()-1., slot.width(), 1.), windowTheme::stroke);
        }
        const RectF grip(slot.left(), slot.top(), panelDockGripWidth, slot.height());
        // Same glyph and 44-unit target as the other docked toolbars.
        m_headerScoreControlsGrip = grip.adjusted(0., 0., 8., 0.);
        drawDockGrip(painter, m_headerScoreControlsGrip);
        m_buttons.push_back({ m_headerScoreControlsGrip, Action::BlockInput, 0, uiText(u"Undock score controls toolbar") });
        renderScoreControls(painter, slot.adjusted(panelTouchGripSize, 1., -2., -1.), true);
    }

    CutoutMotionFrame animateCutoutGroup(Painter& painter,CutoutGroupMotion& state,
                                       const std::vector<RectF>& preferred,std::vector<RectF>& target,
                                       const RectF& row,const std::vector<uint64_t>& keys={})
    {
        if(!uiCutoutsActive(painter)||m_preferences.disableAnimations){state.clear();return {};}
        auto stableKeys=keys;
        if(stableKeys.empty())for(size_t i=0;i<preferred.size();++i)stableKeys.push_back(i);
        auto frame=uiAnimateControls(painter,state,preferred,target,row,stableKeys,windowClock());
        if(frame.animating)requestFrame();
        if(frame.bounds.size()==target.size())target=frame.bounds;
        return frame;
    }
    // A transition uses the same rectangle for paint and hit-testing. The
    // opacity scope is only needed for a discontinuous (cutout-crossing) move.
    bool beginCutoutOpacity(Painter& painter,const CutoutMotionFrame& frame,size_t index)
    {
        if(index>=frame.opacity.size()||frame.opacity[index]>=1.)return false;
        painter.save();m_provider->setOpacity(frame.opacity[index]);return true;
    }
    void renderCompactHeader(Painter& painter,double width,double position)
    {
        const auto navFont=editorMenuFont(14);
        struct Navigation {const char16_t* title;Action action;bool selected;};
        const Navigation nav[]{{u"Home",Action::Home,m_home},{u"Score",Action::Score,!m_home&&!m_publish},
                               {u"Publish",Action::PublishPreview,m_publish}};
        std::array<double,3> navWidths{};
        double navigationWidth=0.;
        for(size_t i=0;i<3;++i) {
            auto font=navFont;font.setBold(nav[i].selected);
            navWidths[i]=std::ceil(FontMetrics(font).width(uiText(nav[i].title)))+18.;
            navigationWidth+=navWidths[i];
        }
        const bool hasScore=m_score.pageCount()!=0;
        const bool scoreDocked=!m_publish&&m_deck.dockedScoreControls();
        const double scoreWidth=scoreDocked?panelTouchGripSize+scoreControlItems().size()*scoreControlCell:0.;
        const double transportWidth=headerPlaybackVisible()?dockedPlaybackNaturalWidth(true):0.;
        // Keep the desktop's logical ordering: navigation, score controls,
        // transport, undo / redo, then the separate rightmost window group.
        const double toolsWidth=compactToolbarGroupWidth+2.*compactToolbarCell+8.;
        const double gap=2.;
        const double natural=navigationWidth+gap+toolsWidth+scoreWidth+transportWidth;
        const RectF wholeRow(0.,menuHeight,width,compactToolbarHeight);
        const auto lanes=uiRowIntervals(painter,wholeRow);
        const bool split=lanes.size()>1;
        const auto safeRow=split?wholeRow:uiFitRow(painter,wholeRow,40.);
        const double rowWidth=safeRow.isValid()?safeRow.width():width;
        const double spacer=std::max(0.,rowWidth-natural);
        const double content=natural+spacer;
        const auto geometry=compactToolbarLayout(rowWidth,content,m_compactToolbarScroll);
        m_compactToolbarScroll=geometry.scroll;
        m_compactToolbarOverflow=geometry.overflow;
        const RectF row(safeRow.isValid()?safeRow.left():0.,menuHeight,geometry.viewportWidth,compactToolbarHeight);
        m_compactToolbarViewport=row;
        const RectF view=row.adjusted(0.,1.,0.,-1.);
        m_headerWide=true; // Parts and Mixer are directly available in the shared strip.
        if(!m_publish) {
            m_headerScoreControlsDockTarget=row;
            if(m_playbackToolbar)m_headerPlaybackDockTarget={row.left(),row.top(),row.right(),row.bottom()};
        }
        painter.save();
        painter.setClipRect(view);
        double x=view.left()-geometry.scroll;
        std::vector<RectF> navBase;double navX=x;
        for(auto w:navWidths){navBase.emplace_back(navX,view.top(),w,view.height());navX+=w;}
        auto navPlan=split?uiFitControls(painter,navBase,RectF(view.left(),view.top(),navigationWidth+gap+(scoreDocked?0.:spacer),view.height()),30.):navBase;
        const auto navMotion=animateCutoutGroup(painter,m_cutoutNavMotion,navBase,navPlan,view);
        for(size_t i=0;i<3;++i) {
            const RectF base=navBase[i];
            const auto tab=navPlan[i].isValid()?navPlan[i]:uiFitControl(painter,base,22.,20.);
            if(!tab.isValid()){x+=navWidths[i];continue;}
            const bool faded=beginCutoutOpacity(painter,navMotion,i);
            auto font=navFont;font.setBold(nav[i].selected);
            const auto text=uiText(nav[i].title);
            const auto ratio=std::min(1.,std::max(1.,tab.width()-7.)/std::max(1.,FontMetrics(font).width(text)));
            if(ratio<1.)font.setPointSizeF(14.*ratio*72./draw::DPI);
            windowTheme::segmentedSurface(painter,tab,nav[i].selected,true);
            painter.setFont(font);painter.setPen(Pen(windowTheme::title));
            painter.drawText(tab,AlignCenter,text);
            if(const auto visible=tab.intersected(view);visible.isValid())
                m_buttons.push_back({visible,nav[i].action,0,uiText(nav[i].title),nav[i].selected});
            if(faded)painter.restore();
            x+=navWidths[i];
        }
        x+=gap;
        const auto toolIcon=[&](Icon glyph,Action action,const char16_t* title,bool active,bool enabled) {
            const RectF base(x,view.top(),compactToolbarCell,view.height());
            const auto cell=split?uiFitControl(painter,base,18.,20.):base;
            if(cell.isValid())iconButton(painter,m_buttons,cell,glyph,action,0,active,enabled,view,uiText(title));
            x+=compactToolbarCell;
        };
        if(scoreDocked) {
            const auto grip=uiFitControl(painter,RectF(x,view.top(),panelTouchGripSize,view.height()),14.,20.);
            m_headerScoreControlsGrip=grip.intersected(view);
            if(grip.isValid())drawDockGrip(painter,grip);
            if(m_headerScoreControlsGrip.isValid())m_buttons.push_back({m_headerScoreControlsGrip,Action::BlockInput,0,uiText(u"Undock score controls toolbar")});
            renderScoreControls(painter,RectF(x+panelTouchGripSize,view.top(),scoreWidth-panelTouchGripSize,view.height()),true,view,true);
            x+=scoreWidth;
        }
        const auto playbackLane=split?RectF(x,view.top(),spacer+transportWidth,view.height()):RectF{};
        x+=spacer;
        if(headerPlaybackVisible()) {
            renderDockedPlayback(painter,RectF(x,view.top(),transportWidth,view.height()),position,view,true,playbackLane);
            x+=transportWidth;
        }
        toolIcon(Icon::UNDO,Action::Undo,u"Undo",false,m_score.canUndo()&&!m_publish);
        toolIcon(Icon::REDO,Action::Redo,u"Redo",false,m_score.canRedo()&&!m_publish);
        painter.fillRect(RectF(x+3.,view.top()+6.,1.,std::max(0.,view.height()-12.)),windowTheme::stroke);
        x+=8.;
        toolIcon(Icon::LIST,Action::WindowOverview,u"Windows",m_windowOverview,hasScore);
        toolIcon(Icon::SCORE,Action::Parts,u"Parts",m_partsOpen,hasScore&&!m_publish);
        toolIcon(Icon::MIXER,Action::Mixer,u"Mixer",panelOpen(Panel::Mixer),hasScore&&!m_publish);
        painter.restore();
        paintHorizontalOverflowDissolve(painter,row,geometry.contentWidth,geometry.scroll,windowTheme::background);
        painter.fillRect(RectF(0.,toolbarBottom-1.,width,1.),windowTheme::stroke);
    }

    void renderHeader(Painter& painter, double width, double position)
    {
        m_headerPlaybackDockTarget = {};
        m_headerPlaybackGrip = {};
        m_headerScoreControlsGrip = {};
        m_headerScoreControlsDockTarget = {};
        painter.fillRect(RectF(0, 0, width, toolbarBottom), windowTheme::background);
        const auto menuFont = editorMenuFont(int(desktopMenuFontSize));
        const FontMetrics metrics(menuFont);
        std::array<std::pair<String, double>, editorMenuTabs.size()> tabs;
        double nominalWidth = 0.;
        for (size_t i = 0; i < tabs.size(); ++i) {
            auto title = uiText(editorMenuTabs[i].title);
            const double tabWidth = std::max(editorMenuTabs[i].width, std::ceil(metrics.width(title)) + 18.);
            tabs[i] = { std::move(title), tabWidth };
            nominalWidth += tabWidth;
        }
        double scale = desktopMenuScale(width, nominalWidth);
        const RectF menuRow(0.,0.,width,menuHeight);
        std::vector<RectF> preferred;
        double menuX=0.;
        for(const auto& entry:tabs) {
            const double w=entry.second*scale;
            preferred.emplace_back(menuX,1.,w,menuHeight-2.);
            menuX+=w;
        }
        preferred.emplace_back(width-39.,0.,37.,menuHeight);
        auto slots=uiFitControls(painter,preferred,menuRow,20.);
        if(std::any_of(slots.begin(),slots.end(),[](const auto& r){return !r.isValid();})) {
            // Dense menus need real reflow. A common available span keeps
            // every action reachable rather than drawing icons under a notch.
            const auto safe=uiFitRow(painter,menuRow,60.);
            if(safe.isValid()) {
                scale=desktopMenuScale(safe.width(),nominalWidth);
                slots.clear();double x=safe.left();
                for(const auto& entry:tabs) {const double w=entry.second*scale;slots.emplace_back(x,1.,w,menuHeight-2.);x+=w;}
                slots.emplace_back(safe.right()-39.,0.,37.,menuHeight);
            }
        }
        const auto menuMotion=animateCutoutGroup(painter,m_cutoutMenuMotion,preferred,slots,menuRow);
        auto scaledMenuFont = menuFont;
        scaledMenuFont.setPointSizeF(std::max(1., desktopMenuFontSize * scale) * 72. / draw::DPI);
        for (size_t i = 0; i < tabs.size(); ++i) {
            const auto& menu = editorMenuTabs[i];
            const auto& [title, nominal] = tabs[i];
            const RectF tab=slots[i];
            if(!tab.isValid())continue;
            const bool faded=beginCutoutOpacity(painter,menuMotion,i);
            const bool active = m_menu == menu.menu;
            if (active) {
                windowTheme::fill(painter, tab.adjusted(1., 1., -1., -1.), Color("#BCD9F3"));
                m_menuX = tab.left();
            }
            painter.save();
            painter.setClipRect(tab);
            auto actualFont=scaledMenuFont;
            const auto area=tab.adjusted(4.*scale,0.,-4.*scale,0.);
            const double ratio=std::min(1.,std::max(1.,area.width())/std::max(1.,FontMetrics(actualFont).width(title)));
            if(ratio<1.)actualFont.setPointSizeF(std::max(1.,desktopMenuFontSize*scale*ratio)*72./draw::DPI);
            painter.setFont(actualFont);
            painter.setPen(Pen(windowTheme::title));
            painter.drawText(area,AlignCenter,title);
            painter.restore();
            m_buttons.push_back({ tab, Action::Menu, static_cast<int>(menu.menu), title, active });
            if(faded)painter.restore();
        }
        if(slots.back().isValid()){const bool faded=beginCutoutOpacity(painter,menuMotion,slots.size()-1);tool(painter,slots.back(),Icon::SETTINGS_COG,Action::Preferences,m_preferencesOpen);if(faded)painter.restore();}
        painter.fillRect(RectF(0, menuHeight - 1., width, 1.), Color("#CED1D4"));

        if (m_compactToolbars) {
            renderCompactHeader(painter,width,position);
            if(m_publish)renderPublishToolbar(painter,width);
            renderPartTabs(painter);
            painter.fillRect(RectF(m_scoreCanvas.left(),m_headerHeight-1.,m_scoreCanvas.width(),1.),windowTheme::stroke);
            return;
        }
        // Use the desktop navigation strip and measure translations before
        // placing the action buttons. Keep the active tab underlined.
        double left = 0.;
        const auto tabButton = [&](const char16_t* name, Action action, bool selected, bool enabled) {
            const auto title = uiText(name);
            auto font = editorMenuFont(14);
            font.setBold(selected);
            const double w = std::min(std::ceil(FontMetrics(font).width(title)) + 24., desktopNavigationTabLimit(width, m_score.pageCount() ? 3 : 2));
            const RectF tab(left, menuHeight, w, toolbarBottom - menuHeight);
            windowTheme::segmentedSurface(painter, tab, selected, enabled);
            painter.save();
            painter.setClipRect(tab);
            painter.setFont(font);
            painter.setPen(Pen(windowTheme::title));
            painter.drawText(tab, AlignCenter, title);
            painter.restore();
            if (enabled) {
                m_buttons.push_back({ tab, action, 0, title, selected });
            }
            left += w;
        };
        tabButton(u"Home", Action::Home, m_home, true);
        tabButton(u"Score", Action::Score, !m_home && !m_publish, m_score.pageCount());
        if (m_score.pageCount()) tabButton(u"Publish", Action::PublishPreview, m_publish, true);
        left += 8.;
        if (m_home) {
            if (m_score.pageCount()) {
                iconButton(painter, m_buttons, RectF(width - 6. - desktopOverviewWidth, menuHeight + 3., desktopOverviewWidth - 2., 30.),
                           Icon::LIST, Action::WindowOverview, 0, m_windowOverview, true, {}, uiText(u"Windows"));
            }
            return;
        }

        const bool hasScore = m_score.pageCount() != 0;
        const auto groupWidth = [](const String& title) {
            return std::ceil(FontMetrics(editorMenuFont(13)).width(title)) + 40.;
        };
        const auto partsTitle = uiText(u"Parts");
        const auto mixerTitle = uiText(u"Mixer");
        const double partsWidth = groupWidth(partsTitle);
        const double mixerWidth = groupWidth(mixerTitle);
        const auto layout = desktopHeaderLayout(width, left, partsWidth + mixerWidth, headerPlaybackVisible());
        m_headerWide = layout.full;
        if (hasScore && !m_publish && m_playbackToolbar) {
            m_headerPlaybackDockTarget = headerPlaybackVisible()
                ? dockedPlaybackHeaderTarget(layout,width,menuHeight,toolbarBottom,m_playbackExtraHeight)
                : detachedPlaybackHeaderTarget(desktopHeaderLayout(width,left,partsWidth+mixerWidth,true),width,menuHeight,toolbarBottom);
        }
        const Color disabled("#A1A4B0");
        const auto namedIcon = [&](const RectF& rect, Icon icon, const String& name, Action action, bool selected, bool enabled) {
            if (selected && enabled) windowTheme::fill(painter, rect.adjusted(1., 1., -1., -1.), windowTheme::secondary);
            drawEditorIcon(painter, RectF(rect.left() + 3., rect.top(), 30., rect.height()), icon, enabled);
            label(painter, rect.adjusted(34., 0., -4., 0.), name, 13, enabled ? windowTheme::title : disabled, AlignVCenter);
            if (enabled) m_buttons.push_back({ rect, action, 0, name, selected });
        };
        const double y = menuHeight + 3.;
        constexpr double h = 30.;
        if (layout.full) {
            iconButton(painter, m_buttons, RectF(layout.groupLeft, y, desktopOverviewWidth - 2., h),
                       Icon::LIST, Action::WindowOverview, 0, m_windowOverview, hasScore, {}, uiText(u"Windows"));
            namedIcon(RectF(layout.groupLeft + desktopOverviewWidth, y, partsWidth, h), Icon::SCORE, partsTitle, Action::Parts, m_partsOpen, hasScore && !m_publish);
            namedIcon(RectF(layout.groupLeft + desktopOverviewWidth + partsWidth, y, mixerWidth, h), Icon::MIXER, mixerTitle, Action::Mixer, panelOpen(Panel::Mixer), hasScore && !m_publish);
            if (headerPlaybackVisible() && layout.playbackInline)
                renderDockedPlayback(painter,RectF(layout.playbackLeft,menuHeight+1.,dockedPlaybackNaturalWidth(),dockedPlaybackRow),position);
            // Undo/redo precede the separately divided rightmost group.
            painter.fillRect(RectF(layout.groupLeft-4.,y+4.,1.,h-8.),windowTheme::stroke);
            const double right = layout.groupLeft - 8.;
            tool(painter, RectF(right - 62., y, 29., h), Icon::UNDO, Action::Undo, false, m_score.canUndo() && !m_publish);
            tool(painter, RectF(right - 30., y, 29., h), Icon::REDO, Action::Redo, false, m_score.canRedo() && !m_publish);
        } else {
            // Retain touch access at small logical widths; never draw partial or overlapping buttons.
            struct Compact { Icon icon; Action action; bool selected; bool enabled; };
            const std::array<Compact, desktopCompactButtonCount> priority {{
                { Icon::LIST, Action::WindowOverview, m_windowOverview, hasScore },
                { Icon::UNDO, Action::Undo, false, m_score.canUndo() && !m_publish },
                { Icon::REDO, Action::Redo, false, m_score.canRedo() && !m_publish },
                { Icon::MIXER, Action::Mixer, panelOpen(Panel::Mixer), hasScore && !m_publish },
                { Icon::SCORE, Action::Parts, m_partsOpen, hasScore && !m_publish }
            }};
            double x = layout.groupLeft;
            for (int i : {1,2,0,4,3}) {
                if (i>=layout.compactCount) continue;
                const auto& item = priority[i];
                if (i==0 && layout.compactCount>=2)
                    painter.fillRect(RectF(x-1.,y+4.,1.,h-8.),windowTheme::stroke);
                if (item.action == Action::WindowOverview) {
                    iconButton(painter, m_buttons, RectF(x, y, desktopHeaderButtonWidth - 2., h),
                               item.icon, item.action, 0, item.selected, item.enabled, {}, uiText(u"Windows"));
                } else {
                    tool(painter, RectF(x, y, desktopHeaderButtonWidth - 2., h), item.icon, item.action, item.selected, item.enabled);
                }
                x += desktopHeaderButtonWidth;
            }
        }
        painter.fillRect(RectF(0, toolbarBottom - 1., width, 1.), Color("#CED1D4"));
        if (m_playbackExtraHeight>0.) {
            const RectF strip(0.,toolbarBottom,width,m_playbackExtraHeight);
            painter.fillRect(strip,windowTheme::background);
            painter.fillRect(RectF(0.,strip.bottom()-1.,width,1.),windowTheme::stroke);
            renderDockedPlayback(painter,strip.adjusted(3.,1.,-3.,-1.),position);
        }
        if (m_publish) renderPublishToolbar(painter, width);
        else renderDockedScoreControls(painter, width);
        renderPartTabs(painter);
        painter.fillRect(RectF(m_scoreCanvas.left(), m_headerHeight - 1., m_scoreCanvas.width(), 1.), windowTheme::stroke);
    }

    void renderPublishToolbar(Painter& painter, double width)
    {
        const RectF strip(0., toolbarBottom+m_playbackExtraHeight, width, publishToolbarHeight);
        painter.fillRect(strip, windowTheme::background);
        painter.fillRect(RectF(0., strip.bottom() - 1., width, 1.), windowTheme::stroke);
        const auto safe=uiFitRow(painter,strip,100.);
        if(!safe.isValid())return;
        width=safe.width();
        struct PublishItem { Icon icon; const char16_t* title; Action action; };
        const PublishItem items[] {
            { Icon::PRINT, u"Print (PDF)…", Action::PublishPdf },
            { Icon::CLOUD_FILE, u"Publish to MuseScore.com…", Action::CloudAccountWebsite },
            { Icon::SHARE_AUDIO, u"Export audio…", Action::PublishAudio },
            { Icon::SHARE_FILE, u"Export…", Action::Export }
        };
        double total = 0.;
        for (const auto& item : items)
            total += std::ceil(FontMetrics(editorMenuFont(13)).width(uiText(item.title))) + 44.;
        const bool compact = total > width;
        double left = safe.left()+3.;
        for (const auto& item : items) {
            const auto title = uiText(item.title);
            const double natural = std::ceil(FontMetrics(editorMenuFont(13)).width(title)) + 41.;
            const double w = compact ? std::max(0., (width - 6.) / 4.) : natural;
            const RectF rect(left, strip.top() + 2., w, strip.height() - 4.);
            if (compact) {
                iconButton(painter, m_buttons, rect, item.icon, item.action, 0, false, true, strip, title);
            } else {
                drawEditorIcon(painter, RectF(left, rect.top(), 30., rect.height()), item.icon, true);
                label(painter, rect.adjusted(34., 0., -2., 0.), title, 13, windowTheme::title, AlignVCenter);
                m_buttons.push_back({ rect, item.action, 0, title, false });
            }
            left += w;
        }
    }

    void renderPartTabs(Painter& painter)
    {
        const double height = partTabHeight;
        const double top = partTabTop();
        const RectF strip(m_scoreCanvas.left(),top,m_scoreCanvas.width(),height);
        painter.fillRect(strip,windowTheme::background);
        // Keep the complete tab rail. Obstructions are solved per tab,
        // rather than choosing a single maximum free interval for the rail.
        const double left=strip.left(),tabsWidth=strip.width(),right=strip.right();
        const auto names = m_score.partNames();
        const auto active = m_score.activePart();
        std::vector<size_t> visibleParts;
        for (size_t index = 0; index < names.size(); ++index) {
            if (m_score.isPartTabOpen(index)) {
                visibleParts.push_back(index);
            }
        }
        String title = uiMessage(m_score.title());
        if (!m_originalUri.empty() && !title.endsWith(u".mscx") && !title.endsWith(u".mscz")) title += m_originalXml ? u".mscx" : u".mscz";
        if (documentDirty()) title = String(u"*") + title;
        const auto tabWidth = [&](const String& text) {
            return std::clamp(std::ceil(FontMetrics(editorMenuFont(12)).width(text)) + 38., 74., 220.);
        };
        std::vector<double> widths { tabWidth(title) };
        for (size_t i : visibleParts) widths.push_back(tabWidth(names[i]));
        std::vector<double> starts(widths.size() + 1, 0.);
        for (size_t i = 0; i < widths.size(); ++i) starts[i + 1] = starts[i] + widths[i];
        const bool partShortcut = !m_headerWide && !m_publish && tabsWidth >= 95.;
        m_partTabs = RectF(left, top, std::max(0., tabsWidth - (partShortcut ? 62. : 0.)), height);
        const auto lanes=uiRowIntervals(painter,m_partTabs);
        double usable=0.;for(const auto& lane:lanes)usable+=lane.width();
        usable=std::max(1.,usable);
        if (std::exchange(m_revealPartTab, false)) {
            const auto current = active ? std::find(visibleParts.begin(), visibleParts.end(), *active) : visibleParts.end();
            const size_t slot = current != visibleParts.end() ? size_t(current - visibleParts.begin()) + 1 : 0;
            const double firstVisible = std::clamp(starts[slot + 1] - usable, 0., starts[slot]);
            m_partTabScroll = std::clamp(m_partTabScroll, firstVisible, starts[slot]);
        }
        m_partTabScroll = std::clamp(m_partTabScroll, 0., std::max(0., starts.back() - usable));
        painter.save();
        painter.setClipRect(m_partTabs);
        std::vector<RectF> preferred;preferred.reserve(widths.size());
        for(size_t slot=0;slot<widths.size();++slot){
            const int index=slot?int(visibleParts[slot-1]):-1;
            const double offset=m_partTabDrag&&m_partTabDrag->index==index?m_partTabDrag->offset:0.;
            preferred.emplace_back(left+starts[slot]-m_partTabScroll,top+offset,widths[slot],height);
        }
        auto plan=uiFitControls(painter,preferred,m_partTabs,220.);
        // Only compress a blocked tab if a full-width slot cannot fit.
        // A hidden overflow item remains in the scroll model.
        if(std::any_of(plan.begin(),plan.end(),[](const auto& r){return !r.isValid();}))
            plan=uiFitControls(painter,preferred,m_partTabs,60.);
        std::vector<uint64_t> keys{0};for(size_t part:visibleParts)keys.push_back(part+1);
        const auto motion=animateCutoutGroup(painter,m_cutoutTabMotion,preferred,plan,m_partTabs,keys);
        auto tab = [&](size_t slot, const String& labelText, int index, bool selected) {
            const auto rect=plan[slot];
            const auto clip = rect.intersected(m_partTabs);
            if (!clip.isValid()) return;
            const bool faded=beginCutoutOpacity(painter,motion,slot);
            windowTheme::segmentedSurface(painter, rect, selected);
            const RectF body = rect.adjusted(0., 0., -25., 0.);
            button(painter, body, labelText, Action::PartOpen, false, index, true, true, clip);
            iconButton(painter, m_buttons, RectF(rect.right() - 24., rect.top() + 2., 22., height - 4.),
                       Icon::APP_CLOSE, Action::PartTabClose, index, false, true, clip, uiText(u"Close"));
            if(faded)painter.restore();
        };
        tab(0, title, -1, !active);
        for (size_t slot = 0; slot < visibleParts.size(); ++slot) {
            const size_t index = visibleParts[slot];
            tab(slot + 1, names[index], static_cast<int>(index), active == index);
        }
        painter.restore();
        if (partShortcut) {
            const auto shortcut=uiFitControl(painter,RectF(right-61.,top,60.,height),29.,22.);
            if(!shortcut.isValid())return;
            windowTheme::segmentedSurface(painter, shortcut, m_partsOpen, m_score.pageCount());
            button(painter, shortcut, u"Parts…", Action::Parts, false, 0, m_score.pageCount());
        }
    }

    std::vector<EditorMenuChoice> currentMenuChoices(Menu menu) const
    {
        if (menu == Menu::OutputDevices) {
            return m_outputs;
        }
        if (menu >= Menu::MixerOptions && m_mixerScore) {
            auto rows=m_mixerView.choices(menu, *m_mixerScore, m_mixerSettings, m_mixerTracks);
#ifdef MUSE_VST3_HOST
            if(menu==Menu::MixerFxMenu&&m_mixerView.track<m_mixerTracks.size()) {
                const auto& vst=m_mixerTracks[m_mixerView.track].vst3[m_mixerView.slot];
                for(size_t i=0;i<m_vstCatalog.size();++i) {
                    const auto& candidate=m_vstCatalog[i];
                    rows.push_back({u"",Action::MixerVst3Select,true,{},vst.package==candidate.package&&vst.classId==candidate.classId,
                                    int(i),false,String::fromUtf8(candidate.name)});
                }
                rows.push_back({u"VST3",Action::MixerVst3Package,true,{},false,0,true});
            }
#endif
            return rows;
        }
        if (menu == Menu::FileSwitch) {
            std::vector<EditorMenuChoice> choices;
            for (size_t i = 0; i < m_otherScores.size(); ++i) {
                const auto& item = *m_otherScores[i];
                const bool dirty = item.restored || item.mixerDirty || item.session.hasUnsavedChanges();
                choices.push_back({ u"", Action::SwitchScore, true, {}, false, static_cast<int>(i), false,
                                    item.session.title() + (dirty ? u" *" : u"") });
            }
            return choices;
        }
        if (menu == Menu::FileRecovery || menu == Menu::FileBackups) {
            std::vector<EditorMenuChoice> choices;
            const bool recover = menu == Menu::FileRecovery;
            const auto& entries = (recover ? m_recovery : m_backups).entries();
            for (size_t i = 0; i < entries.size(); ++i) {
                choices.push_back({ u"", recover ? Action::RecoverScore : Action::OpenBackup, true, {}, false,
                                    static_cast<int>(i), false, entries[i].title });
            }
            return choices;
        }
        if (menu == Menu::FileRecent) {
            std::vector<EditorMenuChoice> choices;
            const auto& recent = m_recentScores.entries();
            for (size_t index = 0; index < recent.size(); ++index) {
                choices.push_back({ u"", Action::RecentScore, true, {}, false, static_cast<int>(index), false, recent[index].title });
            }
            if (!choices.empty()) {
                choices.push_back({ u"Clear list of recent files", Action::ClearRecentScores, true, {}, false, 0, true });
            }
            return choices;
        }
        auto choices = editorMenuChoices(menu, {
            .canCreateScore = bool(m_initError),
            .scoreOpen = m_score.pageCount() != 0,
            .libraryScoreOpen = !m_libraryId.empty(),
            .hasRecentScores = !m_recentScores.entries().empty(),
            .hasOtherScores = !m_otherScores.empty(),
            .hasRecovery = !m_recovery.entries().empty(),
            .hasBackups = !m_backups.entries().empty(),
            .scoreVisible = !m_home && m_score.pageCount() != 0,
            .partOpen = m_score.activePart().has_value(),
            .canUndo = !m_publish && m_score.canUndo(),
            .canRedo = !m_publish && m_score.canRedo(),
            .hasSelection = m_score.hasSelection(),
            .hasRangeSelection = m_score.hasRangeSelection(),
            .hasClipboard = (menu == Menu::Edit || menu == Menu::ScoreContext) && canPasteClipboard(),
            .canSelectSection = m_score.canSelectSection(),
            .canExchangeVoices = !m_home && !m_publish && m_score.canExchangeVoices(),
            .hasSelectedNote = m_score.hasSelectedNote(),
            .canAddInstruments = m_score.canEditInstruments(),
            .canInsertInstrumentChange = !m_home && !m_publish && m_score.canInsertInstrumentChange(),
            .canStretchMeasure = m_score.canStretchMeasure(),
            .canResetMeasureStretch = m_score.canResetMeasureStretch(),
            .canChangeLayout = !m_home && !m_publish && m_score.canChangeLayout(),
            .hasMeasure = !m_home && m_score.measureSettings().has_value(),
            .hasStaff = !m_home && m_score.staffSettings().has_value(),
            .hasHarpPedal = !m_home && m_score.harpPedals().has_value(),
            .hasStringTuning = !m_home && m_score.stringTuningSettings().has_value(),
            .hasDrumset = !m_home && menu == Menu::Format && m_score.drumset(),
            .hasCapo = !m_home && menu == Menu::Format && m_score.capoSettings().has_value(),
            .canLockSystems = !m_home && !m_publish && m_score.canRunLayoutCommand(LayoutCommand::LockAllSystems),
            .canDeleteMeasures = !m_home && !m_publish && m_score.canEditMeasures(MeasureEdit::Delete),
            .canDeleteTime = !m_home && !m_publish && m_score.canEditMeasures(MeasureEdit::DeleteTime),
            .canSplitMeasure = !m_home && !m_publish && m_score.canEditMeasures(MeasureEdit::Split),
            .canJoinMeasures = !m_home && !m_publish && m_score.canEditMeasures(MeasureEdit::Join),
            .canAddTuplet = !m_home && !m_publish && m_score.canAddTuplet(),
            .canAdvanceRealtime = !m_home && m_score.realtimeIntervalMs().has_value(),
            .parts = m_partsOpen,
            .panels = m_deck.layout(),
            .instruments = panelOpen(Panel::Instruments),
            .palettes = panelOpen(Panel::Palettes),
            .properties = panelOpen(Panel::Properties),
            .mixer = panelOpen(Panel::Mixer),
            .navigator = panelOpen(Panel::Navigator),
            .timeline = panelOpen(Panel::Timeline),
            .playing = m_audio.playing(),
            .playbackActive = m_audio.active(),
            .transport = m_playbackToolbar,
            .followPlayback = m_followPlayback,
            .playbackRepeats = m_score.playbackRepeats(),
            .playbackChordSymbols = m_score.playbackChordSymbols(),
            .playbackLoop = !m_home && menu == Menu::ToolsEditor && m_playbackLoop && activePlaybackLoop(m_score.cachedPlaybackEvents()).has_value(),
            .metronome = m_audio.metronome(),
            .countIn = m_countIn,
            .showInvisible = m_score.showsInvisible(),
            .showUnprintable = m_score.showsUnprintable(),
            .showFrames = m_score.showsMark(ScoreDisplayMark::Frames),
            .showMargins = m_score.showsMark(ScoreDisplayMark::PageMargins),
            .showIrregular = m_score.showsMark(ScoreDisplayMark::IrregularMeasures),
            .showSoundFlags = m_score.showsMark(ScoreDisplayMark::SoundFlags),
            .statusBar = m_statusBar,
            .noteToolbar = panelOpen(Panel::NoteInput),
            .braille = m_brailleOpen,
            .workspace = m_workspaces.active(),
            .floatSidebar = m_deck.layout()[panelIndex(Panel::Palettes)].edge == DockEdge::None,
            .floatProperties = m_deck.layout()[panelIndex(Panel::Properties)].edge == DockEdge::None,
            .colorNotesEnabled = m_colorNotesEnabled,
            .canEditText = !m_home && m_score.canAddScoreText(ScoreTextKind::Edit),
            .canAddFret = !m_home && menu == Menu::Add && m_score.canAddFretDiagram(),
            .canEditFret = !m_home && menu == Menu::Format && m_score.fretDiagramState().has_value(),
            .canEditFretLegend = !m_home && menu == Menu::Format && !m_score.fretLegendOrder().empty(),
            .canRealizeHarmony = !m_home && menu == Menu::Tools && m_score.canRealizeHarmony(),
            .concertPitch = m_score.concertPitch(),
#ifdef MUSE_LINUX_UI
            .canSetFullscreen = true,
            .fullscreen = linux_ui::fullScreen(),
#endif
        });
        if (menu == Menu::Plugins) {
            const auto& entries = m_extensions.entries();
            for (size_t i = 0; i < entries.size(); ++i) {
                if (entries[i].enabled) {
                    choices.push_back({ u"", Action::PluginRun, !m_home && m_score.canChangeLayout(), {},
                                        false, int(i), false, String::fromUtf8(entries[i].name) });
                }
            }
        }
        for (auto& choice : choices) {
            if (!m_editEnabled && editsScore(choice.action)) {
                choice.enabled = false;
            }
            const auto shortcut = std::find_if(m_shortcuts.begin(), m_shortcuts.end(), [&](const auto& entry) {
                return entry.action == choice.action && entry.argument == choice.argument;
            });
            if (shortcut != m_shortcuts.end()) {
                choice.shortcut = keyChordLabel(shortcut->chord);
            } else if (choice.action == Action::SwapClipboard
                       && std::none_of(m_shortcuts.begin(), m_shortcuts.end(), [](const auto& entry) {
                return entry.chord == swapClipboardShortcut;
            })) {
                choice.shortcut = keyChordLabel(swapClipboardShortcut);
            } else if (choice.action == Action::ScoreUtility && choice.argument == int(ScoreUtility::EnharmonicCurrent)
                       && std::any_of(m_shortcuts.begin(), m_shortcuts.end(), [](const auto& entry) {
                return entry.chord == KeyChord { AKEYCODE_J, AMETA_CTRL_ON };
            })) {
                choice.shortcut.clear();
            }
        }
        return choices;
    }

    void drawMenuLayer(Painter& painter, MenuLayer& layer, double fraction, bool closing)
    {
        if (fraction <= 0.) {
            return;
        }
        const auto& popup = layer.popup;
        const auto& box = popup.bounds;
        const RectF visible = windowTheme::revealBounds(box, fraction, layer.child, layer.left, layer.above);
        if (!visible.isValid()) return;
        painter.save();
        m_provider->setOpacity(std::min(1., fraction * 1.6));
        // Round the moving edge and its shadow, not the final box behind a
        // rectangular scissor. Keep the text anchored to the full layout.
        windowTheme::menuFrame(painter, visible);
        const size_t first = m_buttons.size();
        const auto inner = visible.adjusted(1., 1., -1., -1.);
        if (inner.isValid()) {
            painter.save();
            m_provider->setRoundedClipRect(inner, std::max(0., windowTheme::radius(visible, windowTheme::Shape::Menu) - 1.));
            drawEditorMenu(painter, m_buttons, box, layer.choices, popup.scroll, popup.focus);
            painter.restore();
        }
        painter.restore();
        if (closing) {
            m_buttons.resize(first);
        } else if (fraction < 1.) {
            for (size_t i = first; i < m_buttons.size(); ++i) {
                m_buttons[i].bounds = m_buttons[i].bounds.intersected(visible);
            }
            m_buttons.erase(std::remove_if(m_buttons.begin() + first, m_buttons.end(),
                                           [](const auto& entry) { return !entry.bounds.isValid(); }), m_buttons.end());
        }
    }

    void transitionMenu(Painter& painter, size_t index, Menu key, double now)
    {
        auto& layer = m_openMenus[index];
        auto& previous = m_closingMenus[index];
        if (key != layer.menu) {
            if (layer.menu != Menu::None) {
                const double visible = layer.reveal(now, false);
                previous = std::move(layer);
                previous.from = visible;
                previous.elapsed = 0.;
                previous.lastFrame = now;
            }
            layer = {};
            layer.menu = key;
            layer.lastFrame = now;
            layer.child = index != 0;
        }
        if (previous.menu != Menu::None) {
            const double fraction = previous.reveal(now, true);
            if (m_deck.reducedMotion() || fraction <= 0. || previous.menu == key) {
                previous = {};
            } else {
                drawMenuLayer(painter, previous, fraction, true);
                requestFrame();
            }
        }
    }

    void paintMenuPopup(Painter& painter, MenuPopup& popup, const std::vector<EditorMenuChoice>& choices, size_t index, double now)
    {
        if(uiCutoutsActive(painter)&&popup.bounds.isValid()){
            const auto& box=popup.bounds;bool blocked=false;
            for(double y=box.top()+editorMenuPadding;y<box.bottom();y+=editorMenuRowHeight){
                const auto r=uiFitRow(painter,RectF(box.left()+editorMenuPadding,y,std::max(0.,box.width()-2.*editorMenuPadding-scrollRailInset),editorMenuRowHeight),44.);
                if(!r.isValid()){blocked=true;break;}
            }
            if(blocked){const auto fitted=uiFitControl(painter,box,68.,editorMenuRowHeight+2.*editorMenuPadding);if(fitted.isValid())popup.bounds=fitted;}
        }
        popup.scroll = std::clamp(popup.scroll, 0., editorMenuMaxScroll(choices.size(), popup.bounds.height()));
        m_buttons.push_back({ popup.bounds, Action::BlockInput });
        auto& layer = m_openMenus[index];
        layer.above = (layer.menu == Menu::ScoreContext || layer.menu >= Menu::OutputDevices) && m_contextMenuOrigin.y() > popup.bounds.center().y();
        layer.left = layer.child && popup.bounds.center().x() < (mixerCascadeOpen()?mixerCascadePopup(index-1).bounds.center().x():m_mainMenuPopup.bounds.center().x());
        layer.popup = popup;
        layer.choices = choices;
        if (m_deck.reducedMotion()) { layer.elapsed = 230.; layer.lastFrame = now; }
        const double fraction = m_deck.reducedMotion() ? 1. : layer.reveal(now, false);
        drawMenuLayer(painter, layer, fraction, false);
        if (fraction < 1.) {
            requestFrame();
        }
    }

    bool mixerCascadeOpen() const { return m_menu==Menu::MixerSound; }
    size_t mixerCascadeDepth() const { return m_mixerCascadeDepth; }
    Menu mixerCascadeMenu(size_t level) const { return level?m_mixerCascadeMenus[level-1]:m_menu; }
    MenuPopup& mixerCascadePopup(size_t level) { return level?m_mixerCascadePopups[level-1]:m_mainMenuPopup; }
    const MenuPopup& mixerCascadePopup(size_t level) const { return level?m_mixerCascadePopups[level-1]:m_mainMenuPopup; }
    std::optional<size_t> mixerCascadeHit(PointF point) const {
        if(!mixerCascadeOpen())return {};
        for(size_t i=mixerCascadeDepth()+1;i>0;--i)if(mixerCascadePopup(i-1).bounds.contains(point))return i-1;
        return {};
    }
    void closeMixerCascadeAfter(size_t level) {
        for(size_t i=level;i<m_mixerCascadeDepth;++i){m_mixerCascadeMenus[i]=Menu::None;m_mixerCascadePopups[i]={};}
        m_mixerCascadeDepth=std::min(level,m_mixerCascadeDepth);
    }
    void openMixerCascadeChild(size_t level,Menu menu,size_t row) {
        auto& parent=mixerCascadePopup(level);parent.focus=row;
        if(level+1>=mixerCascadeCapacity)return;
        if(menu==Menu::None){closeMixerCascadeAfter(level);return;}
        if(level<m_mixerCascadeDepth&&m_mixerCascadeMenus[level]==menu)return;
        closeMixerCascadeAfter(level);m_mixerCascadeMenus[level]=menu;m_mixerCascadePopups[level]={};m_mixerCascadeDepth=level+1;
    }
    void renderMixerCascade(Painter& painter,double width,double height,double now) {
        const size_t count=mixerCascadeDepth()+1;
        std::array<std::vector<EditorMenuChoice>,mixerCascadeCapacity> choices;
        std::array<double,mixerCascadeCapacity> widths{},heights{},offsets{};
        const double available=std::max(1.,height-menuHeight-2.);
        for(size_t i=0;i<count;++i){
            choices[i]=currentMenuChoices(mixerCascadeMenu(i));
            const auto scroll=editorMenuMaxScroll(choices[i].size(),available)>0.;
            widths[i]=editorMenuWidth(choices[i])+(scroll?scrollRailInset:0.);
            heights[i]=std::min(available,choices[i].size()*editorMenuRowHeight+2.*editorMenuPadding);
            const auto& popup=mixerCascadePopup(i);
            offsets[i]=popup.focus?std::max(0.,*popup.focus*editorMenuRowHeight-popup.scroll):0.;
        }
        const auto bounds=mixerCascadeBounds(width,height,menuHeight,m_contextMenuOrigin,
            std::span(widths).first(count),std::span(heights).first(count),std::span(offsets).first(count),m_mixerCascadeLeft);
        m_buttons.push_back({RectF(0.,0.,width,height),Action::Cancel});
        for(size_t i=0;i<count;++i){
            auto& popup=mixerCascadePopup(i);popup.bounds=bounds[i];
            paintMenuPopup(painter,popup,choices[i],i,now);
        }
    }
    void renderMenu(Painter& painter, double width, double height)
    {
        const double now = windowClock();
        transitionMenu(painter, 0, m_menu, now);
        for(size_t i=1;i<mixerCascadeCapacity;++i)transitionMenu(painter,i,
            mixerCascadeOpen()?(i<=mixerCascadeDepth()?mixerCascadeMenu(i):Menu::None):(i==1&&m_menu!=Menu::None?m_submenu:Menu::None),now);
        if(mixerCascadeOpen()){renderMixerCascade(painter,width,height,now);return;}
        m_mainMenuPopup.bounds = {};
        m_submenuPopup.bounds = {};
        if (m_menu == Menu::None) {
            return;
        }
        const auto choices = currentMenuChoices(m_menu);
        const bool context = m_menu == Menu::ScoreContext || m_menu >= Menu::OutputDevices;
        const double shieldTop = context ? 0. : menuHeight;
        m_buttons.push_back({ RectF(0., shieldTop, width, height - shieldTop), Action::Cancel });
        const double available = std::max(0., height - menuHeight - 2.);
        const double menuWidth = std::min(editorMenuWidth(choices) + (editorMenuMaxScroll(choices.size(), available) > 0. ? scrollRailInset : 0.), width - 2.);
        const double menuHeightActual = std::min(available, choices.size() * editorMenuRowHeight + 2. * editorMenuPadding);
        const double left = context ? m_contextMenuOrigin.x() : m_menuX;
        const double top = context ? std::clamp(m_contextMenuOrigin.y(), menuHeight, height - menuHeightActual - 2.) : menuHeight;
        m_mainMenuPopup.bounds = RectF(std::clamp(left, 0., std::max(0., width - menuWidth - 2.)), top, menuWidth, menuHeightActual);
        paintMenuPopup(painter, m_mainMenuPopup, choices, 0, now);
        if (m_submenu == Menu::None || !m_mainMenuPopup.focus) {
            return;
        }
        const auto children = currentMenuChoices(m_submenu);
        const double right = m_mainMenuPopup.bounds.right();
        const double adjacentWidth = std::max(m_mainMenuPopup.bounds.left(), width - right - 2.);
        const double maxWidth = m_submenu == Menu::FileRecent && adjacentWidth >= 130. ? adjacentWidth : width - 2.;
        const double submenuWidth = std::min(editorMenuWidth(children) + (editorMenuMaxScroll(children.size(), available) > 0. ? scrollRailInset : 0.), maxWidth);
        const double submenuHeight = std::min(available, children.size() * editorMenuRowHeight + 2. * editorMenuPadding);
        const double rowY = m_mainMenuPopup.bounds.top() + editorMenuPadding + *m_mainMenuPopup.focus * editorMenuRowHeight - m_mainMenuPopup.scroll;
        const double childX = right + submenuWidth <= width - 2. ? right : std::max(0., m_mainMenuPopup.bounds.left() - submenuWidth);
        const double childY = std::clamp(rowY - editorMenuPadding, menuHeight, height - submenuHeight - 2.);
        m_submenuPopup.bounds = RectF(childX, childY, submenuWidth, submenuHeight);
        paintMenuPopup(painter, m_submenuPopup, children, 1, now);
    }

    void openSubmenu(Menu submenu, size_t row)
    {
        m_mainMenuPopup.focus = row;
        if (m_submenu != submenu) {
            m_submenu = submenu;
            m_submenuPopup = {};
        }
    }

    bool hoverMenu(const PointF& point)
    {
        if (m_menu == Menu::None) {
            return false;
        }
        if(mixerCascadeOpen()) {
            if(const auto level=mixerCascadeHit(point)){
                auto& popup=mixerCascadePopup(*level);
                const double offset=point.y()-popup.bounds.top()-editorMenuPadding+popup.scroll;
                if(offset>=0.&&point.x()<popup.bounds.right()-scrollRailInset){
                    const size_t row=size_t(offset/editorMenuRowHeight);const auto choices=currentMenuChoices(mixerCascadeMenu(*level));
                    if(row<choices.size()&&choices[row].enabled&&popup.focus!=row){
                        openMixerCascadeChild(*level,choices[row].action==Action::MenuSubmenu?Menu(choices[row].argument):Menu::None,row);
                        requestFrame();
                    }
                }
            }
            return true;
        }
        const bool child = m_submenu != Menu::None && m_submenuPopup.bounds.contains(point);
        auto& popup = child ? m_submenuPopup : m_mainMenuPopup;
        if (!popup.bounds.contains(point)) {
            return true;
        }
        const double offset = point.y() - popup.bounds.top() - editorMenuPadding + popup.scroll;
        if (offset < 0.) {
            return true;
        }
        const auto row = static_cast<size_t>(offset / editorMenuRowHeight);
        if (popup.focus == row) {
            return true;
        }
        const auto choices = currentMenuChoices(child ? m_submenu : m_menu);
        if (row < choices.size() && choices[row].enabled) {
            popup.focus = row;
            if (!child && !mixerSoundMenu(m_menu)) {
                openSubmenu(choices[row].action == Action::MenuSubmenu ? static_cast<Menu>(choices[row].argument) : Menu::None, row);
            }
            requestFrame();
        }
        return true;
    }

    void moveMenuFocus(int direction)
    {
        const bool child = m_submenu != Menu::None;
        const auto choices = currentMenuChoices(mixerCascadeOpen()?mixerCascadeMenu(mixerCascadeDepth()):(child ? m_submenu : m_menu));
        auto& popup = mixerCascadeOpen()?mixerCascadePopup(mixerCascadeDepth()):(child ? m_submenuPopup : m_mainMenuPopup);
        const int count = static_cast<int>(choices.size());
        if (count == 0) {
            return;
        }
        int next = popup.focus ? static_cast<int>(*popup.focus) : direction > 0 ? -1 : 0;
        for (int i = 0; i < count; ++i) {
            next = (next + direction + count) % count;
            if (choices[next].enabled) {
                popup.focus = static_cast<size_t>(next);
                if (popup.bounds.isValid()) {
                    const double top = editorMenuPadding + next * editorMenuRowHeight;
                    popup.scroll = std::max(top + editorMenuRowHeight - popup.bounds.height(), std::min(popup.scroll, top));
                }
                requestFrame();
                return;
            }
        }
    }

    bool handleMenuKey(int key, int modifiers)
    {
        if ((modifiers & AMETA_ALT_ON) && !(modifiers & (AMETA_CTRL_ON | AMETA_META_ON))) {
            const auto menu = std::find_if(editorMenuTabs.begin(), editorMenuTabs.end(), [&](const EditorMenuTab& tab) {
                return key == AKEYCODE_A + tab.mnemonic - 'A';
            });
            if (menu != editorMenuTabs.end()) {
                activate(Action::Menu, static_cast<int>(menu->menu));
                return true;
            }
        }
        if (m_menu == Menu::None) {
            return false;
        }
        if(mixerCascadeOpen()){
            switch(key){
            case AKEYCODE_DPAD_DOWN:moveMenuFocus(1);return true;
            case AKEYCODE_DPAD_UP:moveMenuFocus(-1);return true;
            case AKEYCODE_DPAD_LEFT:if(mixerCascadeDepth())closeMixerCascadeAfter(mixerCascadeDepth()-1);else activate(Action::Cancel);requestFrame();return true;
            case AKEYCODE_DPAD_RIGHT:case AKEYCODE_ENTER:case AKEYCODE_SPACE:{
                const size_t level=mixerCascadeDepth();auto& popup=mixerCascadePopup(level);
                if(!popup.focus)moveMenuFocus(1);
                const auto choices=currentMenuChoices(mixerCascadeMenu(level));
                if(popup.focus&&*popup.focus<choices.size()&&choices[*popup.focus].enabled){
                    const auto choice=choices[*popup.focus];
                    if(choice.action==Action::MenuSubmenu){openMixerCascadeChild(level,Menu(choice.argument),*popup.focus);moveMenuFocus(1);requestFrame();}
                    else if(key!=AKEYCODE_DPAD_RIGHT)activate(choice.action,choice.argument);
                }
                return true;
            }
            default:return false;
            }
        }
        switch (key) {
        case AKEYCODE_DPAD_DOWN: moveMenuFocus(1); break;
        case AKEYCODE_DPAD_UP: moveMenuFocus(-1); break;
        case AKEYCODE_DPAD_LEFT:
            if (m_submenu != Menu::None) {
                m_submenu = Menu::None;
                requestFrame();
                break;
            }
            [[fallthrough]];
        case AKEYCODE_DPAD_RIGHT: {
            if (m_submenu != Menu::None) {
                break;
            }
            if (key == AKEYCODE_DPAD_RIGHT && m_mainMenuPopup.focus) {
                const auto choices = currentMenuChoices(m_menu);
                if (*m_mainMenuPopup.focus < choices.size()) {
                    const auto& choice = choices[*m_mainMenuPopup.focus];
                    if (choice.action == Action::MenuSubmenu) {
                        activate(choice.action, choice.argument);
                        moveMenuFocus(1);
                        break;
                    }
                }
            }
            if (m_menu == Menu::ScoreContext || m_menu >= Menu::OutputDevices) {
                break;
            }
            const int count = static_cast<int>(editorMenuTabs.size());
            const int direction = key == AKEYCODE_DPAD_LEFT ? -1 : 1;
            const int index = (static_cast<int>(m_menu) - 1 + direction + count) % count;
            if (editorMenuTabs[index].menu != m_menu) {
                activate(Action::Menu, static_cast<int>(editorMenuTabs[index].menu));
            }
            break;
        }
        case AKEYCODE_ENTER:
        case AKEYCODE_SPACE: {
            const bool child = m_submenu != Menu::None;
            const auto& popup = child ? m_submenuPopup : m_mainMenuPopup;
            if (!popup.focus) {
                moveMenuFocus(1);
            }
            const auto choices = currentMenuChoices(child ? m_submenu : m_menu);
            if (popup.focus && *popup.focus < choices.size() && choices[*popup.focus].enabled) {
                const auto& choice = choices[*popup.focus];
                activate(choice.action, choice.argument);
            }
            break;
        }
        default: return false;
        }
        return true;
    }

    void renderPartsDialog(Painter& painter, const RectF& screen)
    {
        if (!m_partsOpen) {
            return;
        }
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto dialog = dialogBounds(screen, Action::PartsClose, { 540., screen.height() - 20. }, { 306., 135. });
        const double width = dialog.width();
        windowTheme::frame(painter, dialog);
        const double left = dialog.left() + 10.;
        const double right = dialog.right() - 10.;
        const auto parts = m_score.partNames();
        m_partCandidates = m_score.availableParts();
        const auto active = m_score.activePart();
        modalLabel(painter, RectF(left, dialog.top() + 3., width - 155., 30.), u"Parts", 19, Color("#111132"));
        button(painter, RectF(right - 129., dialog.top() + 3., 128., 29.),
               m_selectingParts ? u"Open selected" : u"Select parts",
               m_selectingParts ? Action::PartsOpenSelected : Action::PartsChoose, false, 0,
               m_selectingParts ? !m_selectedParts.empty() : !parts.empty());
        const double footer = dialog.bottom() - 38.;
        m_partViewport = RectF(left, dialog.top() + 38., right - left, std::max(0., footer - dialog.top() - 43.));
        if (m_partViewport.isValid()) {
            constexpr double rowHeight = 31.;
            const size_t total = 1 + parts.size() + m_partCandidates.size();
            const auto padding=uiCutoutScrollPadding(painter,m_partViewport,rowHeight);
            const double content=total*rowHeight+padding.total();
            m_partScroll = std::clamp(m_partScroll, 0., std::max(0., content - m_partViewport.height()));
            windowTheme::fill(painter, m_partViewport, Color::WHITE);
            painter.save();
            const auto rows = listScrollContent(m_partViewport,content);

            painter.setClipRect(rows);
            for (size_t row = static_cast<size_t>(std::max(0.,m_partScroll-padding.leading) / rowHeight); row < total; ++row) {
                const double y = m_partViewport.top() + padding.leading + row * rowHeight - m_partScroll;
                if (y >= m_partViewport.bottom()) {
                    break;
                }
                const auto lane=uiFitRow(painter,RectF(rows.left(),y,rows.width(),rowHeight),row==0?42.:88.);
                if(!lane.isValid())continue;
                const auto rowRight=lane.right();
                const RectF name(lane.left(),y,row==0?std::max(1.,lane.width()-64.):lane.width()-64.,rowHeight);
                if (row == 0) {
                    button(painter, uiCutoutsActive(painter)&&lane.width()<88.?lane:name, u"Full score", Action::PartOpen, !active && !m_selectingParts, -1, !m_selectingParts, true, rows);
                } else if (row <= parts.size()) {
                    const int index = static_cast<int>(row - 1);
                    const bool hasInstruments = !m_score.partInstrumentIds(row - 1).empty();
                    const bool checked = m_selectingParts ? m_selectedParts.contains(row - 1) : active == row - 1;
                    button(painter, name, parts[row - 1] + (hasInstruments ? String() : uiText(u" (empty)")),
                           m_selectingParts ? Action::PartToggleSelection : Action::PartOpen,
                           checked, index, hasInstruments, true, rows);
                    if (!m_selectingParts) {
                        button(painter, RectF(rowRight - 62., y, 61., rowHeight), u"Setup…", Action::PartSetup, false, index,
                               m_score.canChangeParts(), false, rows);
                    }
                } else {
                    const size_t index = row - parts.size() - 1;
                    label(painter, name.adjusted(9., 0., -4., 0.), m_partCandidates[index].name, 13, Color("#111132"));
                    button(painter, RectF(rowRight - 65., y, 64., rowHeight), u"Create", Action::PartCreate,
                           false, static_cast<int>(index), !m_selectingParts, false, rows);
                }
            }
            drawListScrollBar(painter, m_partViewport, content, m_partScroll, &m_buttons);
            painter.restore();
        }
        const double cell = (right - left) / 5.;
        if (m_selectingParts) {
            const double slot = (right - left) / 4.;
            modalButtons(painter,RectF(left,footer,right-left,30.),{
                {RectF(left,footer,slot,30.),uiText(u"MSCZ files…"),Action::ExportParts,false,0,!m_selectedParts.empty()},
                {RectF(left+slot,footer,slot,30.),uiText(u"ZIP archive…"),Action::ExportParts,false,1,!m_selectedParts.empty()},
                {RectF(left+2.*slot,footer,slot,30.),uiText(u"Combined PDF…"),Action::ExportParts,false,2,!m_selectedParts.empty()},
                {RectF(left+3.*slot,footer,slot,30.),uiText(u"Close"),Action::PartsClose}});
            return;
        }
        modalButtons(painter,RectF(left,footer,right-left,30.),{
            {RectF(left,footer,cell,30.),uiText(u"New…"),Action::PartNew,false,0,m_score.canChangeParts()},
            {RectF(left+cell,footer,cell,30.),uiText(u"Create all"),Action::PartsCreateAll,false,0,!m_selectingParts&&!m_partCandidates.empty()},
            {RectF(left+2.*cell,footer,cell,30.),uiText(u"Open all"),Action::PartsOpenAll,false,0,!parts.empty()},
            {RectF(left+3.*cell,footer,cell,30.),uiText(u"Export"),Action::PartExport,false,0,!m_selectingParts&&active.has_value()},
            {RectF(left+4.*cell,footer,cell,30.),uiText(u"Close"),Action::PartsClose}});

    }

    void renderSaveDialog(Painter& painter, double width, double height)
    {
        if (!m_pendingDocument) {
            return;
        }
        const RectF screen(0, 0, width, height);
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.push_back({ screen, Action::Cancel });
        const auto dialog = dialogBounds(screen, Action::Cancel, { 380., 127. }, { 280., 111. });
        windowTheme::frame(painter, dialog);
        modalLabel(painter, RectF(dialog.x() + 16., dialog.y() + 9., dialog.width() - 32., 30.), m_pendingDocument == Action::Save ? u"Replace the original score?" : u"Save changes to your score?", 16, Color("#111132"));
        modalLabel(painter, RectF(dialog.x() + 16., dialog.y() + 43., dialog.width() - 32., 25.), m_score.title(), 13, Color("#111132"));
        const double slot = (dialog.width() - 36.) / 3.;
        const double y=dialog.bottom()-43.;
        modalButtons(painter,RectF(dialog.left()+12.,y,dialog.width()-24.,30.),{
            {RectF(dialog.left()+12.,y,slot,30.),uiText(u"Cancel"),Action::Cancel},
            {RectF(dialog.left()+18.+slot,y,slot,30.),uiText(m_pendingDocument==Action::Save?u"Save As…":u"Discard"),Action::Discard},
            {RectF(dialog.left()+24.+2.*slot,y,slot,30.),uiText(m_pendingDocument==Action::Save?u"Replace":u"Save"),Action::ConfirmSave,true}
        });
    }

    void saveParts(const DocumentDestination& destination)
    {
        const auto names = m_score.partNames();
        const auto active = m_score.activePart();
        ByteArray data;
        io::Buffer output(&data);
        std::unique_ptr<ZipWriter> zip;
        if (!destination.folder) {
            if (!output.open(io::IODevice::WriteOnly)) {
                m_notice = uiText(u"Could not export the part");
                return;
            }
            zip = std::make_unique<ZipWriter>(&output);
        }
        size_t done = 0;
        for (size_t i = 0; i < names.size(); ++i) {
            if (!m_selectedParts.contains(i)) {
                continue;
            }
            const bool wasOpen = m_score.isPartTabOpen(i);
            if (!m_score.switchPart(i)) {
                break;
            }
            const auto bytes = m_score.exportPart(true);
            m_score.switchPart(active);
            if (!wasOpen) {
                m_score.closePartTab(i);
            }
            std::string name = std::to_string(i + 1) + " " + names[i].toStdString();
            for (auto& c : name) {
                if (c == '/' || c == 92 || c == ':' || static_cast<unsigned char>(c) < 32) {
                    c = '_';
                }
            }
            name += ".mscz";
            if (bytes.empty()) {
                break;
            }
            if (zip) {
                zip->addFile(name, bytes);
                if (zip->hasError()) {
                    break;
                }
            } else if (!saveDocument(m_activity, destination, bytes, scoreMime, name.c_str())) {
                break;
            }
            ++done;
        }
        bool ok = done && done == m_selectedParts.size();
        if (zip) {
            zip->close();
            ok = ok && !zip->hasError() && saveDocument(m_activity, destination, data, "application/zip");
            if (!ok) {
                discardOutput(destination);
            }
        }
        m_notice = uiText(ok ? u"Parts exported" : u"Could not export all parts");
        if (ok) {
            m_selectedParts.clear();
            m_selectingParts = m_partsOpen = false;
        }
    }

    static bool isMidiFile(const ByteArray& bytes)
    {
        return bytes.size() >= 4 && std::string_view(bytes.constChar(), 4) == "MThd";
    }

    void beginMidi(RecentDocument document)
    {
        m_import = {};
        m_import.grid = m_preferences.midiGrid;
        m_import.lyrics = m_preferences.midiLyrics;
        m_importPage = 0;
        if (!m_import.scan(document.contents)) {
            m_notice = uiText(u"Invalid or unsupported MIDI file");
            return;
        }
        m_midiDocument = std::move(document);
        if (!m_preferences.askMidi) {
            importMidi();
        }
    }

    void importMidi()
    {
        if (!m_midiDocument) {
            return;
        }
        auto xml = m_import.convert(m_midiDocument->contents);
        if (xml.empty()) {
            m_notice = uiText(u"Select tracks with up to four voices each");
            return;
        }
        // Keep the import choices on reopen and never write XML back to a MIDI URI.
        m_midiDocument->contents = std::move(xml);
        m_midiDocument->source.clear();
        if (m_midiDocument->entry.title.empty()) {
            m_midiDocument->entry.title = uiText(u"Imported score");
        }
        m_recentDocument = std::exchange(m_midiDocument, std::nullopt);
        openDocument(Action::OpenScore);
    }

    void renderMidiImport(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::MidiCancel, { 485., 374. }, { 310., 198. });
        windowTheme::frame(painter, panel);
        const double x = panel.left() + 10., y = panel.top() + 6., w = panel.width() - 20.;
        modalLabel(painter, RectF(x, y, w, 29.), u"MIDI and KAR", 17, Color("#111132"));
        modalButtons(painter,RectF(x,y+34.,w,30.),{
            {RectF(x,y+34.,w/2.,30.),uiText(u"Quantization")+u" 1/"+String::number(m_import.grid),Action::MidiGrid},
            {RectF(x+w/2.,y+34.,w/2.,30.),uiText(u"Import lyrics"),Action::MidiLyrics,m_import.lyrics}});
        const auto slots=uiFixedRows(painter,RectF(x,y+69.,w,panel.height()-120.),30.,size_t(std::max(1,int((panel.height()-120.)/30.))));
        const int rows=std::max(1,int(slots.size()));
        const int n = int(m_import.names.size());
        m_importPage = std::clamp(m_importPage, 0, (n - 1) / rows);
        for (int row = 0; row < int(slots.size()) && row + rows * m_importPage < n; ++row) {
            int i = row + rows * m_importPage;
            button(painter, slots[size_t(row)].adjusted(0.,0.,0.,-1.), String::fromStdString(m_import.names[i]),
                   Action::MidiTracks, m_import.enabled[i], i, true, true);
        }
        const double bottom = panel.bottom() - 38.;
        modalButtons(painter,RectF(x,bottom,w,30.),{
            {RectF(x,bottom,32.,30.),uiText(u"‹"),Action::MidiTracksPage,false,-1,m_importPage>0},
            {RectF(x+35.,bottom,32.,30.),uiText(u"›"),Action::MidiTracksPage,false,1,(m_importPage+1)*rows<n},
            {RectF(x+69.,bottom,52.,30.),uiText(u"All"),Action::MidiAllTracks},
            {RectF(x+w-166.,bottom,82.,30.),uiText(u"Cancel"),Action::MidiCancel},
            {RectF(x+w-82.,bottom,82.,30.),uiText(u"Import"),Action::MidiImport,true,0,std::count(m_import.enabled.begin(),m_import.enabled.end(),true)>0}
        });
    }

#include "export_dialog_render.inc"

    bool mediaFocus([[maybe_unused]] bool acquire)
    {
#ifdef __ANDROID__
        auto* env = m_activity->env;
        const JniFrame frame(env);
        auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        auto method = type ? env->GetMethodID(type, "mediaFocus", "(Z)Z") : nullptr;
        const bool ok = method && env->CallBooleanMethod(m_activity->clazz, method, jboolean(acquire));
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }
        m_hasFocus = ok && acquire;
        return ok;
#else
        return true;
#endif
    }

    void chooseOutput()
    {
        m_outputs = { { u"System default", Action::AudioRoute, true, {}, m_output == 0, -1 } };
#ifdef __ANDROID__
        auto* env = m_activity->env;
        const JniFrame frame(env);
        auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        auto method = type ? env->GetMethodID(type, "audioOutputs", "()[Ljava/lang/String;") : nullptr;
        auto rows = method ? static_cast<jobjectArray>(env->CallObjectMethod(m_activity->clazz, method)) : nullptr;
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return;
        }
        for (int i = 0; rows && i < env->GetArrayLength(rows); ++i) {
            auto row = static_cast<jstring>(env->GetObjectArrayElement(rows, i));
            const auto* chars = env->GetStringChars(row, nullptr);
            if (chars) {
                String name(reinterpret_cast<const Char*>(chars), env->GetStringLength(row));
                env->ReleaseStringChars(row, chars);
                const int id = std::atoi(name.toStdString().c_str());
                if (id > 0) {
                    m_outputs.push_back({ u"", Action::AudioRoute, true, {}, id == m_output, id, false, name.mid(name.indexOf(u' ') + 1) });
                }
            }
            env->DeleteLocalRef(row);
        }
#endif
        m_contextMenuOrigin = m_pressed;
        activate(Action::Menu, int(Menu::OutputDevices));
    }

    std::filesystem::path bankPath() const
    {
        return std::filesystem::path(m_activity->internalDataPath) / "custom.sf2";
    }

    void installBank(const std::string& uri)
    {
        if (m_installBank.valid()) {
            return;
        }
#ifdef MUSE_LINUX_UI
        const int fd = open(uri.c_str(), O_RDONLY);
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto file = frame.ready() ? parseDocumentUri(env, uri) : nullptr;
        const int fd = file ? openDocumentFd(env, contentResolver(m_activity), file, "r") : -1;
#endif
        if (fd < 0) {
            m_notice = uiText(u"Could not install SoundFont");
            return;
        }
        stopAudio();
        m_audition.stop();
        m_notice = uiText(u"Installing SoundFont…");
        m_installBank = std::async(std::launch::async, [fd, path = bankPath()] {
            const auto staging = path.string() + ".import.sf2";
            std::ofstream out(staging, std::ios::binary | std::ios::trunc);
            std::array<char, 65536> buffer {};
            size_t total = 0;
            bool complete = false;
            while (out) {
                const ssize_t got = read(fd, buffer.data(), buffer.size());
                if (got < 0 && errno == EINTR) {
                    continue;
                }
                if (got <= 0) {
                    complete = got == 0;
                    break;
                }
                total += size_t(got);
                if (total > 1024ULL * 1024 * 1024) {
                    break;
                }
                out.write(buffer.data(), got);
            }
            close(fd);
            out.close();
            std::error_code ec;
            if (complete && total >= 12 && out && fluid_is_soundfont(staging.c_str())) {
                SoundFontSynth probe;
                SoundPlan plan;
                plan.customBank = staging;
                if (probe.start(ScorePlayback {}, plan, {}, 0.)) {
                    std::filesystem::rename(staging, path, ec);
                    if (!ec) {
                        return true;
                    }
                }
            }
            std::filesystem::remove(staging, ec);
            return false;
        });
    }

    void stopAudio()
    {
        m_resumeOnGain = false;
        m_audio.stop();
        m_cuedPlayback.reset();
        m_cuedPosition.reset();
        m_seekPreview.reset();
        m_draggingSeek = false;
    }

    std::optional<PlaybackLoop> activePlaybackLoop(const std::shared_ptr<const ScorePlayback>& playback) const
    {
        return playback && m_playbackLoop && m_playbackLoop->playback.lock() == playback
               ? std::optional(m_playbackLoop->range) : std::nullopt;
    }

    void togglePlaybackLoop()
    {
        const auto playback = m_score.playbackEvents();
        if (activePlaybackLoop(playback)) {
            stopAudio();
            m_playbackLoop.reset();
            return;
        }
        if (const auto loop = m_score.selectionPlaybackLoop()) {
            stopAudio();
            m_playbackLoop = SelectedPlaybackLoop { playback, *loop };
            m_cuedPlayback = playback;
            m_cuedPosition = loop->startSeconds;
            setPanelOpen(Panel::Playback, true);
        } else {
            m_notice = uiText(u"Select a range to loop");
        }
    }

    void startAudio(std::shared_ptr<const ScorePlayback> playback, SoundPlan plan, double start, bool paused,
                    std::optional<PlaybackLoop> loop)
    {
        m_cuedPlayback.reset();
        m_cuedPosition.reset();
        if (!mediaFocus(true)) {
            m_notice = uiText(u"Audio focus unavailable");
            return;
        }
        updateMixerScore(playback);
        m_audition.stop();
        m_audio.play(std::move(playback), std::move(plan), [fd = m_audioNotification] {
            if (fd >= 0) {
                const uint64_t count = 1;
                const auto written = ::write(fd, &count, sizeof(count));
                (void)written;
            }
        }, start, paused, loop, m_countIn && !m_audio.active());
    }

    void startVideoExport(DocumentDestination destination)
    {
        if(m_videoExport||m_exportSelectedScores.empty()||!videoHeightAvailable(m_exportVideoHeight)){
            discardOutput(destination);m_notice=uiText(u"Could not export the score");return;
        }
        auto& job=m_videoExport.emplace();
        job.options.height=m_exportVideoHeight;job.options.width=m_exportVideoHeight*16/9;
        job.options.reflow=m_exportVideoMode==1;job.options.followPageWidth=m_exportVideoMode==2;job.options.audioRate=m_quality.rate;job.options.audioKbps=m_quality.mp3;
        job.destination=std::move(destination);
        bool ok=true;
        PendingSounds pending;pending.videoExport=true;
        try{
            for(size_t row:m_exportSelectedScores){
                auto part=std::make_shared<VideoPart>();
                part->filename=exportFilename(row,".mp4");
                ok=withExportScore(row,[&]{
                    part->title=m_score.title();
                    if(row){const auto names=m_score.partNames();if(row<=names.size())part->subtitle=names[row-1];}
                    part->archive=m_score.activePart()?m_score.exportPart(false):m_score.saveScore(false);
                    part->playback=m_score.playbackEventsForAudioExport();
                    if(part->archive.empty()||!part->playback||!std::isfinite(part->playback->durationSeconds)
                        ||part->playback->durationSeconds<=0||part->playback->durationSeconds>4*60*60)return false;
                    part->plan=mixerSounds(*part->playback);
                    const size_t count=part->playback->trackNames.size();
                    if(part->playback->trackIds.size()!=count)return false;
                    for(size_t i=0;i<count+mixerBusCount;++i){
                        const auto id=i<count?part->playback->trackIds.at(i):mixerBusId(i-count);
                        const auto saved=m_mixerSettings.strips.find(id);
                        auto value=i<count?MixerTrackSettings{}:mixerBusDefaults(i-count);
                        if(saved!=m_mixerSettings.strips.end())value=saved->second;
                        else if(i==count)value.muted=!m_audio.metronome();
                        part->tracks.push_back(value);
                    }
                    return true;
                });
                if(!ok)break;
                for(size_t i=0;i<soundPackCount;++i)pending.plan.packs[i]|=part->plan.packs[i];
                pending.plan.customBank=part->plan.customBank;
                job.parts.push_back(std::move(part));
            }
        }catch(const std::exception& e){__android_log_print(ANDROID_LOG_ERROR,logTag,"Video preparation: %s",e.what());ok=false;}
        if(!ok||job.parts.empty()){
            discardOutput(job.destination);
            m_videoExport.reset();
            m_notice=uiText(u"Could not export the score");
            m_exportOpen=true;
            return;
        }
#ifdef MUSE_VST3_HOST
        if(std::any_of(job.parts.begin(),job.parts.end(),[](const auto& part){
            return std::any_of(part->tracks.begin(),part->tracks.end(),[](const auto& track){
                return std::any_of(track.fx.begin(),track.fx.end(),[](auto fx){return isVst3(fx);});
            });
        })){
            discoverVst3();
            for(auto& part:job.parts)for(auto& track:part->tracks)for(size_t slot=0;slot<mixerSlots;++slot){
                auto& target=track.vst3[slot];
                if(!isVst3(track.fx[slot])||!target.package)continue;
                const auto found=std::find_if(m_vstCatalog.begin(),m_vstCatalog.end(),[&](const auto& candidate){
                    return candidate.package==target.package&&candidate.classId==target.classId;
                });
                target.resolved=found==m_vstCatalog.end()?nullptr:found->resolved;
                if(found!=m_vstCatalog.end())target.name=found->name;
            }
        }
#endif
        updateMissingSounds(pending);
        if(!pending.missing.empty()){
            job.waitingSounds=true;
            queueMissingSounds(std::move(pending));
        }
        m_notice.clear();
        requestFrame();
    }

    RasterPage videoCard(const VideoOptions& options,const String& title,const String& subtitle)
    {
        const SizeF bounds(options.width,options.height);
        return ScorePageCache::captureDrawing(m_provider,bounds,unsigned(draw::DPI),false,
            [&](Painter& painter,const RectF&){
                painter.fillRect(RectF(0,0,bounds.width(),bounds.height()),Color::BLACK);
                auto text=[&](const String& value,double size,double y,double h,bool bold){
                    Font font(u"Studio UI",Font::Type::Text);font.setBold(bold);
                    font.setPointSizeF(size*72./draw::DPI);
                    const double width=FontMetrics(font).horizontalAdvance(value);
                    if(width>bounds.width()*.9 && width>0.)
                        font.setPointSizeF(size*bounds.width()*.9/width*72./draw::DPI);
                    painter.setFont(font);painter.setPen(Pen(Color::WHITE));
                    painter.drawText(RectF(bounds.width()*.05,y,bounds.width()*.9,h),AlignCenter,value);
                };
                const auto scale=bounds.height()/1080.;
                text(title,128.*scale,bounds.height()*.35,bounds.height()*.21,true);
                if(!subtitle.empty())text(subtitle,48.*scale,bounds.height()*.57,bounds.height()*.12,false);
            });
    }

    void advanceVideoExport()
    {
        if(!m_videoExport||m_paused)return;
        auto& job=*m_videoExport;
        const auto status=job.status.load();
        if(status!=VideoExportJob::Status::Running){
            const bool saved=status==VideoExportJob::Status::Saved;
            if(!saved)discardOutput(job.destination);
#ifdef MUSE_LINUX_UI
            if(saved&&m_exportOpenFolder)revealExportFolder(job.destination);
#endif
            m_notice=uiText(saved?(job.destination.folder?u"Parts exported":u"Score exported"):
                            status==VideoExportJob::Status::Cancelled?u"Cancel":u"Could not export the score");
            m_videoExport.reset();
            return;
        }
        if(job.worker.joinable())return;
        if(job.cancelled){job.status=VideoExportJob::Status::Cancelled;requestFrame();return;}
        if(job.waitingSounds)return;
        try{
            if(job.nextPart>=job.parts.size()){
                launchVideoWorker(job);return;
            }
            auto& part=*job.parts[job.nextPart];
            const auto o=job.options;
            if(!job.snapshot){
                job.snapshot=std::make_unique<ScoreSession>();
                if(!job.snapshot->openScore("video.mscz",part.archive)||!job.snapshot->prepareVideoLayout(o.width,o.height,o.reflow))
                    throw std::runtime_error("Video score snapshot could not be opened");
                part.archive={};
                part.pageFd=createTemporaryDocument(m_activity->internalDataPath);
                if(part.pageFd<0)throw std::runtime_error("Video page storage");
                part.frames=std::make_unique<VideoFrames>(part.pageFd,o);
                job.nextPage=0;job.intro=false;job.outro=false;job.widthPlacement.reset();job.nextStrip=0;
            }
            auto& score=*job.snapshot;
            if(!job.intro){
                auto raster=videoCard(o,part.title,part.subtitle);
                if(!part.frames->append(raster,SizeF(o.width,o.height)))throw std::runtime_error("Video title raster");
                job.intro=true;
                requestFrame();return;
            }
            if(job.nextPage<score.pageCount()){
                const auto size=score.pageSize(job.nextPage);
                if(o.followPageWidth){
                    if(!job.widthPlacement){
                        job.widthPlacement=part.frames->beginWidthPage(size);
                        if(!job.widthPlacement)throw std::runtime_error("Video full-width page storage");
                        job.nextStrip=0;
                    }
                    const auto placement=*job.widthPlacement;
                    const int firstRow=job.nextStrip;
                    // Keep the GL capture and temporary CPU memory bounded on
                    // tall paper; one strip per render pass allows cancellation.
                    const int rows=std::min(512,placement.rasterHeight-firstRow);
                    const double sx=placement.pixels.width()/size.width(),sy=placement.pixels.height()/size.height();
                    auto raster=ScorePageCache::captureDrawing(m_provider,SizeF(o.width,rows),unsigned(draw::DPI),false,
                        [&](Painter& painter,const RectF& visible){
                            painter.fillRect(RectF(0,0,o.width,rows),Color::BLACK);
                            painter.save();
                            painter.translate(0.,placement.pixels.top()-firstRow);
                            painter.scale(sx,sy);
                            painter.fillRect(RectF(0,0,size.width(),size.height()),Color::WHITE);
                            const RectF scoreVisible(visible.left()/sx,(visible.top()+firstRow-placement.pixels.top())/sy,
                                                     visible.width()/sx,visible.height()/sy);
                            score.paintPrintedPage(painter,job.nextPage,scoreVisible);
                            painter.restore();
                        });
                    if(!part.frames->writeWidthStrip(raster,firstRow))throw std::runtime_error("Video full-width score strip");
                    job.nextStrip+=rows;
                    if(job.nextStrip<placement.rasterHeight){
                        job.progress=unsigned(20*(job.nextPart+(job.nextPage+double(job.nextStrip)/placement.rasterHeight)/(score.pageCount()+2))/job.parts.size());
                        requestFrame();return;
                    }
                    job.widthPlacement.reset();job.nextStrip=0;
                }else{
                    const auto dpi=unsigned(std::max(1.,std::floor(std::min(o.width/size.width(),o.height/size.height())*draw::DPI)));
                    auto raster=ScorePageCache::capturePrintedPage(m_provider,score,job.nextPage,dpi,false);
                    if(!part.frames->append(raster,size))throw std::runtime_error("Video score page raster");
                }
                ++job.nextPage;
                job.progress=unsigned(20*(job.nextPart+double(job.nextPage)/(score.pageCount()+2))/job.parts.size());
                requestFrame();return;
            }
            if(!job.outro){
                auto raster=videoCard(o,u"MuseScore Studio",u"Android port by Econty");
                if(!part.frames->append(raster,SizeF(o.width,o.height)))throw std::runtime_error("Video credits raster");
                job.outro=true;
                requestFrame();return;
            }
            const auto lead=size_t(o.leadingSec*o.fps),tail=size_t(o.trailingSec*o.fps);
            const auto count=std::max<size_t>(1,size_t(std::ceil(part.playback->durationSeconds*o.fps)));
            part.positions.assign(lead,{0,{},false});
            part.positions.reserve(lead+count+tail);
            VideoPosition cursor{1,{},false};
            for(size_t i=0;i<count;++i){
                if(const auto c=score.playbackCursor(double(i)/o.fps);c&&c->page<score.pageCount())
                    cursor={c->page+1,c->rect,true};
                part.positions.push_back(cursor);
            }
            part.positions.insert(part.positions.end(),tail,VideoPosition{part.frames->pageCount()-1,{},false});
            if(!part.frames->planCamera(part.positions))throw std::runtime_error("Video camera timeline");
            job.snapshot.reset();++job.nextPart;
            requestFrame();
        }catch(const std::exception& e){
            __android_log_print(ANDROID_LOG_ERROR,logTag,"Video export preparation: %s",e.what());
            job.status=VideoExportJob::Status::Failed;requestFrame();
        }
    }

    void launchVideoWorker(VideoExportJob& job)
    {
        const auto notify=[fd=m_audioNotification]{
            if(fd>=0){const uint64_t count=1;(void)::write(fd,&count,sizeof(count));}
        };
        auto quality=m_quality;
        quality.bits=16;quality.rate=job.options.audioRate;quality.mp3=job.options.audioKbps;
        job.progress=20;
        try{
            job.worker=std::thread([state=&job,parts=std::move(job.parts),quality,cache=m_soundCache,
                                    vm=m_activity->vm,activity=m_activity->clazz,
                                    directory=std::string(m_activity->internalDataPath),notify]{
                bool ok=true;
                JNIEnv* env=nullptr;
                bool attached=false;
                if(vm){attached=vm->AttachCurrentThread(&env,nullptr)==JNI_OK;if(!attached)ok=false;}
                struct TempFd{int fd=-1;~TempFd(){if(fd>=0)::close(fd);}};
                try{
                    for(size_t n=0;n<parts.size()&&ok&&!state->cancelled;++n){
                        auto& part=*parts[n];
                        TempFd audio{createTemporaryDocument(directory)},video{createTemporaryDocument(directory)};
                        if(audio.fd<0||video.fd<0){ok=false;break;}
                        auto progress=[&](double value){
                            state->progress=unsigned(20+80*(n+value)/parts.size());notify();
                        };
                        ok=writeAudio(audio.fd,AudioExportFormat::Aac,*part.playback,part.plan,cache,part.tracks,state->cancelled,
                            [&](unsigned value){progress(.2*value/100.);},quality);
                        if(ok&&!state->cancelled)
                            ok=encodeScoreVideo(video.fd,audio.fd,*part.frames,part.positions,state->cancelled,
                                [&](unsigned value){progress(.2+.79*value/100.);});
                        if(ok&&!state->cancelled)
                            ok=copyDocument(env,activity,state->destination,video.fd,&state->cancelled,"video/mp4",part.filename.c_str());
                        if(ok)progress(1.);
                    }
                }catch(const std::exception& e){__android_log_print(ANDROID_LOG_ERROR,logTag,"Video export: %s",e.what());ok=false;}
                if(attached)vm->DetachCurrentThread();
                state->status=state->cancelled?VideoExportJob::Status::Cancelled:ok?VideoExportJob::Status::Saved:VideoExportJob::Status::Failed;
                notify();
            });
        }catch(const std::exception& e){
            __android_log_print(ANDROID_LOG_ERROR,logTag,"Video export worker: %s",e.what());job.status=VideoExportJob::Status::Failed;requestFrame();
        }
    }

    void renderVideoExport(Painter& painter,const RectF& screen)
    {
        if(!m_videoExport||m_videoExport->waitingSounds)return;
        const auto& job=*m_videoExport;
        painter.fillRect(screen,Color(17,17,50,85));m_buttons.clear();m_buttons.push_back({screen,Action::BlockInput});
        const auto panel=dialogBounds(screen,Action::VideoExportCancel,{375.,126.},{240.,112.});
        windowTheme::frame(painter,panel);
        const Color ink("#111132");
        modalLabel(painter,RectF(panel.left()+14.,panel.top()+8.,panel.width()-28.,31.),u"MP4 video",18,ink);
        const unsigned progress=job.progress.load();
        const auto text=job.cancelled?uiText(u"Cancelling…"):String::number(int(progress))+u"%";
        modalLabel(painter,RectF(panel.left()+14.,panel.top()+39.,panel.width()-28.,22.),text,13,ink);
        const auto bar=uiFitRow(painter,RectF(panel.left()+14.,panel.top()+61.,panel.width()-28.,5.),18.);
        windowTheme::fill(painter,bar,Color("#D7D7DC"),windowTheme::Shape::Track);
        windowTheme::fill(painter,RectF(bar.left(),bar.top(),bar.width()*progress/100.,bar.height()),Color("#4969C0"),windowTheme::Shape::Track);
        modalButtons(painter,RectF(panel.left()+12.,panel.bottom()-41.,panel.width()-24.,30.),{{RectF(panel.right()-88.,panel.bottom()-41.,75.,30.),uiText(u"Cancel"),Action::VideoExportCancel,false,0,!job.cancelled}});
        if(m_audioNotification<0||!job.worker.joinable())requestFrame();
    }


    void startAudioExport(std::shared_ptr<const ScorePlayback> playback, SoundPlan plan, AudioExportFormat encoding,
                          DocumentDestination destination)
    {
        updateMixerScore(playback);
        auto& job = m_audioExport.emplace();
        job.destination = std::move(destination);
        const auto notify = [fd = m_audioNotification] {
            if (fd >= 0) {
                const uint64_t count = 1;
                (void)::write(fd, &count, sizeof(count));
            }
        };
        try {
            job.worker = std::thread([state = &job, playback = std::move(playback), plan = std::move(plan), cache = m_soundCache,
                                       quality = m_quality, tracks = m_mixerTracks, vm = m_activity->vm, activity = m_activity->clazz,
                                       directory = std::string(m_activity->internalDataPath), notify, encoding] {
                bool saved = false;
                const int fd = createTemporaryDocument(directory);
                if (fd >= 0) {
                    try {
                        const bool encoded = writeAudio(fd, encoding, *playback, plan, cache, tracks, state->cancelled, [&](unsigned progress) {
                            state->progress = progress;
                            notify();
                        }, quality);
                        JNIEnv* env = nullptr;
                        if (encoded && !state->cancelled && (!vm || vm->AttachCurrentThread(&env, nullptr) == JNI_OK)) {
                            saved = copyDocument(env, activity, state->destination, fd, &state->cancelled);
                            if (vm) {
                                vm->DetachCurrentThread();
                            }
                        }
                    } catch (const std::exception& error) {
                        __android_log_print(ANDROID_LOG_ERROR, logTag, "Audio export failed: %s", error.what());
                    }
                    ::close(fd);
                }
                state->status = saved ? AudioExportJob::Status::Saved
                                : state->cancelled ? AudioExportJob::Status::Cancelled : AudioExportJob::Status::Failed;
                notify();
            });
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_ERROR, logTag, "Could not start audio export: %s", error.what());
            discardOutput(job.destination);
            m_audioExport.reset();
            m_notice = u"Could not start audio export";
        }
    }

    void startAudioBatchExport(PendingSounds pending)
    {
        auto& job = m_audioExport.emplace();
        job.destination = std::move(pending.destination);
        job.totalParts = pending.audioParts.size();
        const auto notify = [fd = m_audioNotification] {
            if (fd >= 0) { const uint64_t count = 1; (void)::write(fd, &count, sizeof(count)); }
        };
        try {
            job.worker = std::thread([state = &job, parts = std::move(pending.audioParts),
                                       mime = std::move(pending.audioMime), encoding = *pending.exportFormat,
                                       cache = m_soundCache, quality = m_quality, vm = m_activity->vm,
                                       activity = m_activity->clazz, directory = std::string(m_activity->internalDataPath), notify] {
                try {
                    JNIEnv* env = nullptr;
                    if (!vm || vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
                        struct Detach { JavaVM* vm; ~Detach() { if (vm) vm->DetachCurrentThread(); } } detach {vm};
                        for (const auto& part : parts) {
                            if (state->cancelled) break;
                            const int fd = createTemporaryDocument(directory);
                            if (fd < 0) break;
                            struct Close { int fd; ~Close() { ::close(fd); } } close {fd};
                            const size_t index = state->completedParts.load();
                            const bool encoded = writeAudio(fd, encoding, *part.playback, part.plan, cache, part.tracks,
                                state->cancelled, [&](unsigned progress) {
                                    // Reserve the final fraction of each file for the document copy.
                                    state->progress = unsigned((index * 100 + std::min(progress, 99u)) / parts.size());
                                    notify();
                                }, quality);
                            if (!encoded || state->cancelled || !copyDocument(env, activity, state->destination, fd,
                                    &state->cancelled, mime.c_str(), part.filename.c_str())) break;
                            state->completedParts = index + 1;
                            state->progress = unsigned((index + 1) * 100 / parts.size());
                            notify();
                        }
                    }
                } catch (const std::exception& error) {
                    __android_log_print(ANDROID_LOG_ERROR, logTag, "Audio batch export failed: %s", error.what());
                }
                state->status = state->completedParts == parts.size() ? AudioExportJob::Status::Saved
                    : state->cancelled ? AudioExportJob::Status::Cancelled : AudioExportJob::Status::Failed;
                notify();
            });
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_ERROR, logTag, "Could not start audio batch export: %s", error.what());
            discardOutput(job.destination);
            m_audioExport.reset();
            m_notice = uiText(u"Could not start audio export");
        }
    }

    void finishAudioExport()
    {
        if (!m_audioExport) {
            return;
        }
        switch (m_audioExport->status.load()) {
        case AudioExportJob::Status::Running:
            return;
        case AudioExportJob::Status::Saved:
            m_notice = u"Audio exported";
#ifdef MUSE_LINUX_UI
            if(m_exportOpenFolder)revealExportFolder(m_audioExport->destination);
#endif
            break;
        case AudioExportJob::Status::Cancelled:
            discardOutput(m_audioExport->destination);
            m_notice = u"Audio export cancelled";
            break;
        case AudioExportJob::Status::Failed:
            discardOutput(m_audioExport->destination);
            m_notice = u"Could not export audio. Check sounds and available storage.";
            break;
        }
        if (m_audioExport->totalParts > 1) {
            // Completed files remain valid and are not deleted on cancellation.
            m_notice += u" · " + String::number(m_audioExport->completedParts.load()) + u"/" + String::number(m_audioExport->totalParts);
        }
        m_audioExport.reset();
    }

    void renderAudioExport(Painter& painter, const RectF& screen)
    {
        if (!m_audioExport) {
            return;
        }
        const bool stopping = m_audioExport->cancelled;
        const unsigned progress = m_audioExport->progress.load();
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::AudioExportCancel, { 375., 126. }, { 240., 112. });
        windowTheme::frame(painter, panel);
        const Color ink("#111132");
        modalLabel(painter, RectF(panel.left() + 14., panel.top() + 8., panel.width() - 28., 31.), u"Export Audio", 18, ink);
        String status = stopping ? uiText(u"Cancelling…")
                              : progress == 0 ? uiText(u"Preparing sounds…") : String::number(static_cast<int>(progress)) + u"%";
        if (m_audioExport->totalParts > 1) status += u" · " + String::number(m_audioExport->completedParts.load()) + u"/" + String::number(m_audioExport->totalParts);
        modalLabel(painter, RectF(panel.left() + 14., panel.top() + 39., panel.width() - 28., 22.), status, 13, ink);
        const auto bar=uiFitRow(painter,RectF(panel.left()+14.,panel.top()+61.,panel.width()-28.,5.),18.);
        windowTheme::fill(painter, bar, Color("#D7D7DC"), windowTheme::Shape::Track);
        windowTheme::fill(painter, RectF(bar.left(), bar.top(), bar.width() * progress / 100., bar.height()), Color("#4969C0"), windowTheme::Shape::Track);
        modalButtons(painter,RectF(panel.left()+12.,panel.bottom()-41.,panel.width()-24.,30.),{{RectF(panel.right()-88.,panel.bottom()-41.,75.,30.),uiText(u"Cancel"),Action::AudioExportCancel,false,0,!stopping}});
        if (m_audioNotification < 0) {
            requestFrame();
        }
    }

    static SoundPlan allSoundPacks()
    {
        SoundPlan plan;
        plan.packs.fill(true);
        return plan;
    }

    static const std::vector<std::vector<size_t>>& instrumentSoundPacks()
    {
        static const auto packs = [] {
            std::vector<std::vector<size_t>> result;
            for (const auto& entry : instrumentCatalog()) {
                auto& indices = result.emplace_back();
                const auto* instrument = searchTemplateIndexForId(String::fromStdString(entry.identifier)).instrTemplate;
                if (!instrument) {
                    continue;
                }
                const auto playable = Instrument::fromTemplate(instrument);
                for (const auto* channel : playable.channel()) {
                    if (const auto* preset = soundPreset(channel->bank(), channel->program());
                        preset && std::find(indices.begin(), indices.end(), preset->pack) == indices.end()) {
                        indices.push_back(preset->pack);
                    }
                }
            }
            return result;
        }();
        return packs;
    }

    bool packageInstalled(PackageId id) const
    {
        if (std::find(m_invalidPackages.begin(), m_invalidPackages.end(), id) != m_invalidPackages.end()) return false;
        const auto spec = packageSpec(id);
        if (!spec) return false;
        const auto path = packagePath(m_activity->internalDataPath, id);
        if(id.kind==PackageKind::Vst3&&!packageTransfer::vst3Directories(path,*spec,false))return false;
        std::error_code ec;
        const auto type = std::filesystem::symlink_status(path, ec);
        if(id.kind==PackageKind::Vst3) {
            const auto writes=std::filesystem::perms::owner_write|std::filesystem::perms::group_write|std::filesystem::perms::others_write;
            if(ec||(type.permissions()&writes)!=std::filesystem::perms::none)return false;
        }
        return !ec && std::filesystem::is_regular_file(type) &&
            std::filesystem::file_size(path, ec) == spec->bytes && !ec;
    }

    static String packageSize(uint64_t bytes)
    {
        const auto tenths = (bytes * 10 + 524288) / 1048576;
        return String::number(tenths / 10) + u"." + String::number(tenths % 10) + uiText(u" MiB");
    }

    static String packageName(PackageId id)
    {
        if (id.kind == PackageKind::Language)
            return interfaceLanguageDisplayName(InterfaceLanguage(id.index));
        if (id.kind == PackageKind::Vst3) {
            const auto spec=packageSpec(id);
            return spec ? String::fromUtf8(std::string(spec->label).c_str()) : String();
        }
        // These are catalog content names, not filenames; use the exact
        // instrument label where the upstream dictionary has one.
        return uiInstrument(String::fromAscii(soundPacks[id.index].label));
    }

    bool packageSelected(PackageId id) const
    {
        return std::find(m_packageSelection.begin(), m_packageSelection.end(), id) != m_packageSelection.end();
    }

    bool packageRunning() const
    {
        return m_packageJob && m_packageJob->status() == PackageStatus::Running;
    }

    void openPackageLibrary(PackageKind kind)
    {
        m_soundLibraryOpen = true;
        m_packageKind = kind;
        m_packageScroll = 0.;
        m_soundLibraryQuery.clear();
    }

    void beginPackageDownload()
    {
        if (packageRunning()) return;
        std::vector<PackageId> missing;
        for (auto id : m_packageSelection) if (!packageInstalled(id)) missing.push_back(id);
        if (missing.empty()) return;
        if(m_packageJob)m_packageBatch.update(m_packageJob->snapshots());
        const bool resume=m_packageJob&&m_packageJob->status()!=PackageStatus::Ready
            &&m_packageBatch.canResume(missing);
        if(!resume)m_packageBatch.begin(missing);
        m_packageJob = PackageDownload::start(m_activity->vm, m_activity->internalDataPath, std::move(missing), m_audioNotification);
        m_packagePauseRequested = false;
        m_packageJobHandled = false;
    }

    void finishPackageDownload()
    {
        if (!m_packageJob || packageRunning() || m_packageJobHandled) return;
        m_packageJobHandled = true;
        const auto completedSnapshot=m_packageJob->snapshots();
        m_packageBatch.update(completedSnapshot);
        for (const auto& item : completedSnapshot) {
            if (item.phase == PackagePhase::Installed) {
                std::erase(m_invalidPackages, item.id);
                std::erase(m_packageSelection, item.id);
            }
        }
        if (m_packageActivate) {
            const PackageId id{PackageKind::Language, size_t(*m_packageActivate)};
            const auto snapshot = m_packageJob->snapshots();
            if (std::any_of(snapshot.begin(), snapshot.end(), [&](const auto& row) {
                    return row.id == id && row.phase == PackagePhase::Installed;
                })) {
                const auto selected = *m_packageActivate;
                m_packageActivate.reset();
                activateInstalledLanguage(selected, std::exchange(m_restoreSystemLanguage, false));
            }
        }
    }

    void activateInstalledLanguage(InterfaceLanguage selected, bool restoreSystem = false)
    {
        if (applyLanguage(selected)) {
            const auto previous = m_preferences.language;
            m_preferences.language = restoreSystem && previous == InterfaceLanguage::System
                && localization::resolve(previous, m_systemLanguage) == selected ? previous : selected;
            if (!saveInterfacePreferences(m_interfacePreferencesPath, m_preferences)) {
                m_preferences.language = previous;
                applyLanguage(previous);
                m_notice = uiText(u"Could not save interface preferences");
            } else {
                m_originalPreferences.language = m_preferences.language;
            }
        } else {
            const PackageId id{PackageKind::Language, size_t(selected)};
            if(packageSpec(id))openPackageLibrary(PackageKind::Language);
            if (packageSpec(id) && !packageSelected(id)) m_packageSelection.push_back(id);
            if (packageSpec(id) && std::find(m_invalidPackages.begin(), m_invalidPackages.end(), id)==m_invalidPackages.end())
                m_invalidPackages.push_back(id);
            m_packageActivate = selected;
            m_restoreSystemLanguage = restoreSystem;
            m_notice = uiText(u"Language pack unavailable");
        }
    }

    bool packageCanRemove(PackageId id) const
    {
        if(packageRunning()||m_pendingSounds||!packageInstalled(id))return false;
        if((id.kind==PackageKind::Sound||id.kind==PackageKind::Vst3)&&(m_audio.active()||m_audition.active()||m_audioExport||m_videoExport))return false;
        return true;
    }

    bool removePackage(PackageId id)
    {
        if(!packageCanRemove(id))return false;
        const auto spec=packageSpec(id);
        if(!spec)return false;
        const bool activeLanguage=id.kind==PackageKind::Language&&activeInterfaceLanguageCode()==spec->locale;
        const auto before=m_preferences.language;
        if(activeLanguage) {
            // Confirm dialog describes the fallback before the user approves.
            // Persist it before removing the only installed translation.
            if(!applyLanguage(InterfaceLanguage::English))return false;
            m_preferences.language=InterfaceLanguage::English;
            if(!saveInterfacePreferences(m_interfacePreferencesPath,m_preferences)) {
                m_preferences.language=before;applyLanguage(before);return false;
            }
            m_originalPreferences.language=InterfaceLanguage::English;
        }
        const auto result=packageTransfer::removeInstalled(m_activity->internalDataPath,id);
        if(result!=packageTransfer::Removal::Removed&&result!=packageTransfer::Removal::Missing) {
            if(activeLanguage&&applyLanguage(before)) {
                m_preferences.language=before;m_originalPreferences.language=before;
                saveInterfacePreferences(m_interfacePreferencesPath,m_preferences);
            }
            return false;
        }
#ifdef MUSE_VST3_HOST
        if(id.kind==PackageKind::Vst3) {
            discoverVst3();
            commitMixer();
        }
#endif
        std::erase(m_invalidPackages,id);
        std::erase(m_packageSelection,id);
        if(id.kind==PackageKind::Language&&m_packageActivate&&size_t(*m_packageActivate)==id.index)m_packageActivate.reset();
        std::erase_if(m_packageTileAnimations,[&](const auto& a){return a.id==id;});
        // Do not draw stale completion progress over a now-available row.
        m_packageJob.reset();m_packageBatch.clear();
        m_notice=uiText(u"%1 removed").arg(packageName(id));
        return true;
    }

    void renderPackageRemoveConfirmation(Painter& painter,const RectF& screen)
    {
        if(!m_packageRemoveConfirm)return;
        const auto id=*m_packageRemoveConfirm;
        const auto spec=packageSpec(id);
        if(!spec){m_packageRemoveConfirm.reset();return;}
        const bool activeLanguage=id.kind==PackageKind::Language&&activeInterfaceLanguageCode()==spec->locale;
        const double w=std::min(360.,screen.width()-22.),h=activeLanguage?132.:108.;
        const RectF panel(screen.center().x()-w/2.,screen.center().y()-h/2.,w,h);
        windowTheme::fillRadius(painter,screen,Color(17,17,50,75),0.);
        windowTheme::frame(painter,panel);
        m_buttons.clear();m_buttons.push_back({screen,Action::PackageLibraryCancelRemove});
        m_buttons.push_back({panel,Action::BlockInput});
        modalLabel(painter,panel.adjusted(12.,8.,-12.,-h+42.),uiText(u"Remove")+u" “"+packageName(id)+u"”?",14,windowTheme::title);
        if(activeLanguage)modalLabel(painter,RectF(panel.left()+12.,panel.top()+43.,w-24.,25.),
            uiText(u"Interface language")+u": English",12,windowTheme::title);
        const double y=panel.bottom()-40.;
        modalButtons(painter,RectF(panel.left()+8.,y,panel.width()-16.,31.),{
            {RectF(panel.left()+10.,y,100.,30.),uiText(u"Cancel"),Action::PackageLibraryCancelRemove},
            {RectF(panel.right()-110.,y,100.,30.),uiText(u"Remove"),Action::PackageLibraryConfirmRemove,true}});
    }

    void renderSoundLibrary(Painter& painter, const RectF& screen)
    {
        constexpr auto close = Action::SoundLibraryClose;
        const auto panel = dialogBounds(screen, close, { 610., 480. }, { 292., 242. });
        painter.fillRect(screen, Color(17, 17, 50, 85));
        windowTheme::frame(painter, panel);
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        const Color ink = windowTheme::title;
        const double left = panel.left() + 12., width = panel.width() - 24.;
        const bool running = packageRunning();
        const auto snapshot = m_packageJob ? m_packageJob->snapshots() : std::vector<PackageProgress>{};
        if(m_packageJob)m_packageBatch.update(snapshot);
        const double top = panel.top() + 38.;
        const auto titleRow=uiFitRow(painter,RectF(left,panel.top()+5.,width,30.),45.);
        if(titleRow.isValid())label(painter,titleRow,u"Downloads",18,ink);
        const auto tabs=uiFitRow(painter,RectF(left,top,width,32.),90.);
        const double tab = (tabs.width() - 12.) / 3.;
        const auto categoryTab=[&](const RectF& bounds,const char16_t* key,Icon glyph,PackageKind kind,int argument){
            if(!bounds.isValid())return;
            const bool active=m_packageKind==kind;
            if(active)windowTheme::fill(painter,bounds,windowTheme::selected);
            const auto title=kind==PackageKind::Vst3?String(u"VST3"):uiText(key);
            constexpr double iconWidth=20.,gap=4.;
            const double textWidth=std::clamp(FontMetrics(editorMenuFont(14)).width(title)+2.,1.,std::max(1.,bounds.width()-iconWidth-gap-10.));
            const double group=iconWidth+gap+textWidth;
            const double x=bounds.left()+(bounds.width()-group)/2.;
            drawEditorIcon(painter,RectF(x,bounds.top(),iconWidth,bounds.height()),glyph,true);
            label(painter,RectF(x+iconWidth+gap,bounds.top(),textWidth,bounds.height()),title,14,ink);
            m_buttons.push_back({bounds,Action::PackageLibraryTab,argument,title,active});
        };
        categoryTab(RectF(tabs.left(),top,tab,32.),u"Sounds",Icon::AUDIO,PackageKind::Sound,0);
        categoryTab(RectF(tabs.left()+tab+6.,top,tab,32.),u"Language",Icon::GLOBE,PackageKind::Language,1);
        categoryTab(RectF(tabs.left()+2.*(tab+6.),top,tab,32.),u"VST3",Icon::SETTINGS_COG,PackageKind::Vst3,2);
        const auto search=uiFitRow(painter,RectF(left,top+38.,width,30.),60.);
        if(search.isValid()){
        drawFormSearch(painter,search,m_soundLibraryQuery.empty()?uiText(u"Search…"):m_soundLibraryQuery,m_soundLibraryQuery.empty());
        m_buttons.push_back({search,Action::SoundLibrarySearch,0,uiText(u"Search…")});
        }
        const double listTop = top + 74.;
        const double footer = panel.bottom() - 40.;
        const double summaryTop = footer - (m_packageJob&&m_packageBatch.totals().bytes?49.:29.);
        m_packageViewport = RectF(left, listTop, width, std::max(1., summaryTop - listTop - 3.));

        auto ids = allPackages(m_packageKind);
        const auto queryKey=packageSortKey(m_soundLibraryQuery.toStdU16String());
        const auto queryMatches=[&](const String& value) {
            return queryKey.empty()||packageSortKey(value.toStdU16String()).find(queryKey)!=std::u16string::npos;
        };
        struct MatchedPackage {PackageId id; String name; std::u16string alphabeticKey; bool installed;};
        std::vector<MatchedPackage> matches;
        for (auto id : ids) {
            const auto name = packageName(id);
            bool match = queryMatches(name);
            if (!match && id.kind == PackageKind::Language) {
                match = queryMatches(String::fromStdString(std::string(packageSpec(id)->locale)));
            }
            if (!match && id.kind == PackageKind::Sound) {
                // Preserve instrument-specific search, but choose physical
                // packages (one library can contain many instruments).
                const auto& catalog = instrumentCatalog();
                const auto& packs = instrumentSoundPacks();
                for (size_t i = 0; i < packs.size() && !match; ++i) {
                    if (std::find(packs[i].begin(), packs[i].end(), id.index) != packs[i].end())
                        match = queryMatches(uiInstrument(catalog[i].name,catalog[i].identifier))||queryMatches(catalog[i].name);
                }
            }
            if (match) matches.push_back({id,name,packageSortKey(name.toStdU16String()),packageInstalled(id)});
        }
        // Snapshot installed status before sorting so concurrent atomic
        // installation cannot change the comparator while it is running.
        std::stable_sort(matches.begin(),matches.end(),[](const auto& a,const auto& b) {
            if(a.installed!=b.installed)return a.installed>b.installed;
            if(a.alphabeticKey!=b.alphabeticKey)return a.alphabeticKey<b.alphabeticKey;
            if(a.name!=b.name)return a.name<b.name;
            return a.id.index<b.id.index;
        });
        constexpr double rowHeight = 53.;
        const double contentHeight = matches.size()*rowHeight + (uiFitRow(painter,m_packageViewport,1.)!=m_packageViewport?m_packageViewport.height()*.35:0.);
        m_packageScroll = std::clamp(m_packageScroll, 0., std::max(0., contentHeight - m_packageViewport.height()));
        const auto list = listScrollContent(m_packageViewport, contentHeight);
        painter.save();
        painter.setClipRect(m_packageViewport);
        for(size_t i=size_t(m_packageScroll/rowHeight); i<matches.size(); ++i) {
            const auto id=matches[i].id;
            const double y=list.top()+i*rowHeight-m_packageScroll;
            if(y>=list.bottom())break;
            const auto row=uiFitRow(painter,RectF(list.left(),y,list.width(),rowHeight-4.),85.);
            if(!row.isValid())continue;
            const auto spec=*packageSpec(id);
            const auto item=std::find_if(snapshot.begin(), snapshot.end(), [&](const auto& state){return state.id==id;});
            const bool installed=matches[i].installed;
            const bool selected=!installed&&packageSelected(id);
            const auto& name=matches[i].name;
            // Borderless alternating surfaces stay distinguishable without a
            // dense grid of strokes. Dark mapping needs slightly stronger
            // tonal separation because very light colors clamp to one shade.
            const Color tile = m_preferences.theme==InterfaceTheme::Dark
                ? Color(i%2 ? "#D0D6DF" : "#DDE2E9")
                : Color(i%2 ? "#E2E7EE" : "#EDF0F4");
            windowTheme::fill(painter,row,tile,windowTheme::Shape::Control);
            // The full tile (not a bordered inset) becomes the progress bar.
            // Keep the rounded contour even when the fill is incomplete.
            if(item!=snapshot.end()&&item->bytes) {
                const double target=std::clamp(double(item->received)/item->bytes,0.,1.);
                const double now=windowClock();
                auto animation=std::find_if(m_packageTileAnimations.begin(),m_packageTileAnimations.end(),
                    [&](const auto& a){return a.id==id;});
                if(animation==m_packageTileAnimations.end()) {
                    m_packageTileAnimations.push_back({id,0.,now,-1.});
                    animation=std::prev(m_packageTileAnimations.end());
                }
                const double elapsed=std::clamp(now-animation->at,0.,200.);
                animation->at=now;
                if(m_deck.reducedMotion()||target<animation->fraction)animation->fraction=target; // honest restart/invalid partial
                else animation->fraction+=(target-animation->fraction)*(1.-std::exp(-elapsed/85.));
                if(target-animation->fraction>.004)requestFrame();
                else animation->fraction=target;
                if(!installed||target<1.)animation->installedAt=-1.;
                else if(animation->fraction==1.&&animation->installedAt<0.)animation->installedAt=now;
                const double fade=m_deck.reducedMotion()?(installed&&target>=1.?0.:1.):animation->installedAt<0.?1.:1.-std::clamp((now-animation->installedAt-160.)/260.,0.,1.);
                if(!m_deck.reducedMotion()&&animation->installedAt>=0.&&fade>0.)requestFrame();
                if(animation->fraction>0.&&fade>0.) {
                    painter.save();
                    m_provider->setRoundedClipRect(row,windowTheme::radius(row,windowTheme::Shape::Control));
                    auto progressColor=windowTheme::selected;
                    progressColor.setAlpha(int(255.*fade));
                    windowTheme::fillRadius(painter,RectF(row.left(),row.top(),row.width()*animation->fraction,row.height()),
                        progressColor,0.);
                    painter.restore();
                }
            }
            const double textLeft=installed?row.left()+12.:row.left()+38.;
            const double textRight=row.right()-(installed?51.:9.);
            // Installed rows show only Installed plus the same trash glyph
            // as the editor's interface controls. The resting icon is
            // intentionally subordinate, never a white/colored badge.
            if(installed) {
                const RectF trash(row.right()-47.,row.center().y()-21.,42.,42.);
                const bool enabled=packageCanRemove(id);
                const auto theme=m_provider->interfaceTheme();
                const auto accent=m_provider->interfaceAccent();
                m_provider->setInterfaceTheme(InterfaceTheme::Light);
                Font font(u"MusescoreIcon",Font::Type::Icon);font.setPointSizeF(17.*72./draw::DPI);
                const Color subtle=m_preferences.theme==InterfaceTheme::Dark
                    ? Color(enabled?"#818895":"#59616C") : Color(enabled?"#89919E":"#B6BDC6");
                painter.setFont(font);painter.setPen(Pen(subtle));
                painter.drawText(trash,AlignCenter,String::fromUcs4(static_cast<char32_t>(Icon::DELETE_TANK)));
                m_provider->setInterfaceTheme(theme,accent);
                if(enabled) m_buttons.push_back({trash.intersected(m_packageViewport),Action::PackageLibraryRemove,int(id.index),uiText(u"Remove")+u" "+name});
            } else {
                const RectF marker(row.left()+9.,row.center().y()-10.,20.,20.);
                drawCheckbox(painter,marker,selected);
            }
            label(painter,RectF(textLeft,row.top()+2.,textRight-textLeft,22.),name,14,ink);
            String detail=String::fromStdString(std::string(spec.version))+u"  ·  "+packageSize(spec.bytes);
            if(id.kind==PackageKind::Vst3)detail+=u"  ·  "+String::fromAscii(std::string(spec.license).c_str());
            if (installed) {
                detail+=uiText(u"  ·  Installed");
                if(id.kind==PackageKind::Language)detail+=u"  ·  "+uiText(activeInterfaceLanguageCode()==spec.locale?u"Selected":u"Apply");
            }
            else if (item!=snapshot.end() && item->phase==PackagePhase::Waiting) detail+=u"  ·  "+uiText(u"Reconnecting… Progress saved");
            else if (item!=snapshot.end() && item->phase==PackagePhase::Failed) {
                const auto reason=item->status==PackageStatus::IntegrityError
                    ? (id.kind==PackageKind::Sound?u"Downloaded sounds failed verification.":id.kind==PackageKind::Language?u"Language pack unavailable":u"Package verification failed.")
                    : item->status==PackageStatus::StorageError ? u"Could not save packages. Check storage."
                    : u"Server unavailable. Progress saved.";
                detail+=u"  ·  "+uiText(reason);
            }
            else if (item!=snapshot.end() && item->received) detail+=u"  ·  "+String::number(item->received*100/item->bytes)+u"%";
            label(painter,RectF(textLeft,row.top()+24.,textRight-textLeft,19.),detail,11,ink);
            if(!running && (!installed||id.kind==PackageKind::Language)) {
                m_buttons.push_back({(installed?row.adjusted(0.,0.,-49.,0.):row).intersected(m_packageViewport),
                    installed?Action::PackageLibraryActivate:Action::SoundLibraryToggle,
                    int(id.index),name,selected});
            }
        }
        if(matches.empty())label(painter,list,m_packageKind==PackageKind::Vst3&&!vst3HostEnabled
            ?u"VST3 unavailable":u"No packages found",13,ink);
        drawListScrollBar(painter,m_packageViewport,contentHeight,m_packageScroll,&m_buttons);
        painter.restore();
        uint64_t total=0;
        size_t selectedCount=0;
        for(auto id:m_packageSelection)if(!packageInstalled(id)){total+=packageSpec(id)->bytes;++selectedCount;}
        String summary=uiText(u"Selected")+u": "+String::number(selectedCount)+u"  ·  "+packageSize(total);
        double aggregateFraction=-1.;
        String aggregateDetail;
        if(m_packageJob) {
            const auto aggregate=m_packageBatch.totals();
            if(running)summary=uiText(m_packagePauseRequested?u"Cancelling…":u"Downloading…");
            else if(m_packageJob->status()==PackageStatus::NetworkError) summary=uiText(u"Server unavailable. Progress saved.");
            else if(m_packageJob->status()==PackageStatus::StorageError) summary=uiText(u"Could not save packages. Check storage.");
            else if(m_packageJob->status()==PackageStatus::IntegrityError) summary=uiText(u"Package verification failed.");
            else if(m_packageJob->status()==PackageStatus::Cancelled) summary=uiText(u"Resume download");
            else if(m_packageJob->status()==PackageStatus::Ready) summary=uiText(u"Done");
            if(aggregate.bytes) {
                // One immutable snapshot for fraction, percentage and bytes.
                // Two decimals avoid showing small locale packs as 0.7/0.7
                // while they are still transferring.
                const auto sizeText=[&](uint64_t bytes) {
                    const auto hundredths=(bytes*100)/1048576;
                    const auto remainder=hundredths%100;
                    return String::number(hundredths/100)+u"."+
                        (remainder<10?u"0":u"")+String::number(remainder);
                };
                aggregateFraction=aggregate.fraction();
                aggregateDetail=String::number(int(aggregate.percent()))+u"%  ·  "+
                    sizeText(aggregate.received)+u" / "+sizeText(aggregate.bytes)+uiText(u" MiB")+
                    u"  ·  "+String::number(aggregate.installed)+u"/"+String::number(aggregate.packages);
            }
        }
        if(m_packageRemovalError&&!running)summary=uiText(u"Could not remove the Library copy");
        const auto summaryRect=uiFitRow(painter,RectF(left,summaryTop,width,aggregateFraction>=0.?19.:24.),35.);
        if(summaryRect.isValid())label(painter,summaryRect,summary,12,ink);
        if(aggregateFraction>=0.) {
            const auto details=uiFitRow(painter,RectF(left,summaryTop+19.,width,18.),35.);
            if(details.isValid())label(painter,details,aggregateDetail,12,ink);
            const auto track=uiFitRow(painter,RectF(left,summaryTop+39.,width,5.),25.);
            if(track.isValid()) {
                windowTheme::fill(painter,track,windowTheme::secondary,windowTheme::Shape::Track);
                if(aggregateFraction>0.)windowTheme::fill(painter,RectF(track.left(),track.top(),track.width()*aggregateFraction,track.height()),windowTheme::accent,windowTheme::Shape::Track);
            }
        }
        const auto foot=uiFitRow(painter,RectF(left,footer,width,30.),95.);
        const double side=std::min(92.,foot.width()*.25), gap=5.;
        bool anyMissing=false,allSelected=true;
        for(auto id:ids)if(!packageInstalled(id)){anyMissing=true;allSelected&=packageSelected(id);}
        if(foot.isValid()){
        button(painter,RectF(foot.left(),footer,side,30.),allSelected&&anyMissing?u"Clear Selection":u"Select all",Action::PackageLibrarySelectAll,allSelected&&anyMissing,0,!running&&anyMissing);
        button(painter,RectF(foot.left()+side+gap,footer,foot.width()-side*2-gap*2,30.),
               running?uiText(u"Pause"):m_packageJob&&m_packageJob->status()!=PackageStatus::Ready?uiText(u"Resume download"):uiText(u"Download selected"),
               running?Action::PackageLibraryPause:Action::SoundLibrarySelected,true,0,running?!m_packagePauseRequested:selectedCount>0);
        button(painter,RectF(foot.right()-side,footer,side,30.),u"Close",close);
        }
        if(running&&m_audioNotification<0)requestFrame(100);
        renderPackageRemoveConfirmation(painter,screen);
    }

    void startPreparedAudio(PendingSounds pending)
    {
        if(pending.videoExport){
            if(m_videoExport){m_videoExport->waitingSounds=false;requestFrame();}
        } else if (!pending.audioParts.empty()) {
            startAudioBatchExport(std::move(pending));
        } else if (!pending.playback) {
            m_notice = u"Sounds installed for offline use";
        } else if (pending.exportFormat) {
            startAudioExport(std::move(pending.playback), std::move(pending.plan), *pending.exportFormat,
                             std::move(pending.destination));
        } else {
            startAudio(std::move(pending.playback), std::move(pending.plan), pending.startSeconds, pending.startPaused, pending.loop);
        }
    }

    void updateMissingSounds(PendingSounds& pending)
    {
        pending.missing = missingSoundPacks(m_soundCache, pending.plan);
    }

    // All playback and export requests use the same verified package manager.
    void queueMissingSounds(PendingSounds pending)
    {
        if(m_pendingSounds)cancelPendingSounds();
        m_pendingSounds=std::move(pending);
        openPackageLibrary(PackageKind::Sound);
        if(!packageRunning()){
            m_packageSelection.clear();
            m_packageJob.reset();m_packageBatch.clear();
            m_packageJobHandled=false;
        }
        for(auto pack:m_pendingSounds->missing){
            const PackageId id{PackageKind::Sound,pack};
            if(!packageSelected(id))m_packageSelection.push_back(id);
        }
        m_notice=uiText(u"Missing sounds");
    }

    void cancelPendingSounds()
    {
        if(!m_pendingSounds)return;
        if(m_pendingSounds->videoExport && m_videoExport){
            m_videoExport->cancelled=true;requestFrame();
        }else discardOutput(m_pendingSounds->destination);
        m_pendingSounds.reset();
    }

    void resumePendingSounds()
    {
        if(m_paused||!m_pendingSounds||packageRunning())return;
        updateMissingSounds(*m_pendingSounds);
        if(!m_pendingSounds->missing.empty())return;
        auto ready=std::move(*m_pendingSounds);
        m_pendingSounds.reset();
        // Resume only when every required pack has actually been installed.
        // The user may explicitly close or pause before all are ready.
        m_soundLibraryOpen=false;
        m_packageRemoveConfirm.reset();
        m_packageActivate.reset();
        m_restoreSystemLanguage=false;
        if(m_textPurpose==TextPurpose::SoundLibrarySearch)closeTextEntry();
        m_notice.clear();
        startPreparedAudio(std::move(ready));
    }

    void prepareAudio(double start = 0., bool paused = false, std::optional<AudioExportFormat> exportFormat = std::nullopt,
                      DocumentDestination destination = {})
    {
        auto playback = exportFormat ? m_score.playbackEventsForAudioExport() : m_score.playbackEvents();
        if (!playback || playback->events.empty()) {
            if (exportFormat) {
                discardOutput(destination);
                m_notice = u"No playback events to export";
            }
            return;
        }
        if (!exportFormat && !m_reader) {
            setPanelOpen(Panel::Playback, true);
        }
        PendingSounds pending;
        pending.playback = std::move(playback);
        pending.plan = mixerSounds(*pending.playback);
        pending.startSeconds = start;
        pending.startPaused = paused;
        if (!exportFormat) {
            pending.loop = activePlaybackLoop(pending.playback);
        }
        pending.exportFormat = exportFormat;
        pending.destination = std::move(destination);
        updateMissingSounds(pending);
        m_notice.clear();
        if (pending.missing.empty()) {
            startPreparedAudio(std::move(pending));
        } else {
            queueMissingSounds(std::move(pending));
        }
    }

    void setReaderPresentation(bool enabled)
    {
#ifndef MUSE_LINUX_UI
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        if (const auto method = type ? env->GetMethodID(type, "setReaderPresentation", "(Z)V") : nullptr) {
            env->CallVoidMethod(m_activity->clazz, method, static_cast<jboolean>(enabled));
        }
#else
        (void)enabled;
#endif
    }

    void rebuildReaderPages()
    {
        std::vector<SizeF> pages;
        pages.reserve(m_score.pageCount());
        for (size_t page = 0; page < m_score.pageCount(); ++page) pages.push_back(m_score.pageSize(page));
        m_readerLayout = layoutReaderPages(pages, m_readerAxis);
        m_readerAnchor = true;
    }

    void enterReader()
    {
        if (m_reader || !m_score.pageCount() || m_publish || m_score.scoreTextActive()) return;
        cancelScoreGesture();
        m_deck.cancel();
        m_scroll.stop();
        m_score.endNoteInput();
        m_followInput = false;
        m_scrolling = m_pinching = m_dragging = false;
        m_reader = ReaderReturnState { m_score.layoutMode(), m_page, m_pan, m_zoom };
        m_home = false;
        m_menu = m_submenu = Menu::None;
        m_viewModeMenu = false;
        m_score.setLayoutMode(LayoutMode::PAGE);
        m_page = std::min(m_page, m_score.pageCount() ? m_score.pageCount()-1 : size_t(0));
        m_zoom = 1.;
        m_readerFollow = m_followPlayback;
        m_readerMoved = m_readerPressedScore = false;
        m_readerPinch = 0.;
        m_readerOverlay = {};
        m_readerOverlay.show(windowClock());
        m_readerTempoOpen = false;
        m_readerTempoDrag.reset();
        m_readerViewport = {};
        m_notice.clear();
        rebuildReaderPages();
        setReaderPresentation(true);
        requestFrame();
    }

    void clearReader()
    {
        if (!m_reader) return;
        m_reader.reset();
        m_readerLayout = {};
        m_readerViewport = {};
        m_readerOverlay = {};
        m_readerControls = m_readerTempoPanel = m_readerTempoTrack = {};
        m_readerTempoOpen = false;
        m_readerTempoDrag.reset();
        if (m_readerHideFrame) {
            m_readerHideFrame->activity = nullptr;
            m_readerHideFrame = nullptr;
        }
        m_readerPressedScore = m_readerMoved = false;
        m_readerAnchor = false;
        m_readerPinch = 0.;
        m_scrolling = m_pinching = m_dragging = false;
        setReaderPresentation(false);
    }

    void leaveReader()
    {
        if (!m_reader) return;
        const auto state = *m_reader;
        clearReader();
        m_score.setLayoutMode(state.mode);
        m_page = std::min(state.page, m_score.pageCount() ? m_score.pageCount()-1 : size_t(0));
        m_zoom = state.zoom;
        m_pan = state.pan;
        m_updateVisiblePage = false;
        requestFrame();
    }

    void setReaderAxis(ReaderAxis axis)
    {
        if (!m_reader || m_readerAxis == axis) return;
        m_readerAxis = axis;
        m_zoom = 1.;
        rebuildReaderPages();
        requestFrame();
    }

    void readerTapNote(const PointF& point, bool touch)
    {
        const auto page = pageAt(point);
        if (!page) return;
        const double scale = pageScale();
        const auto local = (point - pageOffset(*page, scale)) * (1. / scale);
        const auto events = m_score.playbackEvents();
        const auto seconds = m_score.notePlaybackSecondsAt(*page, local, (touch ? 14. : 8.) / scale,
                                                           activePlaybackLoop(events));
        if (!seconds || !events) return;
        if (m_audio.active()) {
            if (!m_audio.seek(events, *seconds)) return;
        } else {
            // Tap while stopped cues this note without producing sound or
            // selecting/editing anything. Play resumes at the cue.
            m_cuedPlayback = events;
            m_cuedPosition = *seconds;
        }
        m_readerFollow = m_followPlayback;
        setCurrentPage(*page);
        if (m_followPlayback) {
            if (const auto cursor = m_score.playbackCursor(*seconds)) revealCursor(cursor->page, cursor->rect);
        }
        requestFrame();
    }

    // A separate deadline callback must not occupy m_pendingFrame, otherwise
    // touch/seek/playback frames would be blocked until the toolbar hides.
    void scheduleReaderHide()
    {
        if (!m_reader || m_paused || m_readerHideFrame || m_readerOverlay.held
            || m_keyboardNavigation || m_accessibilityEnabled) return;
        const auto now = windowClock();
        if (!m_readerOverlay.visible(now)) return;
        if (auto* choreographer = AChoreographer_getInstance()) {
            m_readerHideFrame = new FrameRequest { this };
            AChoreographer_postFrameCallbackDelayed64(choreographer, [](int64_t, void* data) {
                std::unique_ptr<FrameRequest> request(static_cast<FrameRequest*>(data));
                if (auto* owner = request->activity) {
                    owner->m_readerHideFrame = nullptr;
                    if (!owner->m_reader) return;
                    if (owner->m_readerOverlay.visible(windowClock())) owner->scheduleReaderHide();
                    else owner->requestFrame();
                }
            }, m_readerHideFrame, static_cast<uint32_t>(std::max(1., std::ceil(m_readerOverlay.remaining(now)))));
        }
    }

    void setReaderTempo(int percent)
    {
        if (!m_reader || m_pendingSounds) return;
        const int previous = m_score.playbackTempo();
        percent = std::clamp(percent, 25, 200);
        if (percent == previous) return;
        const auto old = m_score.playbackEvents();
        const auto loop = activePlaybackLoop(old);
        const bool active = m_audio.active();
        const bool paused = m_audio.paused();
        auto position = m_audio.positionSeconds();
        if (!position && m_cuedPlayback == old) position = m_cuedPosition;
        if (!m_score.setPlaybackTempo(percent)) return;
        const auto playback = m_score.playbackEvents();
        if (!playback) return;
        // Keep the same musical position (and A–B endpoints) when the duration
        // in seconds changes. This is a playback preference, not a score edit.
        if (loop) {
            const PlaybackLoop retimed { readerRetimedSeconds(loop->startSeconds, previous, percent),
                                         readerRetimedSeconds(loop->endSeconds, previous, percent) };
            m_playbackLoop = SelectedPlaybackLoop { playback, retimed };
        }
        const double start = std::clamp(readerRetimedSeconds(position.value_or(0.), previous, percent),
                                        0., playback->durationSeconds);
        if (active) {
            // Preserve pause state; active() prevents a new count-in.
            prepareAudio(start, paused);
        } else if (position) {
            m_cuedPlayback = playback;
            m_cuedPosition = start;
        }
    }

    void renderReaderControls(Painter& painter, const RectF& screen)
    {
        m_readerControls = readerControlsBounds(screen);
        windowTheme::frame(painter,m_readerControls);
        const auto bar=uiFitRow(painter,m_readerControls,140.);
        if(!bar.isValid())return;
        const double tempoWidth = std::min(56., bar.width() * .16);
        const double pageWidth = bar.width() >= 290. ? std::min(63., bar.width() * .15) : 0.;
        const double cell = (bar.width() - 10. - tempoWidth - pageWidth) / 6.;
        const double y = bar.top() + 3.;
        const double controlHeight = bar.height() - 6.;
        double x = bar.left() + 5.;
        auto control = [&](Icon icon, Action action, int argument, const char16_t* title, bool selected = false, bool primary = false) {
            const RectF area(x, y, cell, controlHeight);
            if (primary) windowTheme::fill(painter, area.adjusted(2., 2., -2., -2.), Color("#99C6F1"));
            else if (selected) windowTheme::segmentedSurface(painter, area, true);
            iconButton(painter, m_buttons, area, icon, action, argument, false, true, bar, uiText(title));
            x += cell;
        };
        control(Icon::ARROW_LEFT, Action::ReaderMode, 0, u"Exit reading mode");
        control(m_audio.playing() ? Icon::PAUSE : Icon::PLAY, Action::Play, 0, m_audio.playing() ? u"Pause" : u"Play", false, true);
        control(Icon::CONTINUOUS_VIEW_VERTICAL, Action::ReaderDirection, 0, u"Vertical page scrolling", m_readerAxis == ReaderAxis::Vertical);
        control(Icon::CONTINUOUS_VIEW, Action::ReaderDirection, 1, u"Horizontal page scrolling", m_readerAxis == ReaderAxis::Horizontal);
        control(Icon::FIT_PROJECT, Action::ReaderFit, 0, u"Fit reading page");
        iconButton(painter, m_buttons, RectF(x,y,cell,controlHeight), Icon::PAN_SCORE, Action::PlaybackFollow, 0,
                   m_followPlayback, true, bar, uiOriginal(u"musescore", u"action", u"Pan score automatically during playback"));
        x += cell;
        const int percent = m_readerTempoDrag.value_or(m_score.playbackTempo());
        const auto percentText = String::number(percent) + u"%";
        button(painter, RectF(x, y, tempoWidth, controlHeight), percentText, Action::ReaderTempo, m_readerTempoOpen || percent != 100);
        m_buttons.back().title = uiText(u"Playback Tempo…") + u" " + percentText;
        x += tempoWidth;
        if (pageWidth > 0.) {
            label(painter, RectF(x, y, pageWidth, controlHeight),
                  String::number(m_page + 1) + u" / " + String::number(m_score.pageCount()), 13, windowTheme::title, AlignCenter);
        }
        if (!m_readerTempoOpen || m_pendingSounds) return;

        const double pw = std::min(306., bar.width());
        const double ph = 112.;
        const RectF panel(screen.center().x() - pw * .5, std::max(4., bar.top() - ph - 8.), pw, ph);
        m_readerTempoPanel = panel;
        windowTheme::frame(painter, panel);
        label(painter, RectF(panel.left()+10., panel.top()+5., pw-20., 25.),
              uiText(u"Playback tempo (25–200%)"), 13, windowTheme::title, AlignCenter);
        const double rowY = panel.top() + 30.;
        drawFormStepper(painter,m_buttons,RectF(panel.left()+8.,rowY,panel.width()-16.,39.),percentText,
                        Action::ReaderTempo,std::max(25,percent-5),std::min(200,percent+5),true,percent>25,percent<200,
                        FormEditBinding{Action::ReaderTempo,100,uiText(u"Reset")+u" 100%"});
        m_readerTempoTrack = uiFitRow(painter,RectF(panel.left()+23.,panel.top()+86.,pw-46.,6.),35.);
        if(!m_readerTempoTrack.isValid())return;
        const RectF track = m_readerTempoTrack;
        const double knob = track.left() + track.width() * (percent - 25) / 175.;
        windowTheme::fill(painter, track, windowTheme::secondary, windowTheme::Shape::Track);
        windowTheme::fill(painter, RectF(track.left(),track.top(),knob-track.left(),track.height()), windowTheme::accent, windowTheme::Shape::Track);
        windowTheme::fill(painter, RectF(knob-10.,track.center().y()-10.,20.,20.), windowTheme::link, windowTheme::Shape::Track);
    }

    void renderReader(const Size& size, double width, double height)
    {
        const RectF screen(0., 0., width, height);
        m_canvas = m_scoreCanvas = screen;
        m_headerHeight = 0.;
        m_drawnDialog.reset();
        m_previousVisibleDialogs = std::move(m_visibleDialogs);
        m_visibleDialogs.clear();
        if (m_readerLayout.pages.size() != m_score.pageCount()) rebuildReaderPages();
        if (m_readerViewport != m_scoreCanvas) {
            m_readerViewport = m_scoreCanvas;
            m_readerAnchor = true;
        }
        if (std::exchange(m_readerAnchor, false)) navigateTo(m_page);
        const auto events = m_score.playbackEvents();
        auto position = m_audio.positionSeconds();
        if (!position && events == m_cuedPlayback) position = m_cuedPosition;
        m_playbackCursor = position ? m_score.playbackCursor(*position) : std::nullopt;
        // A clean sheet: no formatting marks or selected elements, only music
        // and the playback cursor. Original document view flags are untouched.
        const ScorePaper paper { Color::WHITE, nullptr, false, true };
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        const auto pages = prepareScoreViewport(paper);
        m_provider->startFrame(size.width(), size.height(), Color("#DDE1E7"));
        m_buttons.clear();
        m_adaptiveCutoutGear={};
        Painter painter(m_provider, "MuseScore sight-reading");
        m_provider->setUiCutouts(m_adaptiveCutoutBounds,4.*m_density,m_preferences.disableAnimations?0.:16.*m_density);
        if(m_cutoutViewport!=RectF(0.,0.,size.width(),size.height())) {
            painter.setClipRect(m_cutoutViewport);
            painter.translate(m_cutoutViewport.topLeft());
        }
        painter.scale(m_density, m_density);
        renderScore(painter, pages, paper);
        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);

        m_readerControls = m_readerTempoPanel = m_readerTempoTrack = {};
        if (m_readerOverlay.visible(windowClock()) || m_keyboardNavigation || m_accessibilityEnabled) {
            renderReaderControls(painter, screen);
            scheduleReaderHide();
        } else {
            m_readerTempoOpen = false;
        }
        if (m_audio.failed()) {
            label(painter, RectF(8., std::max(0., height-82.), std::max(1.,width-16.), 22.),
                  uiText(u"Audio playback unavailable"), 12, windowTheme::title, AlignCenter);
        }
        // The exact same package manager and search controls are available
        // while in sight-reading mode. No second missing-sounds dialog.
        if(m_soundLibraryOpen){
            std::optional<RectF> searchPanel;
            const auto imeOcclusion=m_frameImeOcclusion;
            const bool androidTextKeyboard=m_imeActive||imeOcclusion>0.;
            if(m_textPurpose==TextPurpose::SoundLibrarySearch){
                const auto extra=m_textEntry.preferredFieldHeight(std::max(60.,std::min(532.,width-18.)-20.))-30.;
                searchPanel=androidTextKeyboard?dialogBounds(screen,Action::TextCancel,{532.,105.+extra},{275.,89.})
                    :dialogBounds(screen,Action::TextCancel,{532.,270.+extra},{282.,185.});
                if(androidTextKeyboard)*searchPanel=imeFitDialog(*searchPanel,height,imeOcclusion);
                m_imePan=imePanForFocus(height,imeOcclusion,*searchPanel);
            }
            painter.save();painter.translate(0.,-m_imePan);
            renderSoundLibrary(painter,screen);
            if(searchPanel)m_textEntry.paint(painter,m_buttons,screen,*searchPanel,uiText(u"Search"),uiText(u"Search"),m_textError,androidTextKeyboard,u"");
            renderSemanticFocus(painter);painter.restore();
        }else renderSemanticFocus(painter);
        guardCutoutHits(m_density);
#ifdef MUSE_LINUX_UI
        linux_ui::inspectControls(m_density, m_buttons);
#endif
        painter.endDraw();
        m_surface.swap();
    }

    bool handleReaderKey(int key, int action, int modifiers)
    {
        if (action != AKEY_EVENT_ACTION_DOWN) return true;
        m_readerOverlay.show(windowClock());
        if (key == AKEYCODE_BACK || key == AKEYCODE_ESCAPE) {
            if (m_readerTempoOpen) { m_readerTempoOpen = false; requestFrame(); }
            else leaveReader();
            m_consumedBack = key == AKEYCODE_BACK;
            return true;
        }
        if (m_pendingSounds) return true;
        if (handleControlFocus(key, modifiers)) return true;
        if (key == AKEYCODE_SPACE) { activate(Action::Play); return true; }
        if (key == AKEYCODE_PAGE_DOWN || key == AKEYCODE_PAGE_UP) {
            m_readerFollow = false;
            moveScorePage(key == AKEYCODE_PAGE_DOWN ? 1 : -1);
        } else if (key == AKEYCODE_DPAD_DOWN || key == AKEYCODE_DPAD_UP
                   || key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_DPAD_RIGHT) {
            m_readerFollow = false;
            const bool next = key == AKEYCODE_DPAD_DOWN || key == AKEYCODE_DPAD_RIGHT;
            const double d = (next ? -1. : 1.) * .8 * (m_readerAxis == ReaderAxis::Vertical ? m_scoreCanvas.height() : m_scoreCanvas.width());
            panScore(m_readerAxis == ReaderAxis::Vertical ? PointF(0.,d) : PointF(d,0.));
        }
        requestFrame();
        return true; // no editing shortcuts in the reader
    }

    bool handleReaderMotion(AInputEvent* event, int action, const PointF& point, size_t count, bool touch)
    {
        const auto now = windowClock();
        if (action == AMOTION_EVENT_ACTION_SCROLL) {
            m_readerOverlay.show(now);
            const double wheel = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
            const double horizontal = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
            if (m_scoreCanvas.contains(point)) {
                m_readerFollow = false;
                if (AMotionEvent_getMetaState(event) & AMETA_CTRL_ON) {
                    setZoom(m_zoom * std::exp2(wheel / m_preferences.zoomPrecision), point);
                } else {
                    panScore(readerWheel(m_readerAxis, -horizontal * std::max(2.,m_scoreCanvas.width()/10.),
                                         wheel * std::max(2.,m_scoreCanvas.height()/10.)));
                }
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            const int buttons = AMotionEvent_getButtonState(event);
            m_readerPressed = m_readerLast = point;
            m_readerMoved = (buttons & (AMOTION_EVENT_BUTTON_SECONDARY | AMOTION_EVENT_BUTTON_TERTIARY)) != 0;
            // Classify against the previously drawn overlay. A first tap
            // revealing hidden controls must never activate an unseen button.
            const bool controls = (m_readerControls.isValid() && m_readerControls.contains(point))
                                  || (m_readerTempoPanel.isValid() && m_readerTempoPanel.contains(point));
            m_readerPressedScore = !m_pendingSounds && !controls && m_scoreCanvas.contains(point);
            if (!m_pendingSounds && m_readerTempoTrack.isValid() && m_readerTempoTrack.padded(12.).contains(point)) {
                m_readerTempoDrag = readerTempoAt(m_readerTempoTrack, point.x());
            } else if (m_readerPressedScore) {
                m_readerTempoOpen = false;
            }
            m_readerOverlay.begin(now);
            m_readerPinch = 0.;
            m_scrolling = m_readerPressedScore;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_DOWN && count >= 2 && m_readerPressedScore) {
            const PointF second=logicalMotionPoint(event,1,m_density);
            m_readerPinch = std::hypot(second.x()-point.x(), second.y()-point.y());
            m_pinching = m_readerMoved = true;
            m_readerFollow = false;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE) {
            m_readerMoved |= std::hypot(point.x()-m_readerPressed.x(), point.y()-m_readerPressed.y()) > 5.;
            if (m_readerTempoDrag && m_readerTempoTrack.isValid()) {
                m_readerTempoDrag = readerTempoAt(m_readerTempoTrack, point.x());
            } else if (m_readerPressedScore && m_readerMoved) {
                m_readerFollow = false;
                if (count >= 2 && m_readerPinch > 0.) {
                    const PointF second=logicalMotionPoint(event,1,m_density);
                    const double distance = std::hypot(second.x()-point.x(), second.y()-point.y());
                    if (distance > 0.) setZoom(m_zoom * distance / m_readerPinch, (point+second)*.5);
                    m_readerPinch = distance;
                } else if (!m_pinching) {
                    panScore(point-m_readerLast);
                }
            }
            m_readerLast = point;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_UP) {
            m_readerPinch = 0.;
            m_pinching = false;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP) {
            const bool tap = !m_readerMoved && count == 1
                             && std::hypot(point.x()-m_readerPressed.x(), point.y()-m_readerPressed.y()) < 6.;
            const bool scorePressed = m_readerPressedScore;
            m_readerPressedScore = false;
            m_readerPinch = 0.;
            m_scrolling = m_pinching = false;
            m_readerOverlay.end(now);
            if (m_readerTempoDrag) {
                const int percent = *m_readerTempoDrag;
                m_readerTempoDrag.reset();
                setReaderTempo(percent);
            } else if (tap && scorePressed && !m_pendingSounds) {
                readerTapNote(point, touch);
            } else if (tap && !scorePressed) {
                const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const auto& btn) {
                    return btn.bounds.contains(m_readerPressed) && btn.bounds.contains(point);
                });
                if (hit != m_buttons.rend()) {
                    const auto buttonAction = hit->action;
                    const int arg = hit->argument;
                    activate(buttonAction, arg);
                }
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_CANCEL) {
            m_readerPressedScore = false; m_readerMoved = false; m_readerPinch = 0.;
            m_readerOverlay.end(now);
            m_readerTempoDrag.reset();
            m_scrolling = m_pinching = false;
            requestFrame();
        }
        return true;
    }
    void renderViewModeMenu(Painter& painter, double width, double height)
    {
        if (!m_viewModeMenu) {
            return;
        }
        constexpr Action close = Action::ViewModeMenu;
        const SizeF minimum(162., 133.);
        const RectF screen(0., 0., width, height);
        const auto panel = dialogBounds(screen, close, SizeF(290., 255.), minimum);
        painter.fillRect(screen, Color(17, 17, 50, 65));
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        windowTheme::frame(painter, panel);
        modalLabel(painter, RectF(panel.left() + 12., panel.top() + 10., panel.width() - 24., 27.), u"Display Mode", 16, Color("#111132"));
        const double rowHeight = std::max(1., (panel.height() - 54.) / (std::size(viewModes) + 1));
        for (size_t i = 0; i < std::size(viewModes); ++i) {
            const auto& choice = viewModes[i];
            button(painter, RectF(panel.left() + 7., panel.top() + 38. + i * rowHeight, panel.width() - 14., rowHeight),
                   choice.name, Action::ViewMode, m_score.layoutMode() == choice.mode, static_cast<int>(choice.mode), true, true);
        }
        button(painter, RectF(panel.left() + 7., panel.top() + 38. + std::size(viewModes) * rowHeight, panel.width() - 14., rowHeight),
               u"Sight-reading mode", Action::ReaderMode, false, 0, !m_publish, true);
    }

    static String transportTime(double seconds)
    {
        const auto total = static_cast<int>(std::clamp(seconds, 0., double(24 * 60 * 60 - 1)));
        const auto remaining = total % 60;
        return String::number(total / 60) + (remaining < 10 ? u":0" : u":") + String::number(remaining);
    }

    void renderDockedPlayback(Painter& painter, const RectF& panel, double position,const RectF& clip={},bool compact=false,const RectF& allocationLane={})
    {
        using Item=DockedPlaybackItem;
        auto fitted=uiFitRow(painter,panel,100.);
        std::vector<RectF> solved;CutoutMotionFrame playbackMotion;
        if(allocationLane.isValid()){
            const auto normal=layoutDockedPlayback(panel.width(),compact);
            std::vector<RectF> wanted;
            for(const auto& c:normal.cells)wanted.emplace_back(panel.left()+c.x,panel.top()+c.y,c.width,c.height);
            auto plan=uiFitControls(painter,wanted,allocationLane,18.);
            bool all=true;
            for(size_t i=0;i<wanted.size();++i)if(wanted[i].isValid()&&!plan[i].isValid())all=false;
            if(all){playbackMotion=animateCutoutGroup(painter,m_cutoutPlaybackMotion,wanted,plan,allocationLane);solved=std::move(plan);fitted=panel;}
            else m_cutoutPlaybackMotion.clear();
        }else m_cutoutPlaybackMotion.clear();
        if(!fitted.isValid())return;
        const auto layout=layoutDockedPlayback(fitted.width(),compact);
        const auto area=solved.empty()?panel:allocationLane;
        const auto visible=clip.isValid()?area.intersected(clip):area;
        if(!visible.isValid())return;
        painter.save();painter.setClipRect(visible);
        const auto rect=[&](Item item) {
            if(!solved.empty())return solved[size_t(item)];
            const auto& c=layout.cells[size_t(item)];
            return RectF(fitted.left()+c.x,fitted.top()+c.y,c.width,c.height);
        };
        const bool available=m_score.pageCount()!=0;
        const auto loop=m_playbackLoop&&activePlaybackLoop(m_score.cachedPlaybackEvents()).has_value();
        const auto icon=[&](Item item,Icon glyph,Action action,const String& title,bool selected=false,bool enabled=true) {
            const bool faded=beginCutoutOpacity(painter,playbackMotion,size_t(item));
            iconButton(painter,m_buttons,rect(item),glyph,action,0,selected,available&&enabled,visible,title);
            if(faded)painter.restore();
        };
        icon(Item::Start,Icon::REWIND_START_FILL,Action::TransportJump,uiText(u"Return to start"));
        icon(Item::Play,m_audio.playing()?Icon::PAUSE:Icon::PLAY,Action::Play,uiText(m_audio.playing()?u"Pause":u"Play"),m_audio.playing());
        icon(Item::Stop,Icon::STOP,Action::PlaybackStop,uiText(u"Stop"));
        icon(Item::Follow,Icon::PAN_SCORE,Action::PlaybackFollow,uiOriginal(u"musescore",u"action",u"Pan score automatically during playback"),m_followPlayback);
        icon(Item::Repeats,Icon::PLAY_REPEATS,Action::PlaybackRepeats,uiText(u"Play Repeats"),m_score.playbackRepeats());
        icon(Item::Metronome,Icon::METRONOME,Action::Metronome,uiText(u"Metronome"),m_audio.metronome());
        icon(Item::CountIn,Icon::COUNT_IN,Action::CountIn,uiText(u"Count-in"),m_countIn);
        const auto fittedText=[&](const RectF& bounds,const String& value,bool enabled) {
            if(!bounds.isValid()||value.empty())return;
            Font font(u"Studio UI",Font::Type::Text);
            font.setPointSizeF(12.*72./draw::DPI);
            const double advance=FontMetrics(font).horizontalAdvance(value);
            const double fit=std::min(1.,std::max(0.,bounds.width()-4.)/std::max(1.,advance));
            font.setPointSizeF(12.*fit*72./draw::DPI);
            painter.setFont(font);painter.setPen(Pen(enabled?windowTheme::title:Color("#A1A4B0")));
            painter.drawText(bounds,AlignCenter,value);
        };
        const auto text=[&](Item item,const String& value,Action action,const String& title,bool selected=false,bool enabled=true) {
            const auto bounds=rect(item);
            const auto hit=bounds.intersected(visible);
            if(!hit.isValid())return;
            const bool faded=beginCutoutOpacity(painter,playbackMotion,size_t(item));
            if(selected)windowTheme::fill(painter,bounds.adjusted(1.,1.,-1.,-1.),windowTheme::selected);
            fittedText(bounds,value,available&&enabled);
            if(available&&enabled)m_buttons.push_back({hit,action,0,title,selected});
            if(faded)painter.restore();
        };
        text(Item::Loop,u"A–B",Action::PlaybackLoop,uiText(u"Loop Selection (A–B)"),loop,loop||m_score.hasRangeSelection());
        const auto percent=String::number(m_score.playbackTempo())+u"%";
        text(Item::Tempo,percent,Action::PlaybackTempo,uiText(u"Playback Tempo…")+u" "+percent,m_score.playbackTempo()!=100);
        const auto grip = rect(Item::Grip);
        {const bool faded=beginCutoutOpacity(painter,playbackMotion,size_t(Item::Grip));drawDockGrip(painter,grip,available&&!m_publish?windowTheme::title:Color("#A1A4B0"));if(faded)painter.restore();}
        if (available && !m_publish) {
            m_headerPlaybackGrip = grip.intersected(visible);
            if (m_headerPlaybackGrip.isValid())
                m_buttons.push_back({m_headerPlaybackGrip,Action::BlockInput,0,uiText(u"Undock playback toolbar")});
        }
        const auto whole=static_cast<int>(std::clamp(position*10.,0.,863999.));
        char time[24];
        std::snprintf(time,sizeof(time),"%d:%02d:%02d:%d",whole/36000,whole/600%60,whole/10%60,whole%10);
        {const bool faded=beginCutoutOpacity(painter,playbackMotion,size_t(Item::Time));fittedText(rect(Item::Time),String::fromAscii(time),available);if(faded)painter.restore();}
        const auto tick=m_playbackCursor?m_playbackCursor->tick:0;
        auto beat=m_score.playbackBeat(tick);
        if(beat.empty())beat=u"1:1";
        text(Item::Beat,beat,Action::GoToMeasure,uiText(u"Go to measure"));
        const auto tempo=rect(Item::Bpm);
        const bool fadedTempo=beginCutoutOpacity(painter,playbackMotion,size_t(Item::Bpm));
        drawEditorIcon(painter,RectF(tempo.left(),tempo.top(),17.,tempo.height()),Icon::NOTE_QUARTER,available);
        fittedText(tempo.adjusted(16.,0.,0.,0.),u"= "+String::number(m_score.playbackBpm(tick)),available);
        if(available&&tempo.intersected(visible).isValid())m_buttons.push_back({tempo.intersected(visible),Action::PlaybackTempo,0,uiText(u"Playback Tempo…"),false});
        if(fadedTempo)painter.restore();
        painter.restore();
    }

    void renderTransport(Painter& painter, const RectF& panel, const std::shared_ptr<const ScorePlayback>& playback, double position)
    {
        const double duration = playback ? playback->durationSeconds : 0.;
        const auto loop = activePlaybackLoop(playback);
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(panel.left(), panel.top(), panel.width(), 1.), Color("#CED1D4"));
        const auto safe=uiFitRow(painter,panel,90.);
        const auto controls = layoutPlaybackToolbar(safe);
        if (!controls.play.isValid()) {
            m_transportTrack = {};
            return;
        }
        tool(painter, controls.play, m_audio.playing() ? Icon::PAUSE : Icon::PLAY, Action::Play);
        tool(painter, controls.stop, Icon::STOP, Action::PlaybackStop);
        // Match the action, glyph and stable translation identity from the
        // desktop's playback toolbar. This uses the existing saved setting.
        iconButton(painter, m_buttons, controls.follow, Icon::PAN_SCORE, Action::PlaybackFollow, 0, m_followPlayback,
                   true, panel, uiOriginal(u"musescore", u"action", u"Pan score automatically during playback"));
        if (controls.repeats.isValid()) {
            tool(painter, controls.repeats, Icon::PLAY_REPEATS, Action::PlaybackRepeats, m_score.playbackRepeats());
            m_buttons.back().title = uiText(u"Play Repeats");
        }
        if (controls.tempo.isValid()) {
            button(painter, controls.tempo, String::number(m_score.playbackTempo()) + u"%", Action::PlaybackTempo, m_score.playbackTempo() != 100);
            m_buttons.back().title = uiText(u"Playback Tempo…") + u" " + String::number(m_score.playbackTempo()) + u"%";
        }
        if (controls.metronome.isValid()) {
            tool(painter, controls.metronome, Icon::METRONOME, Action::Metronome, m_audio.metronome());
            m_buttons.back().title = uiText(u"Metronome");
            tool(painter, controls.countIn, Icon::COUNT_IN, Action::CountIn, m_countIn);
            m_buttons.back().title = uiText(u"Count-in");
        }
        if (controls.loop.isValid()) {
            const size_t first = m_buttons.size();
            button(painter, controls.loop, u"A–B", Action::PlaybackLoop,
                   loop.has_value(), 0, loop.has_value() || m_score.hasRangeSelection());
            if (m_buttons.size() > first) m_buttons.back().title = uiText(u"Loop Selection (A–B)");
        }
        String status = transportTime(std::min(position, duration)) + u" / " + transportTime(duration);
        if (controls.details && m_playbackCursor) status += u"   " + m_score.playbackBeat(m_playbackCursor->tick);
        label(painter, controls.status, status, 12, Color("#111132"), AlignCenter);
        if (controls.rewind.isValid()) {
            tool(painter, controls.rewind, Icon::REWIND_START_FILL, Action::TransportJump);
            button(painter, controls.back, u"−5", Action::TransportJump, false, -5);
            button(painter, controls.forward, u"+5", Action::TransportJump, false, 5);
            tool(painter, controls.mixer, Icon::MIXER, Action::Mixer, panelOpen(Panel::Mixer));
        }
        m_transportTrack = controls.track;
        if (m_transportTrack.isValid() && duration > 0.) {
            const double progress = std::clamp(position / duration, 0., 1.);
            const auto left = m_transportTrack.left();
            const auto y = m_transportTrack.center().y();
            const auto width = m_transportTrack.width();
            windowTheme::fill(painter, RectF(left, y - 2., width, 4.), Color("#C7CEDB"), windowTheme::Shape::Track);
            windowTheme::fill(painter, RectF(left, y - 2., width * progress, 4.), Color("#0065BF"), windowTheme::Shape::Track);
            if (loop) {
                const double from = left + width * std::clamp(loop->startSeconds / duration, 0., 1.);
                const double to = left + width * std::clamp(loop->endSeconds / duration, 0., 1.);
                windowTheme::fill(painter, RectF(from, y - 3., to - from, 6.), Color("#5699C4"), windowTheme::Shape::Track);
                painter.fillRect(RectF(from, y - 8., 2., 16.), Color("#235C83"));
                painter.fillRect(RectF(to - 2., y - 8., 2., 16.), Color("#235C83"));
            }
            windowTheme::fill(painter, RectF(left + width * progress - 4., y - 7., 8., 14.), Color("#0065BF"), windowTheme::Shape::Compact);
        } else {
            m_transportTrack = {};
        }
    }

    void previewSeek(const PointF& point)
    {
        if (const auto playback = m_score.playbackEvents(); playback && m_transportTrack.isValid()) {
            const double fraction = std::clamp((point.x() - m_transportTrack.left()) / m_transportTrack.width(), 0., 1.);
            m_seekPreview = playback->durationSeconds * fraction;
            if (const auto loop = activePlaybackLoop(playback)) {
                m_seekPreview = std::clamp(*m_seekPreview, loop->startSeconds, loop->endSeconds - .001);
            }
        }
    }

    void applySeek()
    {
        const auto position = std::exchange(m_seekPreview, std::nullopt);
        auto playback = m_score.playbackEvents();
        if (!position || !playback || playback->events.empty()) {
            return;
        }
        const double end = std::max(0., playback->durationSeconds - .001);
        const double start = std::clamp(*position, 0., end);
        if (m_audio.active()) {
            prepareAudio(start, m_audio.paused());
        } else {
            m_cuedPlayback = std::move(playback);
            m_cuedPosition = start;
        }
    }

    void drawBrailleCell(Painter& painter, const PointF& origin, unsigned dots, const Color& color)
    {
        painter.save();
        painter.setPen(PenStyle::NoPen);
        painter.setBrush(color);
        for (unsigned dot = 0; dot < 6; ++dot) {
            if (dots & (1u << dot)) {
                painter.drawEllipse(RectF(origin.x() + (dot / 3) * 5., origin.y() + (dot % 3) * 5., 3., 3.));
            }
        }
        painter.restore();
    }

    void renderBraille(Painter& painter, const RectF& bounds)
    {
        const auto y = bounds.top();
        const auto width = bounds.width();
        const Color ink("#111132");
        painter.fillRect(bounds, Color("#F5F5F6"));
        painter.fillRect(RectF(0., y, width, 1.), Color("#CED1D4"));
        const auto cells = m_score.selectedBraille();
        const auto description = m_score.selectedNoteDescription();
        button(painter, RectF(5., y + 3., 24., 22.), u"‹", Action::NavNote, false, -1);
        m_buttons.back().title = uiText(u"Previous note") + (description.empty() ? String() : u" · " + description);
        button(painter, RectF(31., y + 3., 24., 22.), u"›", Action::NavNote, false, 1);
        m_buttons.back().title = uiText(u"Next note") + (description.empty() ? String() : u" · " + description);
        constexpr double noteLeft = 61.;
        double labelLeft = noteLeft;
        for (size_t i = 0; i < cells.size() && labelLeft + 14. < width - 113.; ++i) {
            drawBrailleCell(painter, PointF(labelLeft, y + 7.), cells[i] - 0x2800u, ink);
            labelLeft += 14.;
        }
        label(painter, RectF(labelLeft, y + 1., std::max(0., width - labelLeft - 113.), 23.),
              cells.empty() ? uiText(u"Select a note or rest") : description, 15, ink);
        button(painter, RectF(width - 110., y + 3., 79., 22.), u"Braille input", Action::BrailleInput, m_brailleInput,
               0, m_score.canChangeLayout());
        button(painter, RectF(width - 29., y + 3., 25., 22.), u"×", Action::BrailleToggle);
        if (!m_brailleInput) {
            return;
        }
        constexpr const char16_t* names[] { u"1", u"2", u"3", u"4", u"5", u"6" };
        double x = 5.;
        for (int dot = 0; dot < 6; ++dot) {
            button(painter, RectF(x, y + 26., 25., 20.), uiText(names[dot]), Action::BrailleDot,
                   (m_braillePattern & (1u << dot)) != 0, dot);
            x += 27.;
        }
        button(painter, RectF(x, y + 26., 40., 20.), u"", Action::BrailleClear, false, 0, m_braillePattern != 0);
        m_buttons.back().title = uiText(u"Clear cell");
        drawBrailleCell(painter, PointF(x + 16., y + 29.), m_braillePattern, ink);
        x += 42.;
        button(painter, RectF(x, y + 26., 67., 20.), u"Insert cell", Action::BrailleCommit, true, 0, m_braillePattern != 0);
        x += 69.;
        button(painter, RectF(x, y + 26., 62., 20.), u"Short values", Action::BrailleShort, m_brailleShortValues);
    }

    void insertBrailleCell()
    {
        const auto pattern = std::exchange(m_braillePattern, 0u);
        if (!m_brailleInput || !m_score.canChangeLayout() || !pattern) {
            return;
        }
        const auto cell = decodeBrailleMusic(pattern, m_brailleShortValues);
        if (!cell) {
            m_notice = u"No supported Braille cell";
            return;
        }
        const auto* input = m_score.inputState();
        if ((!input || !input->noteEntryMode() || !input->usingNoteEntryMethod(NoteEntryMethod::BY_NOTE_NAME))
            && !m_score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, m_page)) {
            return;
        }
        stopAudio();
        m_score.padNote(cell->duration);
        if (cell->step < 0) {
            m_score.enterRest(m_page);
        } else {
            m_score.enterNote(cell->step, false, m_page);
            audition();
        }
        m_notice.clear();
        followInput();
    }

    bool handleBrailleKeys(int key, int action, int modifiers)
    {
        if (!m_brailleInput || !m_brailleOpen || m_home || dismissAction()
            || (modifiers & (AMETA_CTRL_ON | AMETA_ALT_ON | AMETA_META_ON))) {
            return false;
        }
        constexpr int keys[] { AKEYCODE_F, AKEYCODE_D, AKEYCODE_S, AKEYCODE_J, AKEYCODE_K, AKEYCODE_L };
        const auto dot = std::find(std::begin(keys), std::end(keys), key);
        if (dot == std::end(keys)) {
            return false;
        }
        const unsigned bit = 1u << (dot - std::begin(keys));
        if (action == AKEY_EVENT_ACTION_DOWN) {
            if (!m_brailleHeld) {
                m_braillePattern = 0;
            }
            m_brailleHeld |= bit;
            m_braillePattern |= bit;
        } else if (action == AKEY_EVENT_ACTION_UP && (m_brailleHeld & bit)) {
            m_brailleHeld &= ~bit;
            if (!m_brailleHeld) {
                insertBrailleCell();
            }
        }
        requestFrame();
        return true;
    }

    void guardCutoutHits(double density)
    {
        m_cutoutUnsafeFallbacks=0;
        if(m_adaptiveCutoutBounds.empty()||density<=0.)return;
        for(auto& hit:m_buttons){
            if(hit.action==Action::BlockInput||!hit.bounds.isValid())continue;
            auto physical=hit.bounds.scaled(SizeF(density,density)).translated(m_cutoutViewport.topLeft());
            bool changed=false;
            for(const auto& cut:m_adaptiveCutoutBounds){
                if(!physical.intersects(cut))continue;
                ++m_cutoutUnsafeFallbacks;changed=true;
                const auto q=physical.intersected(cut);
                const RectF candidates[]={
                    {physical.left(),physical.top(),q.left()-physical.left(),physical.height()},
                    {q.right(),physical.top(),physical.right()-q.right(),physical.height()},
                    {physical.left(),physical.top(),physical.width(),q.top()-physical.top()},
                    {physical.left(),q.bottom(),physical.width(),physical.bottom()-q.bottom()}};
                RectF best;
                for(const auto& r:candidates)if(r.isValid()&&r.width()*r.height()>best.width()*best.height())best=r;
                physical=best;if(!physical.isValid())break;
            }
            if(changed)hit.bounds=physical.isValid()?physical.translated(-m_cutoutViewport.left(),-m_cutoutViewport.top()).scaled(SizeF(1./density,1./density)):RectF{};
        }
    }

    void renderFooter(Painter& painter, double width, double height)
    {
        const double top = height - footerHeight;
        painter.fillRect(RectF(0, top, width, footerHeight), Color("#F5F5F6"));
        painter.fillRect(RectF(0, top, width, 1.), Color("#CED1D4"));
        const RectF whole(0.,top,width,footerHeight);
        const bool split=uiRowIntervals(painter,whole).size()>1;
        const auto safe=split?whole:uiFitRow(painter,whole,260.);
        if(!safe.isValid())return;
        const auto firstButton=m_buttons.size();
        painter.save();painter.translate(safe.left(),0.);width=safe.width();
        const auto pageNumber = m_score.pageCount() ? String::number(m_page + 1) + u" / " + String::number(m_score.pageCount()) : String();
        const String status = m_audio.failed() ? uiText(u"Audio playback unavailable") : uiMessage(m_notice);
        const bool fullStatus = width >= 860.;
        const auto current = std::find_if(std::begin(viewModes), std::end(viewModes),
                                          [this](const auto& mode) { return mode.mode == m_score.layoutMode(); });
        const auto& mode = current == std::end(viewModes) ? viewModes[0] : *current;
        const auto workspaceName = String::fromUtf8(m_workspaces.entries()[m_workspaces.active()].name);
        const String workspace = uiText(u"Workspace:") + u" " + (m_workspaces.active() < WorkspaceLayouts::builtInCount ? uiMessage(workspaceName) : workspaceName);
        const auto concert = uiText(u"Concert pitch");
        const auto viewTitle = uiText(mode.name);
        const FontMetrics metrics(editorMenuFont(12));
        const double workspaceWidth = std::clamp(std::ceil(metrics.width(workspace)) + 40., 154., 260.);
        const double concertWidth = std::max(137., std::ceil(metrics.width(concert)) + 40.);
        const double viewWidth = std::max(147., std::ceil(metrics.width(viewTitle)) + 56.);
        const double total = workspaceWidth + concertWidth + viewWidth;
        const double fit = std::min(1., std::max(0., width - 145. - 136.) / total);
        const double groupLeft = width - 128. - (total * fit + 6.);
        const double statusRight = fullStatus ? groupLeft - 4. : width - (width >= 385. ? 167. : 122.);
        const double wx=groupLeft,cx=wx+workspaceWidth*fit+3.,vx=cx+concertWidth*fit+3.;
        std::vector<RectF> preferred{
            {6.,top+3.,29.,27.},{38.,top,67.,footerHeight},{108.,top+3.,29.,27.}};
        if(width>=385.){
            if(fullStatus){
                preferred.emplace_back(wx,top+3.,workspaceWidth*fit,27.);
                preferred.emplace_back(cx,top+3.,concertWidth*fit,27.);
                preferred.emplace_back(vx,top+3.,viewWidth*fit,27.);
            }else preferred.emplace_back(width-160.,top+3.,35.,27.);
        }
        preferred.emplace_back(width-116.,top+3.,30.,27.);
        preferred.emplace_back(width-84.,top+3.,50.,27.);
        preferred.emplace_back(width-32.,top+3.,30.,27.);
        auto plan=split?uiFitControls(painter,preferred,RectF(0.,top,width,footerHeight),24.):preferred;
        const auto motion=animateCutoutGroup(painter,m_cutoutFooterMotion,preferred,plan,RectF(0.,top,width,footerHeight));
        const auto fadeFor=[&](const RectF& base){const auto it=std::find(preferred.begin(),preferred.end(),base);return it!=preferred.end()&&beginCutoutOpacity(painter,motion,size_t(it-preferred.begin()));};
        const auto rectFor=[&](const RectF& base){
            if(!split)return base;
            const auto it=std::find(preferred.begin(),preferred.end(),base);
            if(it!=preferred.end()&&plan[size_t(it-preferred.begin())].isValid())return plan[size_t(it-preferred.begin())];
            return uiFitControl(painter,base,18.,20.);
        };
        const auto footerIcon = [&](const RectF& base, Icon icon, Action action, bool enabled = true, bool selected = false) {
            const auto rect=rectFor(base);
            if(!rect.isValid())return;
            const bool faded=fadeFor(base);
            windowTheme::segmentedSurface(painter, rect, selected, enabled);
            const auto count = m_buttons.size();
            iconButton(painter, m_buttons, rect, icon, action, 0, false, enabled);
            if (m_buttons.size() > count) m_buttons.back().active = selected;
            if(faded)painter.restore();
        };
        footerIcon(RectF(6, top + 3, 29, 27), Icon::CHEVRON_LEFT, Action::Previous, m_page > 0);
        const auto pageLabel=rectFor(RectF(38.,top,67.,footerHeight));
        if(pageLabel.isValid()){const bool faded=fadeFor(RectF(38.,top,67.,footerHeight));label(painter,pageLabel,pageNumber,12,Color("#111132"),AlignCenter);if(faded)painter.restore();}
        footerIcon(RectF(108, top + 3, 29, 27), Icon::CHEVRON_RIGHT, Action::Next, m_page + 1 < m_score.pageCount());
        auto statusRect=uiFitRow(painter,RectF(145,top,std::max(0.,statusRight-145.),footerHeight),20.);
        if(split)for(const auto& control:plan)if(statusRect.intersects(control)){const auto q=statusRect.intersected(control);const RectF l(statusRect.left(),statusRect.top(),q.left()-statusRect.left(),statusRect.height()),r(q.right(),statusRect.top(),statusRect.right()-q.right(),statusRect.height());statusRect=l.width()>r.width()?l:r;}
        if (statusRect.isValid()) {
            painter.save(); painter.setClipRect(statusRect);
            label(painter, statusRect, status, 12, Color("#111132"));
            painter.restore();
        }
        if (width >= 385.) {
            if (fullStatus) {
                const auto footerControl = [&](const RectF& base, Icon icon, const String& title, Action action,
                                               bool enabled, int argument = 0, bool selected = false, bool dropdown = false) {
                    const auto rect=rectFor(base);
                    if(!rect.isValid())return;
                    const bool faded=fadeFor(base);
                    windowTheme::segmentedSurface(painter, rect, selected, enabled);
                    if(rect.width()<44.){drawEditorIcon(painter,rect,icon,enabled);if(enabled)m_buttons.push_back({rect,action,argument,title,selected});if(faded)painter.restore();return;}
                    drawEditorIcon(painter, RectF(rect.left() + 5., rect.top(), 22., rect.height()), icon, enabled);
                    painter.save();
                    painter.setClipRect(rect);
                    const auto textRect = rect.adjusted(31., 0., dropdown ? -24. : -6., 0.);
                    auto display = title;
                    auto chars = display.toStdU16String();
                    if (metrics.width(display) > textRect.width()) {
                        while (!chars.empty() && metrics.width(String(chars.c_str()) + u"…") > textRect.width()) chars.pop_back();
                        display = chars.empty() ? String(u"…") : String(chars.c_str()) + u"…";
                    }
                    label(painter, textRect, display, 12, enabled ? windowTheme::title : Color("#A1A4B0"), AlignVCenter);
                    painter.restore();
                    if (dropdown) drawEditorIcon(painter, RectF(rect.right() - 22., rect.top(), 18., rect.height()), Icon::SMALL_ARROW_DOWN, enabled);
                    if (enabled) m_buttons.push_back({ rect, action, argument, title, selected });
                    if(faded)painter.restore();
                };
                footerControl(RectF(wx, top + 3., workspaceWidth * fit, 27.), Icon::WORKSPACE, workspace, Action::WorkspaceList, true);
                footerControl(RectF(cx, top + 3., concertWidth * fit, 27.), Icon::TUNING_FORK, concert, Action::ScoreUtility,
                              m_score.canChangeLayout() && !m_publish, int(ScoreUtility::ToggleConcertPitch), m_score.concertPitch());
                footerControl(RectF(vx, top + 3., viewWidth * fit, 27.), mode.icon, viewTitle, Action::ViewModeMenu,
                              m_score.pageCount() > 0, 0, m_viewModeMenu, true);
            } else {
                footerIcon(RectF(width - 160., top + 3., 35., 27.), mode.icon, Action::ViewModeMenu,
                           m_score.pageCount() > 0, m_viewModeMenu);
            }
        }
        const String zoom = String::number(static_cast<int>(std::lround(100. * m_zoom))) + u"%";
        footerIcon(RectF(width - 116., top + 3., 30., 27.), Icon::ZOOM_OUT, Action::Shrink);
        const auto zoomBox=rectFor(RectF(width-84.,top+3.,50.,27.));
        if(zoomBox.isValid()){const bool faded=fadeFor(RectF(width-84.,top+3.,50.,27.));windowTheme::segmentedSurface(painter,zoomBox);button(painter,zoomBox,zoom,Action::ZoomOptions);if(faded)painter.restore();}
        footerIcon(RectF(width - 32., top + 3., 30., 27.), Icon::ZOOM_IN, Action::Enlarge);
        painter.restore();
        for(size_t i=firstButton;i<m_buttons.size();++i)m_buttons[i].bounds=m_buttons[i].bounds.translated(safe.left(),0.);
    }

    void renderMixer(Painter& painter, const RectF& panel)
    {
        m_mixerView.render(painter, *m_provider, m_buttons, panel, *m_mixerScore, m_mixerSettings, m_mixerTracks, m_audio, m_mixerFaders, m_activeFader);
    }

    uint64_t mixerId(size_t i) const
    {
        const auto count = m_mixerScore->trackNames.size();
        return i < count ? m_mixerScore->trackIds.at(i) : mixerBusId(i - count);
    }

#ifdef MUSE_VST3_HOST
    std::shared_ptr<Vst3Module> openApprovedVst3(uint32_t id)
    {
        const PackageId pid{PackageKind::Vst3,id};
        const auto spec=packageSpec(pid);
        if(!spec)return {};
        const auto path=packagePath(m_activity->internalDataPath,pid);
        if(path.empty()||!packageTransfer::vst3Directories(path,*spec,false))return {};
#ifdef __ANDROID__
        // NativeActivity's rendering thread may not be attached to the JVM.
        // JNIEnv is valid only on its current thread; obtain it for the
        // synchronous MessageDigest check, never store across audio threads.
        auto* vm=m_activity->vm;
        if(!vm)return {};
        JNIEnv* env=nullptr;
        const auto status=vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6);
        if(status!=JNI_OK&&status!=JNI_EDETACHED)return {};
        const bool attach=status==JNI_EDETACHED;
        if(attach&&vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return {};
        struct Detach { JavaVM* vm; bool attached; ~Detach(){if(attached)vm->DetachCurrentThread();} } scope{vm,attach};
        return Vst3Module::open({path,spec->bytes,std::string(spec->sha256),env});
#else
        return Vst3Module::open({path,spec->bytes,std::string(spec->sha256)});
#endif
    }
    void discoverVst3()
    {
        m_vstCatalog.clear();
        // Catalog-known installed files only. No system directories or paths
        // originating from scores. Module code runs only after digest checks.
        for(auto id:allPackages(PackageKind::Vst3)) {
            if(auto module=openApprovedVst3(uint32_t(id.index))) {
                for(const auto& cls:module->classes()) {
                    if(m_vstCatalog.size()>=256)break;
                    // Accept only compatible simple stereo effects with a working
                    // processor, before displaying the candidate.
                    auto probe=module->effect(cls,48000,MixerEngine::block);
                    if(!probe)continue;
                    MixerVst3Settings settings;
                    settings.package=uint32_t(id.index);settings.classId=cls.id;
                    settings.name=cls.name;settings.resolved=module;
                    m_vstCatalog.push_back(std::move(settings));
                }
            }
        }
        // Reinstalling an approved module restores missing selections without
        // replacing the persisted IDs/normalized parameters.
        for(auto& track:m_mixerTracks)for(size_t i=0;i<mixerSlots;++i) {
            auto& target=track.vst3[i];
            if(!isVst3(track.fx[i])||!target.package)continue;
            const auto found=std::find_if(m_vstCatalog.begin(),m_vstCatalog.end(),[&](const auto& c){
                return target.package==c.package&&target.classId==c.classId;
            });
            target.resolved=found==m_vstCatalog.end()?nullptr:found->resolved;
            if(found!=m_vstCatalog.end())target.name=found->name;
        }
    }
#endif
    void updateMixerScore(const std::shared_ptr<const ScorePlayback>& playback)
    {
        m_mixerOverviewRevision = m_score.paintRevision();
        if (m_mixerScore == playback) {
            return;
        }
        // Ordinary note edits invalidate the musical event stream but not
        // the mixer strips. Preserve their live control state when the actual
        // instrument/channel metadata has not changed.
        const auto channelEqual=[](const PlaybackChannel& a,const PlaybackChannel& b) {
            return a.bank==b.bank&&a.program==b.program&&a.volume==b.volume&&a.pan==b.pan
                &&a.reverb==b.reverb&&a.chorus==b.chorus&&a.track==b.track;
        };
        if (playback && m_mixerScore && playback->trackIds == m_mixerScore->trackIds
            && playback->trackNames == m_mixerScore->trackNames
            && std::equal(playback->channels.begin(),playback->channels.end(),
                          m_mixerScore->channels.begin(),m_mixerScore->channels.end(),channelEqual)) {
            m_mixerScore = playback;
            return;
        }
        m_activeFader.reset();
        m_mixerReset.cancel();
        m_mixerScore = playback;
        m_reverbOpen=false;
#ifdef MUSE_VST3_HOST
        m_vstPreview.reset();
#endif
        m_mixerTracks.clear();
        if (playback) {
            const auto n = playback->trackNames.size();
            for (size_t i = 0; i < n + mixerBusCount; ++i) {
                const auto stored = m_mixerSettings.strips.find(mixerId(i));
                auto value = i < n ? MixerTrackSettings {} : mixerBusDefaults(i - n);
                if (stored != m_mixerSettings.strips.end()) {
                    value = stored->second;
                    if (i == n) {
                        m_audio.setMetronome(!value.muted);
                    }
                } else if (i == n) {
                    value.muted = !m_audio.metronome();
                }
                m_mixerTracks.push_back(value);
            }
        }
#ifdef MUSE_VST3_HOST
        if(std::any_of(m_mixerTracks.begin(),m_mixerTracks.end(),[](const auto& t){
            return std::any_of(t.fx.begin(),t.fx.end(),[](auto fx){return isVst3(fx);});
        }))discoverVst3();
#endif
        m_audio.setMix(m_mixerTracks);
    }

    void commitMixer()
    {
        if (!m_mixerScore) {
            return;
        }
        for (size_t i = 0; i < m_mixerTracks.size(); ++i) {
            m_mixerSettings.strips[mixerId(i)] = m_mixerTracks[i];
        }
        m_mixerDirty = true;
        m_checkpointRevision.reset();
        m_audio.setMix(m_mixerTracks);
        requestFrame();
    }

    void setMixerControl(const MixerFader& control, const PointF& point)
    {
        if (control.track >= m_mixerTracks.size()) {
            return;
        }
        auto& track = m_mixerTracks[control.track];
        auto& target = control.kind == 0 ? track.volume : control.kind == 1 ? track.balance : track.sends[control.kind - 2];
        const auto displacement = point - m_pressed;
        const float delta = float(displacement.x() - displacement.y()) / 105.f;
        float value = control.initial;
        if (control.kind == 0) {
            value = MixerView::gain((control.travel.bottom() - point.y()) / control.travel.height());
        } else if (control.kind == 1) {
            value = std::clamp(control.initial + delta, -1.f, 1.f);
            if (std::abs(value) < .03f) {
                value = 0.f;
            }
        } else {
            value = std::clamp(control.initial + delta, 0.f, 1.f);
        }
        if (value != target) {
            target = value;
            commitMixer();
        }
    }

    void resetMixerControl(const MixerFader& control)
    {
        if (control.track >= m_mixerTracks.size() || control.kind < 0 || control.kind > 3) return;
        auto& track = m_mixerTracks[control.track];
        auto& target = control.kind == 0 ? track.volume : control.kind == 1 ? track.balance : track.sends[control.kind - 2];
        const float value = mixerResetValue(control.kind);
        if (target != value) {
            target = value;
            commitMixer();
        }
    }

    bool panelOpen(Panel panel) const { return m_deck.isOpen(panel); }

    void setPanelOpen(Panel panel, bool open)
    {
        if (panel == Panel::Playback && open) m_playbackToolbar = true;
        const bool changed = panelOpen(panel) != open;
        m_deck.setOpen(panel, open, windowClock());
        if (panel == Panel::Mixer && changed) {
            m_activeFader.reset();
            m_mixerReset.cancel();
            if (open) {
                updateMixerScore(m_score.mixerOverview());
            }
        } else if (panel == Panel::Navigator && open && changed) {
            m_pageNavigator.reveal(m_page);
        } else if (panel == Panel::Timeline && changed) {
            m_timelineAnchor.reset();
        }
        if (changed) {
            requestFrame();
        }
    }

    void togglePanel(Panel panel)
    {
        if (m_deck.dockedSidebar(panel) && panelOpen(panel) && m_deck.sidebar(m_deck.layout()[panelIndex(panel)].edge) != panel) {
            m_deck.selectSidebar(panel, windowClock());
        } else {
            setPanelOpen(panel, !panelOpen(panel));
        }
    }

    static RectF panelContent(const RectF& window)
    {
        return window.adjusted(5., PanelDeck::header, -5., -7.);
    }

    void drawResizeCue(Painter& painter, const RectF& bounds, double strength, bool attached = false)
    {
        if (strength <= 0. || !bounds.isValid()) {
            return;
        }
        // Use the exact user-selected accent, not the UI surface tint
        // (dark mode normally remaps the luminance of ordinary fills).
        m_provider->setInterfaceTheme(InterfaceTheme::Light, defaultAccent);
        const Color accent(accentColors[m_preferences.accent]);
        const double thickness = std::min({ 2. + strength, bounds.width() * .5, bounds.height() * .5 });
        auto fill = accent;
        fill.setAlpha(int(255. * strength));
        const double r = windowTheme::outerRadius(bounds, windowTheme::Shape::Window, attached);
        const auto inner = bounds.adjusted(thickness, thickness, -thickness, -thickness);
        if (inner.isValid()) {
            auto glow = accent;
            glow.setAlpha(int(54. * strength));
            windowTheme::outline(painter, inner, glow, std::min({ 2., inner.width() * .5, inner.height() * .5 }),
                                 std::max(0., r - thickness));
        }
        windowTheme::outline(painter, bounds, fill, thickness, r);
        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
    }

    bool acceptsHeaderDock(Panel panel, const PointF& point) const
    {
        return headerDockRegion(panel,point,m_headerPlaybackDockTarget,m_headerScoreControlsDockTarget).isValid();
    }

    void drawWorkspaceDockCue(Painter& painter)
    {
        const auto cue=workspaceDockCue(m_deck,m_headerPlaybackDockTarget,m_headerScoreControlsDockTarget);
        if (cue.valid()) {
            drawDockCue(painter,cue.stage,cue.bounds,cue.edge);
#ifdef MUSE_PACKAGE_FIXTURE_TEST
            m_uiTestPaintedWorkspaceCue=true;
#endif
        }
    }

    void drawDockCue(Painter& painter, const RectF& stage, const RectF& bounds, DockEdge edge)
    {
        if (edge == DockEdge::None || !stage.isValid() || !bounds.isValid()) {
            return;
        }
        const auto side = horizontalDock(edge);
        const auto end = verticalDock(edge);
        if (side != DockEdge::None) {
            const double extent = std::min({ 164., bounds.height(), stage.height() });
            const double y = std::clamp(bounds.center().y() - extent / 2., stage.top(), stage.bottom() - extent);
            painter.fillRect(RectF(side == DockEdge::Left ? stage.left() : stage.right() - 3., y, 3., extent), windowTheme::accent);
        }
        if (end != DockEdge::None) {
            const double extent = std::min({ 164., bounds.width(), stage.width() });
            const double x = std::clamp(bounds.center().x() - extent / 2., stage.left(), stage.right() - extent);
            painter.fillRect(RectF(x, end == DockEdge::Top ? stage.top() : stage.bottom() - 3., extent, 3.), windowTheme::accent);
        }
        const String captions[] { u"", u"Dock left", u"Dock right", u"Dock top", u"Dock bottom",
                                  u"Dock top left", u"Dock top right", u"Dock bottom left", u"Dock bottom right" };
        const double width = std::min(110., stage.width());
        const double x = side == DockEdge::Left ? stage.left() + 5. : side == DockEdge::Right ? stage.right() - width - 5.
                         : bounds.center().x() - width / 2.;
        const double y = end == DockEdge::Top ? stage.top() + 5. : end == DockEdge::Bottom ? stage.bottom() - 27.
                         : bounds.center().y() - 11.;
        const RectF labelBox(std::clamp(x, stage.left(), stage.right() - width),
                             std::clamp(y, stage.top(), std::max(stage.top(), stage.bottom() - 22.)), width, 22.);
        windowTheme::fill(painter, labelBox, windowTheme::link);
        label(painter, labelBox, captions[static_cast<size_t>(edge)], 11, Color::WHITE, AlignCenter);
    }

    static void releasePanelImage(PanelImage& image)
    {
        if (image.texture) {
            glDeleteTextures(1, &image.texture);
        }
        image = {};
    }

    void preparePanelImages(const std::vector<PanelFrame>& frames, const std::shared_ptr<const ScorePlayback>& playback, double position)
    {
        std::array<bool, panelIndex(Panel::Count)> closing {};
        for (const auto& frame : frames) {
            if (frame.interactive) {
                continue;
            }
            const auto index = panelIndex(frame.panel);
            closing[index] = true;
            auto& image = m_closingPanels[index];
            const RectF body = frame.panel == Panel::NoteInput && m_deck.dockedToolbar()
                               ? frame.bounds.adjusted(PanelDeck::dockGripWidth + 1., 0., -4., 0.)
                               : m_deck.dockedSidebar(frame.panel) ? frame.bounds.adjusted(5., partTabHeight, -5., -5.)
                               : panelContent(frame.bounds);
            if (image.attempted || !body.isValid()) {
                continue;
            }
            image.attempted = true;
            const double scale = std::min({ m_density, 1200. / body.width(), 1200. / body.height() });
            const int width = static_cast<int>(std::ceil(body.width() * scale));
            const int height = static_cast<int>(std::ceil(body.height() * scale));
            GLuint framebuffer = 0, stencil = 0, texture = 0;
            GLint previous = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
            glGenFramebuffers(1, &framebuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
            glGenRenderbuffers(1, &stencil);
            glBindRenderbuffer(GL_RENDERBUFFER, stencil);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, width, height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, stencil);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
                m_provider->startFrame(width, height, windowTheme::background);
                Painter painter(m_provider, "Closing panel");
                painter.scale(scale, scale);
                painter.translate(-body.topLeft());
                painter.setClipRect(body);
                paintPanelContent(painter, frame.panel, body, playback, position);
                painter.endDraw();
                image.texture = texture;
            } else {
                glDeleteTextures(1, &texture);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
            glDeleteRenderbuffers(1, &stencil);
            glDeleteFramebuffers(1, &framebuffer);
        }
        for (size_t i = 0; i < closing.size(); ++i) {
            if (!closing[i]) {
                releasePanelImage(m_closingPanels[i]);
            }
        }
    }

    // Opaque stable windows hide the middle of their own shadow. Keep the
    // same eight contours, colors and radii but rasterize only the visible
    // ring around a conservative interior rectangle. This removes large
    // overlapping translucent fills while preserving the exact silhouette.
    // Animated/translucent chrome still uses the original full shadow path.
    static void opaqueWindowFrame(Painter& painter, const RectF& bounds, bool lifted)
    {
        const double radius=windowTheme::outerRadius(bounds,windowTheme::Shape::Window,false);
        const auto inner=bounds.adjusted(radius+2.,radius+2.,-radius-2.,-radius-2.);
        if (!inner.isValid() || radius<8.) {
            windowTheme::frame(painter,bounds,lifted);
            return;
        }
        const std::array corners {inner.topRight(),inner.bottomRight(),inner.bottomLeft(),inner.topLeft()};
        painter.save();
        painter.setNoPen();
        for (int depth=8;depth>0;--depth) {
            const double spread=depth*(lifted?1.5:1.);
            const auto shape=windowTheme::roundedContour(bounds.padded(spread).translated(0.,lifted?6.:3.),radius+spread);
            if(shape.size!=36) continue;
            painter.setBrush(Color(0,0,0,lifted?7:4));
            for (size_t i=0;i<4;++i) {
                std::array<PointF,10> corner;
                corner[0]=corners[i];
                std::copy_n(shape.points.begin()+9*i,9,corner.begin()+1);
                painter.drawConvexPolygon(corner.data(),corner.size());
                const auto n=(i+1)%4;
                const std::array edge{corners[i],shape.points[9*i+8],shape.points[9*n],corners[n]};
                painter.drawConvexPolygon(edge.data(),edge.size());
            }
        }
        painter.restore();
        windowTheme::fillRadius(painter,bounds,windowTheme::stroke,radius);
        windowTheme::fillRadius(painter,bounds.adjusted(1.,1.,-1.,-1.),windowTheme::background,std::max(0.,radius-1.));
    }

    void renderPanelDeck(Painter& painter, const std::vector<PanelFrame>& frames,
                         const std::shared_ptr<const ScorePlayback>& playback, double position, bool floatingPass)
    {
        for (const auto& frame : frames) {
            if (m_deck.freePanel(frame.panel) != floatingPass) continue;
            const RectF panel = frame.bounds;
            const bool toolbar = frame.panel == Panel::NoteInput && m_deck.dockedToolbar();
            const bool sidebar = m_deck.dockedSidebar(frame.panel);
            const bool attached = m_deck.layout()[panelIndex(frame.panel)].edge != DockEdge::None;
            const auto content = toolbar ? panel.adjusted(PanelDeck::dockGripWidth + 1., 0., -4., 0.)
                                 : sidebar ? panel.adjusted(5., partTabHeight, -5., -5.) : panelContent(panel);
            if (frame.opacity < .01 || !content.isValid()) {
                continue;
            }
            const auto index = panelIndex(frame.panel);
            const PointF pivot(panel.center().x(), panel.top() + PanelDeck::header / 2.);
            const PointF shift = frame.offset + pivot * (1. - frame.scale);
            const auto panelArea = m_deck.panelViewport(frame.panel);
            if (!panelArea.isValid()) { continue; }
            painter.save();
            // Only the visible/hit portion is clipped. The floating
            // rectangle can cross the viewport without being resized or moved back.
            painter.setClipRect(panelArea);
            painter.translate(shift);
            painter.scale(frame.scale, frame.scale);
            m_provider->setOpacity(frame.opacity);
            const size_t before = m_buttons.size();
            m_buttons.push_back({ panel, Action::BlockInput });
            const auto titleBar = m_deck.grip(frame.panel).adjusted(1., 1., -1., 0.);
            if (toolbar || sidebar) {
                painter.fillRect(panel, windowTheme::stroke);
                painter.fillRect(panel.adjusted(0., 0., -1., -1.), windowTheme::background);
                drawDockGrip(painter, titleBar);
                if (sidebar) {
                    const auto edge = m_deck.layout()[index].edge;
                    double x = titleBar.right() + 1.;
                    struct DockCaption { Panel panel; String title; double width; };
                    std::vector<DockCaption> captions;
                    double desired = 0.;
                    for (const auto tab : dockTabs) {
                        if (!m_deck.isOpen(tab) || !m_deck.dockedSidebar(tab) || m_deck.layout()[panelIndex(tab)].edge != edge) continue;
                        auto title = uiText(panelTitles[panelIndex(tab)]);
                        auto font = editorMenuFont(12);
                        font.setBold(tab == frame.panel);
                        const auto cell = std::min(160., std::ceil(FontMetrics(font).width(title)) + (tab == frame.panel ? 33. : 18.));
                        desired += cell;
                        captions.push_back({ tab, std::move(title), cell });
                    }
                    const double compression = desired > 0. ? std::min(1., std::max(0., panel.right() - x - 1.) / desired) : 1.;
                    for (const auto& caption : captions) {
                        const bool active = caption.panel == frame.panel;
                        const double cell = caption.width * compression;
                        const auto bounds=uiFitRow(painter,RectF(x,panel.top(),cell,partTabHeight),25.);
                        if(!bounds.isValid()){x+=cell;continue;}
                        windowTheme::segmentedSurface(painter, bounds, active);
                        const bool options = active && cell >= 62.;
                        const RectF textArea = bounds.adjusted(4., 0., options ? -22. : -4., 0.);
                        painter.save();
                        painter.setClipRect(textArea);
                        auto font = editorMenuFont(12);
                        font.setBold(active);
                        painter.setFont(font);
                        painter.setPen(Pen(windowTheme::title));
                        String display = caption.title;
                        auto letters = display.toStdU16String();
                        const FontMetrics metrics(font);
                        if (metrics.width(display) > textArea.width()) {
                            while (!letters.empty() && metrics.width(String(letters.c_str()) + u"…") > textArea.width()) letters.pop_back();
                            display = letters.empty() ? String(u"…") : String(letters.c_str()) + u"…";
                        }
                        painter.drawText(textArea, AlignCenter, display);
                        painter.restore();
                        m_buttons.push_back({ options ? bounds.adjusted(0., 0., -21., 0.) : bounds,
                                              Action::DockTab, int(caption.panel), caption.title, active });
                        if (options) {
                            button(painter, RectF(bounds.right() - 21., bounds.top(), 20., bounds.height()), u"···",
                                   Action::WindowOverview, false, 0, true, false, bounds);
                            m_buttons.back().title = uiText(u"Windows & Panels");
                        }
                        x += cell;
                    }
                    painter.fillRect(RectF(x, panel.top(), std::max(0., panel.right() - x - 1.), partTabHeight), windowTheme::background);
                }
            } else {
                if (!attached && frame.interactive && frame.opacity==1. && frame.scale==1.) {
                    opaqueWindowFrame(painter, panel, frame.raised);
                } else {
                    windowTheme::frame(painter, panel, frame.raised, windowTheme::Shape::Window, attached);
                }
                windowTheme::fillRadius(painter, titleBar, frame.active ? windowTheme::background : windowTheme::secondary,
                                        std::max(0., windowTheme::outerRadius(panel, windowTheme::Shape::Window, attached) - 1.),
                                        windowTheme::TopCorners);
                const auto safeTitle=uiFitRow(painter,titleBar.adjusted(11.,0.,-11.,0.),36.);
                if(safeTitle.isValid())label(painter,safeTitle,panelTitles[index],13,windowTheme::title);
                painter.fillRect(RectF(panel.left() + 1., titleBar.bottom() - 1., panel.width() - 2., 1.), windowTheme::stroke);
            }
            const size_t firstContentButton = m_buttons.size();
            m_panelBodies[index] = content;
            painter.save();
            if (!attached && (frame.opacity < 1. || frame.scale != 1. || !frame.interactive)) {
                const auto inner = panel.adjusted(1., 1., -1., -1.);
                m_provider->setRoundedClipRect(inner, std::max(0., windowTheme::radius(panel, windowTheme::Shape::Window) - 1.));
            }
            painter.setClipRect(content);
            if (!frame.interactive && m_closingPanels[index].texture) {
                m_provider->drawPanelTexture(content, m_closingPanels[index].texture, frame.blur);
            } else {
                paintPanelContent(painter, frame.panel, content, playback, position);
            }
            painter.restore();
            if (frame.interactive) {
                drawResizeCue(painter, panel, m_deck.resizeHighlight(frame.panel, windowClock()), attached);
            }
            painter.restore();
            if (!frame.interactive) {
                m_buttons.resize(before);
                m_panelBodies[index] = {};
            } else {
                for (size_t i = firstContentButton; i < m_buttons.size(); ++i) {
                    m_buttons[i].bounds = m_buttons[i].bounds.intersected(content);
                }
                for (size_t i = before; i < m_buttons.size(); ++i) {
                    const auto hit = m_buttons[i].bounds;
                    if (hit.isValid()) {
                        m_buttons[i].bounds = RectF(hit.topLeft() * frame.scale + shift,
                                                    SizeF(hit.width() * frame.scale, hit.height() * frame.scale)).intersected(panelArea);
                    }
                }
            }
        }
    }

    void paintPanelContent(Painter& painter, Panel panel, const RectF& bounds,
                           const std::shared_ptr<const ScorePlayback>& playback, double position)
    {
        switch (panel) {
        case Panel::Palettes:
        case Panel::Instruments: {
            const size_t first = m_buttons.size();
            painter.save();
            painter.translate(bounds.left(), 0.);
            const RectF local(0., bounds.top(), bounds.width(), bounds.height());
            if (panel == Panel::Palettes) {
                renderPalettes(painter, local);
                if (m_paletteViewport.isValid()) {
                    m_paletteViewport.translate(bounds.left(), 0.);
                }
            } else {
                renderInstruments(painter, local);
                if (m_instrumentViewport.isValid()) {
                    m_instrumentViewport.translate(bounds.left(), 0.);
                }
            }
            painter.restore();
            for (size_t i = first; i < m_buttons.size(); ++i) {
                m_buttons[i].bounds.translate(bounds.left(), 0.);
            }
            break;
        }
        case Panel::Navigator:
            m_pageNavigator.paint(painter, *m_provider, m_buttons, bounds, m_page,m_preferences.roundScorePages);
            break;
        case Panel::Properties:
            m_inspector.paint(painter, m_buttons, bounds, m_panelScroll[panelIndex(panel)], m_score);
            break;
        case Panel::Mixer:
            if (m_mixerScore) {
                renderMixer(painter, bounds);
            }
            break;
        case Panel::Timeline:
            m_timelineViewport = bounds;
            m_timeline.paint(painter, m_buttons, bounds);
            break;
        case Panel::Playback: {
            const auto events = playback ? playback : m_score.playbackEvents();
            renderTransport(painter, bounds, events, position);
            break;
        }
        case Panel::ScoreControls:
            renderScoreControls(painter, bounds.adjusted(6., 4., -6., -4.));
            break;
        case Panel::NoteInput: {
            const double barHeight = std::min(40., bounds.height());
            m_noteToolbar = RectF(bounds.left(), bounds.center().y() - barHeight / 2., bounds.width(), barHeight);
            renderNoteToolbar(painter, m_noteToolbar);
            break;
        }
        case Panel::Layout: {
            const EditPanelRow entries[] {
                { uiText(u"Page Settings…"), Action::LayoutDialog, int(LayoutDialogKind::Page), false, true, Icon::PAGE },
                { uiText(u"Style…"), Action::LayoutDialog, int(LayoutDialogKind::Style), false, true, Icon::BRUSH },
                { uiText(u"System Layout…"), Action::LayoutDialog, int(LayoutDialogKind::Systems), false, true, Icon::CONTINUOUS_VIEW },
                { uiText(u"Measure Properties…"), Action::LayoutDialog, int(LayoutDialogKind::Measure), false, m_score.measureSettings().has_value(), Icon::TIME_SIGNATURE },
                { uiText(u"Staff Properties…"), Action::LayoutDialog, int(LayoutDialogKind::Staff), false, m_score.staffSettings().has_value(), Icon::CLEF_TREBLE },
                { uiText(u"Text Styles…"), Action::LayoutDialog, int(LayoutDialogKind::TextStyles), false, true, Icon::TEXT_FRAME },
            };
            paintScrollablePanel(painter, panel, bounds, entries);
            break;
        }
        case Panel::SelectionFilter:
            renderSelectionFilter(painter, bounds);
            break;
        case Panel::History: {
            const size_t count = m_score.historySize() + 1;
            const auto current = m_score.historyIndex();
            std::vector<EditPanelRow> rows;
            const auto range = panelRows(panel, bounds, count);
            for (size_t i = range.first; i < range.second; ++i) {
                const size_t edit = count - i - 1;
                rows.push_back({ m_score.historyLabel(edit), Action::HistoryJump, int(edit), edit == current });
            }
            paintPanelRows(painter, panel, bounds, rows, range.first);
            break;
        }
        case Panel::Piano:
            paintPianoPanel(painter, bounds);
            break;
        case Panel::Drumset: {
            const EditPanelRow rows[] {
                { u"Edit Drumset…", Action::LayoutDialog, int(LayoutDialogKind::Drums), false, m_score.drumset() != nullptr },
                { u"Open Percussion", Action::PanelToggle, int(Panel::Percussion), panelOpen(Panel::Percussion) },
                { u"Enter Rest", Action::Pad, int(Pad::REST), false, m_score.drumset() != nullptr },
            };
            paintScrollablePanel(painter, panel, bounds, rows);
            break;
        }
        case Panel::Percussion:
            paintPercussionPanel(painter, bounds);
            break;
        case Panel::Extensions: {
            std::vector<EditPanelRow> rows {
                { u"Color Notes", Action::PluginColorNotes, 0, false, m_colorNotesEnabled && !m_home
                  && m_editEnabled && m_score.canChangeLayout() },
                { u"Courtesy Accidentals · Add", Action::PluginCourtesyAccidentals, 0, false,
                  !m_home && m_editEnabled && m_score.canChangeLayout() },
                { u"Manage Extensions…", Action::PluginManager },
            };
            const auto& entries = m_extensions.entries();
            for (size_t i = 0; i < entries.size(); ++i) {
                if (entries[i].enabled) {
                    rows.push_back({ String::fromUtf8(entries[i].name), Action::PluginRun, int(i), false,
                                     !m_home && m_editEnabled && m_score.canChangeLayout() });
                }
            }
            paintScrollablePanel(painter, panel, bounds, rows);
            break;
        }
        case Panel::Count:
            break;
        }
    }

    std::pair<size_t, size_t> panelRows(Panel panel, const RectF& bounds, size_t count)
    {
        constexpr double height = 29.;
        auto& scroll = m_panelScroll[panelIndex(panel)];
        scroll = std::clamp(scroll, 0., std::max(0., count * height - bounds.height()));
        const size_t first = static_cast<size_t>(scroll / height);
        return { first, std::min(count, static_cast<size_t>(std::ceil((scroll + bounds.height()) / height))) };
    }

    void paintPanelRows(Painter& painter, Panel panel, const RectF& bounds, std::span<const EditPanelRow> rows, size_t first)
    {
        constexpr double height = 29.;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            const auto rect=uiFitRow(painter,RectF(bounds.left()+2.,bounds.top()+height*(i+first)-m_panelScroll[panelIndex(panel)],bounds.width()-5.,height-1.),42.);
            if(!rect.isValid())continue;
            if (panel == Panel::History) {
                // Step indices belong to the undo stack, not the visible row.
                // Newest-first order and undo/redo never renumber history.
                const auto hit = rect.intersected(bounds);
                if (!hit.isValid()) continue;
                painter.save();
                painter.setClipRect(hit);
                const auto state = historyStepStyle(size_t(row.argument), m_score.historyIndex());
                if (state != HistoryStepStyle::Undone) {
                    Color tint("#BCD9F3");
                    if (state == HistoryStepStyle::Applied) tint.setAlpha(70);
                    windowTheme::fill(painter, rect.adjusted(1., 1., -1., -1.), tint);
                }
                const auto ink = state == HistoryStepStyle::Undone ? Color("#868796") : windowTheme::title;
                const auto font = editorMenuFont(12);
                const double numberWidth = std::min(rect.width() * .30,
                    std::max(32., std::ceil(FontMetrics(font).width(String::number(m_score.historySize()))) + 12.));
                const RectF numberRect(rect.left() + 4., rect.top(), numberWidth - 8., rect.height());
                label(painter, numberRect, String::number(row.argument), 12, ink, AlignRight | AlignVCenter);
                const RectF titleRect = rect.adjusted(numberWidth + 4., 0., -5., 0.);
                painter.setClipRect(titleRect.intersected(hit));
                label(painter, titleRect, row.title, 13, ink);
                painter.restore();
                if (row.enabled) m_buttons.push_back({ hit, row.action, row.argument, row.title, row.checked });
            } else if (row.icon == Icon::NONE) {
                button(painter, rect, row.title, row.action, row.checked, row.argument, row.enabled, true, bounds);
            } else {
                // Keep the entire row, including its icon, a single hit target.
                // The original MuseScore icon font participates in the same theme
                // and disabled-state color mapping as the rest of the controls.
                const auto hit = rect.intersected(bounds);
                if (!hit.isValid()) continue;
                painter.save();
                painter.setClipRect(hit);
                if (row.checked) windowTheme::fill(painter, rect.adjusted(1., 1., -1., -1.), Color("#BCD9F3"));
                drawEditorIcon(painter, RectF(rect.left() + 3., rect.top(), 29., rect.height()), row.icon, row.enabled);
                label(painter, rect.adjusted(37., 0., -5., 0.), row.title, 13,
                      row.enabled ? windowTheme::title : Color("#A1A4B0"));
                painter.restore();
                if (row.enabled) m_buttons.push_back({ hit, row.action, row.argument, row.title, row.checked });
            }
        }
    }

    void paintScrollablePanel(Painter& painter, Panel panel, const RectF& bounds, std::span<const EditPanelRow> rows)
    {
        const auto [first, last] = panelRows(panel, bounds, rows.size());
        paintPanelRows(painter, panel, bounds, rows.subspan(first, last - first), first);
    }

    void paintPianoPanel(Painter& painter, const RectF& bounds)
    {
        const double controls = bounds.top() + 2.;
        drawFormStepper(painter,m_buttons,RectF(bounds.left()+3.,controls,bounds.width()-7.,24.),
                        uiText(u"Octave ")+String::number(m_pianoOctave),Action::PianoOctave,-1,1,
                        true,m_pianoOctave>0,m_pianoOctave<8);
        const double y = bounds.top() + 30.;
        const double height = std::max(0., bounds.bottom() - y);
        const auto keys=uiFitControl(painter,RectF(bounds.left(),y,bounds.width(),height),70.,std::min(55.,height));
        if(!keys.isValid())return;
        const double width = keys.width() / 7.;
        const int root = 12 * (m_pianoOctave + 1);
        constexpr int pitches[] { 0, 2, 4, 5, 7, 9, 11 };
        for (int i = 0; i < 7; ++i) {
            const RectF key(keys.left() + i * width, keys.top(), width - 1., keys.height());
            windowTheme::fill(painter, key, Color::WHITE, windowTheme::Shape::Compact, windowTheme::BottomCorners);
            m_buttons.push_back({ key, Action::PianoKey, root + pitches[i] });
        }
        for (int i : { 0, 1, 3, 4, 5 }) {
            const RectF key(keys.left() + (i + .70) * width, keys.top(), width * .58, keys.height() * .60);
            windowTheme::fill(painter, key, Color("#2D2D30"), windowTheme::Shape::Compact, windowTheme::BottomCorners);
            m_buttons.push_back({ key, Action::PianoKey, root + pitches[i] + 1 });
        }
    }

    void paintPercussionPanel(Painter& painter, const RectF& bounds)
    {
        const auto* kit = m_score.drumset();
        if (!kit) {
            label(painter, bounds, u"Select a percussion staff", 13, windowTheme::title, AlignCenter);
            return;
        }
        const int layoutColumns = std::clamp(static_cast<int>(kit->percussionPanelColumns()), 1, 128);
        const int columns = std::clamp(static_cast<int>(bounds.width() / 80.), 1, layoutColumns);
        const double rowHeight = 36.;
        std::vector<int> pads;
        std::vector<int> unplaced;
        for (int pitch = 0; pitch < 128; ++pitch) {
            if (!kit->isValid(pitch)) {
                continue;
            }
            const int row = kit->panelRow(pitch), column = kit->panelColumn(pitch);
            if (row < 0 || column < 0) {
                unplaced.push_back(pitch);
                continue;
            }
            const int slot = row * layoutColumns + column;
            if (static_cast<size_t>(slot) >= pads.size()) {
                pads.resize(static_cast<size_t>(slot) + 1, -1);
            }
            if (pads[slot] < 0) {
                pads[slot] = pitch;
            } else {
                unplaced.push_back(pitch);
            }
        }
        size_t free = 0;
        for (const int pitch : unplaced) {
            while (free < pads.size() && pads[free] >= 0) {
                ++free;
            }
            if (free == pads.size()) {
                pads.push_back(pitch);
            } else {
                pads[free] = pitch;
            }
        }
        auto& scroll = m_panelScroll[panelIndex(Panel::Percussion)];
        const double contentHeight = (pads.size() + columns - 1) / columns * rowHeight;
        scroll = std::clamp(scroll, 0., std::max(0., contentHeight - bounds.height()));
        for (size_t slot = static_cast<size_t>(scroll / rowHeight) * columns; slot < pads.size(); ++slot) {
            const double y = bounds.top() + (slot / columns) * rowHeight - scroll;
            if (y >= bounds.bottom()) {
                break;
            }
            if (pads[slot] >= 0) {
                const auto pitch = pads[slot];
                const auto safe=uiFitRow(painter,RectF(bounds.left(),y,bounds.width(),rowHeight),24.);
                if(!safe.isValid())continue;
                const double cell=safe.width()/columns;
                const RectF tile(safe.left()+(slot%columns)*cell+1.,y+1.,cell-2.,rowHeight-2.);
                painter.save();
                painter.setClipRect(tile.intersected(bounds));
                windowTheme::fill(painter, tile, windowTheme::secondary);
                const auto name = uiOriginal(u"musescore", u"engraving/drumset", kit->name(pitch).toStdU16String());
                button(painter, tile, name, Action::PercussionPad, false, pitch, true, false, bounds);
                painter.restore();
            }
        }
    }

    void scrollPanel(Panel panel, const PointF& delta)
    {
        switch (panel) {
        case Panel::Navigator: m_pageNavigator.scroll(delta); break;
        case Panel::Mixer:
            m_mixerView.scrollX += delta.x();
            m_mixerView.scrollY += delta.y();
            break;
        case Panel::Timeline: m_timeline.scroll(delta.x(), delta.y()); break;
        case Panel::Palettes: m_paletteScroll += delta.y(); break;
        case Panel::Instruments: m_instrumentScroll += delta.y(); break;
        case Panel::NoteInput: m_toolbarScroll += delta.x(); break;
        case Panel::ScoreControls: m_panelScroll[panelIndex(panel)] += delta.y(); break;
        case Panel::Properties:
            if (!m_inspector.scrollHeadGrid(m_list.origin, delta.y())) m_panelScroll[panelIndex(panel)] += delta.y();
            break;
        case Panel::SelectionFilter: case Panel::History: case Panel::Percussion: case Panel::Layout:
        case Panel::Drumset: case Panel::Extensions:
            m_panelScroll[panelIndex(panel)] += delta.y();
            break;
        default:
            break;
        }
    }

    bool panelCanScroll(Panel panel, const PointF& point) const
    {
        switch (panel) {
        case Panel::Palettes: return m_paletteViewport.contains(point);
        case Panel::Instruments: return m_instrumentViewport.contains(point);
        case Panel::Mixer: return m_panelBodies[panelIndex(panel)].contains(point);
        case Panel::Timeline: return m_timelineViewport.contains(point);
        case Panel::Navigator: return m_pageNavigator.contains(point);
        case Panel::NoteInput: return m_noteToolbar.contains(point);
        case Panel::ScoreControls: return m_scoreControlsScrollViewport.contains(point);
        case Panel::Layout: case Panel::Properties: case Panel::SelectionFilter: case Panel::History: case Panel::Percussion: case Panel::Drumset: case Panel::Extensions:
            return m_panelBodies[panelIndex(panel)].contains(point);
        default:
            return false;
        }
    }

    static LayoutDialog::ScrollArea layoutScrollArea(ListArea area)
    {
        if (area == ListArea::LayoutSidebar) return LayoutDialog::ScrollArea::Sidebar;
        if (area == ListArea::LayoutContent) return LayoutDialog::ScrollArea::Content;
        return LayoutDialog::ScrollArea::None;
    }

    ScrollTarget listAt(const PointF& point) const
    {
        auto at = [&](ListArea area) { return ScrollTarget { area, Panel::Count, point }; };
        const auto dismiss = dismissAction();
        if (dismiss) {
            switch (*dismiss) {
            case Action::PreferencesDone: case Action::WindowOverviewClose: return at(ListArea::Settings);
            case Action::EditPanelClose: return at(m_editList.contains(point) ? ListArea::Editor : ListArea::None);
            case Action::LayoutCancel:
                if (m_layoutDialog) {
                    const auto area = m_layoutDialog->scrollAreaAt(point);
                    if (area == LayoutDialog::ScrollArea::Sidebar) return at(ListArea::LayoutSidebar);
                    if (area == LayoutDialog::ScrollArea::Content) return at(ListArea::LayoutContent);
                }
                return {};
            case Action::ToolbarClose: return at(m_toolbarOptionsViewport.contains(point) ? ListArea::Toolbar : ListArea::None);
            case Action::SoundLibraryClose: return at(m_packageViewport.contains(point) ? ListArea::Packages : ListArea::None);
            case Action::CatalogCancel: return at(ListArea::Catalog);
            case Action::PartsClose: return at(m_partViewport.contains(point) ? ListArea::Parts : ListArea::None);
            case Action::MixerReverbClose: return at(m_reverbViewport.contains(point) ? ListArea::Reverb : ListArea::None);
            case Action::ExportPicker:
                return at(m_exportPickerViewport.contains(point)?ListArea::ExportPicker:ListArea::None);
            case Action::ExportCancel:
                if (m_exportPartViewport.contains(point)) return at(ListArea::ExportParts);
                if (m_exportSettingsViewport.contains(point)) return at(ListArea::ExportSettings);
                return {};
            case Action::Cancel:
                if (m_menu != Menu::None) {
                    if(const auto level=mixerCascadeHit(point))return {ListArea::MixerMenu,Panel::Count,point,*level};
                    if (m_submenuPopup.bounds.contains(point)) {
                        return at(ListArea::Submenu);
                    }
                    if (m_mainMenuPopup.bounds.contains(point)) {
                        return at(ListArea::MainMenu);
                    }
                }
                break;
            default: break;
            }
            return {};
        }
        if (m_home) {
            return at(ListArea::Home);
        }
        if (const auto panel = visiblePanelAt(point)) {
            if (panelCanScroll(*panel, point)) {
                return { ListArea::Panel, *panel, point };
            }
            return {};
        }
        if(m_compactToolbarOverflow>0.&&m_compactToolbarViewport.contains(point))return at(ListArea::CompactToolbars);
        return at(m_partTabs.contains(point) ? ListArea::Tabs : ListArea::None);
    }

    void applyListScroll(PointF delta)
    {
        switch (m_list.area) {
        case ListArea::CompactToolbars:
            m_compactToolbarScroll=std::clamp(m_compactToolbarScroll+delta.x(),0.,m_compactToolbarOverflow);
            break;
        case ListArea::Panel: scrollPanel(m_list.panel, delta); break;
        case ListArea::Home: m_homeScreen.scroll(m_list.origin, delta.y()); break;
        case ListArea::Settings: scrollWindowOverview(m_list.origin, delta.y()); break;
        case ListArea::Editor: m_editOffset += delta.y(); break;
        case ListArea::LayoutSidebar: case ListArea::LayoutContent:
            if (m_layoutDialog) m_layoutDialog->scroll(layoutScrollArea(m_list.area), delta.y());
            break;
        case ListArea::Toolbar: m_toolbarOptionsScroll += delta.y(); break;
        case ListArea::MixerMenu: {
            if(mixerCascadeOpen()&&m_list.menuLevel<=mixerCascadeDepth()){
                auto& popup=mixerCascadePopup(m_list.menuLevel);popup.scroll+=delta.y();popup.focus.reset();closeMixerCascadeAfter(m_list.menuLevel);
            }
            break;
        }
        case ListArea::Submenu: case ListArea::MainMenu: {
            const bool child = m_list.area == ListArea::Submenu;
            auto& popup = child ? m_submenuPopup : m_mainMenuPopup;
            popup.scroll += delta.y();
            popup.focus.reset();
            if (!child) {
                m_submenu = Menu::None;
            }
            break;
        }
        case ListArea::Packages: m_packageScroll += delta.y(); break;
        case ListArea::Catalog: m_catalog.scroll(m_list.origin, delta.y()); break;
        case ListArea::Parts: m_partScroll += delta.y(); break;
        case ListArea::ExportParts: m_exportPartScroll += delta.y(); break;
        case ListArea::ExportSettings: m_exportSettingsScroll += delta.y(); break;
        case ListArea::ExportPicker: m_exportPickerScroll += delta.y(); break;
        case ListArea::Reverb: m_reverbScroll += delta.y(); break;
        case ListArea::Tabs: m_partTabScroll += delta.x(); break;
        case ListArea::None: return;
        }
    }

    void advanceListScroll(double now)
    {
        if (!m_scroll.active()) {
            return;
        }
        const auto target = listAt(m_list.origin);
        if (target.area != m_list.area || target.panel != m_list.panel || m_deck.reducedMotion()) {
            m_scroll.stop();
            return;
        }
        applyListScroll(m_scroll.advance(now));
    }

    struct ScoreControlItem {
        Action action;
        int argument;
        Icon glyph;
        String caption;
        String title;
        bool selected;
        bool enabled;
        int voice = -1;
    };

    std::vector<ScoreControlItem> scoreControlItems() const
    {
        const auto* input = m_score.inputState();
        const bool entering = input && input->noteEntryMode();
        std::vector<ScoreControlItem> items;
        const auto icon = [&](Action action, const char16_t* title, Icon glyph, bool selected, bool enabled = true) {
            items.push_back({action,0,glyph,{},uiText(title),selected,enabled});
        };
        const auto verb = [&](Action action, int arg, const char16_t* caption, const char16_t* title, bool selected, int voice=-1) {
            items.push_back({action,arg,Icon::NONE,caption,uiText(title),selected,true,voice});
        };
        icon(Action::ToggleSelection,u"Select",Icon::FIT_SELECTION,m_selectEnabled);
        icon(Action::ToggleEditing,u"Edit score",Icon::POSITION_ARROWS,m_editEnabled);
        icon(Action::InspectorGridSnap,u"Snap to grid",Icon::MAGNET,m_score.snapToGrid());
        if (m_selectEnabled && !entering) {
            verb(Action::SelectMode,int(SelectionMode::Single),u"1",u"Single selection",m_selectionMode==SelectionMode::Single);
            verb(Action::SelectMode,int(SelectionMode::Add),u"+",u"Add or remove items",m_selectionMode==SelectionMode::Add);
            verb(Action::SelectMode,int(SelectionMode::Range),m_rangeAnchored?u"→2":u"1–2",
                 u"Range of measures and staves",m_selectionMode==SelectionMode::Range);
        }
        if (m_editEnabled) {
            verb(Action::TouchChord,0,u"N",u"Note",entering&&!m_chordInput);
            verb(Action::TouchChord,1,u"N+",u"Chord",entering&&m_chordInput);
            if (entering) {
                constexpr const char16_t* captions[]={u"1",u"2",u"3",u"4"};
                constexpr const char16_t* titles[]={u"Voice 1",u"Voice 2",u"Voice 3",u"Voice 4"};
                for (int v=0;v<4;++v) verb(Action::Voice,v,captions[v],titles[v],input->voice()==size_t(v),v);
            }
            icon(Action::Delete,u"Delete",Icon::DELETE_TANK,false,m_score.hasSelection());
        }
        return items;
    }

    void renderScoreControls(Painter& painter, const RectF& bounds, bool docked = false,const RectF& clip={},bool forceIcons=false)
    {
        if (!bounds.isValid()) return;
        const auto items=scoreControlItems();
        const auto font=editorMenuFont(12);
        const FontMetrics metrics(font);
        std::vector<double> widths;
        for (const auto& item:items) widths.push_back(metrics.width(item.title));
        auto view=bounds;
        auto layout=scoreControlsLayout(view.width(),view.height(),widths,!forceIcons);
        auto& offset=m_panelScroll[panelIndex(Panel::ScoreControls)];
        if (!docked && layout.height>view.height()) {
            m_scoreControlsScrollViewport=bounds;
            view=listScrollContent(bounds,layout.height);
            layout=scoreControlsLayout(view.width(),view.height(),widths);
            offset=std::clamp(offset,0.,std::max(0.,layout.height-view.height()));
        } else {
            offset=0.;
        }
        const double y=view.top()+std::max(0.,(view.height()-layout.height)*.5)-offset;
        constexpr Color voices[] {Color(0,101,191),Color(0,127,0),Color(197,63,0),Color(195,25,137)};
        const auto visible=clip.isValid()?view.intersected(clip):view;
        if(!visible.isValid())return;
        painter.save();
        painter.setClipRect(visible);
        for (size_t i=0;i<layout.slots.size();++i) {
            const auto& spec=layout.slots[i];
            const auto& item=items[i];
            const auto lane=RectF(view.left(),y+spec.y,view.width(),spec.height);
            const auto safe=uiFitRow(painter,lane,40.);
            if(!safe.isValid())continue;
            const double ratio=safe.width()/lane.width();
            const RectF cell(safe.left()+spec.x*ratio,y+spec.y,spec.width*ratio,spec.height);
            const RectF hit=cell.intersected(visible);
            if (!hit.isValid()) continue;
            const RectF glyph(cell.left(),cell.top(),std::min(scoreControlIconWidth,cell.width()),cell.height());
            if (item.selected)
                windowTheme::fill(painter,cell.adjusted(1.,1.,-1.,-1.),Color("#BCD9F3"));
            if (item.glyph!=Icon::NONE) drawEditorIcon(painter,glyph,item.glyph,item.enabled);
            else label(painter,glyph,item.caption,14,windowTheme::title,AlignCenter);
            if (layout.labelled) {
                painter.setFont(font);
                painter.setPen(Pen(item.enabled ? windowTheme::title : Color("#A1A4B0")));
                painter.drawText(cell.adjusted(scoreControlIconWidth+scoreControlsLabelPadding,0.,-scoreControlsLabelPadding,0.),AlignVCenter,item.title);
            }
            if (item.voice>=0)
                windowTheme::fill(painter,RectF(glyph.left()+4.,glyph.bottom()-4.,glyph.width()-8.,2.),voices[item.voice],windowTheme::Shape::Track);
            if (item.enabled) m_buttons.push_back({hit,item.action,item.argument,item.title,item.selected});
        }
        painter.restore();
        if (!docked && layout.height>bounds.height())
            drawListScrollBar(painter,bounds,layout.height,offset,&m_buttons);
    }

    void renderNoteToolbar(Painter& painter, const RectF& bounds)
    {
        if (!bounds.isValid()) return;
        const auto safe=uiFitRow(painter,bounds,40.);
        if(!safe.isValid())return;
        if(bounds==m_noteToolbar)m_noteToolbar=safe;
        m_toolbarScroll = std::clamp(m_toolbarScroll, 0., std::max(0., noteInputToolbarWidth(m_toolbarItems, m_score.tabInput().has_value()) - safe.width()));
        drawNoteInputToolbar(painter, m_buttons, m_score, safe, m_toolbarScroll, m_toolbarItems, m_editEnabled);
    }

    void renderSelectionFilter(Painter& painter, const RectF& bounds)
    {
        const auto filters = m_score.selectionFilters();
        if (filters.size() <= 13) {
            return;
        }
        const auto view = bounds.adjusted(7., 0., -7., -43.);
        if (!view.isValid()) {
            return;
        }
        const double half = (view.width() - 6.) / 2.;
        for (int i = 0; i < 2; ++i) {
            const RectF r(view.left() + (half + 6.) * i, view.bottom() + 5., half, 31.);
            windowTheme::fill(painter, r, windowTheme::secondary);
            textButton(painter, m_buttons, r, i ? u"Select all" : u"Clear all", Action::FilterAll, i);
        }
        const auto count = std::count_if(filters.begin() + 4, filters.end(), [](const auto& option) { return option.available; });
        const double voices = view.width() < 222. ? 2. : 4.;
        auto& offset = m_panelScroll[panelIndex(Panel::SelectionFilter)];
        const double height = 40. + 4. / voices * 32. + (filters[4].available ? 80. : 40.) + 28. * (count + 1);
        offset = std::clamp(offset, 0., std::max(0., height - view.height()));
        const auto rows = listScrollContent(view, height);
        double y = view.top() - offset;
        const auto ink = Color("#111132");
        painter.save();
        painter.setClipRect(rows);
        const auto section = [&](const char16_t* title) {
            painter.fillRect(RectF(view.left(), y, rows.width(), 1.), windowTheme::stroke);
            Font font(u"Studio UI", Font::Type::Text);
            font.setBold(true);
            font.setPointSizeF(13. * 72. / draw::DPI);
            painter.setFont(font);
            painter.setPen(Pen(ink));
            const auto safe=uiFitRow(painter,RectF(view.left(),y,rows.width(),37.),42.);
            if(safe.isValid())painter.drawText(safe, AlignVCenter, uiText(title));
            y += 37.;
        };
        section(u"Voices");
        for (int i = 0; i < 4; ++i) {
            const auto lane=uiFitRow(painter,RectF(view.left(),y,rows.width(),25.),30.);
            const double cell=lane.width()/voices;
            const RectF button(lane.left()+(i%int(voices))*cell,y,std::max(0.,cell-4.),25.);
            windowTheme::fill(painter, button, filters[i].included ? Color("#99C6F1") : windowTheme::secondary);
            textButton(painter, m_buttons, button, uiMessage(filters[i].label), Action::SelectionFilterToggle, i,
                       false, true, false, rows);
            if ((i + 1) % int(voices) == 0) {
                y += 32.;
            }
        }
        const auto check = [&](int i, const String& title, bool checked, bool partial = false) {
            const auto row=uiFitRow(painter,RectF(view.left(),y,rows.width(),28.),44.);
            y += 28.;
            if (!row.isValid() || !view.intersects(row)) {
                return;
            }
            const RectF box(row.left(), row.top() + 4., 20., 20.);
            drawCheckbox(painter,box,checked,partial);
            label(painter, row.adjusted(26., 0., 0., 0.), title, 13, ink);
            m_buttons.push_back({ row.intersected(rows), i < 0 ? Action::FilterAll : Action::SelectionFilterToggle,
                                  i < 0 ? (checked ? 2 : 3) : i, title, checked });
        };
        if (filters[4].available) {
            section(u"Chords");
            for (int i = 4; i < 12; ++i) {
                if (filters[i].available) {
                    check(i, uiMessage(filters[i].label), filters[i].included);
                }
            }
            check(int(filters.size()) - 1, uiText(u"Include single notes"), filters.back().included);
        }
        section(u"Notation elements");
        const auto enabled = std::count_if(filters.begin() + 12, filters.end() - 1, [](const auto& f) { return f.included; });
        const bool all = size_t(enabled) == filters.size() - 13;
        check(-1, uiText(u"All"), all, !all && enabled);
        for (size_t i = 12; i + 1 < filters.size(); ++i) {
            check(int(i), uiMessage(filters[i].label), filters[i].included);
        }
        painter.restore();
        drawListScrollBar(painter, view, height, offset, &m_buttons);
    }

    void renderInstruments(Painter& painter, const RectF& panel)
    {
        const auto parts = m_score.scoreInstruments();
        const bool editable = m_score.canEditInstruments();
        const bool layoutEditable = m_score.canChangeLayout();
        const double width = panel.width();
        const double top = panel.top() + 8.;
        const bool compact = width < 269.;
        if (!parts.empty()) {
            m_instrumentIndex = std::min(m_instrumentIndex, parts.size() - 1);
        }
        const RectF add(5., top, width - (compact ? 10. : 104.), 30.);
        windowTheme::fill(painter, add, windowTheme::secondary);
        button(painter, add, u"Add instruments", Action::AddInstruments, false, 0, editable);
        const double yTools = top + (compact ? 33. : 0.);
        tool(painter, RectF(width - 95., yTools, 30., 30.), Icon::ARROW_UP, Action::InstrumentUp, false,
             editable && !parts.empty() && m_instrumentIndex > 0);
        tool(painter, RectF(width - 64., yTools, 30., 30.), Icon::ARROW_DOWN, Action::InstrumentDown, false,
             editable && m_instrumentIndex + 1 < parts.size());
        tool(painter, RectF(width - 33., yTools, 30., 30.), Icon::DELETE_TANK, Action::InstrumentRemove, false,
             editable && parts.size() > 1);
        m_instrumentViewport = panel.adjusted(1., compact ? 81. : 48., -1., 0.);
        const auto& view = m_instrumentViewport;
        if (!view.isValid()) {
            return;
        }
        const double listWidth = std::max(1., width - scrollRailInset);
        constexpr double row = 34.;
        std::vector<double> heights;
        double totalHeight = 0.;
        const auto titleFor = [](const ScoreInstrument& part) { return part.name + (part.soloist ? uiText(u" (solo)") : String()); };
        for (const auto& part : parts) {
            const double height = std::max(row, multilineTextHeight(titleFor(part), listWidth - 88. - 14., 13) + 10.);
            heights.push_back(height);
            totalHeight += height;
            if (m_expandedParts.contains(part.id)) totalHeight += (part.staffCount + (editable ? 1 : 0)) * row;
        }
        m_instrumentScroll = std::clamp(m_instrumentScroll, 0., std::max(0., totalHeight - view.height()));
        double y = view.top() - m_instrumentScroll;
        painter.save();
        painter.setClipRect(view);
        for (size_t i = 0; i < parts.size() && y < view.bottom(); ++i) {
            const auto& part = parts[i];
            const bool expanded = m_expandedParts.contains(part.id);
            const double height = heights[i];
            const auto safe=uiFitRow(painter,RectF(2.,y,listWidth-4.,height),90.);
            const double x=safe.left()-2., rw=safe.width()+4.;
            if(safe.isValid()){
            if (i == m_instrumentIndex) {
                windowTheme::fill(painter, RectF(x+2., y + 1., rw - 4., height - 2.), Color("#BCD9F3"));
            }
            iconButton(painter, m_buttons, RectF(x+2., y, 23., height), expanded ? Icon::SMALL_ARROW_DOWN : Icon::SMALL_ARROW_RIGHT,
                       Action::InstrumentExpand, int(i), false, true, view, part.name);
            iconButton(painter, m_buttons, RectF(x+26., y, 27., height), part.visible ? Icon::EYE_OPEN : Icon::EYE_CLOSED,
                       Action::InstrumentShow, int(i + 1), false, editable, view, uiText(u"Show/hide"));
            const RectF nameBounds(x+54., y, rw - 88., height);
            const auto title = titleFor(part);
            multilineLabel(painter, nameBounds.adjusted(9., 4., -5., -4.), title, 13, Color("#111132"));
            if (const auto hit = nameBounds.intersected(view); hit.isValid()) m_buttons.push_back({ hit, Action::InstrumentSelect, int(i), title });
            iconButton(painter, m_buttons, RectF(x+rw - 33., y, 31., height), Icon::SETTINGS_COG, Action::InstrumentSetup,
                       int(i + 1), false, layoutEditable, view, uiText(u"Instrument settings"));
            }
            y += height;
            const auto staves = expanded ? m_score.instrumentStaves(i) : std::vector<StaffSummary>();
            for (size_t staff = 0; expanded && staff < part.staffCount && y < view.bottom(); ++staff) {
                const auto title = uiText(u"Staff") + u" " + String::number(int(staff + 1));
                const int argument = int(i * 65536 + staff);
                const auto safe=uiFitRow(painter,RectF(2.,y,listWidth-4.,row),118.);
                if(!safe.isValid()){y+=row;continue;}
                const double x=safe.left()-2.,rw=safe.width()+4.;
                if (staff < staves.size()) iconButton(painter, m_buttons, RectF(x+53., y, 27., row), staves[staff].visible ? Icon::EYE_OPEN : Icon::EYE_CLOSED,
                   Action::InstrumentStaffVisibility, argument, false, editable, view, uiText(u"Show/hide"));
                textButton(painter, m_buttons, RectF(x+80., y, rw - 114., row), title, Action::InstrumentStaffRow,
                           argument, false, layoutEditable, true, view);
                iconButton(painter, m_buttons, RectF(x+rw - 33., y, 31., row), Icon::SETTINGS_COG, Action::InstrumentStaffSettings,
                           argument, false, layoutEditable, view, uiText(u"Staff settings"));
                y += row;
            }
            if (expanded && editable && y < view.bottom()) {
                const auto safe=uiFitRow(painter,RectF(2.,y,listWidth-4.,row),90.);
                if(!safe.isValid()){y+=row;continue;}
                const double x=safe.left()-2.,rw=safe.width()+4.;
                iconButton(painter, m_buttons, RectF(x+53., y, 27., row), Icon::PLUS, Action::InstrumentAddStaff, int(i), false, true, view, uiText(u"Add staff"));
                textButton(painter, m_buttons, RectF(x+80., y, rw - 84., row), u"Add staff", Action::InstrumentAddStaff,
                           int(i), false, true, true, view);
                y += row;
            }
        }
        painter.restore();
        drawListScrollBar(painter, view, totalHeight, m_instrumentScroll, &m_buttons);
    }

    ScorePalettes& palettes()
    {
        if (!m_scorePalettes) {
            m_scorePalettes.emplace(std::filesystem::path(m_activity->internalDataPath) / "personal.mpal");
        }
        return *m_scorePalettes;
    }

    void refreshPaletteSearch()
    {
        m_paletteScroll = 0.;
        m_paletteMatches = m_paletteSymbols || !m_paletteQuery.empty()
                           ? palettes().search(m_paletteQuery, m_paletteSymbols) : std::vector<ScorePalettes::CellPtr>();
    }

    void renderPalettes(Painter& painter, const RectF& panel)
    {
        painter.fillRect(panel, Color("#F5F5F6"));
        const Color ink("#111132");
        const auto controls = [&](double y, const auto& items) {
            const auto safe=uiFitRow(painter,RectF(4.,y,panel.width()-8.,26.),54.);
            if(!safe.isValid())return;
            const double width = safe.width() / items.size();
            for (size_t i = 0; i < items.size(); ++i) {
                const auto& item = items[i];
                button(painter, RectF(safe.left() + i * width, y, width - 1., 26.),
                       item.action == Action::PaletteSearch && !m_paletteQuery.empty() ? item.label : uiMessage(item.label), item.action, item.checked);
            }
        };
        struct Control { String label; Action action; bool checked = false; };
        const std::array top {
            Control { m_paletteQuery.empty() ? uiText(u"Search") : m_paletteQuery, Action::PaletteSearch },
            Control { u"Master", Action::PaletteMaster, m_masterPalette },
            Control { u"Symbols", Action::PaletteSymbols, m_paletteSymbols },
        };
        const std::array bottom {
            Control { u"Edit mine", Action::PaletteEdit, m_paletteEditing },
            Control { u"Import", Action::PaletteImport },
            Control { u"Export", Action::PaletteExport },
        };
        {
            const double y = panel.top() + 9.;
            const auto safe=uiFitRow(painter,RectF(6.,y,panel.width()-6.,29.),81.);
            const RectF add(safe.isValid()?safe.left():6., y, std::max(1., (safe.isValid()?safe.width():panel.width()-6.) - 70.), 29.);
            windowTheme::fill(painter, add, windowTheme::secondary);
            if (add.width() < FontMetrics(editorMenuFont(12)).width(uiText(u"Add palettes")) + 8.) {
                iconButton(painter, m_buttons, add, Icon::PLUS, Action::PaletteMaster, 0, m_masterPalette, true, add, uiText(u"Add palettes"));
            } else {
                button(painter, add, u"Add palettes", Action::PaletteMaster, m_masterPalette);
            }
            tool(painter, RectF(add.right() + 3., y, 29., 29.), Icon::SEARCH, Action::PaletteSearch, !m_paletteQuery.empty());
            button(painter, RectF(add.right() + 35., y, 29., 29.), u"…", Action::PaletteOptions, m_paletteOptions);
            if (m_paletteOptions) {
                controls(y + 33., top);
                controls(y + 61., bottom);
            }
            m_paletteViewport = panel.adjusted(0., m_paletteOptions ? 103. : 48., 0., 0.);
        }
        if (!m_paletteViewport.isValid()) {
            return;
        }

        auto& library = palettes();
        const auto& groups = library.groups(m_masterPalette);
        constexpr double groupHeight = 30.;
        const bool personalVisible = m_paletteEditing || !library.personal().cells.empty();
        const bool filtered = m_paletteSymbols || !m_paletteQuery.empty();
        // Use each desktop palette's designed grid. In particular, long
        // dynamics/text/lines need wide cells, while clefs need tall ones.
        // All symbols within that grid share the same reference scale.
        struct CellGrid {
            int columns;
            double width;
            double availableWidth;
            double height;
            double labelHeight;
            int moreColumns = 0;
            size_t rows(size_t count) const { return (count + moreColumns + columns - 1) / columns; }
            RectF rect(size_t index, double y) const {
                const double x = (index % columns) * width;
                const double cellWidth = index % columns == size_t(columns - 1) ? availableWidth - x : width;
                const double rowHeight = height + labelHeight;
                return RectF(5. + x, y + (index / columns) * rowHeight, cellWidth, rowHeight);
            }
        };
        const auto expanded = m_palette.value_or(groups.size() + 1);
        const auto* expandedGroup = expanded == 0 ? &library.personal()
                                    : expanded <= groups.size() ? groups[expanded - 1].get() : nullptr;
        const auto expandedCount = expandedGroup ? expandedGroup->cells.size() : 0;
        const bool offerMore = !filtered && !m_masterPalette && expanded > 0 && expanded <= groups.size();
        const auto gridFor = [&](const auto& cells, SizeF size = SizeF(0., 0.)) {
            size = ScorePalettes::previewGrid(cells, size);
            const double width = std::max(1., panel.width() - 5. - scrollRailInset);
            const double nominalWidth = std::max(size.width(), m_paletteEditing ? 70. : 1.);
            const int columns = std::clamp(static_cast<int>(width / nominalWidth), 1, 20);
            // PaletteGridView.qml: a one-row palette with More does not
            // stretch the symbols; a multi-row palette spreads full columns.
            constexpr double moreButtonWidth = 64.;
            const bool oneRow = offerMore && cells.size() * nominalWidth + moreButtonWidth < width;
            const double cellWidth = std::max(1., std::floor(oneRow ? nominalWidth : width / columns));
            const int moreColumns = offerMore ? std::clamp(int(std::ceil(moreButtonWidth / cellWidth)), 1, columns) : 0;
            return CellGrid { columns, cellWidth, width, std::max(1., size.height()), m_paletteEditing ? 16. : 0., moreColumns };
        };
        const auto grid = filtered ? gridFor(m_paletteMatches)
                          : expandedGroup ? gridFor(expandedGroup->cells, expandedGroup->grid)
                            : gridFor(m_paletteMatches, SizeF(40., 41.));
        const double rowHeight = grid.height + grid.labelHeight;
        const double total = (uiCutoutsActive(painter)?m_paletteViewport.height()*.35:0.) + (filtered ? grid.rows(m_paletteMatches.size()) * rowHeight
                             : (groups.size() + personalVisible) * groupHeight + grid.rows(expandedCount) * rowHeight);
        m_paletteScroll = std::clamp(m_paletteScroll, 0., std::max(0., total - m_paletteViewport.height()));
        double y = m_paletteViewport.top() - m_paletteScroll;
        painter.save();
        painter.setClipRect(m_paletteViewport);
        const auto renderCells = [&](const auto& cells, bool personal, bool drawGrid) {
            const auto rows = grid.rows(cells.size());
            const auto firstRow = std::max(0, static_cast<int>((m_paletteViewport.top() - y) / rowHeight));
            const size_t moreIndex = rows * grid.columns - grid.moreColumns;
            const auto cellRect=[&](size_t index) {
                const auto original=grid.rect(index,y);
                const auto safe=uiFitRow(painter,RectF(5.,original.top(),grid.availableWidth,original.height()),std::min(26.,grid.availableWidth));
                if(!safe.isValid())return RectF{};
                const double ratio=safe.width()/grid.availableWidth;
                return RectF(safe.left()+(original.left()-5.)*ratio,original.top(),original.width()*ratio,original.height());
            };
            const auto paintCellBorder = [&](const RectF& rect) {
                if (drawGrid) {
                    const Color line("#DEE0E4");
                    painter.fillRect(RectF(rect.left(), rect.bottom() - 1., rect.width(), 1.), line);
                    painter.fillRect(RectF(rect.right() - 1., rect.top(), 1., rect.height()), line);
                }
            };
            // The More tile occupies the final whole grid columns. Fill
            // leftover cells before it instead of leaving a ragged gray row.
            for (size_t index = size_t(firstRow) * grid.columns; index < moreIndex; ++index) {
                const RectF rect = cellRect(index);
                if(!rect.isValid())continue;
                if (rect.top() >= m_paletteViewport.bottom()) {
                    break;
                }
                windowTheme::fill(painter, rect.adjusted(1., 1., -1., -1.), Color::WHITE, windowTheme::Shape::Compact);
                if (index >= cells.size()) {
                    paintCellBorder(rect);
                    continue;
                }
                const int argument = static_cast<int>(m_paletteHits.size());
                m_paletteHits.push_back({ cells[index], personal ? std::optional<size_t>(index) : std::nullopt });
                const auto name = uiMessage(cells[index]->name);
                m_buttons.push_back({ rect.intersected(m_paletteViewport), Action::PaletteApply, argument, name });
                const auto title = m_paletteEditing ? (personal ? String(u"− ") : String(u"+ ")) + name : name;
                const RectF iconRect(rect.x(), rect.y(), rect.width(), grid.height);
                const bool painted = ScorePalettes::paint(painter, *cells[index], iconRect);
                paintCellBorder(rect);
                if (painted && !m_paletteEditing) {
                    continue;
                }
                painter.save();
                painter.setClipRect(rect.intersected(m_paletteViewport));
                label(painter, painted ? RectF(rect.x() + 2., iconRect.bottom(), rect.width() - 4., grid.labelHeight)
                      : rect.adjusted(3., 0., -3., 0.), title, painted ? 10 : 12, ink, AlignCenter);
                painter.restore();
            }
            if (grid.moreColumns && rows) {
                const auto first = cellRect(moreIndex);
                const auto safe=uiFitRow(painter,RectF(5.,first.top(),grid.availableWidth,first.height()),26.);
                const RectF more=first.isValid()&&safe.isValid()?RectF(first.x(),first.y(),safe.right()-first.x(),first.height()):RectF{};
                if (more.intersects(m_paletteViewport)) {
                    windowTheme::fill(painter, more.adjusted(1.,1.,-1.,-1.), Color::WHITE);
                    paintCellBorder(more);
                    label(painter, more, uiText(u"More"), 12, ink, AlignCenter);
                    m_buttons.push_back({ more.intersected(m_paletteViewport), Action::PaletteMore, 0, uiText(u"More") });
                }
            }
            y += rows * rowHeight;
        };
        if (filtered) {
            if (m_paletteMatches.empty()) {
                label(painter, RectF(5., y, panel.width() - 5. - scrollRailInset, groupHeight), u"No matching elements", 13, ink);
            } else {
                renderCells(m_paletteMatches, false, true);
            }
        } else {
            for (size_t index = personalVisible ? 0 : 1; index <= groups.size() && y < m_paletteViewport.bottom(); ++index) {
                const auto& group = index == 0 ? library.personal() : *groups[index - 1];
                const auto header=uiFitRow(painter,RectF(5., y, panel.width()-5.-scrollRailInset,groupHeight-2.),60.);
                if (header.isValid() && header.bottom() >= m_paletteViewport.top()) {
                    drawEditorIcon(painter, RectF(header.left()-1., y, 21., groupHeight), expanded == index ? Icon::SMALL_ARROW_DOWN : Icon::SMALL_ARROW_RIGHT, true);
                    const auto title = uiMessage(String(group.name));
                    Font font(u"Studio UI", Font::Type::Text);
                    font.setPointSizeF(13. * 72. / draw::DPI);
                    font.setBold(true);
                    painter.setFont(font);
                    painter.setPen(Pen(ink));
                    painter.save();
                    painter.setClipRect(header.intersected(m_paletteViewport));
                    painter.drawText(header.adjusted(25., 0., -3., 0.), AlignVCenter, title);
                    painter.restore();
                    m_buttons.push_back({ header.intersected(m_paletteViewport), Action::PaletteGroup, int(index), title, expanded == index });
                }
                y += groupHeight;
                if (expanded == index) {
                    renderCells(group.cells, index == 0, index == 0 || group.drawGrid);
                }
            }
        }
        painter.restore();
        drawListScrollBar(painter, m_paletteViewport, total, m_paletteScroll, &m_buttons);
    }

    void applyPaletteCell(const ScorePalettes::CellPtr& cell)
    {
        if (cell && m_score.hasSelection()) {
            stopAudio();
            if (!m_score.applyPaletteElement(*cell->element)) {
                m_notice = u"This element cannot be applied to the selection";
            }
        }
    }

    double basePageScale() const
    {
        if (m_reader && !m_readerLayout.pages.empty()) {
            return readerFitScale(m_scoreCanvas, m_readerLayout.pages.front().size(), m_readerAxis);
        }
#ifdef MUSE_LINUX_UI
        return linux_ui::displayDpi() / (mu::engraving::DPI * m_density);
#else
        const double width = m_score.paperSize().width();
        return width > 0. ? std::min(1., std::max(1., m_scoreCanvas.width() - 2. * scoreMarginX()) / width) : 1.;
#endif
    }

    double pageScale() const
    {
        return basePageScale() * m_zoom;
    }

    bool pagedView() const
    {
        return m_score.layoutMode() == LayoutMode::PAGE;
    }

    RectF pageDocumentBounds(size_t page) const
    {
        if (m_reader && page < m_readerLayout.pages.size()) return m_readerLayout.pages[page];
        return pagedView() ? m_score.pageCanvasBounds(page) : RectF(PointF(), m_score.pageSize(page));
    }

    RectF scoreDocumentBounds() const
    {
        if (!m_score.pageCount()) return {};
        if (m_reader) return m_readerLayout.document;
        if (pagedView()) {
            return m_score.pageCanvasBounds(0).united(m_score.pageCanvasBounds(m_score.pageCount() - 1));
        }
        return pageDocumentBounds(m_page);
    }

    double scoreMarginX() const { return m_reader ? readerMargin : m_scoreCanvas.width() >= 850. ? 42. : pageMargin; }

    RectF scorePanViewport() const
    {
        // The viewport is never resized by the IME. It is translated by
        // one shared transform after the ordinary score layout.
        return m_scoreCanvas;
    }

    PointF minimumScorePan(double scale) const
    {
        return scoreMinimumPan(scorePanViewport(), scoreDocumentBounds(), scale,
                               scoreMarginX(), m_reader ? readerMargin : pageMargin);
    }

    PointF scoreOrigin(double scale) const
    {
        const auto document = scoreDocumentBounds();
        if (m_reader) return readerOrigin(m_scoreCanvas, document, scale, m_readerAxis);
        return scoreViewportOrigin(scorePanViewport(), document, scale, scoreMarginX(), pageMargin,
                                   true, pagedView() || m_publish);
    }

    PointF pageOffset(size_t page, double scale) const
    {
        return scoreOrigin(scale) + m_pan + pageDocumentBounds(page).topLeft() * scale;
    }

    RectF documentViewport(double scale) const
    {
        return m_scoreCanvas.translated(-scoreOrigin(scale) - m_pan).scaled(SizeF(1. / scale, 1. / scale));
    }

    void clampPan()
    {
        if (!m_scoreCanvas.isValid() || !m_score.pageCount()) {
            return;
        }
        m_pan = clampScorePan(m_pan, minimumScorePan(pageScale()));
    }

    void setCurrentPage(size_t page)
    {
        if (page == m_page) {
            return;
        }
        m_page = page;
        if (panelOpen(Panel::Navigator)) {
            m_pageNavigator.reveal(page);
        }
    }

    void navigateTo(size_t page, std::optional<PointF> local = std::nullopt)
    {
        if (page >= m_score.pageCount()) {
            return;
        }
        setCurrentPage(page);
        m_updateVisiblePage = false;
        const double scale = pageScale();
        const auto pageStart = pageDocumentBounds(page).topLeft();
        m_pan = local ? scorePanForAnchor(m_scoreCanvas.center(), scoreOrigin(scale), pageStart + *local, scale)
                      : (scoreDocumentBounds().topLeft() - pageStart) * scale;
        clampPan();
    }

    size_t firstPageAt(const PointF& documentPoint) const
    {
        if (m_reader) return m_readerLayout.firstAt(documentPoint);
        if (!pagedView()) {
            return m_page;
        }
        const bool vertical = m_score.pageCanvasBounds(m_score.pageCount() - 1).top() > 0.;
        size_t first = 0;
        size_t end = m_score.pageCount();
        while (first < end) {
            const size_t middle = first + (end - first) / 2;
            const RectF bounds = m_score.pageCanvasBounds(middle);
            if (vertical ? bounds.bottom() <= documentPoint.y() : bounds.right() <= documentPoint.x()) {
                first = middle + 1;
            } else {
                end = middle;
            }
        }
        return first;
    }

    std::optional<size_t> pageAt(const PointF& point) const
    {
        if (!m_score.pageCount() || !m_scoreCanvas.contains(point)) {
            return {};
        }
        const double scale = pageScale();
        const auto documentPoint = scoreDocumentPoint(point, scoreOrigin(scale), m_pan, scale);
        const size_t page = firstPageAt(documentPoint);
        if (page < m_score.pageCount() && pageDocumentBounds(page).contains(documentPoint)) {
            return page;
        }
        return {};
    }

    static constexpr size_t maxWallpaperBytes = 16 * 1024 * 1024;
    std::filesystem::path wallpaperDirectory() const
    {
        return std::filesystem::path(m_activity->internalDataPath) / "custom-wallpapers";
    }

    void pruneCustomWallpapers(bool includeOriginal)
    {
        std::set<std::string> keep;
        auto remember = [&](const InterfacePreferences& prefs) {
            if (validWallpaperName(prefs.paper.customWallpaper)) keep.insert(prefs.paper.customWallpaper);
            for (const auto& fill : prefs.backgrounds)
                if (validWallpaperName(fill.customWallpaper)) keep.insert(fill.customWallpaper);
        };
        remember(m_preferences);
        if (includeOriginal) remember(m_originalPreferences);
        std::error_code ec;
        for (std::filesystem::directory_iterator it(wallpaperDirectory(), ec), end; !ec && it != end; it.increment(ec)) {
            const auto name = it->path().filename().string();
            if (validWallpaperName(name) && !keep.count(name)) {
                std::error_code ignored;
                std::filesystem::remove(it->path(), ignored);
                m_customWallpapers.erase(name);
            }
        }
    }

    bool importWallpaper(const ByteArray& bytes, int target)
    {
        if (target < 0 || target > 1 || bytes.empty() || bytes.size() > maxWallpaperBytes) return false;
        const auto decoded = decodeRasterImage(bytes, 4096);
        if (decoded.rgba.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(wallpaperDirectory(), ec);
        if (ec) return false;
        auto name = (wallpaperDirectory() / "wallpaper-XXXXXX").string();
        const int fd = mkstemp(name.data());
        if (fd < 0) return false;
        FILE* output = fdopen(fd, "wb");
        if (!output) { close(fd); unlink(name.c_str()); return false; }
        const bool written = std::fwrite(bytes.constData(), 1, bytes.size(), output) == bytes.size();
        const bool closed = std::fclose(output) == 0;
        if (!written || !closed) { unlink(name.c_str()); return false; }
        auto& fill = m_preferences.fill(target != 0);
        fill.customWallpaper = std::filesystem::path(name).filename().string();
        fill.useImage = true;
        pruneCustomWallpapers(true);
        return true;
    }

    const Pixmap* wallpaper(const CanvasFill& fill)
    {
        if (!fill.useImage || size_t(fill.wallpaper) >= wallpaperFiles.size()) return nullptr;
        if (validWallpaperName(fill.customWallpaper)) {
            auto [it, inserted] = m_customWallpapers.try_emplace(fill.customWallpaper);
            if (inserted) {
                const auto path = wallpaperDirectory() / fill.customWallpaper;
                std::error_code ec;
                const auto count = std::filesystem::file_size(path, ec);
                if (!ec && count > 0 && count <= maxWallpaperBytes) {
                    ByteArray bytes(static_cast<size_t>(count));
                    std::ifstream stream(path, std::ios::binary);
                    if (stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
                        const auto size = rasterImageSize(bytes);
                        if (size.width() > 0 && size.height() > 0 && size.width() <= 4096 && size.height() <= 4096)
                            it->second.emplace(bytes, size);
                    }
                }
            }
            if (it->second && !it->second->isNull()) return &*it->second;
        }
        auto& cached = m_wallpapers[fill.wallpaper];
        if (!cached) {
            const auto bytes = readAsset(m_activity->assetManager, std::string("wallpapers/") + wallpaperFiles[fill.wallpaper]);
            cached.emplace(bytes, bytes.empty() ? Size() : rasterImageSize(bytes));
        }
        return cached->isNull() || cached->width() <= 0 || cached->height() <= 0 ? nullptr : &*cached;
    }

    ScorePaper scorePaper()
    {
        if (m_publish) return { Color::WHITE, nullptr, false, true };
        if (m_preferences.shouldInvertScore()) {
            return { Color::BLACK, nullptr, true };
        }
        const auto& fill = m_preferences.paper;
        return { fill.useImage ? Color::WHITE : fill.color(), wallpaper(fill), false };
    }

    std::vector<VisiblePage> prepareScoreViewport(const ScorePaper& paper)
    {
        if (!m_score.pageCount() || !m_scoreCanvas.isValid()) {
            return {};
        }
        m_page = std::min(m_page, m_score.pageCount() - 1);
        if (m_reader) {
            if (followPlaybackCamera(m_followPlayback, m_audio.playing() && bool(m_playbackCursor),
                                     m_readerFollow, m_scrolling || m_pinching || bool(m_pendingSounds))) {
                revealCursor(m_playbackCursor->page, m_playbackCursor->rect);
            }
        } else if (const auto text = m_score.scoreTextPosition()) {
            if(!m_inlineImeRestored||m_frameImeOcclusion>0.)revealCursor(text->page,text->caret);
        } else if (followPlaybackCamera(m_followPlayback, bool(m_playbackCursor), true,
                                        m_scrolling || m_pinching || m_partsOpen || m_catalog.isOpen() || bool(m_pendingDocument)
                                        || m_exportOpen || m_viewModeMenu || bool(m_measureEntry) || m_zoomOptions)) {
            revealCursor(m_playbackCursor->page, m_playbackCursor->rect);
        } else if (!m_playbackCursor && std::exchange(m_followInput, false)) {
            if (const auto cursor = m_score.noteInputCursor()) {
                revealCursor(cursor->page, cursor->rect);
            }
        }
        clampPan();
        const double scale = pageScale();
        const auto viewport = documentViewport(scale);
        const auto end = pagedView() ? m_score.pageCount() : m_page + 1;
        std::vector<VisiblePage> pages;
        for (size_t index = firstPageAt(viewport.topLeft()); index < end; ++index) {
            const auto bounds = pageDocumentBounds(index);
            if (bounds.left() >= viewport.right() || bounds.top() >= viewport.bottom()) {
                break;
            }
            const auto clip = viewport.intersected(bounds);
            if (clip.isValid()) {
                pages.push_back({ index, pageOffset(index, scale), clip.translated(-bounds.topLeft()) });
            }
        }
        if (std::exchange(m_updateVisiblePage, false) && !pages.empty()) {
            const auto largest = std::max_element(pages.begin(), pages.end(), [](const auto& first, const auto& second) {
                return first.clip.width() * first.clip.height() < second.clip.width() * second.clip.height();
            });
            setCurrentPage(largest->index);
        }
        if (pages.empty() || (m_scoreDrag && m_dragging)) {
            return pages;
        }
        // A new note invalidates the page revision. During a live input
        // frame draw the actual visible crop directly (same paintPage path
        // already used by dragging and cache fallback) instead of rendering
        // a 1.65x padded FBO crop and immediately sampling it once. A later
        // unchanged frame rebuilds the ordinary cache for pan/animation.
        const auto* input=m_score.inputState();
        if (input && input->noteEntryMode()) {
            if (m_lastNoteInputPaint != m_score.paintRevision()) {
                m_lastNoteInputPaint = m_score.paintRevision();
                return pages;
            }
        } else {
            m_lastNoteInputPaint.reset();
        }
        // Keep the old two 2048² targets' total budget. Reserve visible pixels
        // for each page before spending the remainder on scroll margins.
        constexpr size_t totalPixels = 2 * 2048 * 2048;
        std::array<size_t, std::tuple_size_v<decltype(m_pageCaches)>> budgets {};
        const double densityScale = scale * m_density;
        size_t remaining = totalPixels;
        size_t active = 0;
        for (const auto& page : pages) {
            auto& slot = budgets[page.index % budgets.size()];
            const double pixels = std::ceil(page.clip.width() * densityScale) * std::ceil(page.clip.height() * densityScale);
            if (!slot && pixels > 0 && pixels <= remaining) {
                slot = static_cast<size_t>(pixels);
                remaining -= slot;
                ++active;
            }
        }
        for (size_t i = 0; i < budgets.size(); ++i) {
            if (budgets[i]) {
                budgets[i] += remaining / active;
            }
            if (m_pageCaches[i].pixels() > budgets[i]) {
                m_pageCaches[i].release();
            }
        }
        for (auto& page : pages) {
            const size_t slot = page.index % budgets.size();
            // Never overwrite a texture already referenced by this frame.
            const size_t budget = std::exchange(budgets[slot], 0);
            auto& cache = m_pageCaches[slot];
            if (budget && cache.prepare(m_provider, m_score, page.index, page.clip, densityScale, m_pinching, budget, paper)) {
                page.cache = &cache;
            }
        }
        return pages;
    }

    void revealCursor(size_t page, const RectF& rect, double visibleHeight = 1.)
    {
        if (page >= m_score.pageCount()) {
            return;
        }
        if (pagedView()) {
            setCurrentPage(page);
            m_updateVisiblePage = false;
        } else if (page != m_page) {
            navigateTo(page);
        }
        const double scale = pageScale();
        const PointF origin = pageOffset(page, scale);
        const double margin = std::min({ pageMargin, m_scoreCanvas.width() / 4., visibleHeight * m_scoreCanvas.height() / 4. });
        const double visibleBottom = m_scoreCanvas.top() + visibleHeight * m_scoreCanvas.height();
        const double x = origin.x() + rect.center().x() * scale;
        m_pan.setX(m_pan.x() + std::clamp(x, m_scoreCanvas.left() + margin, m_scoreCanvas.right() - margin) - x);
        const double top = origin.y() + rect.top() * scale;
        const double bottom = origin.y() + rect.bottom() * scale;
        if (top < m_scoreCanvas.top() + margin) {
            m_pan.setY(m_pan.y() + m_scoreCanvas.top() + margin - top);
        } else if (bottom > visibleBottom - margin) {
            const double shift = std::min(top - m_scoreCanvas.top() - margin, bottom - visibleBottom + margin);
            m_pan.setY(m_pan.y() - shift);
        }
    }

    void startScoreLens(size_t page, const PointF& point, double delay = 220.)
    {
        const double now = windowClock();
        m_scoreLens = ScoreLens { page, point, point, now + delay, now };
        requestFrame();
    }

    void moveScoreLens(const PointF& point, bool showNow)
    {
        if (m_scoreLens) {
            m_scoreLens->target = point;
            if (showNow) {
                m_scoreLens->showAfter = std::min(m_scoreLens->showAfter, windowClock());
            }
        }
    }

    void cancelScoreGesture()
    {
        m_score.finishSelectionDrag(false);
        m_scoreDrag.reset();
        m_scoreTouchDrag.cancel();
        m_scoreLens.reset();
        m_inlineDrag = false;
        if (m_palettePress || m_paletteDrop) {
            m_palettePress.reset();
            m_paletteDrop.reset();
            m_palettePreview.reset();
            m_scrollPanel.reset();
            m_deck.cancel();
        }
    }

    void beginScoreDrag(const PointF& point, bool touch, bool previewOnly = false)
    {
        const auto page = pageAt(point);
        if (!page) {
            return;
        }
        const double scale = pageScale();
        const PointF origin = (point - pageOffset(*page, scale)) * (1. / scale);
        auto grips = m_score.selectionGrips(*page);
        auto bounds = m_score.draggableSelection(*page);
        const double radius = (touch ? 8. : 4.) / scale;
        const auto nearestGrip = [&](const auto& handles) {
            return std::min_element(handles.begin(), handles.end(), [&](const PointF& lhs, const PointF& rhs) {
                return std::hypot(lhs.x() - origin.x(), lhs.y() - origin.y()) < std::hypot(rhs.x() - origin.x(), rhs.y() - origin.y());
            });
        };
        const auto atGrip = [&](auto hit) {
            return hit != grips.end() && std::hypot(hit->x() - origin.x(), hit->y() - origin.y()) <= (touch ? 12. : 8.) / scale;
        };
        auto hit = nearestGrip(grips);
        const bool hitsSelection = atGrip(hit) || (bounds.isValid() && bounds.padded(radius).contains(origin));
        if (previewOnly) {
            // Do not change selection/undo on finger-down: this may be a scroll.
            // The lens appears when the hold delay expires as a readiness cue.
            if (hitsSelection || m_score.canSelectDraggableItem(*page, origin, radius)) {
                startScoreLens(*page, point, ScoreTouchDragGate::holdMilliseconds);
            }
            return;
        }
        if (!hitsSelection) {
            if (!m_score.selectDraggableItem(*page, origin, radius)) {
                return;
            }
            grips = m_score.selectionGrips(*page);
            bounds = m_score.draggableSelection(*page);
            hit = nearestGrip(grips);
            m_timelineAnchor.reset();
            requestFrame();
        }
        if (atGrip(hit)) {
            m_scoreDrag = ScoreDrag { *page, origin, {}, scale, static_cast<size_t>(hit - grips.begin()) };
        } else if (bounds.isValid()) {
            m_scoreDrag = ScoreDrag { *page, origin, {}, scale, std::nullopt };
        }
        if (touch && m_scoreDrag) {
            if (m_scoreLens) {
                moveScoreLens(point, true);
            } else {
                startScoreLens(*page, point, 0.);
            }
        }
    }

    // The hit radius and coordinate conversion are shared by the preview and the actual drop.
    static constexpr double paletteDropRadius = 14.;

    struct PaletteDropTarget {
        size_t page;
        PointF local;
        std::optional<RectF> item;
    };

    std::optional<PaletteDropTarget> paletteTargetAt(const PointF& point) const
    {
        const auto page = pageAt(point);
        if (!page || visiblePanelAt(point)) {
            return std::nullopt;
        }
        const double scale = pageScale();
        const PointF local = (point - pageOffset(*page, scale)) * (1. / scale);
        return PaletteDropTarget { *page, local, m_score.itemBoundsAt(*page, local, paletteDropRadius / scale) };
    }

    static void paintPaletteTarget(Painter& painter, const PaletteDropTarget& target, double scale, bool crosshair)
    {
        painter.save();
        const Color color(target.item ? "#0065BF" : "#737B87");
        painter.setPen(Pen(color, 1.5 / scale));
        painter.setBrush(BrushStyle::NoBrush);
        if (target.item) {
            windowTheme::outline(painter, target.item->padded(2. / scale), color, 1.5 / scale, 2. / scale);
        }
        if (crosshair) {
            // Four short strokes leave the exact point visible in the magnified staff.
            const auto& p = target.local;
            const double gap = 2. / scale;
            const double length = 9. / scale;
            painter.drawLine(p.x() - length, p.y(), p.x() - gap, p.y());
            painter.drawLine(p.x() + gap, p.y(), p.x() + length, p.y());
            painter.drawLine(p.x(), p.y() - length, p.x(), p.y() - gap);
            painter.drawLine(p.x(), p.y() + gap, p.x(), p.y() + length);
        }
        painter.restore();
    }

    void renderPaletteDrag(Painter& painter, const RectF& screen)
    {
        if (!m_paletteDrop || !m_palettePress || m_home) return;
        // A valid drop is already engraved by renderScore() on the isolated
        // scratch score. Only the free/invalid part of the gesture needs a
        // pointer ghost. No card, item title or palette index follows it.
        if (m_palettePreview.score()) return;
        painter.save();
        painter.setClipRect(screen);
        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        ScorePalettes::paintDragGhost(painter, *m_palettePress, *m_paletteDrop);
        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
        painter.restore();
    }

    void renderScoreLens(Painter& painter, const RectF& screen, double now)
    {
        if (!m_scoreLens || m_home || m_scoreLens->page >= m_score.pageCount() || m_menu != Menu::None) {
            return;
        }
        auto& lens = *m_scoreLens;
        const bool paletteDrag = m_paletteDrop && m_palettePress;
        // Palette placement needs a precise live sample; don't interpolate the source away from the finger.
        const auto paletteTarget = paletteDrag ? paletteTargetAt(*m_paletteDrop) : std::nullopt;
        if (paletteDrag) {
            if (!paletteTarget) {
                return;
            }
            lens.page = paletteTarget->page;
            lens.target = lens.position = *m_paletteDrop;
            lens.expansion = 1.;
        }
        if (now < lens.showAfter) {
            requestFrame(m_deck.reducedMotion()?uint32_t(std::ceil(lens.showAfter-now)):0);
            return;
        }
        const double elapsed = std::clamp(now - lens.lastFrame, 0., 32.);
        lens.lastFrame = now;
        const double blend = m_deck.reducedMotion() ? 1. : 1. - std::exp(-elapsed / 28.);
        lens.position += (lens.target - lens.position) * blend;
        lens.expansion += (1. - lens.expansion) * blend;
        if (lens.expansion < .99 || (lens.target - lens.position).manhattanLength() > .25) {
            requestFrame();
        }

        const double expansion = .8 + .2 * lens.expansion;
        const SizeF size(std::min(paletteDrag ? 174. : 154., screen.width() - 12.) * expansion,
                         std::min(paletteDrag ? 104. : 86., screen.height() / 3.) * expansion);
        if (size.width() <= 0. || size.height() <= 0.) {
            return;
        }
        const auto* preview = paletteDrag ? m_palettePreview.score() : nullptr;
        const auto placement = preview ? m_palettePreview.placement() : std::nullopt;
        const double scale = pageScale();
        double x = std::clamp(lens.position.x() - size.width() / 2., 6., screen.right() - size.width() - 6.);
        const double above = lens.position.y() - size.height() - 29.;
        const double below = lens.position.y() + 29.;
        double y = std::clamp(above >= 6. ? above : below, 6., screen.bottom() - size.height() - 6.);
        // Dynamics, articulations and lines can be engraved above/below the
        // touched note. Do not cover their live placement with the loupe.
        if (placement && placement->page < m_score.pageCount()) {
            const PointF placed = pageOffset(placement->page, scale) + placement->center * scale;
            const RectF protectedArea(placed.x() - 15., placed.y() - 15., 30., 30.);
            if (RectF(PointF(x,y), size).intersects(protectedArea)) {
                const double alternate = std::clamp(y < lens.position.y() ? below : above, 6., screen.bottom() - size.height() - 6.);
                if (!RectF(PointF(x,alternate), size).intersects(protectedArea)) y = alternate;
                else {
                    for (const double side : { placed.x() + 26., placed.x() - size.width() - 26. }) {
                        const double candidate = std::clamp(side, 6., screen.right() - size.width() - 6.);
                        if (!RectF(PointF(candidate,y),size).intersects(protectedArea)) { x = candidate; break; }
                    }
                }
            }
        }
        const RectF lensRect(PointF(x, y), size);
        const auto window = lensRect.adjusted(5., 5., -5., -5.);
        if (!window.isValid()) {
            return;
        }
        painter.save();
        windowTheme::frame(painter, lensRect);
        painter.setClipRect(window);

        m_provider->setInterfaceTheme(InterfaceTheme::Light);
        const auto paper = scorePaper();
        painter.fillRect(window, paper.color);
        const size_t samplePage = placement ? placement->page : lens.page;
        const auto sample = placement ? placement->center
                            : (lens.position - pageOffset(lens.page, scale)) * (1. / scale);
        const double zoom = scale * 2.;
        painter.translate(window.center() - sample * zoom);
        painter.scale(zoom, zoom);
        const auto visible = RectF(sample - PointF(window.width(), window.height()) * (.5 / zoom), window.size() * (1. / zoom));
        (preview ? *preview : m_score).paintPage(painter, samplePage, visible, paper);
        if (paletteTarget && !preview) {
            paintPaletteTarget(painter, PaletteDropTarget { paletteTarget->page, paletteTarget->local, std::nullopt }, zoom, true);
            // The same glyph and logical scaling as the pointer overlay, now
            // magnified along with the score even when a drop is rejected.
            ScorePalettes::paintDragGhost(painter, *m_palettePress, paletteTarget->local, 1. / scale);
        }
        if (const auto text = m_score.scoreTextPosition(); text && text->page == lens.page) {
            const auto& caret = text->caret;
            painter.fillRect(RectF(caret.x(), caret.y(), 1.6 / zoom, caret.height()), Color("#0065BF"));
        }
        m_provider->setInterfaceTheme(m_preferences.theme, m_preferences.accent);
        painter.restore();
    }

    void renderScore(Painter& painter, const std::vector<VisiblePage>& pages, const ScorePaper& paper)
    {
        if (!m_score.pageCount()) {
            label(painter, m_scoreCanvas.adjusted(14, 14, -14, -14), m_error, 16, Color("#28384B"), AlignCenter);
            return;
        }
        const double scale = pageScale();
        painter.save();
        painter.setClipRect(m_scoreCanvas);
        const auto* preview = m_paletteDrop && m_palettePress ? m_palettePreview.score() : nullptr;
        const auto inputCursor = m_playbackCursor || preview || m_reader ? std::nullopt : m_score.noteInputCursor();
        const auto text = m_score.scoreTextPosition();
        for (const auto& page : pages) {
            if (preview && page.index >= preview->pageCount()) continue;
            painter.save();
            const auto sheet = (preview ? *preview : m_score).pageSize(page.index);
            const RectF visualPaper(page.origin,sheet*scale);
            const double radius=windowTheme::scorePaperRadius(visualPaper,m_preferences.roundScorePages&&(m_reader||m_publish||pagedView()));
            const bool cornerVisible=windowTheme::visibleRoundedCorner(visualPaper,m_scoreCanvas,radius);
            const auto frameColor=Color(paper.invert?"#454545":"#C0C9D6");
            if(cornerVisible){
                windowTheme::fillRadius(painter,visualPaper.padded(1.),frameColor,radius+1.);
                // Clip only the on-screen sheet compositor, including cached
                // raster pages and selection/cursor overlays. Printed pages
                // and score geometry never see this visual mask.
                m_provider->setRoundedClipRect(visualPaper,radius);
            }else painter.fillRect(visualPaper.padded(1.),frameColor);
            painter.translate(page.origin);
            painter.scale(scale, scale);
            if (preview) {
                preview->paintPage(painter, page.index, page.clip, paper);
            } else if (page.cache) {
                page.cache->paint(*m_provider);
            } else {
                m_score.paintPage(painter, page.index, page.clip, paper);
            }
            if (!m_publish && !preview && !m_reader) m_score.drawSelectionRange(painter, page.index, scale);
            if (!preview && m_playbackCursor && m_playbackCursor->page == page.index) {
                const RectF& line = m_playbackCursor->rect;
                painter.fillRect(RectF(line.x(), line.y(), std::max(line.width(), 1.5 / scale), line.height()), Color(59, 132, 227, 178));
            } else if (inputCursor && inputCursor->page == page.index) {
                constexpr Color colors[] { Color(0, 101, 191), Color(0, 127, 0), Color(197, 63, 0), Color(195, 25, 137) };
                auto color = colors[std::min(inputCursor->voice, std::size(colors) - 1)];
                color.setAlpha(50);
                painter.fillRect(inputCursor->rect, color);
                color.setAlpha(170);
                const auto& rect = inputCursor->rect;
                painter.fillRect(RectF(rect.left(), rect.top(), 1.5 / scale, rect.height()), color);
            }
            if (text && text->page == page.index) {
                const auto& caret = text->caret;
                painter.fillRect(RectF(caret.x(), caret.y(), 1.6 / scale, caret.height()), Color("#0065BF"));
            }
            if (!preview && !m_reader && m_editEnabled && m_selectionMode == SelectionMode::Single && !(m_score.inputState() && m_score.inputState()->noteEntryMode())) {
                for (const auto& point : m_score.selectionGrips(page.index)) {
                    const double size = 7. / scale;
                    windowTheme::fill(painter, RectF(point.x() - size / 2., point.y() - size / 2., size, size), Color("#0065BF"), windowTheme::Shape::Compact);
                }
            }
            painter.restore();
        }
        painter.restore();
    }

    void setZoom(double value, const PointF& anchor)
    {
        const double oldScale = pageScale();
        const PointF local = scoreDocumentPoint(anchor, scoreOrigin(oldScale), m_pan, oldScale);
#ifdef MUSE_LINUX_UI
        m_zoom = std::clamp(value, .05, 16.);
#else
        m_zoom = std::clamp(value, .15, 4.);
#endif
        const double scale = pageScale();
        m_pan = scorePanForAnchor(anchor, scoreOrigin(scale), local, scale);
        m_updateVisiblePage = true;
        clampPan();
    }

    void panScore(const PointF& delta)
    {
        m_pan += delta;
        m_updateVisiblePage = true;
        clampPan();
    }

    void scrollScore(const PointF& anchor, double horizontal, double vertical, int modifiers)
    {
        if (modifiers & AMETA_CTRL_ON) {
            const double steps = std::copysign(std::hypot(horizontal, vertical), vertical - horizontal);
            setZoom(m_zoom * std::exp2(steps / m_preferences.zoomPrecision), anchor);
            return;
        }
        const double dx = -horizontal * std::max(2., m_scoreCanvas.width() / 10.);
        const double dy = vertical * std::max(2., m_scoreCanvas.height() / 10.);
        if (modifiers & AMETA_SHIFT_ON) {
            panScore(PointF(std::copysign(std::hypot(dx, dy), dx + dy), 0.));
        } else if (m_score.layoutMode() == LayoutMode::LINE || m_score.layoutMode() == LayoutMode::HORIZONTAL_FIXED) {
            panScore(PointF(horizontal == 0. ? dy : dx, 0.));
        } else {
            panScore(PointF(dx, dy));
        }
    }

    void moveScoreScreen(int direction)
    {
        constexpr double step = .8;
        const double dx = m_scoreCanvas.width() * step * direction;
        const double dy = m_scoreCanvas.height() * step * direction;
        const auto mode = m_score.layoutMode();
        const auto minimum = minimumScorePan(pageScale());
        const double bottom = minimum.y();
        if (mode == LayoutMode::LINE || mode == LayoutMode::HORIZONTAL_FIXED) {
            panScore(PointF(dx, 0.));
        } else if (pagedView() && direction > 0 && m_pan.y() >= 0. && m_pan.x() < 0.) {
            panScore(PointF(dx, bottom - m_pan.y()));
        } else if (pagedView() && direction < 0 && m_pan.y() <= bottom
                   && m_pan.x() > minimum.x()) {
            panScore(PointF(dx, -m_pan.y()));
        } else {
            panScore(PointF(0., dy));
        }
    }

    void moveScorePage(int direction)
    {
        if (!pagedView()) {
            moveScoreScreen(-direction);
            return;
        }
        const size_t target = direction < 0 ? m_page - (m_page > 0) : std::min(m_page + 1, m_score.pageCount() - 1);
        if (target != m_page) {
            const auto distance = pageDocumentBounds(target).topLeft() - pageDocumentBounds(m_page).topLeft();
            m_pan -= distance * pageScale();
            setCurrentPage(target);
            clampPan();
        }
    }

    void discardOutput(const DocumentDestination& destination)
    {
        discardDocument(m_activity->env, m_activity->clazz, destination);
    }

    bool requestFile(FileRequest request, DocumentPicker picker, const char* mime = nullptr, std::u16string_view title = {})
    {
        if (m_filePicker) {
            return false;
        }
        m_filePicker = request;
        if (!showDocumentPicker(m_activity, picker, static_cast<int>(request), mime, title)) {
            m_filePicker.reset();
#ifdef MUSE_LINUX_UI
            m_notice = u"The file picker is unavailable. Check that Zenity is installed.";
#else
            m_notice = u"Android’s file picker is unavailable";
#endif
            return false;
        }
        return true;
    }

    ByteArray readPickedFile(const std::string& uriText, std::string& origin, size_t limit = maxRecentScoreSize)
    {
#ifdef MUSE_LINUX_UI
        origin = RecentScores::importedId(uriText);
        return linux_ui::readFile(uriText, limit);
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto uri = frame.ready() ? parseDocumentUri(env, uriText) : nullptr;
        const auto resolver = uri && !env->ExceptionCheck() ? contentResolver(m_activity) : nullptr;
        return readScoreUri(env, resolver, uri, origin, limit);
#endif
    }

    void openPickedScore(const std::string& uriText)
    {
        std::string origin;
        auto contents = readPickedFile(uriText, origin);
        if (contents.empty()) {
            m_notice = u"Could not read the selected score";
            return;
        }
        if (isMidiFile(contents)) {
            beginMidi({ { origin, {} }, std::move(contents), uriText });
            return;
        }
        m_recentDocument = RecentDocument { { std::move(origin), {} }, std::move(contents), uriText };
        openDocument(Action::OpenScore);
    }

    ByteArray projectBytes(bool thumbnail) const
    {
        if (!m_mixerDirty) {
            return m_score.saveScore(thumbnail);
        }
        return m_score.saveScore(thumbnail, writeProjectMixer(m_mixerSettings));
    }

    void markProjectSaved(const ByteArray& archive)
    {
        m_score.markSaved(archive);
        m_mixerDirty = false;
    }

    bool documentDirty() const
    {
        return m_restored || m_mixerDirty || m_score.hasUnsavedChanges();
    }

    void clearRecovery()
    {
        m_checkpointRevision.reset();
        if (!m_recoveryId.empty()) {
            m_recovery.removeLibraryScore(m_recoveryId);
            m_recoveryId.clear();
        }
        m_restored = false;
    }

    void checkpoint()
    {
        if (!documentDirty()) {
            clearRecovery();
            return;
        }
        const auto revision = std::make_pair(m_score.paintRevision(), m_score.historyIndex());
        if (!m_recoveryId.empty() && m_checkpointRevision == revision) {
            return;
        }
        const auto id = m_recovery.remember(projectBytes(false), m_score.title(), m_recoveryId);
        if (!id.empty()) {
            m_recoveryId = id;
            m_checkpointRevision = revision;
        } else {
            m_notice = u"Could not create a recovery copy";
        }
    }

    void scheduleRecovery()
    {
        if (!m_recoveryId.empty() && !documentDirty()) {
            clearRecovery();
        }
        if (m_paused || m_recoveryFrame || !documentDirty()) {
            return;
        }
        if (auto* choreographer = AChoreographer_getInstance()) {
            m_recoveryFrame = new FrameRequest { this };
            AChoreographer_postFrameCallbackDelayed64(choreographer, [](int64_t, void* data) {
                std::unique_ptr<FrameRequest> request(static_cast<FrameRequest*>(data));
                if (auto* owner = request->activity) {
                    owner->m_recoveryFrame = nullptr;
                    if (!owner->m_audio.active() && !owner->m_score.scoreTextActive() && !owner->m_scoreDrag) {
                        owner->checkpoint();
                    }
                    owner->scheduleRecovery();
                }
            }, m_recoveryFrame, 1000 * (m_preferencesOpen ? m_originalPreferences : m_preferences).recoverySeconds);
        }
    }

    void setOriginal(const std::string& uri, const ByteArray& bytes)
    {
        m_originalUri.clear();
        m_originalBytes.clear();
        m_originalXml = false;
        if (uri.empty() || bytes.empty()) {
            return;
        }
        if (!m_score.openedNativeArchive()) {
            XmlStreamReader xml(bytes);
            if (!xml.readNextStartElement() || xml.name() != "museScore") {
                return;
            }
            m_originalXml = true;
        }
        if (m_score.needsFormatUpgrade()) {
            m_notice = u"Older score. Save as a new MSCZ file.";
        }
        m_originalUri = uri;
        m_originalBytes = bytes;
    }

    bool requiresSaveAs() const
    {
        return m_score.needsFormatUpgrade() || m_originalUri.empty() || (m_originalXml && m_mixerDirty);
    }

    bool overwriteOriginal()
    {
        if (m_score.needsFormatUpgrade()) {
            m_notice = u"Older score. Save as a new MSCZ file.";
            return false;
        }
        std::string origin;
        if (m_originalUri.empty() || (m_originalXml && m_mixerDirty) || readPickedFile(m_originalUri, origin) != m_originalBytes) {
            m_notice = u"Original changed or unavailable. Use Save As.";
            return false;
        }
        const auto archive = projectBytes(true);
        ByteArray payload = archive;
        if (m_originalXml && !archive.empty()) {
            ByteArray compressed = archive;
            io::Buffer buffer(&compressed);
            MscReader::Params params;
            params.device = &buffer;
            MscReader reader(params);
            const auto xml = reader.open() ? reader.readScoreFile() : ByteArray();
            payload = xml;
        }
        if (payload.empty()) {
            m_notice = u"Could not save the score";
            return false;
        }
        if (payload != m_originalBytes) {
            const auto id = m_backups.remember(m_originalBytes, m_score.title(), origin);
            if (id.empty()) {
                m_notice = u"Could not back up the original. Use Save As.";
                return false;
            }
            if (!replaceDocument(m_activity, m_originalUri, payload, m_originalBytes)) {
                m_notice = u"Could not save the score";
                return false;
            }
        }
        m_originalBytes = payload;
        markProjectSaved(archive);
        clearRecovery();
        m_recentId = m_recentScores.remember(archive, m_score.title(), origin);
        m_notice = u"Score saved";
        return true;
    }

    void chooseSaveLocation(FileRequest request)
    {
        if (m_score.pageCount()) {
            stopAudio();
            requestFile(request, DocumentPicker::Create, scoreMime, request == FileRequest::SaveCopy
                        ? u"MuseScore score copy.mscz" : u"MuseScore score.mscz");
        }
    }

    bool saveScoreTo(const DocumentDestination& destination, bool copy)
    {
        if (std::any_of(m_otherScores.begin(), m_otherScores.end(), [&](const auto& item) {
            return item->uri == destination.uri;
        })) {
            m_notice = u"Could not save the score";
            return false;
        }
        if (destination.uri == m_originalUri) {
            if (!copy) {
                return overwriteOriginal();
            }
            m_notice = u"Could not save the score";
            return false;
        }
        const ByteArray archive = projectBytes(true);
        const bool saved = !archive.empty() && saveDocument(m_activity, destination, archive, scoreMime);
        if (saved) {
            const auto id = m_recentScores.remember(archive, m_score.title(), RecentScores::importedId(destination.uri));
            if (!copy) {
                markProjectSaved(archive);
                clearRecovery();
                setOriginal(destination.uri, archive);
                m_recentId = id;
            }
        }
        m_notice = saved ? (copy ? u"Saved a copy" : u"Score saved") : u"Could not save the score";
        return saved;
    }

    bool saveToLibrary()
    {
        if (!m_score.pageCount()) {
            return false;
        }
        const auto archive = projectBytes(true);
        const auto id = m_scoreLibrary.remember(archive, m_score.title(), m_libraryId);
        if (id.empty()) {
            m_notice = u"Could not save to Library. Check available storage.";
            return false;
        }
        m_libraryId = id;
        markProjectSaved(archive);
        clearRecovery();
        setOriginal({}, {});
        if (const auto recent = m_recentScores.remember(archive, m_score.title(), m_recentId); !recent.empty()) {
            m_recentId = recent;
        }
        m_notice = u"Saved to Library";
        return true;
    }

    bool isPageExport() const
    {
        return m_exportFormat == ExportFormat::Pdf || m_exportFormat == ExportFormat::Png || m_exportFormat == ExportFormat::Svg;
    }

    unsigned& exportDpi() { return m_exportFormat == ExportFormat::Pdf ? m_exportPdfDpi : m_exportDpi; }
    unsigned exportMinDpi() const { return m_exportFormat == ExportFormat::Pdf ? 72 : 32; }
    unsigned exportMaxDpi() const { return m_exportFormat == ExportFormat::Pdf ? 2400 : 5000; }
    bool& exportTransparency() {
        return m_exportFormat == ExportFormat::Pdf ? m_exportPdfTransparent
               : m_exportFormat == ExportFormat::Svg ? m_exportSvgTransparent : m_exportTransparent;
    }
    bool& exportGrayscale() { return m_exportFormat == ExportFormat::Pdf ? m_exportPdfGrayscale : m_exportPngGrayscale; }

    ExportPageScope& exportPageScope()
    {
        return m_exportFormat == ExportFormat::Pdf ? m_exportPdfScope : m_exportImageScope;
    }

    size_t printedPageCount()
    {
        const auto layout = m_score.layoutMode();
        m_score.setLayoutMode(LayoutMode::PAGE);
        const auto count = m_score.pageCount();
        m_score.setLayoutMode(layout);
        return count;
    }

    std::optional<size_t> exportPartIndex(size_t row) const
    {
        return row ? std::optional<size_t>(row - 1) : std::nullopt;
    }

    std::string exportFilename(size_t row, const char* extension, std::optional<size_t> page = {}) const
    {
        const auto names = m_score.partNames();
        std::string name = row && row <= names.size() ? names[row - 1].toStdString() : m_score.title().toStdString();
        if (name.empty()) name = "MuseScore";
        // Keep output names provider-safe and unique even if parts have the same title.
        for (auto& ch : name) {
            if (ch == '/' || ch == 92 || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|' || static_cast<unsigned char>(ch) < 32) ch = '_';
        }
        // Leave room for index, collision suffix, and extension on typical filesystems.
        if(name.size()>200) {
            size_t end=200;
            while(end && (static_cast<unsigned char>(name[end])&0xc0)==0x80)--end;
            name.resize(end);
        }
        while(!name.empty()&&(name.back()=='.'||name.back()==' '))name.pop_back();
        if(name.empty())name="MuseScore";
        name = std::to_string(row + 1) + " " + name;
        if (page) name += "-" + std::to_string(*page + 1);
        return name + extension;
    }

    template<typename Callback>
    bool withExportScore(size_t row, Callback&& callback)
    {
        const auto target = exportPartIndex(row), original = m_score.activePart();
        const bool wasOpen = !target || m_score.isPartTabOpen(*target);
        if (!m_score.switchPart(target)) return false;
        struct RestorePart {
            ScoreSession& score;
            std::optional<size_t> original, target;
            bool wasOpen;
            ~RestorePart() {
                score.switchPart(original);
                if (target && !wasOpen) score.closePartTab(*target);
            }
        } restore {m_score, original, target, wasOpen};
        return callback();
    }

    size_t exportPrintedPageCount()
    {
        if (m_exportSelectedScores.size() != 1) return 0;
        size_t count = 0;
        withExportScore(*m_exportSelectedScores.begin(), [&] {
            count = printedPageCount();
            return count > 0;
        });
        return count;
    }

    void chooseExportDestination()
    {
        m_exportPageError.clear();
        m_exportPageSelection.clear();
        if (m_exportSelectedScores.empty()) return;
        const bool multiple = m_exportSelectedScores.size() > 1;
        if (isPageExport() && !multiple) {
            const auto pages = exportPrintedPageCount();
            if (!pages) {
                m_exportPageError = uiText(u"No pages to export");
                return;
            }
            switch (exportPageScope()) {
            case ExportPageScope::All:
                m_exportPageSelection.resize(pages);
                std::iota(m_exportPageSelection.begin(), m_exportPageSelection.end(), size_t(0));
                break;
            case ExportPageScope::Current:
                // A different part has its own page numbering.
                m_exportPageSelection.push_back(exportPartIndex(*m_exportSelectedScores.begin()) == m_score.activePart()
                                                ? std::min(m_page, pages - 1) : size_t(0));
                break;
            case ExportPageScope::Range:
                if (auto range = parseExportPageRange(m_exportPageRange.toStdU16String(), pages)) {
                    m_exportPageSelection = std::move(*range);
                } else {
                    m_exportPageError = uiText(u"Page numbers must be between 1 and %1").arg(pages);
                    return;
                }
                break;
            }
        }
        stopAudio();
        const bool images = isPageExport() && m_exportFormat != ExportFormat::Pdf;
        const bool folder = (images && (multiple || m_exportPageSelection.size() > 1))
                            || (multiple && (m_exportFormat != ExportFormat::Pdf || !m_exportPdfCombined));
        if (folder) {
            m_exportOpen = !requestFile(FileRequest::ExportFolder, DocumentPicker::Folder);
            return;
        }
        const auto& option = exportOptions[size_t(m_exportFormat)];
        m_exportOpen = !requestFile(FileRequest::ExportFile, DocumentPicker::Create, option.mimeType,
                                    String::fromUtf8(option.filename).toStdU16String());
    }

    void prepareAudioBatch(AudioExportFormat format, DocumentDestination destination)
    {
        if (m_exportSelectedScores.size() > 1 && !destination.folder) return;
        PendingSounds pending;
        pending.exportFormat = format;
        pending.destination = std::move(destination);
        const auto& option = exportOptions[size_t(m_exportFormat)];
        pending.audioMime = option.mimeType;
        const auto suffix = std::filesystem::path(option.filename).extension().string();
        for (const size_t row : m_exportSelectedScores) {
            AudioExportPart part;
            part.filename = exportFilename(row, suffix.c_str());
            const bool prepared = withExportScore(row, [&] {
                part.playback = m_score.playbackEventsForAudioExport();
                if (!part.playback || part.playback->events.empty()) return false;
                part.plan = mixerSounds(*part.playback);
                const size_t count = part.playback->trackNames.size();
                for (size_t i = 0; i < count + mixerBusCount; ++i) {
                    const auto id = i < count ? part.playback->trackIds.at(i) : mixerBusId(i - count);
                    const auto stored = m_mixerSettings.strips.find(id);
                    auto value = i < count ? MixerTrackSettings{} : mixerBusDefaults(i - count);
                    if (stored != m_mixerSettings.strips.end()) value = stored->second;
                    else if (i == count) value.muted = !m_audio.metronome();
                    part.tracks.push_back(value);
                }
                return true;
            });
            if (!prepared) {
                discardOutput(pending.destination);
                m_notice = uiText(u"No playback events to export");
                return;
            }
            // Aggregate missing resources; every file retains its own event/preset plan.
            for (size_t i=0; i<soundPackCount; ++i) pending.plan.packs[i] |= part.plan.packs[i];
            pending.plan.customBank = part.plan.customBank;
            pending.audioParts.push_back(std::move(part));
        }
#ifdef MUSE_VST3_HOST
        // The persisted mixer map intentionally stores only IDs and normalized settings.
        // Resolve approved binaries for every private snapshot, including closed parts.
        if(std::any_of(pending.audioParts.begin(),pending.audioParts.end(),[](const auto& part){
            return std::any_of(part.tracks.begin(),part.tracks.end(),[](const auto& track){
                return std::any_of(track.fx.begin(),track.fx.end(),[](auto fx){return isVst3(fx);});
            });
        })) {
            discoverVst3();
            for(auto& part:pending.audioParts)for(auto& track:part.tracks)for(size_t slot=0;slot<mixerSlots;++slot) {
                auto& target=track.vst3[slot];
                if(!isVst3(track.fx[slot])||!target.package)continue;
                const auto found=std::find_if(m_vstCatalog.begin(),m_vstCatalog.end(),[&](const auto& candidate){
                    return candidate.package==target.package&&candidate.classId==target.classId;
                });
                target.resolved=found==m_vstCatalog.end()?nullptr:found->resolved;
                if(found!=m_vstCatalog.end())target.name=found->name;
            }
        }
#endif
        updateMissingSounds(pending);
        m_notice.clear();
        if (pending.missing.empty()) startPreparedAudio(std::move(pending));
        else queueMissingSounds(std::move(pending));
    }

    void exportScore(DocumentDestination destination)
    {
        stopAudio();
        if (m_exportSelectedScores.empty()) {
            discardOutput(destination);
            return;
        }
        if (isPageExport()) {
            m_exportOpen = false;
            startPageExport(std::move(destination));
            return;
        }
        if(m_exportFormat==ExportFormat::Mp4){m_exportOpen=false;startVideoExport(std::move(destination));return;}
        if (isAudioExport()) {
            constexpr std::array formats { AudioExportFormat::Wave, AudioExportFormat::Flac, AudioExportFormat::Mp3, AudioExportFormat::Ogg };
            const auto format = m_exportFormat == ExportFormat::Aac ? AudioExportFormat::Aac : formats[size_t(m_exportFormat) - size_t(ExportFormat::Wave)];
            m_exportOpen = false;
            prepareAudioBatch(format, std::move(destination));
            return;
        }
        const auto& option = exportOptions[size_t(m_exportFormat)];
        const auto suffix = std::filesystem::path(option.filename).extension().string();
        size_t count = 0;
        for (const auto score : m_exportSelectedScores) {
            const bool saved = withExportScore(score, [&] {
                ByteArray contents;
                switch (m_exportFormat) {
                case ExportFormat::MusicXml: case ExportFormat::LegacyMusicXml: contents = m_score.exportMusicXml(false, m_exportMusicXmlLayout); break;
                case ExportFormat::CompressedMusicXml: contents = m_score.exportMusicXml(true, m_exportMusicXmlLayout); break;
                case ExportFormat::Mei: contents = m_score.exportMei(m_exportMeiLayout, m_exportMeiIds); break;
#ifdef MUSE_PORT_MNX_EXPORT
                case ExportFormat::Mnx: contents = m_score.exportMnx(m_exportMnxBeams, m_exportMnxRestPositions, m_exportMnxIndent); break;
#endif
                case ExportFormat::Brf: contents = m_score.exportBraille(); break;
                case ExportFormat::Lrc: contents = m_score.exportLyrics(m_exportLrcEnhanced); break;
                case ExportFormat::Midi: contents = m_score.exportMidi(m_expandMidiRepeats, m_exportMidiRpns); break;
                default: return false;
                }
                if (contents.empty()) {
                    if (m_exportFormat == ExportFormat::Lrc) m_notice = uiText(u"No lyrics in this score or part");
                    return false;
                }
                const auto filename = exportFilename(score, suffix.c_str());
                return saveDocument(m_activity, destination, contents, option.mimeType, filename.c_str());
            });
            if (!saved) break;
            ++count;
        }
        if (count != m_exportSelectedScores.size()) {
            discardOutput(destination);
            if (m_exportFormat != ExportFormat::Lrc || m_notice != uiText(u"No lyrics in this score or part"))
                m_notice = uiText(u"Could not export the score");
        } else {
            m_notice=uiText(u"Score exported");
#ifdef MUSE_LINUX_UI
            if(m_exportOpenFolder)revealExportFolder(destination);
#endif
        }
        m_exportOpen = false;
    }

    void restorePart(PageExportJob& job)
    {
        if (job.partActive) {
            m_score.setLayoutMode(job.previousLayout);
            m_score.switchPart(job.originalPart);
            const auto part = job.parts[job.partIndex];
            if (part && !job.wasOpen) m_score.closePartTab(*part);
            job.partActive = false;
        }
    }

    bool preparePartPages(PageExportJob& job)
    {
        const auto part = job.parts[job.partIndex];
        job.wasOpen = !part || m_score.isPartTabOpen(*part);
        if (!m_score.switchPart(part)) return false;
        job.partActive = true;
        job.previousLayout = m_score.layoutMode();
        m_score.setLayoutMode(LayoutMode::PAGE);
        job.next = 0;
        if (!job.selectedPageRange) {
            job.pages.resize(m_score.pageCount());
            std::iota(job.pages.begin(), job.pages.end(), size_t(0));
        }
        return !job.pages.empty() && job.pages.back() < m_score.pageCount();
    }

    bool beginExportPdf(PageExportJob& job)
    {
        job.pdf.reset();
        if (job.fd >= 0) close(job.fd);
        job.fd = createTemporaryDocument(m_activity->internalDataPath);
        if (job.fd < 0) return false;
        job.pdf = std::make_unique<PdfWriter>(job.fd);
        return true;
    }

    bool writeExportPdf(PageExportJob& job)
    {
        if (!job.pdf->finish()) return false;
        const auto part = job.parts[job.partIndex];
        const auto filename = exportFilename(part ? *part + 1 : 0, ".pdf");
        return copyDocument(m_activity->env, m_activity->clazz, job.destination, job.fd, nullptr, "application/pdf", filename.c_str());
    }

    void startPageExport(DocumentDestination destination, bool selectedParts = false)
    {
        auto& job = m_pageExport.emplace();
        job.format = selectedParts ? ExportFormat::Pdf : m_exportFormat;
        job.originalPart = m_score.activePart();
        job.legacyParts = selectedParts;
        if (selectedParts) {
            std::vector<size_t> parts(m_selectedParts.begin(), m_selectedParts.end());
            std::sort(parts.begin(), parts.end());
            for (const auto part : parts) job.parts.emplace_back(part);
        } else {
            for (const auto score : m_exportSelectedScores) job.parts.push_back(exportPartIndex(score));
        }
        job.previousLayout = m_score.layoutMode();
        job.previousPage = m_page;
        job.previousPan = m_pan;
        job.pages = std::exchange(m_exportPageSelection, {});
        job.selectedPageRange = !selectedParts && job.parts.size() == 1;
        job.dpi = job.format == ExportFormat::Pdf ? m_exportPdfDpi : m_exportDpi;
        job.transparent = job.format == ExportFormat::Pdf ? m_exportPdfTransparent : job.format == ExportFormat::Svg ? m_exportSvgTransparent : m_exportTransparent;
        job.grayscale = job.format == ExportFormat::Pdf ? m_exportPdfGrayscale : job.format == ExportFormat::Png && m_exportPngGrayscale;
        job.destination = std::move(destination);
        if (job.format == ExportFormat::Pdf && !beginExportPdf(job)) {
            finishPageExport(u"Could not create the PDF. Check available storage.");
            return;
        }
        if (job.parts.empty() || !preparePartPages(job)) {
            finishPageExport(u"No pages to export");
            return;
        }
        m_notice.clear();
    }

    void finishPageExport(const String& message, bool saved = false)
    {
        if (m_pageExport) {
            if (!saved) {
                discardOutput(m_pageExport->destination);
            }
            restorePart(*m_pageExport);
#ifdef MUSE_LINUX_UI
            if(saved&&!m_pageExport->legacyParts&&m_exportOpenFolder)revealExportFolder(m_pageExport->destination);
#endif
            if (saved && m_pageExport->legacyParts) {
                m_selectedParts.clear();
                m_selectingParts = m_partsOpen = false;
            }
            setCurrentPage(m_pageExport->previousPage);
            m_pan = m_pageExport->previousPan;
            m_updateVisiblePage = false;
            m_pageExport.reset();
        }
        m_notice = message;
    }

    void advancePageExport()
    {
        if (m_paused || !m_pageExport) return;
        auto& job = *m_pageExport;
        const auto& option = exportOptions[size_t(job.format)];
        const auto page = job.pages[job.next];
        bool saved = false;
        try {
            if (job.pdf) {
                const auto vector = renderPdfPage(m_score, page, job.transparent, job.grayscale);
                RasterPage image;
                if (vector.needsRaster) {
                    image = ScorePageCache::capturePrintedPage(m_provider, m_score, page, job.dpi, job.transparent);
                    if (job.grayscale) grayscaleRaster(image);
                }
                saved = job.pdf->addPage(m_score.pageSize(page), vector, vector.needsRaster ? &image : nullptr);
            } else {
                const bool svg = job.format == ExportFormat::Svg;
                ByteArray contents;
                if (svg) contents = renderSvgPage(m_score, page, job.transparent);
                else {
                    auto image = ScorePageCache::capturePrintedPage(m_provider, m_score, page, job.dpi, job.transparent);
                    if (job.grayscale) grayscaleRaster(image);
                    contents = encodePng(image, job.dpi);
                }
                const auto part = job.parts[job.partIndex];
                const auto name = exportFilename(part ? *part + 1 : 0, svg ? ".svg" : ".png", page);
                saved = saveDocument(m_activity, job.destination, contents, option.mimeType, name.c_str());
            }
            if (saved && ++job.next == job.pages.size()) {
                // In folder mode every part gets a separate PDF; a document
                // destination combines all selected scores into one PDF.
                const bool last = job.partIndex + 1 == job.parts.size();
                if (job.pdf && (job.destination.folder || last)) saved = writeExportPdf(job);
                if (saved && !last) {
                    restorePart(job);
                    ++job.partIndex;
                    if ((job.pdf && job.destination.folder && !beginExportPdf(job)) || !preparePartPages(job)) {
                        finishPageExport(u"Could not export all parts");
                    }
                    return;
                }
                if (saved) {
                    finishPageExport(u"Pages exported", true);
                    return;
                }
            }
        } catch (const std::exception& error) {
            saved = false;
            __android_log_print(ANDROID_LOG_ERROR, logTag, "Page export failed: %s", error.what());
        }
        if (!saved) finishPageExport(u"Could not export the page. Check available storage or use 150 dpi for PNG.");
    }

    void renderPageExport(Painter& painter, const RectF& screen)
    {
        if (!m_pageExport) {
            return;
        }
        const auto& job = *m_pageExport;
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::PageExportCancel, { 360., 112. }, { 224., 106. });
        windowTheme::frame(painter, panel);
        modalLabel(painter, RectF(panel.left() + 14., panel.top() + 8., panel.width() - 28., 31.), u"Export pages", 18, Color("#111132"));
        auto progress = uiText(u"%1 of %2 pages").arg(job.next, job.pages.size());
        if (!job.parts.empty()) {
            progress = uiText(u"Part %1 of %2").arg(job.partIndex + 1, job.parts.size()) + u" · " + progress;
        }
        modalLabel(painter, RectF(panel.left() + 14., panel.top() + 41., panel.width() - 28., 24.), progress, 13, Color("#111132"));
        modalButtons(painter,RectF(panel.left()+12.,panel.bottom()-41.,panel.width()-24.,30.),{{RectF(panel.right()-88.,panel.bottom()-41.,75.,30.),uiText(u"Cancel"),Action::PageExportCancel,false,0,true}});
        if (!m_paused) {
            requestFrame();
        }
    }

    void leavePublish()
    {
        if (!m_publish) return;
        m_publish = false;
        m_editEnabled = m_publishEdit;
        m_selectEnabled = m_publishSelect;
        m_zoom = m_publishEditorZoom;
        m_pan = m_publishEditorPan;
        m_page = m_publishEditorPage;
        m_notice = std::exchange(m_publishEditorNotice, String());
    }

    void enterPublish()
    {
        if (!m_score.pageCount() || m_publish) return;
        m_score.finishScoreText(true);
        m_score.endNoteInput();
        m_score.clearSelection();
        m_publishEdit = m_editEnabled;
        m_publishSelect = m_selectEnabled;
        m_publishEditorPan = m_pan;
        m_publishEditorZoom = m_zoom;
        m_publishEditorPage = m_page;
        m_publishEditorNotice = m_notice;
        m_editEnabled = m_selectEnabled = false;
        m_home = false;
        m_publish = true;
        m_pan = {};
        m_page = 0;
        m_notice = uiText(u"Publish preview: export a file, then publish from the website.");
    }

    std::optional<Panel> visiblePanelAt(const PointF& point, bool touch = false) const
    {
        return m_publish || m_home ? std::nullopt : m_deck.hit(point, touch);
    }

    void resetDocumentView(bool home, bool restore = false)
    {
        clearReader();
        leavePublish();
        m_playbackLoop.reset();
        m_catalog.close();
        m_projectMetadata.reset();
        m_layoutDialog.reset();
        m_fretEditor = false;
        m_lastScoreTapTime = 0;
        m_partsOpen = false;
        m_windowOverview = false;
        m_timeline.reset();
        m_timelineAnchor.reset();
        m_pageNavigator.invalidate();
        m_partTabScroll = 0.;
        m_home = home;
        if (!restore) {
            m_page = 0;
            m_pan = {};
            m_zoom = m_preferences.defaultZoom / 100.;
            m_mixerSettings = {};
            m_mixerDirty = false;
        }
        m_followInput = false;
        m_notice.clear();
        m_mixerView.scrollX = m_mixerView.scrollY = 0.;
        m_reverbOpen=false;
#ifdef MUSE_VST3_HOST
        m_vstPreview.reset();
#endif
        m_mixerTracks.clear();
        m_mixerScore.reset();
        updateMixerScore(panelOpen(Panel::Mixer) ? m_score.mixerOverview() : nullptr);
        m_instrumentIndex = 0;
        m_instrumentScroll = 0.;
    }

    struct InactiveScore {
        ScoreSession session;
        std::string uri;
        ByteArray original;
        bool xml = false;
        bool restored = false;
        std::string recovery;
        std::string recent;
        std::string library;
        ProjectMixer mixer;
        bool mixerDirty = false;
        size_t page = 0;
        double zoom = 1.;
        PointF pan;
    };

    std::vector<std::unique_ptr<InactiveScore>> m_otherScores;

    void exchangeScore(InactiveScore& other)
    {
        leavePublish();
        stopAudio();
        cancelScoreGesture();
        m_score.finishScoreText(true);
        checkpoint();
        m_score.swapDocument(other.session);
        using std::swap;
        swap(other.uri, m_originalUri);
        swap(other.original, m_originalBytes);
        swap(other.xml, m_originalXml);
        swap(other.restored, m_restored);
        swap(other.recovery, m_recoveryId);
        m_checkpointRevision.reset();
        swap(other.recent, m_recentId);
        swap(other.library, m_libraryId);
        swap(other.mixer, m_mixerSettings);
        swap(other.mixerDirty, m_mixerDirty);
        swap(other.page, m_page);
        swap(other.zoom, m_zoom);
        swap(other.pan, m_pan);
        resetDocumentView(false, true);
    }

    void switchScore(size_t index)
    {
        if (index >= m_otherScores.size()) {
            return;
        }
        auto next = std::move(m_otherScores[index]);
        m_otherScores.erase(m_otherScores.begin() + index);
        exchangeScore(*next);
        if (next->session.pageCount()) {
            m_otherScores.push_back(std::move(next));
        }
    }

    void activateOpenedScore(ScoreSession& opened)
    {
        auto previous = std::make_unique<InactiveScore>();
        previous->session.swapDocument(opened);
        previous->mixer = readProjectMixer(previous->session.savedMixer());
        exchangeScore(*previous);
        if (previous->session.pageCount()) {
            m_otherScores.push_back(std::move(previous));
        }
    }

    void openDocument(Action action)
    {
        if (!m_initError) {
            return;
        }
        stopAudio();
        if (action == Action::CloseScore) {
            clearRecovery();
            setOriginal({}, {});
            m_score.closeScore();
            m_recentId.clear();
            m_libraryId.clear();
            m_error.clear();
            m_homeScreen.show(HomeScreen::Tab::Recent);
            resetDocumentView(true);
            if (!m_otherScores.empty()) {
                switchScore(m_otherScores.size() - 1);
            }
            return;
        }
        ScoreSession candidate;
        Ret opened;
        const bool restored = action == Action::RecoverScore || action == Action::OpenBackup;
        const bool externalFile = action == Action::OpenScore || action == Action::DownloadScore || restored;
        if (action == Action::RecentScore || action == Action::LibraryScore || externalFile) {
            if (!m_recentDocument) {
                return;
            }
            auto document = std::move(*m_recentDocument);
            m_recentDocument.reset();
            const auto alreadyOpen = [&](const std::string& uri, const std::string& recent, const std::string& library,
                                         const std::string& recovery) {
                return (!document.source.empty() && document.source == uri)
                       || (action == Action::RecentScore && document.entry.id == recent)
                       || (action == Action::LibraryScore && document.entry.id == library)
                       || (action == Action::RecoverScore && document.entry.id == recovery);
            };
            if (alreadyOpen(m_originalUri, m_recentId, m_libraryId, m_recoveryId)) {
                leavePublish();
                m_home = false;
                return;
            }
            for (size_t i = 0; i < m_otherScores.size(); ++i) {
                const auto& item = *m_otherScores[i];
                if (alreadyOpen(item.uri, item.recent, item.library, item.recovery)) {
                    switchScore(i);
                    return;
                }
            }
            opened = candidate.openSharedScore(document.contents, document.entry.title);
            if (opened) {
                activateOpenedScore(candidate);
                setOriginal(document.source, document.contents);
                m_restored = restored;
                if (action == Action::RecoverScore) {
                    m_recoveryId = document.entry.id;
                }
            }
            if (opened && externalFile) {
                m_libraryId.clear();
                m_recentId = m_recentScores.remember(document.contents, m_score.title(), restored ? std::string() : document.entry.id);
            } else if (opened && action == Action::LibraryScore) {
                m_libraryId = document.entry.id;
                m_scoreLibrary.touch(document.entry, document.contents);
                m_recentId = m_recentScores.remember(document.contents, m_score.title(),
                                                      RecentScores::importedId("library:" + m_libraryId));
            } else if (opened) {
                m_libraryId.clear();
                m_recentId = document.entry.id;
                if (!m_recentScores.touch(document.entry, document.contents)) {
                    m_recentScores.remember(document.contents, m_score.title(), m_recentId);
                }
            }
        } else if (action == Action::CatalogDone) {
            opened = m_catalog.usingTemplate() ? candidate.newScoreFromTemplate(m_catalog.selectedTemplate(), m_catalog.metadata(),
                                                                             m_catalog.templateSettings())
                     : candidate.newScoreFromInstruments(m_catalog.instruments(), m_catalog.settings(), m_catalog.metadata(), m_catalog.soloists());
        } else {
            opened = action == Action::Example ? candidate.openExample()
                     : candidate.newScore(action == Action::NewPiano ? ScoreTemplate::Piano : ScoreTemplate::TrebleClef);
        }
        report(opened);
        if (opened) {
            if (action != Action::RecentScore && action != Action::LibraryScore && !externalFile) {
                activateOpenedScore(candidate);
            }
        } else {
            m_catalog.close();
            m_notice = m_error;
        }
    }

    void jumpToMeasure(size_t index)
    {
        if (const auto location = m_score.measureLocation(index)) {
            stopAudio();
            navigateTo(location->page, location->center);
            m_timeline.reveal(index);
        }
    }

    void activateTimelineCell(const PointF& point, bool extend)
    {
        const auto cell = m_timeline.cellAt(point);
        if (!cell) {
            return;
        }
        const bool rangeMode = m_timeline.selecting();
        if (m_selectEnabled && (extend || rangeMode || cell->part)) {
            m_rangeAnchored = false;
            const auto anchor = (extend || rangeMode) ? m_timelineAnchor.value_or(*cell) : *cell;
            m_score.endNoteInput();
            if (!m_score.selectTimelineRange(anchor, *cell)) {
                return;
            }
            if (rangeMode && !extend && m_timelineAnchor) {
                m_timelineAnchor.reset();
            } else if (!extend || !m_timelineAnchor) {
                m_timelineAnchor = *cell;
            }
        } else {
            m_timelineAnchor = *cell;
        }
        jumpToMeasure(cell->measure);
        requestFrame();
    }

    void applyZoomPreset(int preset)
    {
        if (preset == -2 && pagedView() && m_score.pageCount() >= 2) {
            const size_t first = std::min(m_page, m_score.pageCount() - 2);
            const auto pair = pageDocumentBounds(first).united(pageDocumentBounds(first + 1));
            const double scale = std::min((m_scoreCanvas.width() - 2. * scoreMarginX()) / pair.width(),
                                          (m_scoreCanvas.height() - 2. * pageMargin) / pair.height());
            setZoom(scale / basePageScale(), m_scoreCanvas.center());
            navigateTo(first);
            return;
        }
        double zoom = preset / 100.;
        if (preset <= 0) {
            const auto paper = m_score.paperSize();
            const double scale = basePageScale();
            if (scale <= 0. || paper.width() <= 0. || paper.height() <= 0.) {
                return;
            }
            zoom = (m_scoreCanvas.width() - 2. * scoreMarginX()) / (paper.width() * scale);
            if (preset < 0) {
                zoom = std::min(zoom, (m_scoreCanvas.height() - 2. * pageMargin) / (paper.height() * scale));
            }
        }
        setZoom(zoom, m_scoreCanvas.center());
    }

    void renderDownloadList(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::DownloadListClose, { 460., 348. }, { 280., 143. });
        const double width = panel.width(), height = panel.height();
        windowTheme::frame(painter, panel);
        modalLabel(painter, RectF(panel.left() + 9., panel.top(), width - 18., 29.), u"Downloads / MuseScore", 16, Color("#111132"));
        constexpr double rowHeight = 31.;
        const auto count = m_downloads.size();
        const auto slots=uiFixedRows(painter,RectF(panel.left()+6.,panel.top()+31.,width-12.,height-103.),rowHeight,static_cast<size_t>(std::max(1.,std::floor((height-103.)/rowHeight))));
        const auto rows=std::max<size_t>(1,slots.size());
        const size_t lastPage = count ? (count - 1) / rows : 0;
        m_downloadPage = std::min(m_downloadPage, lastPage);
        const size_t first = m_downloadPage * rows;
        if (!count) {
            modalLabel(painter, RectF(panel.left() + 9., panel.top() + 34., width - 18., 28.),
                  u"No scores saved by this app in Downloads.", 13, Color("#111132"));
        }
        for (size_t index = first; index < std::min(first + slots.size(), count); ++index) {
            const auto row=slots[index-first];
            painter.save();
            painter.setClipRect(row);
            button(painter, row, m_downloads[index].title, Action::DownloadScore, false, static_cast<int>(index), true, true);
            painter.restore();
        }
        const double y = panel.bottom() - 36.;
        if(lastPage)modalButtons(painter,RectF(panel.left()+7.,y,width-14.,30.),{
            {RectF(panel.left()+7.,y,77.,30.),uiText(u"Previous"),Action::OpenDownloads,false,-1,m_downloadPage>0},
            {RectF(panel.left()+89.,y,77.,30.),uiText(u"Next"),Action::OpenDownloads,false,1,m_downloadPage<lastPage},
            {RectF(panel.right()-85.,y,78.,30.),uiText(u"Cancel"),Action::DownloadListClose}
        });
        else modalButtons(painter,RectF(panel.left()+7.,y,width-14.,30.),{
            {RectF(panel.right()-85.,y,78.,30.),uiText(u"Cancel"),Action::DownloadListClose}
        });
    }

    void renderLibraryRemoval(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::LibraryRemove, { 378., 132. }, { 250., 120. });
        windowTheme::frame(painter, panel);
        modalLabel(painter, panel.adjusted(11., 4., -10., -94.), u"Remove this Library copy?", 17, Color("#111132"));
        modalLabel(painter, panel.adjusted(11., 41., -10., -58.), m_score.title(), 13, Color("#111132"));
        modalButtons(painter,RectF(panel.left()+8.,panel.bottom()-39.,panel.width()-16.,31.),{
            {RectF(panel.left() + 8., panel.bottom() - 39., 80., 31.),uiText(u"Cancel"),Action::LibraryRemove},
            {RectF(panel.right() - 100., panel.bottom() - 39., 92., 31.),uiText(u"Remove"),Action::LibraryConfirmRemove,false}});
    }

    std::vector<String> diagnostics() const
    {
        const auto packs = soundPackCount - missingSoundPacks(m_soundCache, allSoundPacks()).size();
        std::error_code error;
        const auto storage = std::filesystem::space(m_activity->internalDataPath, error);
        std::vector<String> report {
#ifdef MUSE_LINUX_UI
            uiText(u"MuseScore Studio Android %1 · Linux").arg(String::fromUtf8(portVersion)),
#else
            uiText(u"MuseScore Studio Android %1").arg(String::fromUtf8(portVersion)),
            uiText(u"Android API %1").arg(android_get_device_api_level()),
#endif
            uiText(u"OpenGL ES · %1").arg(m_graphicsRenderer),
            uiText(u"Sounds installed") + u" · " + String(u"%1/%2").arg(packs, soundPackCount),
        };
        if (!error) {
            report.push_back(uiText(u"Available storage") + u" · " + uiText(u"%1 MiB").arg(storage.available / 1048576));
        }
        return report;
    }

    void startUpdateCheck()
    {
        m_supportOpen = true;
        m_supportUpdate = true;
        if (m_checkingUpdate) {
            return;
        }
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "checkPortUpdate", "(J)V") : nullptr;
        m_latestUpdate.clear();
        if (method) {
            m_checkingUpdate = true;
            env->CallVoidMethod(m_activity->clazz, method, ++m_updateRequest);
            if (env->ExceptionCheck()) {
                m_checkingUpdate = false;
            }
        }
    }

    void applySnapPreferences()
    {
        m_score.setSnapToGrid(m_preferences.snapToGrid);
        MScore::setHRaster(m_preferences.horizontalGrid);
        MScore::setVRaster(m_preferences.verticalGrid);
    }

    struct EffectParameterView {
        String title,unit,display;
        double low=0.,high=1.,initial=0.,step=.01,value=0.;
        bool writable=true,vst=false;
    };

    std::vector<EffectParameterView> effectParameters()
    {
        std::vector<EffectParameterView> result;
        if(m_reverbTrack>=m_mixerTracks.size()||m_reverbSlot>=mixerSlots)return result;
        const auto& track=m_mixerTracks[m_reverbTrack];
        const auto fx=track.fx[m_reverbSlot];
#ifdef MUSE_VST3_HOST
        if(isVst3(fx)) {
            const auto& selection=track.vst3[m_reverbSlot];
            for(const auto& p:m_vstParameters) {
                const auto found=selection.values.find(p.id);
                const double value=found==selection.values.end()?p.value:found->second;
                const auto formatted=m_vstPreview?m_vstPreview->display(p.id,value):std::u16string();
                result.push_back({String(p.name.c_str()),u"%",formatted.empty()?String::number(value*100.,1)+u"%":String(formatted.c_str()),
                                  0.,1.,p.initial,1./(p.steps>0?p.steps:100.),value,p.writable,true});
            }
            return result;
        }
#endif
        const auto append=[&](const auto& p,double value) {
            const int decimals=p.step<.1f?2:p.step<1.f?1:0;
            const auto unit=p.unit&&*p.unit?(std::u16string_view(p.unit)==u"%"?String(u"%"):uiText(p.unit)):String();
            auto display=String::number(value,decimals);
            if(!unit.empty())display+=u" "+unit;
            result.push_back({uiText(p.name),unit,display,p.min,p.max,p.initial,p.step,value,true,false});
        };
        if(const auto kind=nativeFxKind(fx)) {
            const auto metadata=nativeFxParameters(*kind);
            for(size_t i=0;i<metadata.size();++i)append(metadata[i],track.nativeFx[m_reverbSlot][i]);
        } else if(fx==MixerFx::Reverb||fx==MixerFx::Bypassed) {
            for(size_t i=0;i<allReverbParameters.size();++i)append(allReverbParameters[i],track.reverb[m_reverbSlot][i]);
        }
        return result;
    }

    String effectParameterTitle(size_t index)
    {
        const auto params=effectParameters();
        if(index>=params.size())return {};
        const auto& p=params[index];
        return p.unit.empty()?p.title:p.title+u" ("+p.unit+u")";
    }

    bool setEffectParameter(size_t index,double value)
    {
        const auto params=effectParameters();
        if(index>=params.size()||!params[index].writable||!std::isfinite(value))return false;
        const auto& p=params[index];
        const auto requested=std::clamp(value,p.low,p.high);
        auto& track=m_mixerTracks[m_reverbTrack];
        const auto fx=track.fx[m_reverbSlot];
        if(const auto kind=nativeFxKind(fx)) {
            auto& target=track.nativeFx[m_reverbSlot][index];
            const auto next=validNativeFxValue(*kind,index,float(requested));
            if(next!=target){target=next;commitMixer();}
            return true;
        }
#ifdef MUSE_VST3_HOST
        if(isVst3(fx)&&index<m_vstParameters.size()) {
            const auto& meta=m_vstParameters[index];
            const auto next=meta.steps>0?std::round(requested*meta.steps)/meta.steps:requested;
            if(next!=p.value){track.vst3[m_reverbSlot].values[meta.id]=next;commitMixer();}
            return true;
        }
#endif
        if(fx==MixerFx::Reverb||fx==MixerFx::Bypassed) {
            auto& target=track.reverb[m_reverbSlot][index];
            const auto next=validReverbValue(index,float(requested));
            if(next!=target){target=next;commitMixer();}
            return true;
        }
        return false;
    }

    void resetEffectParameter(size_t index)
    {
        const auto params=effectParameters();
        if(index<params.size())setEffectParameter(index,params[index].initial);
    }

    void openEffectParameter(size_t index)
    {
        const auto params=effectParameters();
        if(index>=params.size()||!params[index].writable)return;
        m_effectParameterInput=index;
        const auto& p=params[index];
        openTextEntry(TextPurpose::EffectParameter,String::number(p.vst?p.value*100.:p.value,p.step<.01?4:2));
    }

    void renderReverbDialog(Painter& painter,const RectF& screen)
    {
        if(m_reverbTrack>=m_mixerTracks.size()||m_reverbSlot>=mixerSlots||m_mixerTracks[m_reverbTrack].fx[m_reverbSlot]==MixerFx::Empty) {
            m_reverbOpen=false;return;
        }
        const auto fx=m_mixerTracks[m_reverbTrack].fx[m_reverbSlot];
        const auto panel=dialogBounds(screen,Action::MixerReverbClose,{540.,580.},{270.,215.});
        painter.fillRect(screen,Color(17,17,50,85));
        m_buttons.clear();m_buttons.push_back({screen,Action::BlockInput});
        windowTheme::frame(painter,panel);
        String title=isNativeFx(fx)?uiText(nativeMixerEffectName(fx)):uiText(u"Muse Reverb");
#ifdef MUSE_VST3_HOST
        if(isVst3(fx))title=String::fromUtf8(m_mixerTracks[m_reverbTrack].vst3[m_reverbSlot].name);
#endif
        label(painter,uiFitRow(painter,{panel.left()+12.,panel.top()+6.,panel.width()-24.,30.},48.),title,17,windowTheme::title);
        const auto mode=EffectMode(std::clamp(m_preferences.effectMode,0,2));
        constexpr const char16_t* modes[]={u"Novice",u"Amateur",u"Professional"};
        const double cell=(panel.width()-24.)/3.;
        std::vector<RectF> modeCells;
        for(int i=0;i<3;++i)modeCells.emplace_back(panel.left()+12.+i*cell,panel.top()+40.,cell,30.);
        const auto modePlan=uiFitDenseRow(painter,modeCells,RectF(panel.left()+12.,panel.top()+40.,panel.width()-24.,30.),36.);
        for(int i=0;i<3;++i) {
            const auto r=modePlan[i];if(!r.isValid())continue;
            windowTheme::segmentedSurface(painter,r,int(mode)==i);
            const auto text=uiText(modes[i]);
            auto font=editorMenuFont(12);
            const auto width=FontMetrics(font).width(text);
            if(width>r.width()-8.)font.setPointSizeF(font.pointSizeF()*std::max(.65,(r.width()-8.)/width));
            painter.setFont(font);painter.setPen(Pen(windowTheme::title));painter.drawText(r,AlignCenter,text);
            m_buttons.push_back({r,Action::MixerFxMode,i,text,int(mode)==i});
        }
        const auto params=effectParameters();
        std::vector<size_t> indices;
        if(isVst3(fx)) {
            const size_t limit=mode==EffectMode::Novice?4:mode==EffectMode::Amateur?8:params.size();
            for(size_t i=0;i<params.size()&&indices.size()<limit;++i)
                if(mode==EffectMode::Professional||params[i].writable)indices.push_back(i);
        } else indices=visibleEffectParameters(nativeFxKind(fx),mode,params.size());
        m_reverbViewport={panel.left()+12.,panel.top()+82.,panel.width()-24.,std::max(0.,panel.height()-130.)};
        const FontMetrics metrics(editorMenuFont(12));
        double desired=116.;
        for(auto index:indices)desired=std::max(desired,std::min(180.,metrics.width(params[index].title)+14.));
        auto view=m_reverbViewport;
        auto grid=effectKnobGrid(view.width(),indices.size(),desired);
        const auto padding=uiCutoutScrollPadding(painter,view,effectKnobCellHeight);
        const auto slack=padding.total();
        if(grid.height+slack>view.height()) {
            view=listScrollContent(m_reverbViewport,grid.height+slack);
            grid=effectKnobGrid(view.width(),indices.size(),desired);
        }
        m_reverbScroll=std::clamp(m_reverbScroll,0.,std::max(0.,grid.height+slack-view.height()));
        // Instrument face, not a row of spin-boxes: a common restrained
        // enclosure, one compact grid of genuine rotary controls and readouts.
        windowTheme::fill(painter,m_reverbViewport,windowTheme::secondary,windowTheme::Shape::Control);
        painter.save();painter.setClipRect(view);
        for(size_t n=0;n<indices.size();++n) {
            const auto index=indices[n];const auto& p=params[index];
            const RectF original(view.left()+(n%grid.columns)*grid.cellWidth,view.top()+padding.leading+(n/grid.columns)*effectKnobCellHeight-m_reverbScroll,
                          grid.cellWidth,effectKnobCellHeight);
            if(!original.intersects(view))continue;
            const auto r=uiFitRow(painter,original,66.);
            if(!r.isValid())continue;
            const RectF knob(r.center().x()-29.,r.top()+25.,58.,58.);
            const RectF readout(r.left()+6.,r.top()+86.,r.width()-12.,22.);
            const auto labelRect=r.adjusted(4.,2.,-4.,-effectKnobCellHeight+24.);
            auto font=editorMenuFont(12);
            const auto textWidth=metrics.width(p.title);
            if(textWidth>labelRect.width())font.setPointSizeF(font.pointSizeF()*std::max(.67,labelRect.width()/textWidth));
            painter.setFont(font);painter.setPen(Pen(windowTheme::title));painter.drawText(labelRect,AlignCenter,p.title);
            drawEffectKnob(painter,knob,effectKnobFraction(p.value,p.low,p.high),p.writable,
                           m_activeEffectKnob&&m_activeEffectKnob->index==index);
            label(painter,readout,p.display,12,windowTheme::title,AlignCenter);
            if(p.writable) {
                const auto target=knob.intersected(view);
                if(target.isValid())m_buttons.push_back({target,Action::MixerFxKnob,int(index),p.title+u" "+p.display});
                const auto input=readout.intersected(view);
                if(input.isValid())m_buttons.push_back({input,Action::MixerFxInput,int(index),p.title+u" "+p.display});
            }
        }
        painter.restore();
        drawListScrollBar(painter,m_reverbViewport,grid.height+slack,m_reverbScroll,&m_buttons);
        const bool modified=std::any_of(params.begin(),params.end(),[](const auto& p) {
            return p.writable&&std::abs(p.value-p.initial)>1e-6*std::max(1.,std::abs(p.initial));
        });
        drawResetButton(painter,m_buttons,{panel.left()+12.,panel.bottom()-38.,110.,28.},Action::MixerReverbReset,modified);
        button(painter,{panel.right()-84.,panel.bottom()-38.,72.,28.},u"OK",Action::MixerReverbClose,true);
    }

    void renderInspectorGridDialog(Painter& painter, const RectF& screen)
    {
        if (!m_gridPending) return;
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({screen, Action::BlockInput});
        const auto panel = dialogBounds(screen, Action::InspectorGridCancel, {360., 206.}, {244., 190.});
        windowTheme::frame(painter, panel);
        modalLabel(painter, RectF(panel.left() + 12., panel.top() + 5., panel.width() - 24., 30.), u"Configure grid", 17, windowTheme::title);
        for (int i = 0; i < 2; ++i) {
            const double y = panel.top() + 42. + i * 54.;
            modalLabel(painter, RectF(panel.left() + 12., y, panel.width() - 24., 24.), i ? u"Vertical grid" : u"Horizontal grid", 12, windowTheme::title);
            const int value = (*m_gridPending)[i];
            const RectF line(panel.left() + 12., y + 23., panel.width() - 24., 28.);
            drawFormStepper(painter,m_buttons,line,u"1 / "+String::number(value)+uiText(u" sp"),
                            Action::InspectorGridAdjust,-i-1,i+1,true,value>1,value<20);
        }
        modalButtons(painter,RectF(panel.left()+8.,panel.bottom()-37.,panel.width()-16.,28.),{
            {RectF(panel.right() - 164., panel.bottom() - 37., 76., 28.),uiText(u"Cancel"),Action::InspectorGridCancel},
            {RectF(panel.right() - 83., panel.bottom() - 37., 72., 28.),uiText(u"OK"),Action::InspectorGridApply,true}});
    }

    void renderSupport(Painter& painter, const RectF& screen)
    {
        const auto panel = dialogBounds(screen, Action::SupportClose, { 530., 243. }, { 300., 192. });
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::SupportClose });
        m_buttons.push_back({ panel, Action::BlockInput });
        windowTheme::frame(painter, panel);
        const Color ink("#111132");
        const auto left = panel.left() + 12.;
        const auto width = panel.width() - 24.;
        modalLabel(painter, RectF(left, panel.top() + 6., width, 28.), m_supportUpdate ? u"Check for updates" : u"Diagnostics", 16, ink);
        if (m_supportUpdate) {
            const auto installed = String::fromUtf8(portVersion);
            modalLabel(painter, RectF(left, panel.top() + 42., width, 29.), uiText(u"Installed version") + u" · " + installed, 13, ink);
            const String status = m_checkingUpdate ? uiText(u"Checking GitHub…")
                                  : m_latestUpdate.empty() ? uiText(u"Could not check GitHub")
                                  : m_latestUpdate > portVersion ? uiText(u"Update available") + u" · " + String::fromUtf8(m_latestUpdate)
                                  : uiText(u"Up to date");
            modalLabel(painter, RectF(left, panel.top() + 76., width, 29.), status, 14, ink);

        } else {
            const auto report = diagnostics();
            for (size_t i = 0; i < report.size(); ++i) {
                modalLabel(painter, RectF(left, panel.top() + 36. + 21. * i, width, 21.), report[i], 12, ink);
            }

        }
        modalButtons(painter,RectF(left,panel.bottom()-39.,width,28.),{
            {RectF(left,panel.bottom()-39.,m_supportUpdate?141.:152.,28.),uiText(m_supportUpdate?u"View releases":u"Copy diagnostics"),m_supportUpdate?Action::ReleasePage:Action::CopyDiagnostics},
            {RectF(panel.right()-80.,panel.bottom()-39.,68.,28.),uiText(u"Done"),Action::SupportClose,true}});
    }

    void renderPluginManager(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const auto panel = dialogBounds(screen, Action::PluginManager, { 480., 304. }, { 268., 254. });
        windowTheme::frame(painter, panel);
        const auto left = panel.left() + 8.;
        const auto width = panel.width() - 16.;
        const auto top = panel.top();
        const Color ink("#111132");
        modalLabel(painter, RectF(left + 3., top + 4., width - 6., 30.), u"Extensions", 17, ink);
        button(painter, RectF(left, top + 39., width, 30.), u"Color Notes",
               Action::PluginToggleColorNotes, m_colorNotesEnabled, 0, true, true);

        const auto& entries = m_extensions.entries();
        const bool valid = m_extensionIndex < entries.size();
        const double navigation = std::min(68., width / 4.);
        button(painter, RectF(left, top + 76., navigation, 28.), u"Previous", Action::PluginBrowse,
               false, -1, valid && m_extensionIndex > 0);
        button(painter, RectF(panel.right() - 8. - navigation, top + 76., navigation, 28.), u"Next", Action::PluginBrowse,
               false, 1, valid && m_extensionIndex + 1 < entries.size());
        const String page = valid ? String::number(m_extensionIndex + 1) + u" / " + String::number(entries.size()) : u"0 / 0";
        modalLabel(painter, RectF(left + navigation, top + 76., width - navigation * 2., 28.), page, 13, ink, AlignCenter);
        modalLabel(painter, RectF(left + 3., top + 105., width - 6., 24.),
              valid ? String::fromUtf8(entries[m_extensionIndex].name) : uiText(u"No imported extension"), 13, ink);
        const auto row = top + 131.;
        const double column = (width - 8.) / 3.;
        const bool enabled = valid && entries[m_extensionIndex].enabled;
        modalButtons(painter,RectF(left,row,width,30.),{
            {RectF(left,row,column,30.),uiText(enabled?u"Disable":u"Enable"),Action::PluginToggle,enabled,int(m_extensionIndex),valid},
            {RectF(left+column+4.,row,column,30.),uiText(u"Run"),Action::PluginRun,false,int(m_extensionIndex),enabled&&!m_home&&m_editEnabled&&m_score.canChangeLayout()},
            {RectF(left+2.*(column+4.),row,column,30.),uiText(u"Remove"),Action::PluginRemove,false,int(m_extensionIndex),valid}});
        if (valid) {
            modalLabel(painter, RectF(left + 3., row + 31., width - 6., 22.),
                  uiText(u"Native macro") + u" · " + String::number(entries[m_extensionIndex].commands.size())
                  + u" " + uiText(u"commands"), 12, ink);
        }
        const double footer = panel.bottom() - 36.;
        modalButtons(painter,RectF(left,footer,width,29.),{
            {RectF(left,footer,105.,29.),uiText(u"Import…"),Action::PluginImport,false,0,m_extensions.loaded()},
            {RectF(panel.right()-86.,footer,78.,29.),uiText(u"Done"),Action::PluginManager,true}});
        if (!m_notice.empty() && footer > row + 55.) {
            modalLabel(painter, RectF(left + 3., row + 53., width - 6., footer - row - 55.), uiMessage(m_notice), 12, ink);
        }
    }

    void installScoreExtension(const ByteArray& bytes)
    {
        if (bytes.empty()) {
            m_notice = u"Invalid extension file";
            return;
        }
        const std::string_view contents(reinterpret_cast<const char*>(bytes.constData()), bytes.size());
        const auto entry = parseNativeExtension(contents);
        switch (m_extensions.install(contents)) {
        case NativeExtensionLibrary::InstallResult::Invalid: m_notice = u"Invalid extension file"; return;
        case NativeExtensionLibrary::InstallResult::Full: m_notice = u"Extension library is full"; return;
        case NativeExtensionLibrary::InstallResult::StorageError: m_notice = u"Could not save extension settings"; return;
        case NativeExtensionLibrary::InstallResult::Installed: m_notice = u"Extension imported"; break;
        case NativeExtensionLibrary::InstallResult::Replaced: m_notice = u"Extension replaced"; break;
        }
        const auto& entries = m_extensions.entries();
        const auto found = std::find_if(entries.begin(), entries.end(), [&](const auto& item) { return item.name == entry->name; });
        m_extensionIndex = size_t(found - entries.begin());
    }

    void runNativeExtension(const NativeExtension& extension)
    {
        for (const auto command : extension.commands) {
            switch (command) {
            case NativeExtensionCommand::ResetBeams: m_score.runUtility(ScoreUtility::ResetBeams); break;
            case NativeExtensionCommand::RegroupRhythms: m_score.runUtility(ScoreUtility::RegroupRhythms); break;
            case NativeExtensionCommand::ResequenceRehearsalMarks: m_score.runUtility(ScoreUtility::ResequenceRehearsalMarks); break;
            case NativeExtensionCommand::SpellPitches: m_score.runUtility(ScoreUtility::SpellPitches); break;
            case NativeExtensionCommand::ColorNotesByPitch: m_score.colorNotesByPitch(); break;
            }
        }
    }

    void toggleColorNotes()
    {
        if (m_colorNotesEnabled) {
            const int fd = open(m_colorNotesDisabledPath.c_str(), O_CREAT | O_CLOEXEC | O_WRONLY, 0600);
            if (fd >= 0) {
                close(fd);
                m_colorNotesEnabled = false;
                return;
            }
        } else if (unlink(m_colorNotesDisabledPath.c_str()) == 0 || errno == ENOENT) {
            m_colorNotesEnabled = true;
            return;
        }
        m_notice = u"Could not save extension settings";
    }

    void renderWorkspaceList(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        constexpr Action close = Action::WorkspaceListClose;
        const SizeF minimum(240., 165.);
        const auto panel = dialogBounds(screen, close, SizeF(416., 345.), minimum);
        const double width = panel.width(), height = panel.height();
        windowTheme::frame(painter, panel);
        modalLabel(painter, RectF(panel.left() + 11., panel.top() + 11., width - 22., 29.), u"Workspaces", 17, Color("#111132"));
        constexpr double rowHeight = 32.;
        const auto count = m_workspaces.entries().size();
        const auto slots=uiFixedRows(painter,RectF(panel.left()+8.,panel.top()+41.,width-16.,height-112.),rowHeight,static_cast<size_t>(std::max(1.,std::floor((height-112.)/rowHeight))));
        const auto rows=std::max<size_t>(1,slots.size());
        const size_t lastPage = (count - 1) / rows;
        m_workspacePage = std::min(m_workspacePage, lastPage);
        const size_t first = m_workspacePage * rows;
        for (size_t index = first; index < std::min(first + slots.size(), count); ++index) {
            button(painter, slots[index-first],
                   String::fromUtf8(m_workspaces.entries()[index].name), Action::Workspace,
                   index == m_workspaces.active(), static_cast<int>(index), true, true);
        }
        if (lastPage) {
            const double y = panel.bottom() - 68.;
            modalButtons(painter,RectF(panel.left()+7.,y,width-14.,28.),{
                {RectF(panel.left()+7.,y,78.,28.),uiText(u"Previous"),Action::WorkspaceList,false,-1,m_workspacePage>0},
                {RectF(panel.right()-85.,y,78.,28.),uiText(u"Next"),Action::WorkspaceList,false,1,m_workspacePage<lastPage}});
        }
        const double cell = (width - 42.) / 3.;
        const double y = panel.bottom() - 35.;
        modalButtons(painter,RectF(panel.left()+7.,y,width-14.,29.),{
            {RectF(panel.left()+7.,y,cell,29.),uiText(u"New…"),Action::WorkspaceNew,false,0,count<WorkspaceLayouts::maxCount},
            {RectF(panel.left()+14.+cell,y,cell,29.),uiText(u"Rename…"),Action::WorkspaceRename,false,0,m_workspaces.active()>=WorkspaceLayouts::builtInCount},
            {RectF(panel.right()-21.-cell,y,cell,29.),uiText(u"Close"),Action::WorkspaceListClose}
        });
    }

    void openTextEntry(TextPurpose purpose, const String& initial)
    {
        m_textPurpose = purpose;
        const bool multiline = purpose == TextPurpose::InstrumentName || purpose == TextPurpose::CustomMetadataValue
                               || (purpose == TextPurpose::Metadata && (m_metadataField < std::size(scoreMetadataFields)
                                   || scoreProjectDetailFields[m_metadataField - std::size(scoreMetadataFields)].value != &ScoreProjectDetails::creationDate))
                               || (purpose == TextPurpose::Inspector && m_inspectorFinger < 0 && itemPropertySpec(m_inspectorField).control == ItemPropertyControl::Text)
                               || (purpose == TextPurpose::Layout && m_layoutDialog && m_layoutDialog->textMultiline(m_layoutTextField));
        m_textEntry.open(initial, purpose == TextPurpose::Layout || purpose == TextPurpose::CustomMetadataValue ? 1024
                         : purpose == TextPurpose::Metadata || purpose == TextPurpose::CustomMetadataName || purpose == TextPurpose::InstrumentName
                         || purpose == TextPurpose::InstrumentTuning || purpose == TextPurpose::ExportPages ? 256 : 48, multiline);
        m_textError.clear();
        showAndroidKeyboard();
    }

    void showAndroidKeyboard()
    {
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto begin = type ? env->GetMethodID(type, "beginTextInput", "(JLjava/lang/String;IZ)Z") : nullptr;
        if (!begin) {
            return;
        }
        const auto text = m_score.scoreTextState();
        if(text&&!m_imeScoreRestore&&m_frameImeOcclusion<=0.)
            m_imePendingScoreRestore=ImeScoreRestore{m_pan,m_page,m_updateVisiblePage};
        const auto value = (text ? text->value : m_textEntry.value()).toStdU16String();
        const auto initial = env->NewString(reinterpret_cast<const jchar*>(value.data()), static_cast<jsize>(value.size()));
        if (initial) {
            if (!m_imeActive) {
                ++m_textSession;
            }
            const bool focused = env->CallBooleanMethod(m_activity->clazz, begin, m_textSession, initial,
                                                        static_cast<jint>(text ? 4096 : m_textEntry.limit()),
                                                        static_cast<jboolean>(text ? acceptsScoreTextNewlines(text->kind) : m_textEntry.multiline()));
            m_imeActive = focused && !env->ExceptionCheck();
            if (text) {
                syncKeyboardSelection(*text);
            } else {
                syncKeyboardSelection(m_textEntry.selectionStart(), m_textEntry.selectionEnd());
            }
        }
    }

    void syncKeyboardSelection(const InlineTextState& text)
    {
        syncKeyboardSelection(text.selectionStart, text.selectionEnd);
    }

    void syncKeyboardSelection(size_t start, size_t end)
    {
        if (!m_imeActive) {
            return;
        }
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        if (const auto set = type ? env->GetMethodID(type, "setTextSelection", "(II)V") : nullptr) {
            env->CallVoidMethod(m_activity->clazz, set, static_cast<jint>(start), static_cast<jint>(end));
        }
    }

    double keyboardOcclusion(double screenHeight) const
    {
        if(!m_imeActive && m_imeOccludedPixels==0 && m_frameImeOcclusion<=0.)return 0.;
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "textInputOccludedHeight", "()I") : nullptr;
        const double pixels = method ? env->CallIntMethod(m_activity->clazz, method) : m_imeOccludedPixels;
        const double bottomMargin=std::max(0.,double(m_surface.size().height())-m_cutoutViewport.bottom());
        return std::clamp((pixels-bottomMargin)/m_density, 0., std::max(0., screenHeight));
    }

    void restoreImeScoreViewport()
    {
        if(!m_imeScoreRestore)return;
        const auto saved=*m_imeScoreRestore;
        m_imeScoreRestore.reset();
        if(m_score.pageCount()){
            setCurrentPage(std::min(saved.page,m_score.pageCount()-1));
            m_pan=saved.pan;
            m_updateVisiblePage=saved.updateVisiblePage;
        }
        m_inlineImeRestored=true;
    }

    void advanceInlineText(ScoreTextAdvance move)
    {
        m_inlineImeRestored=false;
        if (!m_score.advanceScoreText(move)) {
            if (!m_score.scoreTextActive()) {
                closeAndroidKeyboard();
            }
            return;
        }
        const auto text = m_score.scoreTextState();
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() && m_imeActive ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto reset = type ? env->GetMethodID(type, "replaceTextInput", "(Ljava/lang/String;)V") : nullptr;
        if (reset) {
            const auto value = text->value.toStdU16String();
            const auto initial = env->NewString(reinterpret_cast<const jchar*>(value.data()), static_cast<jsize>(value.size()));
            if (initial) {
                env->CallVoidMethod(m_activity->clazz, reset, initial);
                syncKeyboardSelection(*text);
            }
        } else {
            showAndroidKeyboard();
        }
    }

    void closeAndroidKeyboard()
    {
        restoreImeScoreViewport();
        m_imePendingScoreRestore.reset();
        if (!std::exchange(m_imeActive, false)) {
            return;
        }
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        if (const auto end = type ? env->GetMethodID(type, "endTextInput", "()V") : nullptr) {
            env->CallVoidMethod(m_activity->clazz, end);
        }
    }

    void closeTextEntry()
    {
        m_textPurpose = TextPurpose::None;
        m_textFieldDrag = m_textScrollbarDrag = false;
        closeAndroidKeyboard();
    }

    String metadataFieldTitle() const
    {
        if (m_metadataField < std::size(scoreMetadataFields)) {
            return uiText(scoreMetadataFields[m_metadataField].label);
        }
        const auto& field = scoreProjectDetailFields[m_metadataField - std::size(scoreMetadataFields)];
        return uiText(field.value == &ScoreProjectDetails::creationDate ? u"Creation date (YYYY-MM-DD)" : field.label);
    }

    void confirmTextEntry()
    {
        const auto value = m_textEntry.value().trimmed();
        switch (m_textPurpose) {
        case TextPurpose::EffectParameter: {
            bool valid=false;
            const auto number=value.toDouble(&valid);
            const auto params=effectParameters();
            if(m_effectParameterInput>=params.size()||!params[m_effectParameterInput].writable)break;
            const auto& param=params[m_effectParameterInput];
            // VST3 readouts accept normalized percent values; native effects
            // accept the actual displayed physical value.
            const double actual=param.vst?number/100.:number;
            if(!valid||!std::isfinite(actual)||actual<param.low||actual>param.high) {
                m_textError=String::number(param.vst?param.low*100.:param.low)+u" – "+String::number(param.vst?param.high*100.:param.high);
                return;
            }
            setEffectParameter(m_effectParameterInput,actual);
            break;
        }
        case TextPurpose::PlaybackTempo: {
            bool parsed = false;
            const int percent = value.toInt(&parsed);
            const int previous = m_score.playbackTempo();
            if (!parsed || !m_score.setPlaybackTempo(percent)) {
                m_textError = uiText(u"Enter a whole number from 25 to 200");
                return;
            }
            if (percent != previous) {
                stopAudio();
            }
            break;
        }
        case TextPurpose::ExportResolution: {
            bool valid = false;
            const int dpi = value.toInt(&valid);
            if (!valid || dpi < int(exportMinDpi()) || dpi > int(exportMaxDpi())) {
                m_textError = String::number(int(exportMinDpi())) + u" – " + String::number(int(exportMaxDpi())) + u" dpi";
                return;
            }
            exportDpi() = unsigned(dpi);
            break;
        }
        case TextPurpose::ExportPages: {
            const auto pages = exportPrintedPageCount();
            if (!parseExportPageRange(value.toStdU16String(), pages)) {
                m_textError = uiText(u"Page numbers must be between 1 and %1").arg(pages);
                return;
            }
            m_exportPageRange = value;
            exportPageScope() = ExportPageScope::Range;
            m_exportPageError.clear();
            break;
        }
        case TextPurpose::NewWorkspace:
        case TextPurpose::RenameWorkspace: {
            const bool creating = m_textPurpose == TextPurpose::NewWorkspace;
            const bool accepted = creating ? m_workspaces.create(value.toStdString(), workspaceLayout())
                                           : m_workspaces.renameActive(value.toStdString());
            if (!accepted) {
                m_textError = u"Enter a unique workspace name";
                return;
            }
            if (creating) {
                m_workspacePage = m_workspaces.active();
            }
            saveWorkspace();
            break;
        }
        case TextPurpose::Rehearsal:
            m_rehearsalQuery = value;
            m_editOffset = 0.;
            break;
        case TextPurpose::SearchLibrary:
            m_homeScreen.setLibraryQuery(value);
            break;
        case TextPurpose::PaletteSearch:
            m_paletteQuery = value;
            refreshPaletteSearch();
            break;
        case TextPurpose::SoundLibrarySearch:
            m_soundLibraryQuery = value;
            m_packageScroll = 0.;
            break;
        case TextPurpose::CatalogSearch:
            m_catalog.setQuery(value);
            break;
        case TextPurpose::InstrumentName:
            stopAudio();
            if (!m_score.setInstrumentName(m_instrumentIndex, m_shortInstrumentName, m_textEntry.value())) {
                m_textError = u"Could not change the instrument name";
                return;
            }
            break;
        case TextPurpose::InstrumentTuning:
            stopAudio();
            if (!m_score.setInstrumentTuning(m_instrumentIndex, value)) {
                m_textError = u"Enter one MIDI pitch (0–127) per string";
                return;
            }
            break;
        case TextPurpose::NewPart:
        case TextPurpose::RenamePart:
        case TextPurpose::CopyPart: {
            stopAudio();
            const bool creating = m_textPurpose == TextPurpose::NewPart;
            const bool copying = m_textPurpose == TextPurpose::CopyPart;
            const bool accepted = creating ? m_score.createCustomPart(value) : copying ? m_score.copyPart(m_partSettingsIndex, value)
                                  : m_score.renamePart(m_partSettingsIndex, value);
            if (!accepted) {
                m_textError = u"Enter a name for the part";
                return;
            }
            if (creating || copying) {
                m_partSettingsIndex = m_score.partNames().size() - 1;
                m_editPanel = EditPanel::PartSetup;
                m_editOffset = 0.;
                m_partStaff = 0;
            }
            break;
        }
        case TextPurpose::Metadata: {
            if (m_metadataField < std::size(scoreMetadataFields)) {
                auto& metadata = m_projectMetadata ? m_projectMetadata->basic : m_catalog.metadata();
                metadata.*(scoreMetadataFields[m_metadataField].value) = m_textEntry.value();
            } else if (m_projectMetadata) {
                const auto& field = scoreProjectDetailFields[m_metadataField - std::size(scoreMetadataFields)];
                if (field.value == &ScoreProjectDetails::creationDate && !validProjectCreationDate(value)) {
                    m_textError = uiText(u"Enter a date in YYYY-MM-DD format");
                    return;
                }
                m_projectMetadata->details.*(field.value) = value;
            }
            break;
        }
        case TextPurpose::CustomMetadataName: {
            if (!m_projectMetadata || (m_customMetadataKey && value == *m_customMetadataKey)) {
                break;
            }
            auto& fields = m_projectMetadata->custom;
            if (!validCustomMetadataName(value) || fields.contains(value)) {
                m_textError = uiText(u"Use a unique, non-reserved field name");
                return;
            }
            if (m_customMetadataKey) {
                auto field = fields.extract(*m_customMetadataKey);
                if (!field.empty()) {
                    field.key() = value;
                    fields.insert(std::move(field));
                }
            } else {
                fields.try_emplace(value);
                m_customMetadataKey = value;
                closeTextEntry();
                openTextEntry(TextPurpose::CustomMetadataValue, {});
                return;
            }
            break;
        }
        case TextPurpose::CustomMetadataValue:
            if (m_projectMetadata && m_customMetadataKey) {
                auto& fields = m_projectMetadata->custom;
                const auto field = fields.find(*m_customMetadataKey);
                if (field != fields.end()) {
                    field->second = m_textEntry.value();
                }
            }
            break;
        case TextPurpose::Inspector: {
            stopAudio();
            bool ok = false;
            if (m_inspectorFinger >= 0) {
                bool number = false;
                const int finger = value.empty() ? 0 : value.toInt(&number);
                ok = (number || value.empty()) && m_score.editInspectorFingering(m_inspectorFinger, finger);
            } else ok = m_score.changeItemPropertyText(m_inspectorField, value);
            if (!ok) {
                m_textError = u"Check the value and try again";
                return;
            }
            break;
        }
        case TextPurpose::Layout:
            if (m_layoutDialog && !m_layoutDialog->setTextValue(m_layoutTextField, m_textEntry.value(), m_score)) {
                m_textError = u"Check the value and try again";
                return;
            }
            break;
        case TextPurpose::MeasureCount: {
            bool valid = false;
            const int count = value.toInt(&valid);
            if (!valid || count < 1 || count > 256) {
                m_textError = u"Enter a number from 1 to 256";
                return;
            }
            if (!applyMeasureEdit(m_pendingMeasureEdit, count)) {
                m_textError = u"Cannot insert measures here";
                return;
            }
            break;
        }
        case TextPurpose::RehearsalLabel:
            if (!m_score.setRehearsalMark(value, m_editRehearsalMark)) {
                m_textError = u"Enter a label for the selected measure or mark";
                return;
            }
            m_editPanel.reset();
            break;
        case TextPurpose::RepeatProperty:
            if (!m_score.setRepeatField(m_repeatField, value)) {
                m_textError = u"Check the value for this marking";
                return;
            }
            m_editPanel.reset();
            break;
        case TextPurpose::TupletRatio: {
            const auto ratio = value.split(u':');
            bool actualOk = false, normalOk = false;
            const int actual = ratio.size() == 2 ? ratio[0].toInt(&actualOk) : 0;
            const int normal = ratio.size() == 2 ? ratio[1].toInt(&normalOk) : 0;
            if (!actualOk || !normalOk || normal <= 0 || !m_score.addTuplet(actual, normal)) {
                m_textError = u"Choose a ratio such as 5:4 that fits the duration";
                return;
            }
            m_editPanel.reset();
            followInput();
            break;
        }
        case TextPurpose::None: break;
        }
        closeTextEntry();
    }

    WorkspaceLayout workspaceLayout() const
    {
        WorkspaceLayout layout = m_workspaces.current();
        layout.toolbarItems = m_toolbarItems;
        layout.statusBar = m_statusBar;
        layout.playbackToolbar = m_playbackToolbar;
        layout.panels = m_deck.layout();
        return layout;
    }

    void applyWorkspace(const WorkspaceLayout& layout)
    {
        m_deck.restore(layout.panels.value_or(migratePanelPlacements(layout)));
        m_toolbarItems = layout.toolbarItems;
        m_statusBar = layout.statusBar;
        m_playbackToolbar = layout.playbackToolbar;
        if (!m_playbackToolbar) m_deck.setOpen(Panel::Playback, false, windowClock());
        m_toolbarScroll = m_paletteScroll = m_instrumentScroll = 0.;
        m_panelScroll.fill(0.);
        m_timeline.reset();
        m_timelineAnchor.reset();
        if (panelOpen(Panel::Navigator)) {
            m_pageNavigator.reveal(m_page);
        }
        if (panelOpen(Panel::Mixer) && m_score.pageCount()) {
            updateMixerScore(m_score.mixerOverview());
        }
    }

    void saveWorkspace()
    {
        m_workspaces.remember(workspaceLayout());
        if (!m_workspaces.save()) {
            m_notice = u"Could not save the workspace";
        }
    }

    void connectMidi(int mode)
    {
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto connect = type ? env->GetMethodID(type, "connectMidi", "(I)V") : nullptr;
        if (connect) {
            env->CallVoidMethod(m_activity->clazz, connect, mode);
        }
    }

    void saveMidiRemote()
    {
        const auto temporary = m_midiRemotePath.string() + ".tmp";
        std::ofstream output(temporary);
        for (int binding : m_midiRemote) {
            output << binding << '\n';
        }
        output.close();
        if (!output || ::rename(temporary.c_str(), m_midiRemotePath.c_str()) != 0) {
            m_notice = u"Could not save MIDI bindings";
            unlink(temporary.c_str());
        }
    }

    void receiveMidi(MidiMessage message)
    {
        if (m_reader) return;
        const int kind = message.status & 0xf0;
        const bool noteOn = kind == 0x90 && message.second > 0;
        const bool noteOff = kind == 0x80 || (kind == 0x90 && message.second == 0);
        const bool controller = kind == 0xb0;
        const int event = (controller ? 2048 : 0) + ((message.status & 15) * 128) + message.first;
        if (noteOff) {
            m_score.midiNote(message.first, 0);
            return;
        }
        bool pressed = noteOn;
        if (controller) {
            auto& high = m_midiControllerHigh[event - 2048];
            if (message.second <= 48) {
                high = false;
            } else if (message.second >= 64 && !high) {
                high = pressed = true;
            }
        }
        if (m_learningMidi && pressed) {
            const auto selected = *std::exchange(m_learningMidi, std::nullopt);
            std::replace(m_midiRemote.begin(), m_midiRemote.end(), event, -1);
            m_midiRemote[selected] = event;
            saveMidiRemote();
            return;
        }
        if (pressed && !dismissAction()) {
            const auto binding = std::find(m_midiRemote.begin(), m_midiRemote.end(), event);
            if (binding != m_midiRemote.end()) {
                const auto& command = midiRemoteCommands[binding - m_midiRemote.begin()];
                activate(command.action, command.argument);
                return;
            }
        }
        if (noteOn && !dismissAction()) {
            if (const auto* input = m_score.inputState(); input && input->noteEntryMode()) {
                stopAudio();
                m_score.midiNote(message.first, message.second);
                scheduleRealtime();
                followInput();
            }
            if (m_preferences.midiPreview) {
                audition(message.first, message.second);
            }
        }
    }

    SoundPlan mixerSounds(const ScorePlayback& score) const
    {
        auto plan = planSounds(score);
        std::error_code bankError;
        if (m_preferences.useBank && std::filesystem::is_regular_file(bankPath(), bankError)) {
            plan.customBank = bankPath();
        }
        if (!m_mixerSettings.presets.empty()) {
            plan.packs = {};
            for (auto& change : plan.changes) {
                const auto part = score.channels[score.events[change.event].channel].track;
                if (part < score.trackIds.size()) {
                    const auto preset = m_mixerSettings.presets.find(score.trackIds[part]);
                    if (preset != m_mixerSettings.presets.end()) {
                        change.preset = soundPreset(preset->second / 128, preset->second % 128);
                    }
                }
                if (change.preset) {
                    plan.packs[change.preset->pack] = true;
                }
            }
        }
        return plan;
    }

    void audition(std::optional<int> pitch = {}, int velocity = 90)
    {
        if (!m_preferences.auditionNotes || m_audio.active() || m_audioExport || m_videoExport || m_paused) {
            return;
        }
        if (auto playback = m_score.auditionNotes(pitch, velocity, m_preferences.previewMs)) {
            auto plan = mixerSounds(*playback);
            if (missingSoundPacks(m_soundCache, plan).empty()) {
                std::vector<MixerTrackSettings> mix(1 + mixerBusCount);
                for (size_t i = 0; i < mix.size(); ++i) {
                    const auto id = i ? mixerBusId(i - 1) : playback->trackIds.front();
                    const auto it = m_mixerSettings.strips.find(id);
                    if (it != m_mixerSettings.strips.end()) {
                        mix[i] = it->second;
                    } else if (i) {
                        mix[i] = mixerBusDefaults(i - 1);
                    }
                }
                m_audition.setMix(mix);
                m_audition.play(std::move(playback), std::move(plan));
            }
        }
    }

    void requestRealtimeFrame()
    {
        if (m_realtimeFrame || !m_realtimeDue) {
            return;
        }
        if (auto* choreographer = AChoreographer_getInstance()) {
            m_realtimeFrame = new FrameRequest { this };
            const auto delay = static_cast<uint32_t>(std::max(0., std::ceil(*m_realtimeDue - windowClock())));
            AChoreographer_postFrameCallbackDelayed64(choreographer, [](int64_t, void* data) {
                std::unique_ptr<FrameRequest> request(static_cast<FrameRequest*>(data));
                if (auto* owner = request->activity) {
                    owner->m_realtimeFrame = nullptr;
                    owner->requestFrame();
                }
            }, m_realtimeFrame, delay);
        }
    }

    void scheduleRealtime()
    {
        const auto* input = m_score.inputState();
        if (!m_realtimeDue && input && input->usingNoteEntryMethod(NoteEntryMethod::REALTIME_AUTO)) {
            if (const auto interval = m_score.realtimeIntervalMs()) {
                m_realtimeDue = windowClock() + *interval;
                requestRealtimeFrame();
            }
        }
    }

    void updateRealtime()
    {
        if (!m_realtimeDue) {
            return;
        }
        const auto* input = m_score.inputState();
        if (m_paused || m_home || m_audio.active() || dismissAction() || !input
            || !input->usingNoteEntryMethod(NoteEntryMethod::REALTIME_AUTO) || !m_score.realtimeIntervalMs()) {
            m_realtimeDue.reset();
            return;
        }
        if (windowClock() >= *m_realtimeDue) {
            m_realtimeDue.reset();
            m_score.advanceRealtime();
            followInput();
            if (m_score.holdsMidiNotes()) {
                scheduleRealtime();
            }
        } else {
            requestRealtimeFrame();
        }
    }

    void followInput()
    {
        m_followInput = true;
    }

    // The clipboard descriptor is safe to inspect when building menus. Read the payload only on Paste.
    static constexpr const char* scoreClipboardTypes[] { mimeStaffListFormat, mimeSymbolListFormat, mimeSymbolFormat };
    static constexpr size_t maxClipboardBytes = 320 * 1024;

    int systemScoreClipboardType() const
    {
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "scoreClipType", "()I") : nullptr;
        const int result = method ? env->CallIntMethod(m_activity->clazz, method) : 0;
        return result > 0 && size_t(result) <= std::size(scoreClipboardTypes) && !env->ExceptionCheck() ? result : 0;
    }

    bool canPasteClipboard() const
    {
        return m_privateClipboard || systemScoreClipboardType() != 0;
    }

    bool writeSystemClipboard(const std::string& mime, const ByteArray& content)
    {
        if (content.empty() || content.size() > maxClipboardBytes) {
            return false;
        }
#ifdef MUSE_LINUX_UI
        if (mime != "text/plain") {
            return false;
        }
        const std::string text(content.constChar(), content.size());
        return SDL_SetClipboardText(text.c_str()) == 0;
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "writeClipboard", "(Ljava/lang/String;[B)Z") : nullptr;
        const auto format = method ? env->NewStringUTF(mime.c_str()) : nullptr;
        const auto bytes = format ? env->NewByteArray(static_cast<jsize>(content.size())) : nullptr;
        if (!bytes || env->ExceptionCheck()) {
            return false;
        }
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(content.size()), reinterpret_cast<const jbyte*>(content.constData()));
        return !env->ExceptionCheck() && env->CallBooleanMethod(m_activity->clazz, method, format, bytes) && !env->ExceptionCheck();
#endif
    }

    String readSystemTextClipboard()
    {
#ifdef MUSE_LINUX_UI
        if (!SDL_HasClipboardText()) return {};
        char* data = SDL_GetClipboardText();
        const auto value = data ? String::fromUtf8(data) : String();
        SDL_free(data);
        return value;
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "readScoreClipboard", "(Ljava/lang/String;)[B") : nullptr;
        const auto mime = method ? env->NewStringUTF("text/plain") : nullptr;
        const auto array = mime ? static_cast<jbyteArray>(env->CallObjectMethod(m_activity->clazz, method, mime)) : nullptr;
        if (!array || env->ExceptionCheck()) return {};
        const auto size = env->GetArrayLength(array);
        if (size <= 0 || size_t(size) > maxClipboardBytes) return {};
        ByteArray bytes(static_cast<size_t>(size));
        env->GetByteArrayRegion(array, 0, size, reinterpret_cast<jbyte*>(bytes.data()));
        return env->ExceptionCheck() ? String() : String::fromUtf8(bytes);
#endif
    }

    bool readSystemClipboard()
    {
        if (m_privateClipboard) {
            return m_score.hasClipboard();
        }
        const int position = systemScoreClipboardType();
        if (!position) {
            return false;
        }
        const auto* mime = scoreClipboardTypes[position - 1];
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto method = type ? env->GetMethodID(type, "readScoreClipboard", "(Ljava/lang/String;)[B") : nullptr;
        const auto format = method ? env->NewStringUTF(mime) : nullptr;
        const auto bytes = format ? static_cast<jbyteArray>(env->CallObjectMethod(m_activity->clazz, method, format)) : nullptr;
        if (!bytes || env->ExceptionCheck()) {
            return false;
        }
        const auto size = env->GetArrayLength(bytes);
        if (size <= 0 || size_t(size) > maxClipboardBytes) {
            return false;
        }
        ByteArray content(static_cast<size_t>(size));
        env->GetByteArrayRegion(bytes, 0, size, reinterpret_cast<jbyte*>(content.data()));
        if (!env->ExceptionCheck() && m_score.setClipboard(mime, std::move(content))) {
            m_privateClipboard = false;
            return true;
        }
        return false;
    }

    bool applyMeasureEdit(MeasureEdit command, int count = 1)
    {
        stopAudio();
        if (!m_score.editMeasures(command, count)) {
            return false;
        }
        m_timelineAnchor.reset();
        if (m_page >= m_score.pageCount()) {
            m_page = m_score.pageCount() ? m_score.pageCount() - 1 : 0;
        }
        return true;
    }

    void renderInlineToolbar(Painter& painter, const RectF& screen, const InlineTextState& text)
    {
        m_buttons.clear();
        painter.fillRect(RectF(0., 0., screen.width(), 35.), Color("#F5F5F6"));
        constexpr const char16_t* formats[] { u"B", u"I", u"U", u"S", u"x²", u"x₂" };
        constexpr double padding = 4.;
        double x = padding;
        struct InlineControl { RectF bounds; String title; Action action; int argument; bool active,enabled; };
        std::vector<InlineControl> controls;
        const auto control = [&](const char16_t* title, Action action, int argument, double width, bool active = false, bool enabled = true) {
            controls.push_back({RectF(x,3.,width,29.),uiText(title),action,argument,active,enabled});
            x += width + 2.;
        };
        const bool lyrics = text.kind == ScoreTextKind::Lyrics;
        const bool step = !acceptsScoreTextNewlines(text.kind) || text.kind == ScoreTextKind::FiguredBass;
        const double scale = std::clamp((screen.width() - 36.) / (lyrics ? 551. : step ? 208. : 300.), 0.3, 1.);
        if (!step || lyrics) {
            for (size_t index = 0; index < std::size(formats); ++index) {
                control(formats[index], Action::InlineFormat, int(index), 24. * scale, text.formats[index]);
            }
        }
        if (step) {
            const auto move = [&](const char16_t* label, ScoreTextAdvance argument, double width, bool enabled = true) {
                control(label, Action::InlineAdvance, int(argument), width * scale, false, enabled);
            };
            move(u"‹", ScoreTextAdvance::Previous, 26.);
            move(u"›", ScoreTextAdvance::Next, 26.);
            if (lyrics) {
                move(u"Hyphen", ScoreTextAdvance::Hyphen, 52.);
                move(u"Extend", ScoreTextAdvance::Melisma, 51.);
                move(u"−", ScoreTextAdvance::VerseUp, 26., text.verse > 0);
                const String verse = uiText(u"Verse %1").arg(text.verse + 1);
                controls.push_back({RectF(x,3.,44.*scale,29.),verse,Action::BlockInput,0,false,false});
                x += 44. * scale;
                move(u"+", ScoreTextAdvance::VerseDown, 26., text.verse + 1 < 32);
            }
        }
        x = std::max(x, screen.right() - 164. * scale - 3. * padding);
        control(u"Keyboard", Action::InlineKeyboard, 0, 62. * scale);
        control(u"Cancel", Action::InlineCancel, 0, 49. * scale);
        control(u"Done", Action::InlineDone, 0, 45. * scale, true);
        std::vector<RectF> preferred;for(const auto& c:controls)preferred.push_back(c.bounds);
        const auto plan=uiFitDenseRow(painter,preferred,RectF(padding,3.,screen.width()-2.*padding,29.),16.);
        for(size_t i=0;i<controls.size();++i){const auto& c=controls[i];const auto r=plan[i];if(!r.isValid())continue;
            if(c.action==Action::BlockInput)label(painter,r,c.title,12,Color("#111132"),AlignCenter);
            else button(painter,r,c.title,c.action,c.active,c.argument,c.enabled);}
    }

    void renderFretEditor(Painter& painter, const RectF& screen)
    {
        const auto state = m_score.fretDiagramState();
        if (!state) {
            m_fretEditor = false;
            return;
        }
        constexpr Action close = Action::FretClose;
        const auto panel = dialogBounds(screen, close, { 398., 325. }, { 280., 213. });
        painter.fillRect(screen, Color(17, 17, 50, 85));
        windowTheme::frame(painter, panel);
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        const auto foreground = Color("#111132");
        const auto left = panel.left() + 8.;
        const auto top = panel.top() + 38.;
        const auto bottom = panel.bottom() - 32.;
        label(painter, RectF(left, panel.top() + 6., panel.width() - 16., 25.), u"Fretboard Diagram", 16, foreground);

        const double toolsWidth = std::min(panel.width() * 0.42, 143.);
        const auto gridArea=uiFitOrOriginal(painter,RectF(left,top,panel.width()-toolsWidth-19.,bottom-top),
                                            80.,75.);
        const double gridWidth = gridArea.width()-31.;
        const double gridX = gridArea.left()+31.;
        const double gridY = gridArea.top()+21.;
        const double dy = std::max(4., gridArea.bottom() - gridY - 6.) / std::max(1, state->frets);
        const double dx = gridWidth / std::max(1, state->strings - 1);
        const auto stringX = [&](int string) { return gridX + string * dx; };
        const auto fretY = [&](int fret) { return gridY + (fret - 0.5) * dy; };
        painter.setPen(Pen(foreground));
        for (int fret = 0; fret <= state->frets; ++fret) {
            const auto y = gridY + fret * dy;
            painter.fillRect(RectF(gridX, y, gridWidth, fret == 0 && !state->offset ? 3. : 1.), foreground);
        }
        for (int string = 0; string < state->strings; ++string) {
            const auto x = stringX(string);
            painter.fillRect(RectF(x, gridY, 1., state->frets * dy), foreground);
            const int marker = state->markers[string];
            const auto markerTitle = marker == 1 ? u"O" : marker == 2 ? u"X" : u"·";
            button(painter, RectF(x - dx / 2., gridArea.top(), dx, 19.), markerTitle, Action::FretMarker, marker != 0, string);
            for (int fret = 1; fret <= state->frets; ++fret) {
                m_buttons.push_back({ RectF(x - dx / 2., fretY(fret) - dy / 2., dx, dy), Action::FretDot, 10 * string + fret });
            }
        }
        const auto dotRadius = std::max(2., std::min({ 5., dx * 0.28, dy * 0.35 }));
        painter.setBrush(Brush(foreground));
        for (const auto& [string, fret, type] : state->dots) {
            const PointF center(stringX(string), fretY(fret));
            const RectF mark(center.x() - dotRadius, center.y() - dotRadius, 2. * dotRadius, 2. * dotRadius);
            switch (type) {
            case FretDotType::NORMAL:
                painter.drawEllipse(mark);
                break;
            case FretDotType::CROSS:
                painter.drawLine(mark.topLeft(), mark.bottomRight());
                painter.drawLine(mark.bottomLeft(), mark.topRight());
                break;
            case FretDotType::SQUARE:
                painter.fillRect(mark, foreground);
                break;
            case FretDotType::TRIANGLE: {
                PainterPath triangle;
                triangle.moveTo(center.x(), mark.top());
                triangle.lineTo(mark.bottomRight());
                triangle.lineTo(mark.bottomLeft());
                triangle.closeSubpath();
                painter.drawPath(triangle);
                break;
            }
            }
        }
        for (const auto& [first, last, fret] : state->barres) {
            painter.fillRect(RectF(stringX(first) - dotRadius, fretY(fret) - dotRadius,
                                   (last - first) * dx + 2. * dotRadius, 2. * dotRadius), foreground);
        }
        label(painter, RectF(gridArea.left(), gridY + 1., 24., dy), String::number(state->offset + 1), 12, foreground, AlignCenter);

        const double toolsX = panel.right() - toolsWidth - 8.;
        const double row = std::min(26., (bottom - top) / 8.);
        const auto stepper = [&](double y, const String& title, FretEdit operation, bool down, bool up) {
            const auto lane=uiFitRow(painter,RectF(toolsX,y,toolsWidth,row-1.),62.);
            if(!lane.isValid())return;
            label(painter,lane.adjusted(0.,0.,-50.,0.),title,11,foreground);
            const RectF minus(lane.right()-49.,lane.top(),23.,lane.height()),plus(lane.right()-24.,lane.top(),23.,lane.height());
            drawFormStepGlyph(painter,minus,-1,down);
            drawFormStepGlyph(painter,plus,1,up);
            formHit(m_buttons,minus,Action::FretAdjust,-int(operation),uiText(u"Decrease")+u" "+title,down);
            formHit(m_buttons,plus,Action::FretAdjust,int(operation),uiText(u"Increase")+u" "+title,up);
        };
        const auto chordLabel=uiFitRow(painter,RectF(toolsX,top,toolsWidth,row-1.),40.);
        const auto chordName=state->chord.empty()?uiText(u"Chord label…"):state->chord;
        const bool chordEditable=m_score.canAddScoreText(ScoreTextKind::Chord);
        drawFormField(painter,chordLabel,chordName,chordEditable,FormAffordance::Edit);
        formHit(m_buttons,chordLabel,Action::FretLabel,0,chordName,chordEditable);
        stepper(top + row, uiText(u"First fret %1").arg(state->offset + 1), FretEdit::Offset, state->offset > 0, state->offset < 24);
        stepper(top + 2. * row, uiText(u"Strings %1").arg(state->strings), FretEdit::Strings, state->strings > 3, state->strings < 12);
        stepper(top + 3. * row, uiText(u"Frets %1").arg(state->frets), FretEdit::Frets, state->frets > 3, state->frets < 8);
        button(painter, RectF(toolsX, top + 4. * row, toolsWidth, row - 1.), u"Barre", Action::FretBarre, m_fretBarreMode);
        constexpr const char16_t* dotNames[] { u"Circle", u"Cross", u"Square", u"Triangle" };
        button(painter, RectF(toolsX, top + 5. * row, toolsWidth, row - 1.), dotNames[static_cast<size_t>(m_fretDotType)], Action::FretDotType);
        const String shape = state->shapeIndex ? uiText(u"Shape %1 of %2").arg(*state->shapeIndex + 1, state->shapeCount) : uiText(u"Choose chord shape");
        button(painter, RectF(toolsX, top + 6. * row, toolsWidth, row - 1.), shape, Action::FretShape, false, 0,
               state->shapeCount && (!state->shapeIndex || state->shapeCount > 1));
        button(painter, RectF(toolsX, top + 7. * row, toolsWidth, row - 1.), u"Clear", Action::FretClear);
        button(painter, RectF(panel.right() - 69., bottom, 61., 26.), u"Done", close, true);
    }

    // A gear opens the compact original Layout-panel popup, not a second list of unrelated commands.
    void renderInstrumentSettings(Painter& painter, const RectF& screen)
    {
        constexpr auto close = Action::EditPanelClose;
        const auto parts = m_score.scoreInstruments();
        const bool staffPopup = m_editPanel == EditPanel::InstrumentStaffSettings;
        if (m_instrumentIndex >= parts.size()) return;
        const bool multiple = parts[m_instrumentIndex].staffCount > 1;
        const bool mainScore = !m_score.activePart();
        const auto staves = m_score.instrumentStaves(m_instrumentIndex);
        const auto staff = staffPopup ? m_score.instrumentStaffPopup(m_instrumentIndex, m_instrumentStaff) : std::nullopt;
        if (staffPopup && (!staff || m_instrumentStaff >= staves.size())) return;
        const auto types = staffPopup ? m_score.instrumentStaffTypes(m_instrumentIndex) : std::vector<std::pair<int,String>>{};
        const double width = std::min(264., screen.width() - 18.);
        const double contentWidth = std::max(1., width - 24.);
        const auto nameHeight = [&](bool abbreviated) {
            return std::max(30., multilineTextHeight(m_score.instrumentName(m_instrumentIndex, abbreviated), contentWidth - 20., 13) + 12.);
        };
        const auto checkHeight = [&](const String& text) {
            return std::max(24., multilineTextHeight(text, contentWidth - 27., 12) + 3.);
        };
        const String togetherText = uiText(u"Only hide staves on a system if the entire instrument is empty");
        const String cutawayText = uiText(u"Hide all measures that do not contain notation (cutaway)");
        const String systemText = uiText(u"If the entire system is empty, show this staff");
        const String linkedText = uiText(u"Linked staves contain identical notation (e.g. for guitar tablature)");
        double content = staffPopup ? 296. + checkHeight(cutawayText) + checkHeight(systemText)
                         + multilineTextHeight(linkedText,contentWidth,12)
                         + (!mainScore ? 68. : 0.) + (m_staffTypesOpen ? types.size()*34. : 0.)
                         : 268. + nameHeight(false) + nameHeight(true) + (multiple ? checkHeight(togetherText) : 0.);
        // Original 240 px content plus 12 px padding on each edge. Grow for real multiline names.
        const RectF panel = dialogBounds(screen, close, {width,content+24.}, {200.,180.});
        m_buttons.clear();
        m_buttons.push_back({screen,close});
        m_buttons.push_back({panel,Action::BlockInput});
        windowTheme::menuFrame(painter,panel);
        if (m_gearAnchor && m_gearAnchor->x() > panel.left()+12. && m_gearAnchor->x() < panel.right()-12.) {
            const bool below = m_gearAnchor->y() < panel.top();
            const double edge = below ? panel.top() : panel.bottom();
            if (std::abs(m_gearAnchor->y()-edge) < 40.) {
                PainterPath triangle;
                triangle.moveTo(m_gearAnchor->x(),edge + (below ? -10. : 10.));
                triangle.lineTo(m_gearAnchor->x()+12.,edge);
                triangle.lineTo(m_gearAnchor->x()-12.,edge);
                triangle.closeSubpath();
                painter.setPen(Pen(windowTheme::background));
                painter.setBrush(Brush(windowTheme::background));
                painter.drawPath(triangle);
            }
        }
        const Color ink = windowTheme::title, muted("#9296A0"), fill("#DCE0E6"), selected("#99C6F1");
        m_editList = panel.adjusted(12.,12.,-12.,-12.);
        const auto& view=m_editList;
        if (!view.isValid()) return;
        const auto padding=uiCutoutScrollPadding(painter,view,34.);
        content+=padding.total();
        m_editOffset=std::clamp(m_editOffset,0.,std::max(0.,content-view.height()));
        double y=view.top()+padding.leading-m_editOffset;
        const double x=view.left(), w=listScrollContent(view,content).width();
        painter.save(); painter.setClipRect(view);
        auto hit=[&](const RectF& r,Action action,int arg,const String& title,bool active=false,bool enabled=true) {
            const auto area=r.intersected(view);
            if(enabled && area.isValid()) m_buttons.push_back({area,action,arg,title,active});
        };
        auto title=[&](const String& text,bool bold=false) {
            Font font(u"Studio UI",Font::Type::Text); font.setPointSizeF(12.*72./draw::DPI);font.setBold(bold);
            painter.setFont(font);painter.setPen(Pen(ink));
            const auto r=uiFitRow(painter,RectF(x,y,w,19.),24.);
            if(r.isValid())painter.drawText(r,AlignVCenter,text);y+=26.;
        };
        auto sep=[&] { y+=4.;painter.fillRect(RectF(x,y,w,1.),windowTheme::stroke);y+=12.; };
        auto flat=[&](String text,Action action,int arg=0,bool active=false,bool enabled=true) {
            const auto r=uiFitRow(painter,RectF(x,y,w,30.),48.);
            if(!r.isValid()){y+=34.;return;}
            windowTheme::fill(painter,r,active?selected:fill);
            label(painter,r,text,12,enabled?ink:muted,AlignCenter);
            hit(r,action,arg,text,active,enabled); y+=34.;
        };
        auto check=[&](String text,Action action,int arg,bool value,bool enabled=true) {
            const double h=std::max(24.,multilineTextHeight(text,w-27.,12)+3.);
            const auto r=uiFitRow(painter,RectF(x,y,w,h),52.);
            if(!r.isValid()){y+=h;return;}
            const RectF box(r.left(),r.top()+2.,20.,20.);
            drawCheckbox(painter,box,value,false,enabled);
            painter.save();painter.setClipRect(r);
            multilineLabel(painter,r.adjusted(27.,0.,0.,0.),text,12,enabled?ink:muted,AlignVCenter);painter.restore();
            hit(r,action,arg,text,value,enabled);y+=h;
        };
        auto name=[&](String labelText,bool abbreviated) {
            title(labelText);
            const auto value=m_score.instrumentName(m_instrumentIndex,abbreviated);
            const double h=std::max(30.,multilineTextHeight(value,w-20.,13)+12.);
            const auto r=uiFitRow(painter,RectF(x,y,w,h),48.);
            if(!r.isValid()){y+=h+11.;return;}
            drawFormFieldSurface(painter,r);
            painter.save();painter.setClipRect(r);
            multilineLabel(painter,r.adjusted(11.,4.,-9.,-4.),value,13,ink);painter.restore();
            hit(r,Action::InstrumentRename,abbreviated?1:0,value);
            y+=h+11.;
        };
        if (!staffPopup) {
            name(uiText(mainScore?u"Name on main score":u"Name on part score"),false);
            name(uiText(u"Abbreviated name"),true);
            sep();
            title(uiText(u"Hide empty staves"),true);
            const auto [mode,together]=m_score.emptyStaffOptions(m_instrumentIndex);
            for(int i=0;i<3;++i) flat(uiText(i==0?u"Auto":i==1?u"Always hide":u"Never hide"),Action::InstrumentHideEmpty,i,i==mode);
            if(multiple) check(togetherText,Action::InstrumentHideTogether,0,together,mode!=2);
            sep();
            if(mainScore) flat(uiText(u"Replace instrument"),Action::InstrumentReplace);
            else flat(uiText(u"Reset all formatting"),Action::InstrumentResetFormatting);
        } else {
            title(uiText(u"Staff type"),true);
            const auto current=std::find_if(types.begin(),types.end(),[&](const auto& pair){ return pair.first==staves[m_instrumentStaff].type; });
            const String typeName=current==types.end()?staves[m_instrumentStaff].name:current->second;
            const auto combo=uiFitRow(painter,RectF(x,y,w,30.),48.);
            drawFormField(painter,combo,uiMessage(typeName),types.size()>1,FormAffordance::Choice,m_staffTypesOpen);
            hit(combo,Action::InstrumentStaffType,-1,typeName,m_staffTypesOpen,types.size()>1);
            y+=34.;
            if(m_staffTypesOpen) for(const auto& [id,type]:types) flat(uiMessage(type),Action::InstrumentStaffType,id,id==staves[m_instrumentStaff].type);
            if(!mainScore) {
                sep();title(uiText(u"Voices visible in the score"));
                for(int i=0;i<4;++i) {
                    const double cell=w/4.;
                    const auto r=uiFitControl(painter,RectF(x+cell*i,y,cell,26.),30.,22.);
                    if(!r.isValid())continue;
                    const RectF box(r.left()+2.,r.top()+2.,20.,20.);
                    drawCheckbox(painter,box,staff->voices[i]);
                    label(painter,r.adjusted(25.,0.,0.,0.),String::number(i+1),12,ink);
                    hit(r,Action::InstrumentStaffOption,6+i,String::number(i+1),staff->voices[i]);
                }
                y+=26.;
            }
            sep();check(uiText(u"Small staff"),Action::InstrumentStaffOption,0,staff->small);
            check(cutawayText,Action::InstrumentStaffOption,1,staff->cutaway);
            sep();title(uiText(u"Hide empty staves"),true);
            for(int i=0;i<3;++i) flat(uiText(i==0?u"Follow instrument":i==1?u"Always hide":u"Never hide"),Action::InstrumentStaffOption,2+i,staff->hideEmpty==i);
            check(systemText,Action::InstrumentStaffOption,5,staff->showWhenSystemEmpty);
            sep();flat(uiText(u"Create a linked staff"),Action::InstrumentStaffEdit,int(StaffEdit::AppendLinked));
            const auto note=uiFitRow(painter,RectF(x,y+2.,w,multilineTextHeight(linkedText,w,12)),45.);
            if(note.isValid())multilineLabel(painter,note,linkedText,12,ink,AlignCenter);
        }
        painter.restore();
        drawListScrollBar(painter,view,content,m_editOffset, &m_buttons);
    }

    void renderEditPanel(Painter& painter, const RectF& screen)
    {
        if (*m_editPanel == EditPanel::InstrumentSetup || *m_editPanel == EditPanel::InstrumentStaffSettings) {
            renderInstrumentSettings(painter,screen);
            return;
        }
        std::vector<EditPanelRow> rows;
        String title;
        switch (*m_editPanel) {
        case EditPanel::Context:
            title = uiText(u"Selection Actions");
            rows = {
                { u"Single selection", Action::SelectMode, int(SelectionMode::Single), m_selectionMode == SelectionMode::Single },
                { u"Add or remove items", Action::SelectMode, int(SelectionMode::Add), m_selectionMode == SelectionMode::Add },
                { u"Range of measures and staves", Action::SelectMode, int(SelectionMode::Range), m_selectionMode == SelectionMode::Range },
                { u"Select All", Action::SelectAll },
                { u"Select Section", Action::SelectSection, 0, false, m_score.canSelectSection() },
                { u"Select Similar", Action::SelectSimilar, 0, false, m_score.hasSelection() },
                { u"Select Similar on This Staff", Action::SelectSimilar, 1, false, m_score.hasSelection() },
                { u"Selection Filter…", Action::PanelToggle, int(Panel::SelectionFilter) },
                { u"Cut", Action::Cut, 0, false, m_score.hasSelection() },
                { u"Edit Selected Text", Action::ScoreText, int(ScoreTextKind::Edit), false, m_score.canAddScoreText(ScoreTextKind::Edit) },
                { u"Text and Harmony…", Action::EditPanel, int(EditPanel::ScoreText), false, m_score.canChangeLayout() },
                { u"Edit Fretboard Diagram…", Action::FretOpen, 0, false, m_score.fretDiagramState().has_value() },
                { u"Copy", Action::Copy, 0, false, m_score.hasSelection() },
                { u"Paste", Action::Paste, 0, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Paste half duration", Action::Paste, -1, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Paste double duration", Action::Paste, 1, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Swap with clipboard", Action::SwapClipboard, 0, false, m_score.hasSelection() },
                { u"Delete", Action::Delete, 0, false, m_score.hasSelection() },
                { u"Clear Selection", Action::ClearSelection, 0, false, m_score.hasSelection() },
            };
            break;
        case EditPanel::Rehearsal:
            title = uiText(u"Go to Rehearsal Mark");
            for (const auto& item : m_score.rehearsalLocations()) {
                if (m_rehearsalQuery.empty() || item.label.contains(m_rehearsalQuery, CaseInsensitive)) {
                    rows.push_back({ item.label + u"  ·  " + String::number(item.number), Action::RehearsalJump, int(item.measure) });
                }
            }
            break;
        case EditPanel::Shortcuts:
            title = m_shortcutError && m_shortcutCapture ? uiText(u"Choose an unused Ctrl shortcut")
                    : m_shortcutCapture ? uiText(u"Press Ctrl or Ctrl+Shift with a letter") : uiText(u"Keyboard Shortcuts");
            for (size_t index = 0; index < m_shortcuts.size(); ++index) {
                const auto& binding = m_shortcuts[index];
                rows.push_back({ uiText(binding.name) + u"  ·  " + keyChordLabel(binding.chord),
                                 Action::ShortcutPick, int(index), m_shortcutCapture == index });
            }
            break;
        case EditPanel::TabFrets: {
            const auto tab = m_score.tabInput();
            if (!tab) { m_editPanel.reset(); return; }
            title = uiText(u"Fret") + u" · " + uiText(u"String %1").arg(tab->string + 1);
            for (int fret = 0; fret <= tab->maxFret; ++fret)
                rows.push_back({ String::number(fret), Action::TabFret, fret, fret == tab->currentFret });
            break;
        }
        case EditPanel::NoteInput: {
            title = uiText(u"Note Input Modes");
            const auto* input = m_score.inputState();
            const auto checked = [&](NoteEntryMethod method) {
                return input && input->noteEntryMode() && input->usingNoteEntryMethod(method);
            };
            rows = {
                { u"By note name", Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME), checked(NoteEntryMethod::BY_NOTE_NAME) },
                { u"By duration", Action::NoteInput, int(NoteEntryMethod::BY_DURATION), checked(NoteEntryMethod::BY_DURATION) },
                { u"Repitch", Action::NoteInput, int(NoteEntryMethod::REPITCH), checked(NoteEntryMethod::REPITCH) },
                { u"Rhythm", Action::NoteInput, int(NoteEntryMethod::RHYTHM), checked(NoteEntryMethod::RHYTHM) },
                { u"Real-time (automatic)", Action::NoteInput, int(NoteEntryMethod::REALTIME_AUTO), checked(NoteEntryMethod::REALTIME_AUTO) },
                { u"Real-time (manual)", Action::NoteInput, int(NoteEntryMethod::REALTIME_MANUAL), checked(NoteEntryMethod::REALTIME_MANUAL) },
                { u"Timewise (insert time)", Action::NoteInput, int(NoteEntryMethod::TIMEWISE), checked(NoteEntryMethod::TIMEWISE) },
            };
            break;
        }
        case EditPanel::Rhythm: {
            title = uiText(u"Rhythm and Tuplets");
            const bool tuplet = m_score.canAddTuplet();
            const bool note = m_score.hasSelectedNote();
            const bool selected = m_score.hasSelection();
            constexpr const char16_t* names[] { u"Duplet", u"Triplet", u"Quadruplet", u"Quintuplet", u"Sextuplet",
                                               u"Septuplet", u"Octuplet", u"Nonuplet" };
            for (size_t i = 0; i < std::size(names); ++i) {
                rows.push_back({ names[i], Action::Tuplet, static_cast<int>(i) + 2, false, tuplet });
            }
            const EditPanelRow extra[] {
                { u"Custom Tuplet…", Action::CustomTuplet, 0, false, tuplet },
                { u"Longa", Action::Pad, int(Pad::NOTE00) }, { u"Breve", Action::Pad, int(Pad::NOTE0) },
                { u"128th Note", Action::Pad, int(Pad::NOTE128) }, { u"256th Note", Action::Pad, int(Pad::NOTE256) },
                { u"512th Note", Action::Pad, int(Pad::NOTE512) }, { u"1024th Note", Action::Pad, int(Pad::NOTE1024) },
                { u"Double Dot", Action::Pad, int(Pad::DOT2) }, { u"Triple Dot", Action::Pad, int(Pad::DOT3) },
                { u"Quadruple Dot", Action::Pad, int(Pad::DOT4) },
                { u"Acciaccatura", Action::GraceNote, int(NoteType::ACCIACCATURA), false, note },
                { u"Appoggiatura", Action::GraceNote, int(NoteType::APPOGGIATURA), false, note },
                { u"Quarter Grace Note", Action::GraceNote, int(NoteType::GRACE4), false, note },
                { u"16th Grace Note", Action::GraceNote, int(NoteType::GRACE16), false, note },
                { u"32nd Grace Note", Action::GraceNote, int(NoteType::GRACE32), false, note },
                { u"Eighth Grace Note After", Action::GraceNote, int(NoteType::GRACE8_AFTER), false, note },
                { u"16th Grace Note After", Action::GraceNote, int(NoteType::GRACE16_AFTER), false, note },
                { u"32nd Grace Note After", Action::GraceNote, int(NoteType::GRACE32_AFTER), false, note },
                { u"Laissez Vibrer", Action::LaissezVibrer, 0, false, note },
                { u"Toggle Incoming Partial Tie", Action::PartialTie, 0, false, note },
                { u"Toggle Outgoing Partial Tie", Action::PartialTie, 1, false, note },
                { u"Automatic Beaming", Action::BeamMode, int(BeamMode::AUTO), false, selected },
                { u"No Beam", Action::BeamMode, int(BeamMode::NONE), false, selected },
                { u"Start Beam", Action::BeamMode, int(BeamMode::BEGIN), false, selected },
                { u"Join Beam", Action::BeamMode, int(BeamMode::MID), false, selected },
                { u"End Beam", Action::BeamMode, int(BeamMode::END), false, selected },
                { u"Break Inner Beam (16th)", Action::BeamMode, int(BeamMode::BEGIN16), false, selected },
                { u"Break Inner Beam (32nd)", Action::BeamMode, int(BeamMode::BEGIN32), false, selected },
            };
            rows.insert(rows.end(), std::begin(extra), std::end(extra));
            break;
        }
        case EditPanel::Repeats: {
            title = uiText(u"Repeats and Rehearsal Marks");
            const bool measure = m_score.measureSettings().has_value();
            rows = {
                { u"Toggle Start Repeat", Action::RepeatBarline, 1, false, measure },
                { u"Toggle End Repeat", Action::RepeatBarline, 0, false, measure },
                { u"First Ending", Action::RepeatEnding, 1, false, measure },
                { u"Second Ending", Action::RepeatEnding, 2, false, measure },
                { u"Second Ending (Open)", Action::RepeatEnding, -2, false, measure },
                { u"Third Ending", Action::RepeatEnding, 3, false, measure },
                { u"D.C.", Action::RepeatJump, int(JumpType::DC), false, measure },
                { u"D.C. al Fine", Action::RepeatJump, int(JumpType::DC_AL_FINE), false, measure },
                { u"D.C. al Coda", Action::RepeatJump, int(JumpType::DC_AL_CODA), false, measure },
                { u"D.S.", Action::RepeatJump, int(JumpType::DS), false, measure },
                { u"D.S. al Fine", Action::RepeatJump, int(JumpType::DS_AL_FINE), false, measure },
                { u"D.S. al Coda", Action::RepeatJump, int(JumpType::DS_AL_CODA), false, measure },
                { u"Segno", Action::RepeatMarker, int(MarkerType::SEGNO), false, measure },
                { u"Coda", Action::RepeatMarker, int(MarkerType::CODA), false, measure },
                { u"To Coda", Action::RepeatMarker, int(MarkerType::TOCODA), false, measure },
                { u"Fine", Action::RepeatMarker, int(MarkerType::FINE), false, measure },
                { u"Add Rehearsal Mark…", Action::RehearsalMark, 0, false, measure },
                { u"Edit Rehearsal Mark…", Action::RehearsalMark, 1, false, m_score.selectedRehearsalMark().has_value() },
                { u"Save with Repeats Unrolled…", Action::SaveUnrolled },
            };
            for (size_t i = 0; i < repeatFieldTitles.size(); ++i) {
                if (m_score.repeatField(static_cast<RepeatField>(i))) {
                    rows.insert(rows.begin(), { repeatFieldTitles[i], Action::RepeatEdit, static_cast<int>(i) });
                }
            }
            break;
        }
        case EditPanel::Midi: {
            title = m_learningMidi ? uiText(u"Play a note or press a controller")
                    : m_midiStatus.startsWith(u"Connected · ")
                    ? uiText(u"Connected · %1").arg(m_midiStatus.mid(std::u16string_view(u"Connected · ").size()))
                    : uiMessage(m_midiStatus);
            rows = {
                { u"Connect USB MIDI", Action::MidiConnect, 1 },
                { u"Find Bluetooth MIDI", Action::MidiConnect, 2 },
                { u"Disconnect MIDI", Action::MidiConnect, 0 },
            };
            for (size_t i = 0; i < m_midiRemote.size(); ++i) {
                const int binding = m_midiRemote[i];
                const String trigger = binding < 0 ? uiText(u"Unassigned") : (binding >= 2048 ? uiText(u"CC ") : uiText(u"Note "))
                                       + String::number(binding % 128) + uiText(u" (channel %1)").arg((binding / 128) % 16 + 1);
                rows.push_back({ uiText(midiRemoteCommands[i].title) + u" · " + trigger, Action::MidiLearn, static_cast<int>(i), m_learningMidi == i });
            }
            rows.push_back({ u"Clear MIDI remote assignments", Action::MidiClear });
            break;
        }
        case EditPanel::InstrumentResetConfirm:
            title=uiText(u"Reset all formatting?");
            rows={{u"Reset instrument formatting",Action::InstrumentResetFormatting,1},{u"Cancel",Action::EditPanelClose}};
            break;
        case EditPanel::InstrumentSetup: case EditPanel::InstrumentStaffSettings: case EditPanel::InstrumentStaffTypes:
            return; // Compact popups are rendered above.
        case EditPanel::ScoreText: {
            title = uiText(u"Text and Harmony");
            constexpr std::pair<ScoreTextKind, const char16_t*> options[] {
                { ScoreTextKind::Title, u"Title" }, { ScoreTextKind::Subtitle, u"Subtitle" },
                { ScoreTextKind::Composer, u"Composer" }, { ScoreTextKind::Lyricist, u"Lyricist" },
                { ScoreTextKind::Lyrics, u"Lyrics" }, { ScoreTextKind::Chord, u"Chord Symbol" },
                { ScoreTextKind::Roman, u"Roman Numeral Analysis" }, { ScoreTextKind::Nashville, u"Nashville Number" },
                { ScoreTextKind::FiguredBass, u"Figured Bass" }, { ScoreTextKind::Staff, u"Staff Text" },
                { ScoreTextKind::System, u"System Text" }, { ScoreTextKind::Expression, u"Expression" },
                { ScoreTextKind::Tempo, u"Tempo Text" }, { ScoreTextKind::Rehearsal, u"Rehearsal Mark" },
                { ScoreTextKind::Fingering, u"Fingering" }, { ScoreTextKind::GuitarLeft, u"Guitar Left Hand Fingering" },
                { ScoreTextKind::GuitarRight, u"Guitar Right Hand Fingering" }, { ScoreTextKind::StringNumber, u"String Number" },
                { ScoreTextKind::Sticking, u"Sticking" }, { ScoreTextKind::Frame, u"Frame Text" },
            };
            for (const auto& [kind, name] : options) {
                rows.push_back({ name, Action::ScoreText, int(kind), false, m_score.canAddScoreText(kind) });
            }
            break;
        }
        case EditPanel::PartSetup: {
            const auto names = m_score.partNames();
            title = uiText(u"Part Setup");
            if (m_partSettingsIndex >= names.size()) {
                break;
            }
            title = names[m_partSettingsIndex];
            rows = {
                { u"Rename…", Action::PartRename },
                { u"Copy…", Action::PartCopy },
                { u"Reset layout", Action::PartReset },
                { u"Remove part", Action::PartRemove, static_cast<int>(m_partSettingsIndex) },
            };
            const auto included = m_score.partInstrumentIds(m_partSettingsIndex);
            const auto instruments = m_score.masterInstruments();
            for (size_t i = 0; i < instruments.size(); ++i) {
                const auto& part = instruments[i];
                const bool checked = std::find(included.begin(), included.end(), part.id) != included.end();
                rows.push_back({ uiText(u"Include · ") + part.name, Action::PartInclude, static_cast<int>(i), checked });
            }
            const auto staves = m_score.partStaves(m_partSettingsIndex);
            if (!staves.empty()) {
                m_partStaff = std::min(m_partStaff, staves.size() - 1);
                for (size_t i = 0; i < staves.size(); ++i) {
                    rows.push_back({ uiText(u"Show staff %1 · ").arg(i + 1) + staves[i].name,
                                     Action::PartStaffVisibility, static_cast<int>(i), staves[i].visible });
                }
                for (size_t voice = 0; voice < staves[m_partStaff].voices.size(); ++voice) {
                    rows.push_back({ uiText(u"Staff %1 · Voice %2").arg(m_partStaff + 1, voice + 1), Action::PartVoiceVisibility,
                                     static_cast<int>(voice), staves[m_partStaff].voices[voice] });
                }
                rows.push_back({ u"Next staff for voice controls", Action::PartVoiceVisibility, -1, false, staves.size() > 1 });
            }
            break;
        }
        }

        constexpr Action close = Action::EditPanelClose;
        const auto panel = dialogBounds(screen, close, { 430., 365. }, { 285., 143. });
        const double width = panel.width(), height = panel.height();
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        windowTheme::frame(painter, panel);
        label(painter, uiFitRow(painter,RectF(panel.left() + 10., panel.top() + 13., width - 20., 26.),42.), title, 16, Color("#111132"));

        if (*m_editPanel == EditPanel::TabFrets) {
            // Direct full-fret keypad; keeps all standard 0–24 fret buttons
            // visible without horizontal scrolling on a typical phone.
            const RectF grid = panel.adjusted(8., 44., -8., -42.);
            m_editList=grid;
            const int columns = 5;
            const int rowCount = std::max(1, (int(rows.size()) + columns - 1) / columns);
            const double h=grid.height()/rowCount;
            const auto padding=uiCutoutScrollPadding(painter,grid,h);
            const auto content=grid.height()+padding.total();
            const auto area=listScrollContent(grid,content);
            const auto w=area.width()/columns;
            m_editOffset=std::clamp(m_editOffset,0.,std::max(0.,content-grid.height()));
            painter.save();painter.setClipRect(area);
            for (size_t i = 0; i < rows.size(); ++i) {
                const auto& row = rows[i];
                const auto original=RectF(area.left() + (i % columns) * w + 2., area.top() + padding.leading + (i / columns) * h + 2.-m_editOffset, w - 4., h - 4.);
                const auto cell=uiFitControl(painter,original,24.,20.);
                if(!cell.isValid()||!cell.intersects(area))continue;
                // Large, individually readable touch keys. Use the same
                // shared rounded surfaces and selected tone as other controls.
                windowTheme::fill(painter, cell, row.checked ? windowTheme::selected : windowTheme::secondary);
                label(painter, cell, row.title, 18, windowTheme::title, AlignCenter);
                formHit(m_buttons,cell,row.action,row.argument,row.title,true,area,row.checked);
            }
            painter.restore();
            drawListScrollBar(painter,grid,content,m_editOffset,&m_buttons);
            button(painter, RectF(panel.right() - 65., panel.bottom() - 34., 58., 29.), u"Done", close);
            return;
        }
        constexpr double rowHeight = 29.;
        m_editList = panel.adjusted(8., 40., -8., -38.);
        const size_t perPage = std::max(1, static_cast<int>((height - 78.) / rowHeight));
        const size_t count = rows.size();
        const auto padding=uiCutoutScrollPadding(painter,m_editList,rowHeight);
        const auto content=count*rowHeight+padding.total();
        m_editOffset = std::clamp(m_editOffset, 0., std::max(0., content - m_editList.height()));
        const size_t first = size_t(std::max(0.,m_editOffset-padding.leading) / rowHeight);
        if (!count) {
            label(painter, panel.adjusted(10., 42., -10., -42.), u"No rehearsal marks", 13, Color("#536073"), AlignCenter);
        }
        painter.save();
        painter.setClipRect(m_editList);
        for (size_t index = first; index < std::min(count, first + perPage + 2); ++index) {
            const auto& row = rows[index];
            const auto bounds=uiFitRow(painter,RectF(panel.left() + 8., panel.top() + 40. + padding.leading + rowHeight * index - m_editOffset, listScrollContent(m_editList,content).width(), rowHeight),48.);
            if(!bounds.isValid())continue;
            button(painter, bounds, row.title, row.action, row.checked, row.argument, row.enabled, true, m_editList);
        }
        painter.restore();
        drawListScrollBar(painter, m_editList, content, m_editOffset, &m_buttons);
        const double y = panel.bottom() - 34.;
        button(painter, RectF(panel.left() + 7., y, 53., 29.), u"Prev", Action::EditPanelPage, false, -1, m_editOffset > 0.);
        button(painter, RectF(panel.left() + 63., y, 53., 29.), u"Next", Action::EditPanelPage, false, 1, m_editOffset + m_editList.height() < content);
        if (*m_editPanel == EditPanel::Rehearsal) {
            button(painter, RectF(panel.right() - 150., y, 78., 29.), u"Find…", Action::RehearsalFind);
        } else if (*m_editPanel == EditPanel::Shortcuts) {
            button(painter, RectF(panel.right() - 134., y, 64., 29.), u"Reset", Action::ShortcutReset);
        }
        button(painter, RectF(panel.right() - 65., y, 58., 29.), u"Done", close);

    }

    void navigateSelection(int direction, bool extend)
    {
        if (!m_selectEnabled && !m_editEnabled) {
            return;
        }
        m_rangeAnchored = false;
        if (const auto location = m_score.moveSelection(direction, extend && m_selectEnabled)) {
            const RectF focus(location->center.x() - 8., location->center.y() - 8., 16., 16.);
            revealCursor(location->page, focus);
            m_timelineAnchor.reset();
            requestFrame();
        }
    }

    void resetPartView()
    {
        m_rangeAnchored = false;
        m_timeline.reset();
        m_timelineAnchor.reset();
        m_home = false;
        m_page = 0;
        m_pan = {};
        m_zoom = 1.;
        m_followInput = false;
        m_revealPartTab = true;
        m_instrumentIndex = 0;
        m_instrumentScroll = 0.;
        m_mixerView.scrollX = m_mixerView.scrollY = 0.;
        if (panelOpen(Panel::Mixer)) {
            updateMixerScore(m_score.mixerOverview());
        }
    }

    void finishDocumentDialog(bool save)
    {
        if (!m_pendingDocument) {
            return;
        }
        if (*m_pendingDocument == Action::Save) {
            m_pendingDocument.reset();
            if (save) {
                overwriteOriginal();
            } else {
                chooseSaveLocation(FileRequest::Save);
            }
            return;
        }
        if (save && requiresSaveAs()) {
            chooseSaveLocation(FileRequest::SaveBeforeSwitch);
            return;
        }
        if (save && !overwriteOriginal()) {
            m_pendingDocument.reset();
            return;
        }
        const Action pending = *m_pendingDocument;
        m_pendingDocument.reset();
        openDocument(pending);
    }

    bool editsScore(Action action) const
    {
        switch (action) {
        case Action::PaletteApply: return !m_paletteEditing;
        case Action::TabString: case Action::TabFret: case Action::TabAdvance:
        case Action::PianoKey: case Action::PercussionPad: case Action::Pad: case Action::Accidental:
        case Action::Voice: case Action::Tie: case Action::PartialTie: case Action::LaissezVibrer:
        case Action::Slur: case Action::Tremolo: case Action::Articulation: case Action::Triplet:
        case Action::Tuplet: case Action::CustomTuplet: case Action::GraceNote: case Action::Flip:
        case Action::BeamMode: case Action::PitchDown: case Action::PitchUp: case Action::Visibility:
        case Action::Delete: case Action::Cut: case Action::Paste: case Action::SwapClipboard:
        case Action::Clef: case Action::KeySignature: case Action::TimeSignature: case Action::Dynamic:
        case Action::MeasureEdit: case Action::AppendMeasure: case Action::MeasureStretch:
        case Action::ScoreUtility: case Action::ExchangeVoices: case Action::ScoreText:
        case Action::PluginRun: case Action::PluginColorNotes: case Action::PluginCourtesyAccidentals:
        case Action::Undo: case Action::Redo: case Action::HistoryJump: case Action::FretAdd:
        case Action::RepeatBarline: case Action::RepeatEnding: case Action::RepeatMarker:
        case Action::RepeatJump: case Action::RepeatEdit: case Action::RehearsalMark:
        case Action::InspectorAdjust: case Action::InspectorChoice: case Action::InspectorBeamMode:
        case Action::InspectorParentheses: case Action::InspectorReset: case Action::InspectorSaveStyle:
        case Action::InspectorArrange: case Action::InspectorFlagStyle: case Action::InspectorFeathering:
        case Action::InspectorBarlineDefaults: case Action::InspectorAmbitusMatch: case Action::InspectorTremoloPoint: case Action::InspectorBarlinePreset:
        case Action::InspectorColor: case Action::InspectorHead: case Action::InspectorText: case Action::InspectorFretFinger:
        case Action::BrailleCommit: case Action::TouchChord: case Action::NoteInput: return true;
        default: return false;
        }
    }

    void activate(Action action, int argument = 0)
    {
        m_scroll.stop();
        const bool readerDownloadAction=m_soundLibraryOpen&&(
            action==Action::SoundLibraryClose||action==Action::SoundLibrarySearch||action==Action::SoundLibraryPage
            ||action==Action::SoundLibraryToggle||action==Action::SoundLibrarySelected||action==Action::PackageLibraryTab
            ||action==Action::PackageLibrarySelectAll||action==Action::PackageLibraryPause||action==Action::PackageLibraryActivate
            ||action==Action::PackageLibraryRemove||action==Action::PackageLibraryCancelRemove||action==Action::PackageLibraryConfirmRemove
            ||action==Action::TextAndroidKeyboard||action==Action::TextAppKeyboard||action==Action::TextCharacter||action==Action::TextShift
            ||action==Action::TextLanguage||action==Action::TextErase||action==Action::TextCancel||action==Action::TextConfirm);
        if (m_reader && action != Action::ReaderMode && action != Action::ReaderDirection && action != Action::ReaderFit
            && action != Action::ReaderTempo && action != Action::Play && action != Action::PlaybackFollow
            && action != Action::BlockInput && !readerDownloadAction) return;
        if (m_publish && (action == Action::ToggleEditing || action == Action::ToggleSelection
                          || action == Action::ProjectProperties || action == Action::LayoutDialog
                          || action == Action::StyleImport || action == Action::DrumsetImport
                          || action == Action::Parts || action == Action::AddInstruments || action == Action::Instruments
                          || action == Action::PaletteMaster || action == Action::Mixer || action == Action::Properties
                          || action == Action::PaletteApply || action == Action::EditPanel || editsScore(action))) {
            m_menu = m_submenu = Menu::None;
            m_notice = uiText(u"Back to Score to edit");
            requestFrame();
            return;
        }
        if (!m_selectEnabled && !m_editEnabled && (action == Action::SelectAll || action == Action::SelectSection
                                                   || action == Action::SelectSimilar)) {
            return;
        }
        if (!m_editEnabled && editsScore(action)) {
            m_menu = m_submenu = Menu::None;
            m_notice = u"Enable editing on the note input toolbar";
            requestFrame();
            return;
        }
        if (m_scoreDrag || m_scoreTouchDrag.pending()) {
            cancelScoreGesture();
            m_scrolling = false;
            m_dragging = true;
        }
        if (action == Action::CatalogHighlight && m_catalog.isOpen()) {
            const auto now = windowClock();
            if (m_lastCatalogRow == argument && now - m_lastCatalogTap < 350.) {
                action = m_catalog.pickingInstrument() ? Action::CatalogDone : Action::CatalogAdd;
                m_lastCatalogRow = -1;
            } else {
                m_lastCatalogRow = argument;
                m_lastCatalogTap = now;
            }
        } else {
            m_lastCatalogRow = -1;
        }
        if (m_catalog.isOpen() && m_catalog.activate(action, argument)) {
            if(action==Action::CatalogCancel && m_staffReplacementDraft && !m_catalog.isOpen()){
                m_layoutDialog=std::move(m_staffReplacementDraft);
                m_staffReplacementDraft.reset();
            }
            requestFrame();
            return;
        }
        if (action == Action::Menu) {
            const auto selected = static_cast<Menu>(argument);
            m_menu = m_menu == selected ? Menu::None : selected;
            if (m_menu == Menu::File) {
                m_recentScores.refresh();
            }
            m_mainMenuPopup = {};
            m_submenuPopup = {};
            m_submenu = Menu::None;
            closeMixerCascadeAfter(0);
            if(mixerCascadeOpen())m_mixerCascadeLeft=m_contextMenuOrigin.x()>m_canvas.right()*.5;
            requestFrame();
            return;
        }
        if (action == Action::MenuSubmenu) {
            if(mixerCascadeOpen()){
                for(size_t i=mixerCascadeDepth()+1;i>0;--i){
                    const auto choices=currentMenuChoices(mixerCascadeMenu(i-1));
                    const auto row=std::find_if(choices.begin(),choices.end(),[&](const auto& choice){return choice.action==action&&choice.argument==argument&&choice.enabled;});
                    if(row!=choices.end()){openMixerCascadeChild(i-1,Menu(argument),size_t(row-choices.begin()));requestFrame();break;}
                }
                return;
            }
            const auto choices = currentMenuChoices(m_menu);
            const auto row = std::find_if(choices.begin(), choices.end(), [&](const auto& choice) {
                return choice.action == action && choice.argument == argument && choice.enabled;
            });
            if (row != choices.end()) {
                openSubmenu(static_cast<Menu>(argument), static_cast<size_t>(row - choices.begin()));
                requestFrame();
            }
            return;
        }
        if (action == Action::BlockInput && m_menu != Menu::None) {
            return;
        }
        m_menu = m_submenu = Menu::None;
        if (m_editPanel == EditPanel::Context && action != Action::EditPanelPage) {
            m_editPanel.reset();
        }
        switch (action) {
        case Action::Menu: case Action::MenuSubmenu: break;
        case Action::Home: case Action::HomeRecent: case Action::HomeHelp: case Action::HomeLibrary: case Action::HomeCloud:
            leavePublish();
            stopAudio();
            m_home = true;
            m_homeScreen.show(action == Action::HomeHelp ? HomeScreen::Tab::Help
                              : action == Action::HomeLibrary ? HomeScreen::Tab::Library
                              : action == Action::HomeCloud ? HomeScreen::Tab::Cloud : HomeScreen::Tab::Recent);
            m_recentScores.refresh();
            m_scoreLibrary.refresh();
            break;
        case Action::CloudAccountWebsite:
            // The ordinary browser handles sign-in, cookies, downloads and uploads.
            // Do not collect passwords, reuse browser tokens or impersonate the desktop API.
            if (!openWebPage(m_activity, "https://musescore.com/my-scores")) {
                m_notice = u"Could not open MuseScore.com";
            }
            break;
        case Action::DesktopDensity: setInterfaceScale(0); break;
        case Action::HomeGrid: case Action::HomeList: m_homeScreen.setGrid(action == Action::HomeGrid); break;
        case Action::LearnTab: m_homeScreen.learnTab(argument); break;
        case Action::LearnVideo: {
            if (!m_preferences.showVideo) {
                m_notice = uiText(u"Enable video lessons in Preferences");
                break;
            }
            const auto url = HomeScreen::videoUrl(argument);
            if (url.empty() || !openWebPage(m_activity, url.c_str())) {
                m_notice = u"Could not open video";
            }
            break;
        }
        case Action::LearnCourse:
            if (!openWebPage(m_activity, "https://www.masteringmusescore.com/musescore4")) {
                m_notice = u"Could not open course";
            }
            break;
        case Action::LibrarySearch: openTextEntry(TextPurpose::SearchLibrary, m_homeScreen.libraryQuery()); break;
        case Action::ProjectProperties:
            if (m_score.pageCount()) {
                m_projectMetadata = m_score.projectMetadata();
                m_showCustomMetadata = false;
                m_customMetadataPage = 0;
            }
            break;
        case Action::ProjectPropertiesSave:
            if (m_projectMetadata) {
                if (*m_projectMetadata != m_score.projectMetadata() && !m_score.setProjectMetadata(*m_projectMetadata)) {
                    m_notice = u"Could not edit project properties";
                }
                m_projectMetadata.reset();
            }
            break;
        case Action::ProjectPropertiesCancel: m_projectMetadata.reset(); break;
        case Action::ProjectMetadataTab: m_showCustomMetadata = !m_showCustomMetadata; break;
        case Action::ProjectMetadataPage: m_customMetadataPage = std::max(0, m_customMetadataPage + argument); break;
        case Action::ProjectMetadataAdd:
            if (m_projectMetadata) {
                m_customMetadataKey.reset();
                openTextEntry(TextPurpose::CustomMetadataName, {});
            }
            break;
        case Action::ProjectMetadataRename: case Action::ProjectMetadataValue: case Action::ProjectMetadataRemove:
            if (m_projectMetadata && static_cast<size_t>(argument) < m_projectMetadata->custom.size()) {
                auto& fields = m_projectMetadata->custom;
                const auto field = std::next(fields.begin(), argument);
                if (action == Action::ProjectMetadataRemove) {
                    fields.erase(field);
                } else {
                    const bool rename = action == Action::ProjectMetadataRename;
                    m_customMetadataKey = field->first;
                    openTextEntry(rename ? TextPurpose::CustomMetadataName : TextPurpose::CustomMetadataValue,
                                  rename ? field->first : field->second);
                }
            }
            break;
        case Action::InspectorFretFinger: {
            const auto fingers = m_score.inspectorFingerings();
            if (argument >= 0 && size_t(argument) < fingers.size()) {
                m_inspectorFinger = argument;
                m_inspectorField = ItemProperty::NativeFretFingerings;
                openTextEntry(TextPurpose::Inspector, fingers[argument] <= 0 ? String() : String::number(fingers[argument]));
            }
            break;
        }
        case Action::InspectorText: {
            m_inspectorFinger = -1;
            m_inspectorField = static_cast<ItemProperty>(argument);
            const auto current = m_score.itemProperty(m_inspectorField);
            const bool number = itemPropertySpec(m_inspectorField).control == ItemPropertyControl::Number;
            openTextEntry(TextPurpose::Inspector, current.mixed ? String() : number ? String::number(current.number, 2) : current.text);
            break;
        }
        case Action::InspectorMore: case Action::InspectorSection: case Action::InspectorPopup: case Action::InspectorTab:
            m_inspector.activate(action, argument, m_score);
            break;
        case Action::InspectorGridSnap:
            m_inspector.activate(action, argument, m_score);
            m_preferences.snapToGrid = m_score.snapToGrid();
            saveInterfacePreferences(m_interfacePreferencesPath, m_preferences);
            break;
        case Action::InspectorGridConfig:
            m_gridPending = std::array { m_preferences.horizontalGrid, m_preferences.verticalGrid };
            break;
        case Action::InspectorGridAdjust:
            if (m_gridPending && argument != 0 && std::abs(argument) <= 2) {
                auto& value = (*m_gridPending)[std::abs(argument) - 1];
                value = std::clamp(value + (argument > 0 ? 1 : -1), 1, 20);
            }
            break;
        case Action::InspectorGridApply:
            if (m_gridPending) {
                m_preferences.horizontalGrid = (*m_gridPending)[0];
                m_preferences.verticalGrid = (*m_gridPending)[1];
                applySnapPreferences();
                saveInterfacePreferences(m_interfacePreferencesPath, m_preferences);
                m_gridPending.reset();
            }
            break;
        case Action::InspectorGridCancel: m_gridPending.reset(); break;
        case Action::InspectorPick: case Action::InspectorAdjust: case Action::InspectorChoice: case Action::InspectorStyle:
        case Action::InspectorSaveStyle: case Action::InspectorColor: case Action::InspectorHead:
        case Action::InspectorBeamMode: case Action::InspectorReset: case Action::InspectorParentheses:
        case Action::InspectorArrange: case Action::InspectorFlagStyle: case Action::InspectorFeathering:
        case Action::InspectorBarlineDefaults: case Action::InspectorAmbitusMatch: case Action::InspectorTremoloPoint: case Action::InspectorBarlinePreset:
            if (action != Action::InspectorPick || argument == int(ItemProperty::Reset)
                || itemPropertySpec(ItemProperty(argument)).control != ItemPropertyControl::Choice) {
                stopAudio();
            }
            m_inspector.activate(action, argument, m_score);
            break;
        case Action::LayoutDialog: {
            const auto kind = static_cast<LayoutDialogKind>(argument);
            if (!m_score.canChangeLayout() || (kind == LayoutDialogKind::Measure && !m_score.measureSettings())
                || (kind == LayoutDialogKind::Staff && !m_score.staffSettings()) || (kind == LayoutDialogKind::Harp && !m_score.harpPedals())
                || (kind == LayoutDialogKind::Strings && !m_score.stringTuningSettings())
                || (kind == LayoutDialogKind::Drums && !m_score.drumset())
                || (kind == LayoutDialogKind::Capo && !m_score.capoSettings())
                || (kind == LayoutDialogKind::Harmony && !m_score.canRealizeHarmony())
                || (kind == LayoutDialogKind::FretLegend && m_score.fretLegendOrder().empty())
                || (kind == LayoutDialogKind::Elements && !m_score.hasSelection())) {
                break;
            }
            m_layoutDialog.emplace(kind, m_score);
            break;
        }
        case Action::LayoutPick: case Action::LayoutAdjust: case Action::LayoutMore: case Action::LayoutTab: case Action::LayoutReset:
            if (m_layoutDialog) {
                if (action == Action::LayoutPick || action == Action::LayoutAdjust) {
                    stopAudio();
                }
                m_layoutDialog->change(action, argument, m_score);
            }
            break;
        case Action::LayoutText:
            if (m_layoutDialog && !m_layoutDialog->textLabel(static_cast<size_t>(argument)).empty()) {
                m_layoutTextField = static_cast<size_t>(argument);
                openTextEntry(TextPurpose::Layout, m_layoutDialog->textValue(m_layoutTextField));
            }
            break;
        case Action::LayoutApply:
            if (m_layoutDialog) {
                stopAudio();
                if (m_layoutDialog->apply(m_score) && argument == 0) {
                    m_layoutDialog.reset();
                }
            }
            break;
        case Action::LayoutCancel:
            if (m_layoutDialog && !m_layoutDialog->goBack()) {
                m_layoutDialog.reset();
            }
            break;
        case Action::RunLayoutCommand:
            stopAudio();
            m_score.runLayoutCommand(static_cast<LayoutCommand>(argument));
            break;
        case Action::StyleImport:
            requestFile(FileRequest::ImportStyle, DocumentPicker::Open);
            break;
        case Action::StyleExport:
            requestFile(FileRequest::SaveStyle, DocumentPicker::Create, "application/octet-stream", u"MuseScore style.mss");
            break;
        case Action::DrumsetImport:
            requestFile(FileRequest::ImportDrumset, DocumentPicker::Open);
            break;
        case Action::DrumsetExport:
            requestFile(FileRequest::SaveDrumset, DocumentPicker::Create, "application/octet-stream", u"MuseScore drumset.drm");
            break;
        case Action::MetadataField:
            if (static_cast<size_t>(argument) < std::size(scoreMetadataFields) && (m_projectMetadata || m_catalog.editingDetails())) {
                const auto& metadata = m_projectMetadata ? m_projectMetadata->basic : m_catalog.metadata();
                m_metadataField = static_cast<size_t>(argument);
                openTextEntry(TextPurpose::Metadata, metadata.*(scoreMetadataFields[m_metadataField].value));
            } else if (m_projectMetadata && static_cast<size_t>(argument) >= std::size(scoreMetadataFields)
                       && static_cast<size_t>(argument) < std::size(scoreMetadataFields) + std::size(scoreProjectDetailFields)) {
                m_metadataField = static_cast<size_t>(argument);
                const auto& field = scoreProjectDetailFields[m_metadataField - std::size(scoreMetadataFields)];
                openTextEntry(TextPurpose::Metadata, m_projectMetadata->details.*(field.value));
            }
            break;
        case Action::LibrarySort: m_homeScreen.toggleLibraryOrder(); break;
        case Action::LibrarySave: saveToLibrary(); break;
        case Action::LibraryRemove:
            m_libraryRemoving = !m_libraryId.empty() && !m_libraryRemoving;
            break;
        case Action::LibraryConfirmRemove:
            if (m_libraryRemoving) {
                // A confirmed removal must leave the open document available for a later Save.
                if (m_scoreLibrary.removeLibraryScore(m_libraryId)) {
                    m_libraryId.clear();
                    m_notice = u"Removed from Library. The score is still open.";
                } else {
                    m_notice = u"Could not remove the Library copy";
                }
                m_libraryRemoving = false;
            }
            break;
        case Action::PluginManager:
            m_notice = m_extensions.loaded() ? String() : uiText(u"Could not load extension settings");
            m_pluginManagerOpen = !m_pluginManagerOpen;
            break;
        case Action::PluginToggleColorNotes: toggleColorNotes(); break;
        case Action::PluginImport: requestFile(FileRequest::ImportExtension, DocumentPicker::Open); break;
        case Action::PluginBrowse:
            if (argument < 0 && m_extensionIndex > 0) {
                --m_extensionIndex;
            } else if (argument > 0 && m_extensionIndex + 1 < m_extensions.entries().size()) {
                ++m_extensionIndex;
            }
            break;
        case Action::PluginToggle:
            if (argument >= 0 && !m_extensions.toggle(size_t(argument))) {
                m_notice = u"Could not save extension settings";
            }
            break;
        case Action::PluginRemove:
            if (argument >= 0 && m_extensions.remove(size_t(argument))) {
                m_extensionIndex = std::min(m_extensionIndex, m_extensions.entries().empty() ? 0 : m_extensions.entries().size() - 1);
                m_notice = u"Extension removed";
            } else {
                m_notice = u"Could not save extension settings";
            }
            break;
        case Action::PluginRun:
            if (argument >= 0 && size_t(argument) < m_extensions.entries().size()
                && m_extensions.entries()[size_t(argument)].enabled && !m_home && m_score.canChangeLayout()) {
                stopAudio();
                runNativeExtension(m_extensions.entries()[size_t(argument)]);
                m_pluginManagerOpen = false;
            }
            break;
        case Action::PluginCourtesyAccidentals:
            if (!m_home && m_score.canChangeLayout()) {
                stopAudio();
                m_notice = m_score.addCourtesyAccidentals() ? String() : uiText(u"No courtesy accidentals needed");
            }
            break;
        case Action::PluginColorNotes:
            if (m_colorNotesEnabled && !m_home && m_score.canChangeLayout()) {
                stopAudio();
                m_notice = m_score.colorNotesByPitch() ? String() : uiText(u"No notes to color");
            }
            break;
        case Action::Diagnostics: case Action::CheckUpdate:
            if (!finishPreferences(true)) {
                break;
            }
            if (action == Action::CheckUpdate) {
                startUpdateCheck();
            } else {
                m_supportOpen = true;
                m_supportUpdate = false;
            }
            break;
        case Action::SupportClose: m_supportOpen = false; break;
        case Action::CopyDiagnostics: {
            String report;
            for (const auto& line : diagnostics()) {
                report += line + u"\n";
            }
            if (writeSystemClipboard("text/plain", report.toUtf8())) {
                m_privateClipboard = false;
                m_notice = u"Diagnostics copied";
            }
            break;
        }
        case Action::ReleasePage:
            openWebPage(m_activity, releasePage);
            break;
        case Action::Handbook:
            if (!openWebPage(m_activity, "https://handbook.musescore.org/")) {
                m_notice = u"Could not open the handbook";
            }
            break;
        case Action::SelectAll:
            m_score.endNoteInput();
            m_score.selectAll();
            m_timelineAnchor.reset();
            break;
        case Action::SelectSection:
            m_score.endNoteInput();
            m_score.selectSection();
            m_timelineAnchor.reset();
            break;
        case Action::ClearSelection:
            m_score.clearSelection();
            m_rangeAnchored = false;
            m_timelineAnchor.reset();
            break;
        case Action::EditPanel:
            if (argument >= int(EditPanel::Context) && argument <= int(EditPanel::ScoreText)) {
                m_editPanel = static_cast<EditPanel>(argument);
                m_editOffset = 0.;
                m_rehearsalQuery.clear();
                m_shortcutCapture.reset();
            }
            break;
        case Action::EditPanelClose: m_staffTypesOpen = false; m_editPanel.reset(); m_shortcutCapture.reset(); m_learningMidi.reset(); break;
        case Action::EditPanelPage:
            m_editOffset += argument * std::max(29., std::floor(m_editList.height() / 29.) * 29.);
            break;
        case Action::ToggleEditing: case Action::ToggleSelection:
            if (action == Action::ToggleEditing) {
                m_editEnabled = !m_editEnabled;
            } else {
                m_selectEnabled = !m_selectEnabled;
                m_selectionMode = SelectionMode::Single;
            }
            m_rangeAnchored = false;
            m_lastScoreTapTime = 0;
            m_timelineAnchor.reset();
            cancelScoreGesture();
            if (!m_editEnabled) {
                m_score.endNoteInput();
                m_realtimeDue.reset();
            }
            if (!m_selectEnabled && !m_editEnabled) {
                m_score.clearSelection();
                m_notice = u"Pan and zoom only";
            } else {
                m_notice = m_editEnabled ? uiText(u"Editing enabled") : uiText(u"Selection only");
            }
            break;
        case Action::SelectMode:
            m_rangeAnchored = false;
            m_selectEnabled = true;
            m_lastScoreTapTime = 0;
            if (argument >= int(SelectionMode::Single) && argument <= int(SelectionMode::Range)) {
                m_selectionMode = static_cast<SelectionMode>(argument);
                m_score.endNoteInput();
                if (m_selectionMode == SelectionMode::Range) {
                    m_score.clearSelection();
                }
                m_notice = m_selectionMode == SelectionMode::Range ? uiText(u"Tap the first and last measures")
                           : m_selectionMode == SelectionMode::Add ? uiText(u"Tap items to add or remove them") : String();
                m_timelineAnchor.reset();
            }
            break;
        case Action::SelectSimilar:
            m_notice = m_score.selectSimilar(argument != 0) ? String() : uiText(u"Select one item first");
            break;
        case Action::FilterAll: {
            // Desktop bulk actions preserve the voice buttons. The "All"
            // checkbox only controls the notation elements section.
            const auto filters = m_score.selectionFilters();
            for (size_t i = argument < 2 ? 4 : 12; i < filters.size(); ++i) {
                if ((argument < 2 || i + 1 != filters.size()) && filters[i].included != bool(argument & 1)) {
                    m_score.toggleSelectionFilter(i);
                }
            }
            break;
        }
        case Action::SelectionFilterToggle: m_score.toggleSelectionFilter(static_cast<size_t>(argument)); break;
        case Action::SelectionFilterReset: m_score.resetSelectionFilters(); break;
        case Action::RehearsalFind: openTextEntry(TextPurpose::Rehearsal, m_rehearsalQuery); break;
        case Action::RehearsalJump:
            if (argument >= 0) {
                jumpToMeasure(static_cast<size_t>(argument));
            }
            m_editPanel.reset();
            break;
        case Action::HistoryJump:
            stopAudio();
            m_score.endNoteInput();
            m_score.goToHistory(static_cast<size_t>(argument));
            m_timelineAnchor.reset();
            break;
        case Action::ShortcutPick:
            if (argument >= 0 && static_cast<size_t>(argument) < m_shortcuts.size()) {
                m_shortcutCapture = static_cast<size_t>(argument);
                m_shortcutError = false;
            }
            break;
        case Action::ShortcutReset:
            if (saveEditorShortcuts(m_shortcutPath, defaultEditorShortcuts)) {
                m_shortcuts = defaultEditorShortcuts;
                m_shortcutCapture.reset();
            }
            break;
        case Action::Copy: case Action::Cut: {
            if (action == Action::Cut) {
                stopAudio();
            }
            const bool success = action == Action::Cut ? m_score.cutSelection() : m_score.copySelection();
            if (success) {
                m_privateClipboard = !writeSystemClipboard(m_score.clipboardMime(), m_score.clipboardBytes());
                m_notice = m_privateClipboard ? u"Selection copied inside MuseScore" : u"Selection copied to Android clipboard";
            } else {
                m_notice = u"Could not copy the selection";
            }
            break;
        }
        case Action::CopyLyrics: {
            const auto lyrics = m_score.lyricsText();
            if (lyrics.empty()) {
                m_notice = u"No lyrics in the score";
            } else if (writeSystemClipboard("text/plain", lyrics.toUtf8())) {
                m_privateClipboard = false;
                m_notice = u"Lyrics copied to clipboard";
            } else {
                m_notice = u"Could not copy lyrics";
            }
            break;
        }
        case Action::Paste:
            stopAudio();
            m_notice = readSystemClipboard() && m_score.pasteSelection(argument)
                       ? String() : uiText(u"Could not paste at the selected position");
            followInput();
            break;
        case Action::SwapClipboard:
            if (!canPasteClipboard()) {
                activate(Action::Copy);
                break;
            }
            stopAudio();
            if (readSystemClipboard() && m_score.swapWithClipboard()) {
                m_privateClipboard = !writeSystemClipboard(m_score.clipboardMime(), m_score.clipboardBytes());
                m_notice.clear();
                followInput();
            } else {
                m_notice = u"Could not swap with clipboard";
            }
            break;
        case Action::NewScore:
            if (m_initError) {
                m_catalog.open(CatalogPicker::Mode::NewScore);
            }
            break;
        case Action::Score: if (m_score.pageCount()) { leavePublish(); m_home = false; } break;
        case Action::PublishPreview: enterPublish(); break;
        case Action::PublishPdf: m_exportFormat = ExportFormat::Pdf; openExportDialog(); break;
        case Action::PublishAudio: m_exportFormat = ExportFormat::Mp3; openExportDialog(); break;
        case Action::Preferences:
            if (!m_preferencesOpen) {
                m_preferencesOpen = true;
                m_scalePreviewFade.reset();
                m_interfaceScaleDragTrack={};
                m_scalePreviewPanel={};
                m_preferencesDensity = m_density;
                m_originalPreferences = m_preferences;
                m_preferencesView = {};
                m_preferencesView.shortcuts = m_shortcuts;
                if (argument == 1) {
                    m_preferencesView.tab = PreferencesTab::Audio;
                    m_preferencesView.revealTab = true;
                }
            }
            break;
        case Action::PreferencesPage:
            if (argument >= 0 && argument < int(PreferencesTab::Count)) {
                m_preferencesView.tab = static_cast<PreferencesTab>(argument);
                m_preferencesView.scroll = 0.;
                m_preferencesView.revealTab = true;
                m_preferencesView.colorEditor = m_preferencesView.imageEditor = -1;
                m_preferencesView.channelDrag = -1;
                m_preferencesView.languageCursor = -1;
                m_preferencesView.capture.reset();
            }
            break;
        case Action::SplashDuration:
            m_preferences.splashSeconds = argument == 0 ? 0 : std::clamp(m_preferences.splashSeconds + argument, 0, maxSplashSeconds);
            break;
        case Action::BrailleToggle:
            if (!m_home && m_score.pageCount()) {
                m_brailleOpen = !m_brailleOpen;
                if (!m_brailleOpen) {
                    m_brailleInput = false;
                    m_braillePattern = m_brailleHeld = 0;
                }
            }
            break;
        case Action::BrailleInput:
            m_brailleInput = m_brailleOpen && m_score.canChangeLayout() && !m_brailleInput;
            m_braillePattern = m_brailleHeld = 0;
            break;
        case Action::BrailleShort: m_brailleShortValues = !m_brailleShortValues; break;
        case Action::BrailleDot:
            if (m_brailleInput && argument >= 0 && argument < 6) {
                m_braillePattern ^= 1u << argument;
            }
            break;
        case Action::BrailleCommit: insertBrailleCell(); break;
        case Action::BrailleClear: m_braillePattern = m_brailleHeld = 0; break;
        case Action::NavNote: navigateSelection(argument, false); break;
        case Action::PreferencesLanguage:
            if (argument < 0) {
                m_preferencesView.languageCursor = languageOffered(m_preferences.language) ? int(m_preferences.language) : int(InterfaceLanguage::English);
                m_preferencesView.languageScroll = 0.;
                m_preferencesView.revealLanguage = true;
            } else if (argument < interfaceLanguageCount) {
                m_preferencesView.languageCursor = -1;
                const auto selected = static_cast<InterfaceLanguage>(argument);
                if (languageOffered(selected)) {
                    m_preferencesView.languageError = !applyLanguage(selected);
                    if (!m_preferencesView.languageError) m_preferences.language = selected;
                    else if (packageSpec({PackageKind::Language,size_t(selected)}) && finishPreferences(true)) {
                        openPackageLibrary(PackageKind::Language);
                        m_packageActivate=selected;
                        m_restoreSystemLanguage=false;
                        const PackageId id{PackageKind::Language,size_t(selected)};
                        if(!packageSelected(id))m_packageSelection.push_back(id);
                        if(std::find(m_invalidPackages.begin(),m_invalidPackages.end(),id)==m_invalidPackages.end())m_invalidPackages.push_back(id);
                    }
                }
            }
            break;
        case Action::PreferencesPopupClose: m_preferencesView.languageCursor = -1; break;
        case Action::PreferencesStart: m_preferences.startWithNewScore = argument != 0; break;
        case Action::PreferencesZoom: m_preferences.defaultZoom = std::clamp(m_preferences.defaultZoom + argument, 25, 400); break;
        case Action::PreferencesPrecision: m_preferences.zoomPrecision = std::clamp(m_preferences.zoomPrecision + argument, 1, 20); break;
        case Action::PreferencesDuration: m_preferences.previewMs = std::clamp(m_preferences.previewMs + argument, 50, 2000); break;
        case Action::PreferencesInterval: m_preferences.recoverySeconds = std::clamp(m_preferences.recoverySeconds + argument, 30, 1800); break;
        case Action::PreferencesAccent:
            if (size_t(argument) < accentColors.size()) {
                m_preferences.accent = argument;
            }
            break;
        case Action::PreferencesShortcut:
            if (size_t(argument) < m_shortcuts.size()) {
                m_preferencesView.capture = argument;
                m_preferencesView.shortcutError = false;
            }
            break;
        case Action::PreferencesShortcutReset:
            m_preferencesView.shortcuts = defaultEditorShortcuts;
            m_preferencesView.capture.reset();
            break;
        case Action::PreferencesTheme:
            if (argument == 2 && m_preferences.theme == InterfaceTheme::HighContrast) {
                m_preferences.theme = InterfaceTheme::Light;
            } else if (argument >= 0 && argument <= 2) {
                m_preferences.theme = static_cast<InterfaceTheme>(argument);
            }
            break;
        case Action::PreferencesPaper:
            m_preferences.paper.rgb = m_preferences.paper.rgb == warmPaper ? defaultPaper : warmPaper;
            break;
        case Action::PreferencesInvert:
            m_preferences.invertScore = !m_preferences.invertScore;
            break;
        case Action::PreferencesDarkOnly:
            m_preferences.onlyInvertInDarkTheme = !m_preferences.onlyInvertInDarkTheme;
            break;
        case Action::PreferencesColor:
            m_preferences.fill(argument).useImage = false;
            m_preferencesView.colorEditor = m_preferencesView.imageEditor = -1;
            break;
        case Action::PreferencesColorEditor:
            m_preferencesView.colorEditor = m_preferencesView.colorEditor == argument ? -1 : argument;
            m_preferencesView.imageEditor = -1;
            break;
        case Action::PreferencesWallpaper:
            m_preferences.fill(argument).useImage = true;
            m_preferencesView.imageEditor = m_preferencesView.imageEditor == argument ? -1 : argument;
            m_preferencesView.colorEditor = -1;
            break;
        case Action::PreferencesBrowseWallpaper:
            if (argument >= 0 && argument <= 1) {
                m_wallpaperTarget = argument;
                requestFile(FileRequest::ImportWallpaper, DocumentPicker::Open, "image/*");
            }
            break;
        case Action::PreferencesImage:
            if (m_preferencesView.imageEditor >= 0 && size_t(argument) < wallpaperFiles.size()) {
                auto& fill = m_preferences.fill(m_preferencesView.imageEditor);
                fill.wallpaper = argument;
                fill.customWallpaper.clear();
                m_preferencesView.imageEditor = -1;
            }
            break;
        case Action::PreferencesFillReset:
            m_preferences.fill(argument).rgb = argument ? InterfacePreferences().backgrounds[size_t(m_preferences.theme)].rgb : defaultPaper;
            break;
        case Action::PreferencesChannel:
            setColorChannel(std::abs(argument) - 1, argument < 0 ? -1 : 1);
            break;
        case Action::PreferencesRestoreAppearance: {
            const InterfacePreferences defaults;
            m_preferences.theme = defaults.theme;
            m_preferences.accent = defaults.accent;
            m_preferences.backgrounds = defaults.backgrounds;
            m_preferences.paper = defaults.paper;
            m_preferences.invertScore = m_preferences.onlyInvertInDarkTheme = false;
            m_preferences.roundScorePages = defaults.roundScorePages;
            m_preferencesView.colorEditor = m_preferencesView.imageEditor = -1;
            break;
        }
        case Action::PreferencesAudition: m_preferences.auditionNotes = !m_preferences.auditionNotes; break;
        case Action::PreferencesFollow: m_preferences.followPlayback = !m_preferences.followPlayback; break;
        case Action::AudioQuality:
            if (argument == 0) {
                m_quality.rate = m_quality.rate == 48000 ? 44100 : m_quality.rate == 44100 ? 32000 : 48000;
            } else if (argument == 1) {
                m_quality.bits = m_quality.bits == 16 ? 24 : 16;
            } else {
                auto& rate = argument == 2 ? m_quality.mp3 : m_quality.opus;
                rate = rate == 320 ? 96 : rate == 96 ? 128 : rate + 64;
            }
            break;
        case Action::AudioRoute:
            if (!argument) {
                if (finishPreferences(true)) {
                    chooseOutput();
                }
            } else {
                const auto position = m_audio.positionSeconds();
                const bool paused = m_audio.paused();
                stopAudio();
                m_audition.stop();
                m_output = std::max(0, argument);
                m_audio.setOutputDevice(m_output);
                m_audition.setOutputDevice(m_output);
                if (position) {
                    prepareAudio(*position, paused);
                }
            }
            break;
        case Action::UseBank: {
            std::error_code ec;
            if (!m_preferences.useBank && !std::filesystem::is_regular_file(bankPath(), ec)) {
                activate(Action::InstallBank);
            } else {
                stopAudio();
                m_preferences.useBank = !m_preferences.useBank;
            }
            break;
        }
        case Action::InstallBank:
            if (!m_installBank.valid() && finishPreferences(true)) {
                requestFile(FileRequest::ImportBank, DocumentPicker::Open, "*/*");
            }
            break;
        case Action::ExportParts:
            stopAudio();
            if (!m_selectedParts.empty()) {
                if (argument == 2) {
                    requestFile(FileRequest::PartsPdf, DocumentPicker::Create, "application/pdf", u"Parts.pdf");
                } else if (argument == 1) {
                    requestFile(FileRequest::PartsArchive, DocumentPicker::Create, "application/zip", u"Parts.zip");
                } else {
                    requestFile(FileRequest::PartsFolder, DocumentPicker::Folder);
                }
            }
            break;
        case Action::MidiGrid: {
            auto& grid = m_midiDocument ? m_import.grid : m_preferences.midiGrid;
            grid = grid >= 64 ? 8 : grid * 2;
            break;
        }
        case Action::MidiTracks:
            if (size_t(argument) < m_import.enabled.size()) {
                m_import.enabled[argument] = !m_import.enabled[argument];
            }
            break;
        case Action::MidiTracksPage: m_importPage += argument; break;
        case Action::MidiAllTracks:
            std::fill(m_import.enabled.begin(), m_import.enabled.end(),
                      std::find(m_import.enabled.begin(), m_import.enabled.end(), false) != m_import.enabled.end());
            break;
        case Action::MidiLyrics: m_import.lyrics = !m_import.lyrics; break;
        case Action::MidiImport: importMidi(); break;
        case Action::MidiCancel: m_midiDocument.reset(); break;
        case Action::TransportJump:
            m_seekPreview = argument ? m_audio.positionSeconds().value_or(m_cuedPosition.value_or(0.)) + argument : 0.;
            applySeek();
            break;
        case Action::PrefOption: {
            bool* options[] { nullptr, &m_preferences.askMidi, &m_preferences.midiLyrics, &m_preferences.shortBraille,
                &m_preferences.percussionPreview, &m_preferences.showVideo, &m_preferences.pauseUnplugged, &m_preferences.midiPreview };
            if (!argument && finishPreferences(true)) {
                activate(Action::LayoutDialog, int(LayoutDialogKind::Drums));
            } else if (argument > 0 && size_t(argument) < std::size(options)) {
                *options[argument] = !*options[argument];
            }
            break;
        }
        case Action::SystemFolder:
            if (finishPreferences(true)) {
                activate(Action::OpenDownloads);
            }
            break;
        case Action::PreferencesMidi:
            if (!finishPreferences(true)) {
                break;
            }
            m_editPanel = EditPanel::Midi;
            m_editOffset = 0.;
            break;
        case Action::PreferencesDone: finishPreferences(true); break;
        case Action::PreferencesCancel: finishPreferences(false); break;
        case Action::PreferencesReset:
            setInterfaceScale(defaultInterfaceScale);
            m_preferences = {};
            applyMotionPreference();
            m_preferencesView.colorEditor = m_preferencesView.imageEditor = -1;
            m_preferencesView.capture.reset();
            m_preferencesView.shortcuts = defaultEditorShortcuts;
            if (!applyLanguage(m_preferences.language)) m_notice = u"Language pack unavailable";
            break;
        case Action::ToggleAnimations:
            m_preferences.disableAnimations = !m_preferences.disableAnimations;
            applyMotionPreference();
            break;
        case Action::ToggleOutlineDrag:
            m_preferences.outlineWindowDrag = !m_preferences.outlineWindowDrag;
            applyMotionPreference();
            break;
        case Action::ToggleCompactToolbars: m_preferences.compactToolbars=!m_preferences.compactToolbars; m_compactToolbarScroll=0.; break;
        case Action::ToggleRoundScorePages: m_preferences.roundScorePages=!m_preferences.roundScorePages; break;
        case Action::PreferencesCutout: m_preferences.cutoutMode=std::clamp(argument,0,2); break;
        case Action::ToggleWindowGestures: m_preferences.windowGestures = !m_preferences.windowGestures; break;
        case Action::WindowOverview:
            m_windowOverview = m_score.pageCount() > 0;
            m_windowPartScroll = 0.;
            m_windowPanelScroll = 0.;
            break;
        case Action::WindowOverviewClose: m_windowOverview = false; break;
        case Action::WindowScoreClose:
            m_windowOverview = false;
            activate(Action::CloseScore);
            return;
        case Action::WindowSidebar: togglePanel(Panel::Palettes); break;
        case Action::DockTab: m_deck.selectSidebar(static_cast<Panel>(argument), windowClock()); break;
        case Action::PanelToggle:
            if (argument >= 0 && size_t(argument) < panelIndex(Panel::Count)) {
                const auto panel = static_cast<Panel>(argument);
                togglePanel(panel);
            }
            break;
        case Action::PianoOctave:
            m_pianoOctave = std::clamp(m_pianoOctave + argument, 0, 8);
            break;
        case Action::TabString:
            m_score.moveTabString(argument);
            followInput();
            break;
        case Action::TabFret:
            if (argument < 0) {
                if (m_score.tabInput()) m_editPanel = EditPanel::TabFrets;
            } else {
                stopAudio();
                if (m_score.enterTabFret(argument)) audition();
                m_editPanel.reset();
                followInput();
            }
            break;
        case Action::TabAdvance:
            m_score.advanceTabInput();
            followInput();
            break;
        case Action::PianoKey: case Action::PercussionPad:
            stopAudio();
            m_score.enterPanelPitch(argument, m_page, action == Action::PercussionPad);
            if (action != Action::PercussionPad || m_preferences.percussionPreview) {
                audition();
            }
            scheduleRealtime();
            followInput();
            break;
        case Action::Parts:
            m_partsOpen = m_score.pageCount() > 0;
            m_partScroll = 0.;
            m_selectingParts = false;
            m_selectedParts.clear();
            break;
        case Action::PartsClose:
            m_partsOpen = false;
            m_selectingParts = false;
            m_selectedParts.clear();
            break;
        case Action::PartsChoose:
            m_selectingParts = true;
            m_selectedParts.clear();
            break;
        case Action::PartToggleSelection:
            if (argument >= 0 && static_cast<size_t>(argument) < m_score.partNames().size()) {
                if (!m_selectedParts.insert(static_cast<size_t>(argument)).second) {
                    m_selectedParts.erase(static_cast<size_t>(argument));
                }
            }
            break;
        case Action::PartsOpenSelected:
            for (size_t index : m_selectedParts) {
                m_score.openPartTab(index);
            }
            m_selectedParts.clear();
            m_selectingParts = false;
            m_revealPartTab = true;
            break;
        case Action::PartTabClose: {
            if (argument < 0) {
                activate(Action::CloseScore);
                return;
            }
            const auto index = static_cast<size_t>(argument);
            const bool active = m_score.activePart() == index;
            if (m_score.closePartTab(index) && active) {
                const bool wasHome = m_home;
                stopAudio();
                resetPartView();
                m_home = wasHome;
            }
            break;
        }
        case Action::WindowPartOpen:
            m_windowOverview = false;
            [[fallthrough]];
        case Action::PartOpen: {
            const auto selected = argument < 0 ? std::nullopt : std::optional(static_cast<size_t>(argument));
            const auto before = m_score.activePart();
            if (m_score.switchPart(selected)) {
                m_partsOpen = false;
                if (before != selected) {
                    stopAudio();
                    resetPartView();
                } else {
                    m_home = false;
                }
            }
            break;
        }
        case Action::PartCreate:
            if (static_cast<size_t>(argument) < m_partCandidates.size()) {
                stopAudio();
                m_score.createParts(m_partCandidates[argument].id);
            }
            break;
        case Action::PartsCreateAll:
            stopAudio();
            m_score.createParts();
            break;
        case Action::PartSetup:
            if (argument >= 0 && static_cast<size_t>(argument) < m_score.partNames().size()) {
                m_partSettingsIndex = static_cast<size_t>(argument);
                m_partStaff = 0;
                m_editPanel = EditPanel::PartSetup;
                m_editOffset = 0.;
            }
            break;
        case Action::PartNew:
            openTextEntry(TextPurpose::NewPart, {});
            break;
        case Action::PartRename: case Action::PartCopy: {
            const auto names = m_score.partNames();
            if (m_partSettingsIndex < names.size()) {
                const bool copy = action == Action::PartCopy;
                openTextEntry(copy ? TextPurpose::CopyPart : TextPurpose::RenamePart,
                              names[m_partSettingsIndex] + (copy ? uiText(u" copy") : String()));
            }
            break;
        }
        case Action::PartReset:
            stopAudio();
            if (m_score.resetPart(m_partSettingsIndex)) {
                m_partSettingsIndex = m_score.partNames().size() - 1;
                m_page = 0;
                m_timeline.reset();
                m_revealPartTab = true;
            }
            break;
        case Action::PartInclude: {
            const auto instruments = m_score.masterInstruments();
            if (argument >= 0 && static_cast<size_t>(argument) < instruments.size()) {
                const auto before = m_score.activePart();
                const auto ids = m_score.partInstrumentIds(m_partSettingsIndex);
                const auto id = instruments[argument].id;
                const bool including = std::find(ids.begin(), ids.end(), id) == ids.end();
                stopAudio();
                if (m_score.changePartInstrument(m_partSettingsIndex, id, including)) {
                    m_timeline.reset();
                    if (before != m_score.activePart()) {
                        resetPartView();
                    }
                }
            }
            break;
        }
        case Action::PartsOpenAll:
            m_score.openAllParts();
            m_selectingParts = false;
            m_selectedParts.clear();
            m_revealPartTab = true;
            break;
        case Action::PartStaffVisibility: case Action::PartVoiceVisibility: {
            const auto staves = m_score.partStaves(m_partSettingsIndex);
            if (staves.empty()) {
                break;
            }
            if (action == Action::PartStaffVisibility && argument >= 0 && static_cast<size_t>(argument) < staves.size()) {
                m_partStaff = static_cast<size_t>(argument);
                if (!m_score.setPartStaffVisible(m_partSettingsIndex, staves[m_partStaff].id)) {
                    m_notice = u"Keep at least one visible staff";
                }
            } else if (action == Action::PartVoiceVisibility && argument < 0) {
                m_partStaff = (m_partStaff + 1) % staves.size();
            } else if (action == Action::PartVoiceVisibility) {
                stopAudio();
                m_partStaff = std::min(m_partStaff, staves.size() - 1);
                if (!m_score.setPartStaffVisible(m_partSettingsIndex, staves[m_partStaff].id, static_cast<size_t>(argument))) {
                    m_notice = u"Keep at least one visible voice";
                }
            }
            break;
        }
        case Action::PartRemove: {
            stopAudio();
            const auto before = m_score.activePart();
            if (m_score.removePart(static_cast<size_t>(argument))) {
                if (m_editPanel == EditPanel::PartSetup) {
                    m_editPanel.reset();
                }
                if (before && !m_score.activePart()) {
                    resetPartView();
                } else {
                    m_revealPartTab = true;
                }
            }
            break;
        }
        case Action::PartExport:
            m_partsOpen = false;
            if (m_score.activePart()) {
                stopAudio();
                requestFile(FileRequest::Part, DocumentPicker::Create, scoreMime, u"MuseScore part.mscz");
            }
            break;
        case Action::Palettes: togglePanel(Panel::Palettes); break;
        case Action::Pages: togglePanel(Panel::Navigator); break;
        case Action::Instruments: togglePanel(Panel::Instruments); break;
        case Action::AddInstruments:
            if (m_score.canEditInstruments()) {
                m_catalog.editInstruments(m_score.scoreInstruments(), m_score.instrumentOrderIndex());
            }
            break;
        case Action::InstrumentExpand: {
            const auto parts = m_score.scoreInstruments();
            if (size_t(argument) < parts.size()) {
                const auto id = parts[argument].id;
                if (!m_expandedParts.erase(id)) {
                    m_expandedParts.insert(id);
                }
            }
            break;
        }
        case Action::InstrumentStaffRow:
            m_instrumentIndex = size_t(argument) / 65536;
            m_instrumentStaff = size_t(argument) % 65536;
            activate(Action::InstrumentStaffProperties);
            break;
        case Action::InstrumentResetFormatting:
            if (argument==0) {
                m_editPanel=EditPanel::InstrumentResetConfirm;
                m_editOffset=0.;
            } else {
                stopAudio();
                m_score.resetInstrumentFormatting(m_instrumentIndex);
                m_editPanel.reset();
                m_timeline.reset();
            }
            break;
        case Action::InstrumentStaffVisibility:
            m_score.editInstrumentStaff(size_t(argument)/65536,size_t(argument)%65536,StaffEdit::ToggleVisible);
            m_timeline.reset();
            break;
        case Action::InstrumentStaffSettings:
            m_instrumentIndex = size_t(argument) / 65536;
            m_instrumentStaff = size_t(argument) % 65536;
            m_gearAnchor=m_pressed;
            m_staffTypesOpen=false;
            m_editPanel=EditPanel::InstrumentStaffSettings;
            m_editOffset=0.;
            break;
        case Action::InstrumentAddStaff:
            stopAudio();
            if (argument>=0) m_score.editInstrumentStaff(size_t(argument),0,StaffEdit::Append);
            m_timeline.reset();
            break;
        case Action::InstrumentStaffOption: {
            const auto option=argument==0?StaffPopupOption::Small:argument==1?StaffPopupOption::Cutaway:argument<=4?StaffPopupOption::HideEmpty:argument==5?StaffPopupOption::ShowWhenSystemEmpty:StaffPopupOption::VoiceVisible;
            m_score.setInstrumentStaffPopup(m_instrumentIndex,m_instrumentStaff,option,argument<=4?argument-2:argument-6);
            break;
        }
        case Action::InstrumentHideEmpty: case Action::InstrumentHideTogether: {
            const auto [mode, together] = m_score.emptyStaffOptions(m_instrumentIndex);
            m_score.setEmptyStaffOptions(m_instrumentIndex, action == Action::InstrumentHideEmpty ? argument : mode,
                                         action == Action::InstrumentHideTogether ? !together : together);
            break;
        }
        case Action::InstrumentAdvanced:
            activate(Action::InstrumentStaffProperties);
            break;
        case Action::InstrumentSetup:
            m_gearAnchor = argument > 0 ? std::optional(m_pressed) : std::nullopt;
            m_staffTypesOpen = false;
            if (argument > 0) {
                m_instrumentIndex = size_t(argument - 1);
            }
            m_editPanel = EditPanel::InstrumentSetup;
            m_instrumentStaff = 0;
            m_editOffset = 0.;
            break;
        case Action::InstrumentReplace:
            if (m_layoutDialog && m_layoutDialog->instrumentPartIndex()) {
                m_instrumentIndex=*m_layoutDialog->instrumentPartIndex();
                m_staffReplacementDraft=std::move(m_layoutDialog);
                m_layoutDialog.reset();
            }
            if (m_score.canEditInstruments() && (!argument || m_score.canInsertInstrumentChange())) {
                m_changeAtSelection = argument != 0;
                m_editPanel.reset();
                const auto parts = m_score.scoreInstruments();
                m_catalog.replaceInstrument(m_instrumentIndex < parts.size() ? parts[m_instrumentIndex].templateId : String());
            }
            break;
        case Action::InstrumentRename:
            m_shortInstrumentName = argument != 0;
            openTextEntry(TextPurpose::InstrumentName, m_score.instrumentName(m_instrumentIndex, m_shortInstrumentName));
            break;
        case Action::InstrumentSoloist:
            m_score.editInstrument(m_instrumentIndex, InstrumentEdit::Soloist);
            break;
        case Action::InstrumentStaffSelect:
            if (argument >= 0) {
                m_instrumentStaff = static_cast<size_t>(argument);
            }
            break;
        case Action::InstrumentStaffEdit:
            stopAudio();
            if(m_score.editInstrumentStaff(m_instrumentIndex, m_instrumentStaff, static_cast<StaffEdit>(argument))
               && static_cast<StaffEdit>(argument)==StaffEdit::AppendLinked) m_editPanel.reset();
            m_timeline.reset();
            break;
        case Action::InstrumentStaffType:
            if (argument < 0) {
                m_staffTypesOpen=!m_staffTypesOpen;
                m_editOffset=0.;
            } else {
                stopAudio();
                m_score.editInstrumentStaff(m_instrumentIndex, m_instrumentStaff, StaffEdit::SetType, argument);
                m_staffTypesOpen=false;
                m_editOffset=0.;
            }
            break;
        case Action::InstrumentBracket:
            m_score.editInstrumentStaff(m_instrumentIndex, m_instrumentStaff, StaffEdit::SetBracket, argument);
            break;
        case Action::InstrumentTuning:
            if(m_layoutDialog && m_layoutDialog->instrumentPartIndex()) m_instrumentIndex=*m_layoutDialog->instrumentPartIndex();
            if (const auto tuning = m_score.instrumentTuning(m_instrumentIndex)) {
                openTextEntry(TextPurpose::InstrumentTuning, *tuning);
            }
            break;
        case Action::InstrumentDrums: case Action::InstrumentStaffProperties:
            if (m_score.selectInstrumentStaff(m_instrumentIndex, m_instrumentStaff)) {
                const auto kind = action == Action::InstrumentDrums ? LayoutDialogKind::Drums : LayoutDialogKind::Staff;
                if (kind != LayoutDialogKind::Drums || m_score.drumset()) {
                    m_editPanel.reset();
                    activate(Action::LayoutDialog, int(kind));
                    return;
                }
            }
            m_notice = u"This staff has no drumset";
            break;
        case Action::InstrumentSelect: m_instrumentIndex = static_cast<size_t>(argument); break;
        case Action::InstrumentShow: case Action::InstrumentUp: case Action::InstrumentDown: case Action::InstrumentRemove: {
            if (action == Action::InstrumentShow && argument > 0) {
                m_instrumentIndex = size_t(argument - 1);
            }
            const auto change = action == Action::InstrumentShow ? InstrumentEdit::ShowHide
                                : action == Action::InstrumentUp ? InstrumentEdit::MoveUp
                                : action == Action::InstrumentDown ? InstrumentEdit::MoveDown : InstrumentEdit::Remove;
            stopAudio();
            if (m_score.editInstrument(m_instrumentIndex, change)) {
                if (change == InstrumentEdit::MoveUp) {
                    --m_instrumentIndex;
                } else if (change == InstrumentEdit::MoveDown) {
                    ++m_instrumentIndex;
                }
                if (panelOpen(Panel::Mixer)) {
                    updateMixerScore(m_score.mixerOverview());
                }
            }
            break;
        }
        case Action::Properties: togglePanel(Panel::Properties); break;
        case Action::Mixer: togglePanel(Panel::Mixer); break;
        case Action::MixerMute:
        case Action::MixerSolo: {
            if (static_cast<size_t>(argument) >= m_mixerTracks.size()) {
                break;
            }
            auto& track = m_mixerTracks[static_cast<size_t>(argument)];
            bool& checked = action == Action::MixerMute ? track.muted : track.solo;
            checked = !checked;
            if (m_mixerScore && size_t(argument) == m_mixerScore->trackNames.size()) {
                m_audio.setMetronome(!checked);
            }
            commitMixer();
            break;
        }
        case Action::MixerScroll: m_mixerView.scrollX += 109. * argument; break;
        case Action::MixerSection:
            if (size_t(argument) < m_mixerView.visible.size()) {
                m_mixerView.visible[argument] = !m_mixerView.visible[argument];
            }
            break;
        case Action::MixerOptions:
            m_contextMenuOrigin = m_pressed;
            activate(Action::Menu, int(Menu::MixerOptions));
            break;
        case Action::MixerSlot:
            if (argument < 0) {
                const size_t index = size_t(-1 - argument);
                if (index / mixerSlots < m_mixerTracks.size()) {
                    auto& fx = m_mixerTracks[index / mixerSlots].fx[index % mixerSlots];
                    fx = toggleEffect(fx);
                    commitMixer();
                }
                break;
            }
            m_mixerView.track = size_t(argument) / mixerSlots;
            m_mixerView.slot = size_t(argument) % mixerSlots;
#ifdef MUSE_VST3_HOST
            if(!m_audio.active()&&!m_audition.active()&&!m_audioExport&&!m_videoExport)discoverVst3();
#endif
            m_contextMenuOrigin = m_pressed;
            activate(Action::Menu, int(Menu::MixerFxMenu));
            break;
        case Action::MixerVst3Package: openPackageLibrary(PackageKind::Vst3); break;
        case Action::MixerVst3Select:
#ifdef MUSE_VST3_HOST
            if(m_mixerView.track<m_mixerTracks.size()&&m_mixerView.slot<mixerSlots&&size_t(argument)<m_vstCatalog.size()) {
                stopAudio();
                auto& track=m_mixerTracks[m_mixerView.track];const auto slot=m_mixerView.slot;
                selectMixerEffect(track,slot,MixerFx::Vst3);track.vst3[slot]=m_vstCatalog[argument];commitMixer();
            }
#endif
            break;
        case Action::MixerReverbOpen:
            if (m_mixerView.track < m_mixerTracks.size() && m_mixerView.slot < mixerSlots
                && m_mixerTracks[m_mixerView.track].fx[m_mixerView.slot] != MixerFx::Empty) {
                m_reverbTrack=m_mixerView.track; m_reverbSlot=m_mixerView.slot;
                if(isVst3(m_mixerTracks[m_reverbTrack].fx[m_reverbSlot])) {
#ifdef MUSE_VST3_HOST
                    auto& v=m_mixerTracks[m_reverbTrack].vst3[m_reverbSlot];
                    if(!v.resolved)break;
                    auto probe=v.resolved->effect({v.classId,v.name},48000,MixerEngine::block);
                    if(!probe)break;
                    m_vstParameters=probe->parameters();
                    m_vstPreview=std::move(probe);
#else
                    break;
#endif
                }
                m_reverbOpen=true; m_reverbScroll=0.;m_activeEffectKnob.reset();m_effectKnobReset.cancel();
            }
            break;
        case Action::MixerFxMode:
            if(m_reverbOpen&&argument>=0&&argument<=2) {
                m_preferences.effectMode=argument;m_reverbScroll=0.;
                m_activeEffectKnob.reset();m_effectKnobReset.cancel();
                if(!saveInterfacePreferences(m_interfacePreferencesPath,m_preferences))m_notice=u"Could not save interface preferences";
            }
            break;
        case Action::MixerFxKnob: case Action::MixerFxInput:
            if(m_reverbOpen&&argument>=0)openEffectParameter(size_t(argument));
            break;
        case Action::MixerReverbClose:
            m_reverbOpen=false;m_activeEffectKnob.reset();m_effectKnobReset.cancel();
#ifdef MUSE_VST3_HOST
            m_vstPreview.reset();
#endif
            break;
        case Action::MixerReverbReset:
        case Action::MixerReverbAdjust:
            if (m_reverbOpen && m_reverbTrack < m_mixerTracks.size() && m_reverbSlot < mixerSlots) {
#ifdef MUSE_VST3_HOST
                auto& track=m_mixerTracks[m_reverbTrack];
                if(isVst3(track.fx[m_reverbSlot])) {
                    auto& values=track.vst3[m_reverbSlot].values;
                    if(action==Action::MixerReverbReset) {
                        values.clear();
                        for(const auto& p:m_vstParameters)if(p.writable)values[p.id]=p.initial;
                    } else if(argument&&size_t(std::abs(argument)-1)<m_vstParameters.size()) {
                        const auto& p=m_vstParameters[size_t(std::abs(argument)-1)];
                        if(p.writable) {
                            const auto found=values.find(p.id);
                            const auto value=found==values.end()?p.value:found->second;
                            values[p.id]=std::clamp(value+(argument>0?1.:-1.)/(p.steps>0?p.steps:100.),0.,1.);
                        }
                    }
                    commitMixer();break;
                }
#endif
                auto& nativeTrack=m_mixerTracks[m_reverbTrack];
                if(const auto kind=nativeFxKind(nativeTrack.fx[m_reverbSlot])) {
                    auto& values=nativeTrack.nativeFx[m_reverbSlot];
                    const auto parameters=nativeFxParameters(*kind);
                    if(action==Action::MixerReverbReset)values=nativeFxDefaults(*kind);
                    else if(argument&&size_t(std::abs(argument)-1)<parameters.size()) {
                        const size_t i=size_t(std::abs(argument)-1);
                        values[i]=validNativeFxValue(*kind,i,values[i]+(argument>0?1.f:-1.f)*parameters[i].step);
                    }
                    commitMixer();break;
                }
                auto& v=nativeTrack.reverb[m_reverbSlot];
                const size_t i=size_t(std::abs(argument)-1);
                if (action==Action::MixerReverbReset) v=reverbDefaults;
                else if (argument && i<v.size()) {
                    v[i]=validReverbValue(i,v[i]+(argument>0?1.f:-1.f)*allReverbParameters[i].step);
                }
                commitMixer();
            }
            break;
        case Action::MixerEffect:
            if (m_mixerView.track < m_mixerTracks.size() && m_mixerView.slot < mixerSlots && validMixerEffect(argument)) {
                auto& track=m_mixerTracks[m_mixerView.track];
                if(selectMixerEffect(track,m_mixerView.slot,MixerFx(argument)))commitMixer();
            }
            break;
        case Action::MixerSound:
            if (argument <= -2) {
                m_mixerView.track = size_t(-2 - argument);
                m_contextMenuOrigin = m_pressed;
                activate(Action::Menu, int(Menu::MixerSound));
            } else if (m_mixerScore && m_mixerView.track < m_mixerScore->trackIds.size()) {
                stopAudio();
                const auto id = mixerId(m_mixerView.track);
                if (argument < 0) {
                    m_mixerSettings.presets.erase(id);
                } else {
                    m_mixerSettings.presets[id] = argument;
                }
                commitMixer();
            }
            break;
        case Action::MixerSend:
            if (m_mixerScore && size_t(argument) / 2 < m_mixerScore->trackNames.size()) {
                auto& active = m_mixerTracks[argument / 2].sendActive[argument % 2];
                active = !active;
                commitMixer();
            }
            break;
        case Action::PaletteGroup: {
            const auto selected = static_cast<size_t>(argument);
            m_palette = m_palette == selected ? std::nullopt : std::optional(selected);
            break;
        }
        case Action::PaletteSearch: openTextEntry(TextPurpose::PaletteSearch, m_paletteQuery); break;
        case Action::PaletteMaster:
            setPanelOpen(Panel::Palettes, true);
            m_deck.selectSidebar(Panel::Palettes, windowClock());
            m_masterPalette = !m_masterPalette;
            m_paletteSymbols = false;
            m_paletteQuery.clear();
            m_palette.reset();
            refreshPaletteSearch();
            break;
        case Action::PaletteMore:
            if (m_palette && *m_palette > 0 && *m_palette <= palettes().groups(false).size()
                && palettes().groups(true)[*m_palette - 1]->cells.size() == palettes().groups(false)[*m_palette - 1]->cells.size()) {
                m_notice = u"No more elements";
            } else {
                m_masterPalette = true;
            }
            break;
        case Action::PaletteSymbols:
            m_paletteSymbols = !m_paletteSymbols;
            refreshPaletteSearch();
            break;
        case Action::PaletteEdit:
            m_paletteEditing = !m_paletteEditing;
            break;
        case Action::PaletteOptions: m_paletteOptions = !m_paletteOptions; break;
        case Action::PaletteImport: requestFile(FileRequest::ImportPalette, DocumentPicker::Open); break;
        case Action::PaletteExport:
            if (palettes().personal().cells.empty()) {
                m_notice = u"Add elements to My palette before exporting";
            } else {
                requestFile(FileRequest::SavePalette, DocumentPicker::Create, "application/octet-stream", u"MuseScore palette.mpal");
            }
            break;
        case Action::PaletteApply:
            if (argument >= 0 && static_cast<size_t>(argument) < m_paletteHits.size()) {
                const auto hit = m_paletteHits[argument];
                if (m_paletteEditing) {
                    if (hit.personal) {
                        palettes().remove(*hit.personal);
                    } else {
                        palettes().add(hit.cell);
                    }
                } else {
                    applyPaletteCell(hit.cell);
                }
            }
            break;
        case Action::CatalogSearch:
            openTextEntry(TextPurpose::CatalogSearch, m_catalog.query());
            break;
        case Action::CatalogDone:
            if (!m_catalog.canFinish()) {
                break;
            }
            if (m_catalog.pickingInstrument()) {
                if(m_staffReplacementDraft){
                    if(m_staffReplacementDraft->stageInstrumentReplacement(m_catalog.instruments().front(),m_score)){
                        m_catalog.close();
                        m_layoutDialog=std::move(m_staffReplacementDraft);
                        m_staffReplacementDraft.reset();
                    }else m_notice=u"Cannot replace the instrument";
                    break;
                }
                stopAudio();
                const bool done = m_score.replaceInstrument(m_instrumentIndex, m_catalog.instruments().front(), m_changeAtSelection);
                if (done) {
                    m_catalog.close();
                    if (!m_changeAtSelection) {
                        m_editPanel=EditPanel::InstrumentSetup;
                        m_editOffset=0.;
                    }
                    if (panelOpen(Panel::Mixer)) {
                        updateMixerScore(m_score.mixerOverview());
                    }
                } else {
                    m_notice = u"Cannot change the instrument here";
                }
                break;
            }
            if (m_catalog.addingInstruments()) {
                stopAudio();
                if (m_score.applyInstrumentRows(m_catalog.plan(), m_catalog.chosenOrder())) {
                    m_catalog.close();
                    if (panelOpen(Panel::Mixer)) {
                        updateMixerScore(m_score.mixerOverview());
                    }
                }
                break;
            }
            [[fallthrough]];
        case Action::NewTreble: case Action::NewPiano: case Action::Example: case Action::CloseScore:
            if (action == Action::CloseScore && documentDirty()) {
                m_pendingDocument = action;
                break;
            }
            if (action == Action::CloseScore && !m_score.pageCount()) {
                break;
            }
            openDocument(action);
            break;
        case Action::OpenScore:
            if (m_initError && finishPreferences(true)) {
                stopAudio();
                requestFile(FileRequest::Open, DocumentPicker::Open);
            }
            break;
        case Action::OpenDownloads:
            if (!m_downloadListOpen) {
                m_downloads = downloadedScores(m_activity);
                m_downloadPage = 0;
                m_downloadListOpen = true;
            } else {
                m_downloadPage = static_cast<size_t>(std::max(0, static_cast<int>(m_downloadPage) + argument));
            }
            break;
        case Action::DownloadListClose: m_downloadListOpen = false; break;
        case Action::DownloadScore: {
            const auto index = static_cast<size_t>(argument);
            if (index >= m_downloads.size()) {
                break;
            }
            const auto& row = m_downloads[index];
            std::string origin;
            std::string source;
            auto contents = readDownloadedScore(m_activity, row.id, origin, source);
            m_downloadListOpen = false;
            if (contents.empty()) {
                m_notice = u"Could not read the downloaded score";
                break;
            }
            RecentDocument document { { std::move(origin), row.title }, std::move(contents), std::move(source) };
            if (isMidiFile(document.contents)) {
                beginMidi(std::move(document));
            } else {
                m_recentDocument = std::move(document);
                openDocument(action);
            }
            break;
        }
        case Action::SwitchScore: switchScore(static_cast<size_t>(argument)); break;
        case Action::RecoverScore: case Action::OpenBackup:
        case Action::RecentScore: case Action::LibraryScore: {
            auto& collection = action == Action::RecoverScore ? m_recovery : action == Action::OpenBackup ? m_backups
                               : action == Action::LibraryScore ? m_scoreLibrary : m_recentScores;
            const auto index = static_cast<size_t>(argument);
            if (index >= collection.entries().size()) {
                break;
            }
            const auto entry = collection.entries()[index];
            auto contents = collection.read(entry);
            if (contents.empty()) {
                m_notice = u"Could not reopen the score";
                collection.refresh();
                break;
            }
            m_recentDocument = RecentDocument { entry, std::move(contents) };
            openDocument(action);
            break;
        }
        case Action::ClearRecentScores:
            m_notice = m_recentScores.clearRecentScores() ? u"Recent files cleared" : u"Could not clear recent files";
            break;
        case Action::ConfirmSave: finishDocumentDialog(true); break;
        case Action::Discard: finishDocumentDialog(false); break;
        case Action::Cancel:
            m_pendingDocument.reset();
            m_recentDocument.reset();
            break;
        case Action::PlaybackControls:
            if (argument == 1) {
                m_playbackToolbar = !m_playbackToolbar;
                if (!m_playbackToolbar) setPanelOpen(Panel::Playback, false);
                saveWorkspace();
            } else {
                togglePanel(Panel::Playback);
            }
            break;
        case Action::PlaybackFollow:
            m_followPlayback = !m_followPlayback;
            m_preferences.followPlayback = m_followPlayback;
            if (m_reader) m_readerFollow = m_followPlayback;
            if (!saveInterfacePreferences(m_interfacePreferencesPath, m_preferences)) {
                m_notice = u"Could not save interface preferences";
            }
            break;
        case Action::PlaybackStop: stopAudio(); break;
        case Action::PlaybackRepeats:
            stopAudio();
            m_score.setPlaybackRepeats(!m_score.playbackRepeats());
            break;
        case Action::PlaybackTempo:
            openTextEntry(TextPurpose::PlaybackTempo, String::number(m_score.playbackTempo()));
            break;
        case Action::PlaybackChordSymbols:
            stopAudio();
            m_score.setPlaybackChordSymbols(!m_score.playbackChordSymbols());
            break;
        case Action::Metronome:
            m_audio.setMetronome(!m_audio.metronome());
            if (m_mixerScore) {
                m_mixerTracks[m_mixerScore->trackNames.size()].muted = !m_audio.metronome();
                commitMixer();
            }
            break;
        case Action::CountIn: m_countIn = !m_countIn; break;
        case Action::PlaybackLoop: togglePlaybackLoop(); break;
        case Action::PlayFromSelection:
            if (m_score.playbackEvents()) {
                prepareAudio(m_score.selectionPlaybackSeconds().value_or(0.));
            }
            break;
        case Action::Play:
            if (m_reader) m_readerFollow = m_followPlayback;
            if (m_audio.active()) {
                m_resumeOnGain = false;
                if (m_audio.playing() || mediaFocus(true)) {
                    m_audio.setPaused(m_audio.playing());
                }
            } else {
                prepareAudio(m_cuedPlayback == m_score.playbackEvents() ? m_cuedPosition.value_or(0.) : 0.);
            }
            break;
        case Action::SoundDownload: case Action::SoundCancel: break; // obsolete legacy actions; no old dialog
        case Action::SoundLibrary:
        case Action::PackageLibraryLanguage:
            if (finishPreferences(true))
                openPackageLibrary(action==Action::SoundLibrary?PackageKind::Sound:PackageKind::Language);
            break;
        case Action::SoundLibraryClose:
            m_packageRemoveConfirm.reset();
            if(packageRunning()){m_packageJob->cancel();m_packagePauseRequested=true;}
            cancelPendingSounds();
            m_soundLibraryOpen=false;
            m_packageActivate.reset();
            m_restoreSystemLanguage=false;
            break;
        case Action::SoundLibrarySearch: openTextEntry(TextPurpose::SoundLibrarySearch, m_soundLibraryQuery); break;
        case Action::SoundLibraryPage: m_packageScroll += argument*std::max(50.,m_packageViewport.height()*.85); break;
        case Action::PackageLibraryTab:
            if(argument>=0&&argument<=2)m_packageKind=PackageKind(argument);
            m_packageScroll=0.;m_soundLibraryQuery.clear();
            break;
        case Action::SoundLibraryToggle: {
            const PackageId id{m_packageKind,size_t(argument)};
            if(argument>=0&&packageSpec(id)&&!packageInstalled(id)&&!packageRunning()) {
                if(packageSelected(id))std::erase(m_packageSelection,id);
                else m_packageSelection.push_back(id);
                if(m_packageJob&&m_packageJob->status()!=PackageStatus::Running){m_packageJob.reset();m_packageBatch.clear();}
            }
            break;
        }
        case Action::PackageLibrarySelectAll: {
            const auto ids=allPackages(m_packageKind);
            const bool all=std::all_of(ids.begin(),ids.end(),[&](auto id){return packageInstalled(id)||packageSelected(id);});
            if(!packageRunning()) {
                for(auto id:ids)if(!packageInstalled(id)) {
                    if(all)std::erase(m_packageSelection,id);
                    else if(!packageSelected(id))m_packageSelection.push_back(id);
                }
                if(m_packageJob){m_packageJob.reset();m_packageBatch.clear();}
            }
            break;
        }
        case Action::SoundLibraryAll:
            if(finishPreferences(true)&&!packageRunning()) {
                openPackageLibrary(PackageKind::Sound);
                m_packageSelection.clear();m_packageJob.reset();m_packageBatch.clear();
                for(auto id:allPackages(PackageKind::Sound))
                    if(!packageInstalled(id)&&!packageSelected(id))m_packageSelection.push_back(id);
                beginPackageDownload();
            }
            break;
        case Action::SoundLibrarySelected: beginPackageDownload(); break;
        case Action::PackageLibraryPause:
            if(packageRunning()){m_packageJob->cancel();m_packagePauseRequested=true;}
            break;
        case Action::PackageLibraryActivate:
            if(m_packageKind==PackageKind::Language&&!packageRunning()&&argument>=0&&packageSpec({PackageKind::Language,size_t(argument)}))
                activateInstalledLanguage(InterfaceLanguage(argument));
            break;
        case Action::PackageLibraryRemove: {
            const PackageId id{m_packageKind,size_t(argument)};
            if(argument>=0&&packageCanRemove(id)){m_packageRemovalError=false;m_packageRemoveConfirm=id;}
            break;
        }
        case Action::PackageLibraryCancelRemove: m_packageRemoveConfirm.reset();break;
        case Action::PackageLibraryConfirmRemove:
            if(m_packageRemoveConfirm) {
                const auto id=*m_packageRemoveConfirm;m_packageRemoveConfirm.reset();
                m_packageRemovalError=!removePackage(id);
                if(m_packageRemovalError)m_notice=uiText(u"Could not remove the Library copy");
            }
            break;
        case Action::ReaderMode: if (m_reader) leaveReader(); else enterReader(); break;
        case Action::ReaderDirection: setReaderAxis(argument == 0 ? ReaderAxis::Vertical : ReaderAxis::Horizontal); break;
        case Action::ReaderFit: if (m_reader) { m_zoom = 1.; navigateTo(m_page); } break;
        case Action::ReaderTempo:
            if (m_reader) {
                m_readerOverlay.show(windowClock());
                if (argument == 0) m_readerTempoOpen = !m_readerTempoOpen;
                else setReaderTempo(argument);
            }
            break;
        case Action::ViewModeMenu: m_viewModeMenu = !m_viewModeMenu && m_score.pageCount() > 0; break;
        case Action::FullScreen:
#ifdef MUSE_LINUX_UI
            linux_ui::toggleFullScreen();
#endif
            break;
        case Action::ViewMode:
            m_viewModeMenu = false;
            if (m_score.setLayoutMode(static_cast<LayoutMode>(argument))) {
                m_home = false;
                navigateTo(0);
                followInput();
            }
            break;
        case Action::Previous: if (m_page > 0) { navigateTo(m_page - 1); } break;
        case Action::Next: navigateTo(m_page + 1); break;
        case Action::Shrink: setZoom(m_zoom / 1.25, m_scoreCanvas.center()); break;
        case Action::Enlarge: setZoom(m_zoom * 1.25, m_scoreCanvas.center()); break;
        case Action::Fit: m_zoom = 1.; navigateTo(m_page); break;
        case Action::GoToMeasure:
            if (m_score.measureCount()) {
                m_measureEntry = 0;
            }
            break;
        case Action::MeasureDigit:
            if (m_measureEntry && *m_measureEntry < 10000000 && argument >= 0 && argument <= 9) {
                *m_measureEntry = *m_measureEntry * 10 + static_cast<size_t>(argument);
            }
            break;
        case Action::MeasureErase:
            if (m_measureEntry) {
                *m_measureEntry /= 10;
            }
            break;
        case Action::MeasureGo:
            if (m_measureEntry && *m_measureEntry > 0) {
                if (const auto index = m_score.measureIndexForNumber(static_cast<int>(*m_measureEntry))) {
                    jumpToMeasure(*index);
                    m_measureEntry.reset();
                }
            }
            break;
        case Action::MeasureCancel: m_measureEntry.reset(); break;
        case Action::ZoomOptions: m_zoomOptions = m_score.pageCount() > 0; break;
        case Action::ZoomPreset: applyZoomPreset(argument); m_zoomOptions = false; break;
        case Action::ZoomCancel: m_zoomOptions = false; break;
        case Action::Workspace:
            if (argument >= 0 && m_workspaces.select(static_cast<size_t>(argument))) {
                applyWorkspace(m_workspaces.current());
                m_workspaceListOpen = false;
            }
            break;
        case Action::WorkspaceList:
            if (!m_workspaceListOpen) {
                m_workspaceListOpen = true;
                m_workspacePage = 0;
            } else {
                m_workspacePage = static_cast<size_t>(std::max(0, static_cast<int>(m_workspacePage) + argument));
            }
            break;
        case Action::WorkspaceNew: openTextEntry(TextPurpose::NewWorkspace, {}); break;
        case Action::WorkspaceRename:
            if (m_workspaces.active() >= WorkspaceLayouts::builtInCount) {
                openTextEntry(TextPurpose::RenameWorkspace, String::fromUtf8(m_workspaces.entries()[m_workspaces.active()].name));
            }
            break;
        case Action::WorkspaceListClose: m_workspaceListOpen = false; break;
        case Action::TextCharacter: m_textEntry.append(static_cast<char32_t>(argument)); m_textError.clear(); break;
        case Action::TextShift: m_textEntry.toggleCase(); break;
        case Action::TextLanguage: m_textEntry.toggleLanguage(); break;
        case Action::TextErase: m_textEntry.backspace(); m_textError.clear(); break;
        case Action::TextAndroidKeyboard: showAndroidKeyboard(); break;
        case Action::TextAppKeyboard: closeAndroidKeyboard(); break;
        case Action::TextCancel: closeTextEntry(); break;
        case Action::TextConfirm: confirmTextEntry(); break;
        case Action::FloatSidebar:
            setPanelOpen(Panel::Palettes, true);
            m_deck.detach(Panel::Palettes, windowClock());
            break;
        case Action::FloatProperties:
            setPanelOpen(Panel::Properties, true);
            m_deck.detach(Panel::Properties, windowClock());
            break;
        case Action::ResetWorkspace:
            applyWorkspace(defaultWorkspace(m_workspaces.active() == static_cast<size_t>(WorkspaceProfile::Review)
                                            ? WorkspaceProfile::Review : WorkspaceProfile::Editing));
            break;
        case Action::SwapDocks: m_deck.swapSideEdges(windowClock()); break;
        case Action::ShowNoteToolbar: togglePanel(Panel::NoteInput); break;
        case Action::CustomizeToolbar:
            m_toolbarOptions = m_score.pageCount() > 0;
            m_toolbarOptionsScroll = 0.;
            m_toolbarOptionsFocus = -1;
            break;
        case Action::ToolbarToggle:
            m_toolbarItems = toggleNoteToolbarItem(m_toolbarItems, argument);
            m_toolbarOptionsFocus = argument;
            break;
        case Action::ToolbarDefaults: m_toolbarItems = defaultNoteToolbar; break;
        case Action::ToolbarClose: m_toolbarOptions = false; break;
        case Action::ShowStatusBar: m_statusBar = !m_statusBar; saveWorkspace(); break;
        case Action::ShowScoreMarks: m_score.toggleShowMark(static_cast<ScoreDisplayMark>(argument)); break;
        case Action::ShowInvisible: m_score.toggleShowInvisible(); break;
        case Action::ShowUnprintable: m_score.toggleShowUnprintable(); break;
        case Action::Timeline:
            togglePanel(Panel::Timeline);
            break;
        case Action::TimelineMetadata:
            m_timeline.toggleMarks();
            m_timelineAnchor.reset();
            break;
        case Action::TimelineSelect:
            m_timeline.toggleSelecting();
            m_timelineAnchor.reset();
            break;
        case Action::TimelineMeasure:
            if (argument >= 0) {
                jumpToMeasure(static_cast<size_t>(argument));
            }
            break;
        case Action::Page: navigateTo(static_cast<size_t>(argument)); break;
        case Action::PitchDown: case Action::PitchUp:
            stopAudio();
            m_score.transposeSelectedNote(action == Action::PitchUp);
            break;
        case Action::Undo: case Action::Redo: {
            stopAudio();
            const auto parts = panelOpen(Panel::Mixer) ? m_score.scoreInstruments() : std::vector<ScoreInstrument>();
            const auto currentPart = m_score.activePart();
            m_score.undoRedo(action == Action::Undo);
            if (currentPart != m_score.activePart()) {
                resetPartView();
            } else if (panelOpen(Panel::Mixer) && parts != m_score.scoreInstruments()) {
                updateMixerScore(m_score.mixerOverview());
            }
            followInput();
            break;
        }
        case Action::Save:
            if (requiresSaveAs()) {
                chooseSaveLocation(FileRequest::Save);
            } else {
                stopAudio();
                m_pendingDocument = Action::Save;
            }
            break;
        case Action::SaveAs: chooseSaveLocation(FileRequest::Save); break;
        case Action::SaveCopy: chooseSaveLocation(FileRequest::SaveCopy); break;
        case Action::SaveSelection:
            if (m_score.hasRangeSelection()) {
                stopAudio();
                requestFile(FileRequest::SaveSelection, DocumentPicker::Create, scoreMime, u"MuseScore selection.mscz");
            }
            break;
        case Action::Export: openExportDialog(); break;
        case Action::ExportPicker:
            if(argument>=0&&argument<=int(ExportPicker::VideoResolution))
                resetExportPicker(m_exportPicker==static_cast<ExportPicker>(argument)?ExportPicker::None:static_cast<ExportPicker>(argument));
            break;
        case Action::ExportSelectScore:
            if (argument >= 0 && size_t(argument) <= m_score.partNames().size()) {
                const auto score = size_t(argument);
                if (!m_exportSelectedScores.erase(score)) {
                    m_exportSelectedScores.insert(score);
                }
                m_exportPageError.clear();
            }
            break;
        case Action::ExportSelectAll:
            m_exportSelectedScores.clear();
            if (argument)
                for (size_t i = 0; i <= m_score.partNames().size(); ++i) m_exportSelectedScores.insert(i);
            break;
        case Action::ExportMusicXmlLayout: m_exportMusicXmlLayout = static_cast<MusicXmlExportLayout>(argument); break;
        case Action::ExportMeiLayout: m_exportMeiLayout = !m_exportMeiLayout; break;
        case Action::ExportMeiIds: m_exportMeiIds = !m_exportMeiIds; break;
        case Action::ExportMnxBeams: m_exportMnxBeams = !m_exportMnxBeams; break;
        case Action::ExportMnxRestPositions: m_exportMnxRestPositions = !m_exportMnxRestPositions; break;
        case Action::ExportVideoResolution:
            if(videoHeightAvailable(argument))m_exportVideoHeight=argument;
            resetExportPicker();break;
        case Action::ExportVideoViewMode:if(argument>=0&&argument<=2)m_exportVideoMode=argument;break;
        case Action::ExportMnxIndent:
            m_exportMnxIndent = std::clamp(argument, -1, 8);
            resetExportPicker();
            break;
        case Action::ExportPdfCombined: m_exportPdfCombined = argument != 0; break;
        case Action::ExportRevealFolder: m_exportOpenFolder = !m_exportOpenFolder; break;
        case Action::ExportGrayscale: exportGrayscale() = !exportGrayscale(); break;
        case Action::ExportAudioSetting:
            if (m_exportPicker == ExportPicker::SampleRate) m_quality.rate = argument;
            else if (m_exportPicker == ExportPicker::SampleFormat) m_quality.bits = argument;
            else if (m_exportPicker == ExportPicker::BitRate) {
                auto& rate = (m_exportFormat == ExportFormat::Mp3 || m_exportFormat == ExportFormat::Aac || m_exportFormat == ExportFormat::Mp4) ? m_quality.mp3 : m_quality.opus;
                rate = argument;
            }
            resetExportPicker();
            break;
        case Action::ExportFormat:
            if (static_cast<size_t>(argument) < std::size(exportOptions) && exportFormatAvailable(static_cast<ExportFormat>(argument))) {
                m_exportFormat = static_cast<ExportFormat>(argument);
                if(m_exportFormat==ExportFormat::Mp4 && !videoHeightAvailable(m_exportVideoHeight)) {
                    for(int h:{1080,1440,2160})if(videoHeightAvailable(h)){m_exportVideoHeight=h;break;}
                }
                if (m_exportFormat != ExportFormat::Wave && m_quality.bits == 32) m_quality.bits = 24;
                resetExportPicker();
                m_exportSettingsScroll = 0.;
                m_exportPageError.clear();
            }
            break;
        case Action::ExportRepeats: m_expandMidiRepeats = !m_expandMidiRepeats; break;
        case Action::ExportMidiRpn: m_exportMidiRpns = !m_exportMidiRpns; break;
        case Action::ExportLrcEnhanced: m_exportLrcEnhanced = !m_exportLrcEnhanced; break;
        case Action::ExportPageScope:
            exportPageScope() = static_cast<ExportPageScope>(argument);
            m_exportPageError.clear();
            break;
        case Action::ExportPageRange:
            openTextEntry(TextPurpose::ExportPages, m_exportPageRange.empty() ? u"1" : m_exportPageRange);
            break;
        case Action::ExportDpi:
            if (!argument) openTextEntry(TextPurpose::ExportResolution, String::number(int(exportDpi())));
            else exportDpi() = static_cast<unsigned>(std::clamp(int(exportDpi()) + argument, int(exportMinDpi()), int(exportMaxDpi())));
            break;
        case Action::ExportTransparency: exportTransparency() = !exportTransparency(); break;
        case Action::ExportSubmit: chooseExportDestination(); break;
        case Action::ExportCancel: resetExportPicker();m_exportOpen = false; break;
        case Action::PageExportCancel: finishPageExport(u"Page export cancelled"); break;
        case Action::VideoExportCancel:if(m_videoExport)m_videoExport->cancelled=true;break;
        case Action::AudioExportCancel:
            if (m_audioExport) {
                m_audioExport->cancelled = true;
            }
            break;
        case Action::TouchChord: {
            const auto* input = m_score.inputState();
            const bool entering = input && input->noteEntryMode();
            stopAudio();
            m_rangeAnchored = false;
            m_realtimeDue.reset();
            if (entering && m_chordInput == bool(argument)) {
                m_score.endNoteInput();
                m_chordInput = false;
            } else if (m_score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, m_page)) {
                m_chordInput = bool(argument);
                m_notice = m_chordInput ? uiText(u"Tap above or below a note to add a pitch") : uiText(u"Note");
                followInput();
            }
            break;
        }
        case Action::NoteInput: {
            m_chordInput = false;
            if (!m_editEnabled) {
                m_notice = u"Enable editing on the note input toolbar";
                break;
            }
            if (m_editPanel == EditPanel::NoteInput) {
                m_editPanel.reset();
            }
            m_realtimeDue.reset();
            const auto method = static_cast<NoteEntryMethod>(argument);
            if (const auto* input = m_score.inputState(); input && input->noteEntryMode() && input->noteEntryMethod() == method) {
                m_score.endNoteInput();
            } else {
                stopAudio();
                m_score.startNoteInput(method, m_page);
                followInput();
            }
            break;
        }
        case Action::MidiConnect:
            m_learningMidi.reset();
            connectMidi(argument);
            break;
        case Action::MidiLearn:
            if (argument >= 0 && static_cast<size_t>(argument) < m_midiRemote.size()) {
                m_learningMidi = static_cast<size_t>(argument);
            }
            break;
        case Action::MidiClear:
            m_learningMidi.reset();
            m_midiRemote.fill(-1);
            saveMidiRemote();
            break;
        case Action::RepeatBarline: case Action::RepeatEnding: case Action::RepeatMarker: case Action::RepeatJump: {
            m_editPanel.reset();
            stopAudio();
            const bool ok = action == Action::RepeatBarline ? m_score.toggleRepeatBarline(argument != 0)
                            : action == Action::RepeatEnding ? m_score.addEnding(std::abs(argument), argument < 0)
                            : action == Action::RepeatMarker ? m_score.addMarker(static_cast<MarkerType>(argument))
                            : m_score.addJump(static_cast<JumpType>(argument));
            m_notice = ok ? String() : uiText(u"Cannot add the repeat marking here");
            break;
        }
        case Action::RepeatEdit: {
            if (argument >= 0 && static_cast<size_t>(argument) < repeatFieldTitles.size()) {
                const auto field = static_cast<RepeatField>(argument);
                if (const auto value = m_score.repeatField(field)) {
                    stopAudio();
                    m_repeatField = field;
                    openTextEntry(TextPurpose::RepeatProperty, *value);
                }
            }
            break;
        }
        case Action::RehearsalMark:
            stopAudio();
            m_editRehearsalMark = argument != 0;
            openTextEntry(TextPurpose::RehearsalLabel,
                          m_editRehearsalMark ? m_score.selectedRehearsalMark().value_or(String()) : String());
            break;
        case Action::SaveUnrolled:
            m_editPanel.reset();
            stopAudio();
            requestFile(FileRequest::SaveUnrolled, DocumentPicker::Create, scoreMime, u"MuseScore unrolled score.mscz");
            break;
        case Action::RealtimeAdvance:
            m_score.advanceRealtime();
            followInput();
            break;
        case Action::Pad:
            if (m_editPanel == EditPanel::Rhythm) {
                m_editPanel.reset();
            }
            stopAudio();
            m_score.padNote(static_cast<Pad>(argument));
            if (const auto* input = m_score.inputState(); input && input->noteEntryMode() && !input->rest()
                && (input->usingNoteEntryMethod(NoteEntryMethod::BY_DURATION) || input->usingNoteEntryMethod(NoteEntryMethod::RHYTHM))) {
                audition();
            }
            followInput();
            break;
        case Action::Accidental: stopAudio(); m_score.applyAccidental(static_cast<AccidentalType>(argument)); break;
        case Action::Articulation: stopAudio(); m_score.applyArticulation(static_cast<SymId>(argument)); break;
        case Action::Tremolo: stopAudio(); m_score.applySingleTremolo(static_cast<TremoloType>(argument)); break;
        case Action::Voice: stopAudio(); m_score.changeVoice(static_cast<size_t>(argument)); followInput(); break;
        case Action::Tie: stopAudio(); m_score.addTie(); followInput(); break;
        case Action::Slur: stopAudio(); m_score.addSlur(); break;
        case Action::Triplet: case Action::Tuplet:
            m_editPanel.reset();
            stopAudio();
            m_notice = m_score.addTuplet(action == Action::Triplet ? 3 : argument) ? String() : uiText(u"Tuplet does not fit here");
            followInput();
            break;
        case Action::CustomTuplet:
            stopAudio();
            openTextEntry(TextPurpose::TupletRatio, u"3:2");
            break;
        case Action::GraceNote:
            m_editPanel.reset();
            stopAudio();
            m_score.addGraceNote(static_cast<NoteType>(argument));
            break;
        case Action::BeamMode:
            m_editPanel.reset();
            stopAudio();
            m_score.setBeamMode(static_cast<BeamMode>(argument));
            break;
        case Action::PartialTie:
            m_editPanel.reset();
            stopAudio();
            m_score.togglePartialTie(argument != 0);
            break;
        case Action::LaissezVibrer:
            m_editPanel.reset();
            stopAudio();
            m_score.toggleLaissezVibrer();
            break;
        case Action::MeasureEdit: {
            const auto command = static_cast<MeasureEdit>(argument);
            if (m_score.canEditMeasures(command)) {
                if (command == MeasureEdit::InsertBefore || command == MeasureEdit::InsertAfter
                    || command == MeasureEdit::InsertAtStart || command == MeasureEdit::Append) {
                    m_pendingMeasureEdit = command;
                    openTextEntry(TextPurpose::MeasureCount, u"1");
                } else if (!applyMeasureEdit(command)) {
                    m_notice = u"Cannot change the selected measures";
                }
            }
            break;
        }
        case Action::Flip: m_score.flipSelection(); break;
        case Action::Delete:
            stopAudio();
            m_score.endNoteInput();
            m_chordInput = m_rangeAnchored = false;
            m_score.deleteSelection();
            followInput();
            break;
        case Action::AppendMeasure: stopAudio(); m_score.appendMeasure(); break;
        case Action::Visibility: m_score.toggleVisibility(); break;
        case Action::MeasureStretch: m_score.changeMeasureStretch(argument); break;
        case Action::ScoreText:
            stopAudio();
            if (m_score.beginScoreText(static_cast<ScoreTextKind>(argument))) {
                m_inlineImeRestored=false;
                m_editPanel.reset();
                m_fretEditor = false;
                showAndroidKeyboard();
            }
            break;
        case Action::InlineDone: case Action::InlineCancel:
            m_score.finishScoreText(action == Action::InlineDone);
            closeAndroidKeyboard();
            break;
        case Action::InlineFormat: m_score.changeScoreTextFormat(static_cast<ScoreTextFormat>(argument)); break;
        case Action::InlineAdvance: advanceInlineText(static_cast<ScoreTextAdvance>(argument)); break;
        case Action::InlineKeyboard: showAndroidKeyboard(); break;
        case Action::FretAdd:
            stopAudio();
            if (m_score.addFretDiagram()) {
                activate(Action::FretOpen);
            }
            break;
        case Action::FretOpen:
            m_fretEditor = m_score.fretDiagramState().has_value();
            m_fretBarreMode = false;
            m_fretDotType = FretDotType::NORMAL;
            break;
        case Action::FretClose: m_fretEditor = false; break;
        case Action::FretDot:
            m_score.editFretDiagram(m_fretBarreMode ? FretEdit::Barre : FretEdit::Dot, argument / 10, argument % 10, m_fretDotType);
            break;
        case Action::FretDotType:
            m_fretDotType = static_cast<FretDotType>((static_cast<int>(m_fretDotType) + 1) % 4);
            m_fretBarreMode = false;
            break;
        case Action::FretShape: m_score.cycleFretShape(); break;
        case Action::FretMarker: m_score.editFretDiagram(FretEdit::Marker, argument); break;
        case Action::FretBarre: m_fretBarreMode = !m_fretBarreMode; break;
        case Action::FretAdjust: m_score.editFretDiagram(static_cast<FretEdit>(std::abs(argument)), argument < 0 ? -1 : 1); break;
        case Action::FretClear: m_score.editFretDiagram(FretEdit::Clear); break;
        case Action::FretLabel: activate(Action::ScoreText, int(ScoreTextKind::Chord)); break;
        case Action::ScoreUtility:
            stopAudio();
            m_score.runUtility(static_cast<ScoreUtility>(argument));
            break;
        case Action::ExchangeVoices:
            stopAudio();
            m_score.exchangeVoices(argument / 4, argument % 4);
            break;
        case Action::Clef: stopAudio(); m_score.applyClef(static_cast<ClefType>(argument)); break;
        case Action::KeySignature: stopAudio(); m_score.applyKeySignature(argument); break;
        case Action::TimeSignature: stopAudio(); m_score.applyTimeSignature(argument / 10, argument % 10); break;
        case Action::Dynamic: stopAudio(); m_score.applyDynamic(static_cast<DynamicType>(argument)); break;
        case Action::CatalogHighlight: case Action::CatalogAdd: case Action::CatalogSelected:
        case Action::CatalogOrder: case Action::CatalogGenre:
        case Action::CatalogInstruments: case Action::CatalogTemplates: case Action::CatalogGroup:
        case Action::CatalogEntry: case Action::CatalogRemove: case Action::CatalogMeasures:
        case Action::CatalogMove: case Action::CatalogSolo: case Action::CatalogFilter: case Action::CatalogTemplateSetup:
        case Action::CatalogTempoUnit: case Action::CatalogTempoDot:
        case Action::CatalogSettings: case Action::CatalogBeats: case Action::CatalogBeatUnit:
        case Action::CatalogKey: case Action::CatalogPickup: case Action::CatalogTempo:
        case Action::CatalogCancel: case Action::CatalogDetails: case Action::CatalogDetailsBack: case Action::BlockInput: break;
        }
        switch (action) {
        case Action::Workspace: case Action::ResetWorkspace: case Action::SwapDocks: case Action::ShowNoteToolbar:
        case Action::FloatSidebar: case Action::FloatProperties: case Action::PanelToggle: case Action::DockTab:
        case Action::Palettes: case Action::Pages: case Action::Instruments: case Action::Properties: case Action::WindowSidebar:
        case Action::Mixer: case Action::Timeline: case Action::PlaybackControls: case Action::ToolbarToggle: case Action::ToolbarDefaults:
            saveWorkspace();
            break;
        default: break;
        }
        requestFrame();
    }

    std::optional<Action> dismissAction() const
    {
        const std::pair<bool, Action> layers[] {
            { m_preferencesOpen, Action::PreferencesDone },
            { m_windowOverview, Action::WindowOverviewClose },
            { m_supportOpen, Action::SupportClose },
            { m_reverbOpen && m_textPurpose!=TextPurpose::EffectParameter, Action::MixerReverbClose },
            { m_gridPending.has_value(), Action::InspectorGridCancel },
            { m_textPurpose != TextPurpose::None, Action::TextCancel },
            { m_score.scoreTextActive(), Action::InlineDone },
            { m_fretEditor, Action::FretClose },
            { m_editPanel.has_value(), Action::EditPanelClose },
            { m_layoutDialog.has_value(), Action::LayoutCancel },
            { m_projectMetadata.has_value(), Action::ProjectPropertiesCancel },
            { m_workspaceListOpen, Action::WorkspaceListClose },
            { m_pluginManagerOpen, Action::PluginManager },
            { m_libraryRemoving, Action::LibraryRemove },
            { m_downloadListOpen, Action::DownloadListClose },
            { m_measureEntry.has_value(), Action::MeasureCancel },
            { m_zoomOptions, Action::ZoomCancel },
            { m_toolbarOptions, Action::ToolbarClose },
            { m_pageExport.has_value(), Action::PageExportCancel },
            { m_videoExport && !m_videoExport->waitingSounds, Action::VideoExportCancel },
            { m_audioExport.has_value(), Action::AudioExportCancel },
            { m_packageRemoveConfirm.has_value(), Action::PackageLibraryCancelRemove },
            { m_soundLibraryOpen, Action::SoundLibraryClose },
            { m_pendingDocument.has_value(), Action::Cancel },
            { m_midiDocument.has_value(), Action::MidiCancel },
            { m_exportOpen && m_exportPicker!=ExportPicker::None, Action::ExportPicker },
            { m_exportOpen, Action::ExportCancel },
            { m_catalog.isOpen(), m_catalog.editingDetails() ? Action::CatalogDetailsBack : Action::CatalogCancel },
            { m_partsOpen, Action::PartsClose },
            { m_viewModeMenu, Action::ViewModeMenu },
            { m_menu != Menu::None, Action::Cancel },
        };
        for (const auto& [visible, action] : layers) {
            if (visible) {
                return action;
            }
        }
        return std::nullopt;
    }

    bool handleKey(AInputEvent* event,int syntheticBackAction=-1)
    {
        // Predictive-back callbacks deliver one committed action, not a
        // KeyEvent. Route that action through the existing BACK path.
        const int key=event?AKeyEvent_getKeyCode(event):AKEYCODE_BACK;
        const int action=event?AKeyEvent_getAction(event):syntheticBackAction;
        const int meta=event?AKeyEvent_getMetaState(event):0;
        const int repeat=event?AKeyEvent_getRepeatCount(event):0;
        if (!m_launchFinished) {
            if(m_deck.reducedMotion()) return true;
            if(action==AKEY_EVENT_ACTION_DOWN){
                m_splashLastInput=windowClock();
                if(key==AKEYCODE_ENTER||key==AKEYCODE_ESCAPE||key==AKEYCODE_BACK){m_splashDepartRequested=true;if(m_engravingStarted)finishSplash();}
                else if(key==AKEYCODE_R&&!m_splashScene.flying)replaySplash(windowClock());
                else if(key==AKEYCODE_SPACE&&!m_splashScene.flying)m_splashScene.frozen=!m_splashScene.frozen;
                requestFrame();
            }
            return true;
        }
        if (m_filePicker) {
            return true;
        }
        if (m_reader&&!m_soundLibraryOpen) return handleReaderKey(key, action, meta);
        if (handleBrailleKeys(key, action, meta)) {
            return true;
        }
        if (action != AKEY_EVENT_ACTION_DOWN) {
            return key == AKEYCODE_BACK && action == AKEY_EVENT_ACTION_UP && std::exchange(m_consumedBack, false);
        }
        if (m_scoreLens || m_scoreDrag || m_scoreTouchDrag.pending() || m_paletteDrop) {
            cancelScoreGesture();
            m_scrolling = false;
            m_dragging = true;
            requestFrame();
            if (key == AKEYCODE_BACK || key == AKEYCODE_ESCAPE) {
                m_consumedBack = key == AKEYCODE_BACK;
                return true;
            }
        }
        if (m_preferencesOpen) {
            auto& view = m_preferencesView;
            const int mods = meta;
            const bool cancel = key == AKEYCODE_BACK || key == AKEYCODE_ESCAPE;
            const bool enter = key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER;
            if (key == AKEYCODE_BACK) {
                m_consumedBack = true;
                if (repeat) {
                    return true;
                }
            }
            if (view.languageCursor >= 0) {
                if (cancel) {
                    view.languageCursor = -1;
                } else if (enter || key == AKEYCODE_SPACE) {
                    activate(Action::PreferencesLanguage, view.languageCursor);
                } else if (key == AKEYCODE_DPAD_DOWN || key == AKEYCODE_DPAD_UP) {
                    view.languageCursor = int(nextOfferedLanguage(InterfaceLanguage(view.languageCursor),key==AKEYCODE_DPAD_DOWN?1:-1));
                    view.revealLanguage = true;
                }
            } else if (view.capture) {
                if (cancel) {
                    view.capture.reset();
                } else if (key >= AKEYCODE_A && key <= AKEYCODE_Z) {
                    view.shortcutError = !assignEditorShortcut(view.shortcuts, *view.capture, { key, mods & editorModifierMask });
                    if (!view.shortcutError) {
                        view.capture.reset();
                    }
                }
            } else if (handleControlFocus(key, mods)) {
                return true;
            } else if (cancel || enter) {
                activate(cancel ? Action::PreferencesCancel : Action::PreferencesDone);
            } else if (key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_DPAD_RIGHT) {
                const int direction = key == AKEYCODE_DPAD_LEFT ? -1 : 1;
                if (view.tab == PreferencesTab::Appearance) {
                    const int base = m_preferences.scale ? m_preferences.scale
                                     : int(std::round(100. / m_systemDensity / interfaceScaleStep)) * interfaceScaleStep;
                    setInterfaceScale(std::clamp(base + direction * interfaceScaleStep, minInterfaceScale, maxInterfaceScale));
                } else if (view.tab == PreferencesTab::General) {
                    activate(Action::SplashDuration, direction);
                }
            } else if (key == AKEYCODE_TAB || key == AKEYCODE_DPAD_DOWN || key == AKEYCODE_DPAD_UP) {
                const int count = int(PreferencesTab::Count);
                const bool back = key == AKEYCODE_DPAD_UP || (key == AKEYCODE_TAB && (mods & AMETA_SHIFT_ON));
                activate(Action::PreferencesPage, (int(view.tab) + (back ? count - 1 : 1)) % count);
            } else if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                view.scroll += (key == AKEYCODE_PAGE_UP ? -1. : 1.) * view.body.height() * .85;
            }
            requestFrame();
            return true;
        }
        if(m_exportOpen&&m_exportPicker!=ExportPicker::None&&m_textPurpose==TextPurpose::None) {
            const auto choices=exportPickerOptions();
            if(key==AKEYCODE_DPAD_UP||key==AKEYCODE_DPAD_DOWN||key==AKEYCODE_ENTER||key==AKEYCODE_NUMPAD_ENTER||key==AKEYCODE_SPACE) {
                if(!choices.empty()) {
                    auto index=std::min(m_exportPickerFocus.value_or(0),choices.size()-1);
                    if(key==AKEYCODE_DPAD_UP)index=index?index-1:0;
                    else if(key==AKEYCODE_DPAD_DOWN)index=std::min(index+1,choices.size()-1);
                    else {activate(choices[index].action,choices[index].argument);return true;}
                    m_exportPickerFocus=index;
                    m_exportPickerScroll=exportPopupReveal(choices.size(),index,m_exportPickerScroll,m_exportPickerViewport.height());
                    requestFrame();
                }
                return true;
            }
            if(key==AKEYCODE_ESCAPE||key==AKEYCODE_BACK) {
                if(key==AKEYCODE_BACK&&repeat>0)return m_consumedBack;
                m_consumedBack=key==AKEYCODE_BACK;
                activate(Action::ExportPicker,0);return true;
            }
        }
        if (m_textPurpose == TextPurpose::None && !m_score.scoreTextActive() && !m_shortcutCapture
            && handleControlFocus(key, meta)) {
            return true;
        }
        if (key == AKEYCODE_BACK || key == AKEYCODE_ESCAPE) {
            if(key==AKEYCODE_BACK && m_imeActive && m_frameImeOcclusion>0.){
                m_consumedBack=true;
                if(repeat==0){
                    auto* env=m_activity->env;
                    const JniFrame frame(env);
                    const auto type=frame.ready()?env->GetObjectClass(m_activity->clazz):nullptr;
                    if(const auto hide=type?env->GetMethodID(type,"hideTextKeyboard","()V"):nullptr)
                        env->CallVoidMethod(m_activity->clazz,hide);
                }
                return true;
            }
            if (key == AKEYCODE_BACK && repeat > 0) {
                return m_consumedBack;
            }
            if(mixerCascadeOpen()&&mixerCascadeDepth()){
                m_consumedBack=key==AKEYCODE_BACK;closeMixerCascadeAfter(mixerCascadeDepth()-1);requestFrame();return true;
            }
            if (m_submenu != Menu::None) {
                m_submenu = Menu::None;
                m_consumedBack = key == AKEYCODE_BACK;
                requestFrame();
                return true;
            }
            if (const auto close = dismissAction()) {
                if (key == AKEYCODE_BACK) {
                    m_consumedBack = true;
                }
                activate(*close);
                return true;
            }
            if (key == AKEYCODE_BACK) {
                m_consumedBack = true;
                if (!m_home && m_score.activePart()) {
                    activate(Action::PartOpen, -1);
                } else if (!m_home) {
                    activate(Action::Home);
                } else if (documentDirty()) {
                    activate(Action::CloseScore);
                } else {
                    m_consumedBack = false;
                }
                return m_consumedBack;
            }
            const bool editing = m_score.inputState() && m_score.inputState()->noteEntryMode();
            m_score.endNoteInput();
            if (!editing && !m_audio.playing()) {
                m_rangeAnchored = false;
                m_score.clearSelection();
            }
            stopAudio();
            requestFrame();
            return true;
        }
        if (const auto text = m_score.scoreTextState()) {
            const bool shift = (meta & AMETA_SHIFT_ON) != 0;
            if (key == AKEYCODE_TAB && !acceptsScoreTextNewlines(text->kind)) {
                activate(Action::InlineAdvance, int(shift ? ScoreTextAdvance::Previous : ScoreTextAdvance::Next));
                return true;
            }
            if (m_imeActive) {
                return false;
            }
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::InlineDone);
            } else {
                auto value = text->value.toStdU16String();
                const auto start = std::min(text->selectionStart, value.size());
                const auto end = std::min(text->selectionEnd, value.size());
                size_t offset = start;
                if (key == AKEYCODE_DEL && start == end && start) {
                    offset = start - (Char(value[start - 1]).isLowSurrogate() && start > 1 ? 2 : 1);
                    value.erase(offset, start - offset);
                } else if (key == AKEYCODE_DEL) {
                    value.erase(start, end - start);
                } else if (const auto character = (event?unicodeKey(m_activity,event):decltype(unicodeKey(m_activity,event)){})) {
                    const auto inserted = String::fromUcs4(character).toStdU16String();
                    value.replace(start, end - start, inserted);
                    offset += inserted.size();
                } else {
                    return true;
                }
                m_inlineImeRestored=false;
                m_score.updateScoreText(String(value.c_str()), offset, offset);
                requestFrame();
            }
            return true;
        }
        if (m_fretEditor) {
            return true;
        }
        if (m_editPanel && m_textPurpose == TextPurpose::None) {
            if (m_shortcutCapture) {
                if (key >= AKEYCODE_A && key <= AKEYCODE_Z) {
                    auto updated = m_shortcuts;
                    const bool assigned = assignEditorShortcut(updated, *m_shortcutCapture, { key, meta & editorModifierMask });
                    if (assigned && saveEditorShortcuts(m_shortcutPath, updated)) {
                        m_shortcuts = updated;
                        m_shortcutCapture.reset();
                    } else {
                        m_notice = u"Shortcut is reserved, in use, or could not be saved";
                        m_shortcutError = true;
                    }
                    requestFrame();
                }
            } else if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN || key == AKEYCODE_DPAD_UP || key == AKEYCODE_DPAD_DOWN) {
                activate(Action::EditPanelPage, key == AKEYCODE_PAGE_UP || key == AKEYCODE_DPAD_UP ? -1 : 1);
            } else if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::EditPanelClose);
            }
            return true;
        }
        if (m_windowOverview) {
            if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                m_windowPartScroll += key == AKEYCODE_PAGE_UP ? -m_windowPartsViewport.height() : m_windowPartsViewport.height();
                requestFrame();
            } else if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::WindowOverviewClose);
            }
            return true;
        }
        if (m_textPurpose != TextPurpose::None) {
            if (m_imeActive) {
                return false;
            }
            const int mods = meta;
            const bool ctrl = mods & AMETA_CTRL_ON;
            const bool extend = mods & AMETA_SHIFT_ON;
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                if (m_textEntry.multiline() && !ctrl) m_textEntry.append(U'\n');
                else {
                    activate(Action::TextConfirm);
                    return true;
                }
            } else if (ctrl && key == AKEYCODE_A) {
                m_textEntry.selectAll();
            } else if (ctrl && (key == AKEYCODE_C || key == AKEYCODE_X)) {
                if (writeSystemClipboard("text/plain", m_textEntry.selectedText().toUtf8()) && key == AKEYCODE_X) m_textEntry.eraseSelection();
            } else if (ctrl && key == AKEYCODE_V) {
                m_textEntry.insert(readSystemTextClipboard());
            } else if (key == AKEYCODE_DEL) {
                m_textEntry.backspace();
            } else if (key == AKEYCODE_FORWARD_DEL) {
                m_textEntry.deleteForward();
            } else if (key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_DPAD_RIGHT) {
                m_textEntry.moveHorizontal(key == AKEYCODE_DPAD_LEFT ? -1 : 1, extend);
            } else if (key == AKEYCODE_DPAD_UP || key == AKEYCODE_DPAD_DOWN) {
                m_textEntry.moveVertical(key == AKEYCODE_DPAD_UP ? -1 : 1, extend);
            } else if (key == AKEYCODE_MOVE_HOME || key == AKEYCODE_MOVE_END) {
                m_textEntry.moveLineBoundary(key == AKEYCODE_MOVE_END, extend, ctrl);
            } else if (const auto character = (event?unicodeKey(m_activity,event):decltype(unicodeKey(m_activity,event)){})) {
                if (!ctrl) m_textEntry.append(character);
            }
            m_textError.clear();
            requestFrame();
            return true;
        }
        if (m_projectMetadata) {
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::ProjectPropertiesSave);
            }
            return true;
        }
        if (m_layoutDialog) {
            if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                activate(Action::LayoutMore, key == AKEYCODE_PAGE_UP ? -1 : 1);
            } else if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::LayoutApply);
            }
            return true;
        }
        if (m_downloadListOpen) {
            if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                activate(Action::OpenDownloads, key == AKEYCODE_PAGE_UP ? -1 : 1);
            }
            return true;
        }
        if (m_supportOpen) {
            return true;
        }
        if (m_pluginManagerOpen) {
            if (key == AKEYCODE_ENTER) {
                activate(Action::PluginManager);
            } else if (key == AKEYCODE_SPACE) {
                activate(Action::PluginToggleColorNotes);
            } else if (key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_DPAD_RIGHT) {
                activate(Action::PluginBrowse, key == AKEYCODE_DPAD_LEFT ? -1 : 1);
            }
            return true;
        }
        if (m_workspaceListOpen) {
            if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                activate(Action::WorkspaceList, key == AKEYCODE_PAGE_UP ? -1 : 1);
            }
            return true;
        }
        if (m_toolbarOptions) {
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::ToolbarClose);
            } else if (key == AKEYCODE_DPAD_DOWN || key == AKEYCODE_DPAD_UP
                       || key == AKEYCODE_DPAD_RIGHT || key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_TAB) {
                const bool previous = key == AKEYCODE_DPAD_UP || key == AKEYCODE_DPAD_LEFT
                                      || (key == AKEYCODE_TAB && (meta & AMETA_SHIFT_ON));
                m_toolbarOptionsFocus = adjacentNoteToolbarItem(m_toolbarOptionsFocus, previous ? -1 : 1);
                m_revealToolbarOption = true;
                requestFrame();
            } else if (key == AKEYCODE_SPACE && m_toolbarOptionsFocus >= 0) {
                activate(Action::ToolbarToggle, m_toolbarOptionsFocus);
                m_revealToolbarOption = true;
            }
            return true;
        }
        if (m_measureEntry) {
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::MeasureGo);
            } else if (key == AKEYCODE_DEL || key == AKEYCODE_FORWARD_DEL) {
                activate(Action::MeasureErase);
            } else if (key >= AKEYCODE_0 && key <= AKEYCODE_9) {
                activate(Action::MeasureDigit, key - AKEYCODE_0);
            } else if (key >= AKEYCODE_NUMPAD_0 && key <= AKEYCODE_NUMPAD_9) {
                activate(Action::MeasureDigit, key - AKEYCODE_NUMPAD_0);
            }
            return true;
        }
        if (m_midiDocument) {
            if (key == AKEYCODE_ENTER) {
                activate(Action::MidiImport);
            }
            return true;
        }
        if (m_zoomOptions || m_viewModeMenu || m_pageExport || m_audioExport || m_videoExport || m_libraryRemoving) {
            return true;
        }
        if (m_soundLibraryOpen) {
            if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                activate(Action::SoundLibraryPage, key == AKEYCODE_PAGE_UP ? -1 : 1);
            }else if(key==AKEYCODE_ENTER||key==AKEYCODE_NUMPAD_ENTER)activate(Action::SoundLibrarySelected);
            return true;
        }
        const int modifiers = meta;
        const bool ctrl = (modifiers & AMETA_CTRL_ON) != 0;
        const bool shift = (modifiers & AMETA_SHIFT_ON) != 0;
        if (!m_home && !dismissAction()) {
            const int shortcutModifiers = modifiers & editorModifierMask;
            if (shortcutModifiers == AMETA_CTRL_ON && (key == AKEYCODE_FORWARD_DEL || key == AKEYCODE_DEL)) {
                activate(Action::MeasureEdit, int(MeasureEdit::DeleteTime));
                return true;
            }
            if (key == AKEYCODE_INSERT && shortcutModifiers == AMETA_CTRL_ON
                && m_score.canEditMeasures(MeasureEdit::InsertBefore)) {
                activate(Action::MeasureEdit, int(MeasureEdit::InsertBefore));
                return true;
            }
            if (key == AKEYCODE_B && shortcutModifiers == (AMETA_ALT_ON | AMETA_SHIFT_ON)
                && m_score.canEditMeasures(MeasureEdit::Append)) {
                activate(Action::MeasureEdit, int(MeasureEdit::Append));
                return true;
            }
            if (key == AKEYCODE_F11 && (modifiers & editorModifierMask) == AMETA_ALT_ON) {
                activate(Action::BrailleToggle);
                return true;
            }
            if (key == AKEYCODE_F2 || (ctrl && !shift && (key == AKEYCODE_L || key == AKEYCODE_K))) {
                const auto kind = key == AKEYCODE_L ? ScoreTextKind::Lyrics : key == AKEYCODE_K ? ScoreTextKind::Chord : ScoreTextKind::Edit;
                if (m_score.canAddScoreText(kind)) {
                    activate(Action::ScoreText, int(kind));
                    return true;
                }
            }
        }
        if (!m_pendingDocument && !m_catalog.isOpen() && !m_partsOpen && !m_exportOpen && handleMenuKey(key, modifiers)) {
            return true;
        }
        if (m_pendingDocument || m_menu != Menu::None) {
            return false;
        }
        if (m_catalog.isOpen()) {
            if ((key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) && m_catalog.canFinish()) {
                activate(m_catalog.nextAction(), 1);
            }
            return true;
        }
        if (m_exportOpen) {
            if (key == AKEYCODE_ENTER) {
                activate(Action::ExportSubmit);
            }
            return true;
        }
        if (m_partsOpen) {
            return true;
        }
        if (ctrl && key == AKEYCODE_TAB && !m_otherScores.empty()) {
            switchScore(shift ? m_otherScores.size() - 1 : 0);
            requestFrame();
            return true;
        }
        if (!m_home && ctrl && key == AKEYCODE_TAB && m_deck.focusNext(shift, windowClock())) {
            saveWorkspace();
            requestFrame();
            return true;
        }
        if (!m_home && (modifiers & AMETA_ALT_ON) && m_deck.active()) {
            PointF delta;
            switch (key) {
            case AKEYCODE_DPAD_LEFT: delta.setX(-12.); break;
            case AKEYCODE_DPAD_RIGHT: delta.setX(12.); break;
            case AKEYCODE_DPAD_UP: delta.setY(-12.); break;
            case AKEYCODE_DPAD_DOWN: delta.setY(12.); break;
            case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER:
                setPanelOpen(*m_deck.active(), false);
                saveWorkspace();
                return true;
            default: break;
            }
            if (!delta.isNull() && m_deck.nudge(delta, windowClock())) {
                saveWorkspace();
                requestFrame();
                return true;
            }
        }
        if (!m_home) {
            const KeyChord chord { key, modifiers & editorModifierMask };
            const auto mapped = std::find_if(m_shortcuts.begin(), m_shortcuts.end(), [&](const auto& binding) {
                return binding.chord == chord;
            });
            if (mapped != m_shortcuts.end()) {
                activate(mapped->action, mapped->argument);
                return true;
            }
            if (!dismissAction() && chord == swapClipboardShortcut && m_score.hasSelection()) {
                activate(Action::SwapClipboard);
                return true;
            }
            if (!dismissAction() && key == AKEYCODE_J && (chord.modifiers == 0 || chord.modifiers == AMETA_CTRL_ON)
                && m_score.canChangeLayout() && m_score.hasSelectedNote()) {
                activate(Action::ScoreUtility, int(ctrl ? ScoreUtility::EnharmonicCurrent : ScoreUtility::Enharmonic));
                return true;
            }
            if ((key == AKEYCODE_F10 && shift) || key == AKEYCODE_MENU) {
                activate(Action::EditPanel, int(EditPanel::Context));
                return true;
            }
            if (!dismissAction() && m_score.pageCount() && !(modifiers & (AMETA_SHIFT_ON | AMETA_ALT_ON | AMETA_META_ON))) {
                if (key == AKEYCODE_PAGE_UP || key == AKEYCODE_PAGE_DOWN) {
                    const int direction = key == AKEYCODE_PAGE_UP ? -1 : 1;
                    if (ctrl) {
                        moveScorePage(direction);
                    } else {
                        moveScoreScreen(-direction);
                    }
                    requestFrame();
                    return true;
                }
                if (!ctrl && key == AKEYCODE_MOVE_HOME) {
                    navigateTo(0);
                    requestFrame();
                    return true;
                }
                if (!ctrl && key == AKEYCODE_MOVE_END && m_score.measureCount()) {
                    if (const auto last = m_score.measureLocation(m_score.measureCount() - 1)) {
                        navigateTo(last->page, last->center);
                    }
                    requestFrame();
                    return true;
                }
            }
        }
        if (ctrl) {
            switch (key) {
            case AKEYCODE_N: activate(Action::NewScore); return true;
            case AKEYCODE_O: activate(Action::OpenScore); return true;
            case AKEYCODE_COMMA: activate(Action::Preferences); return true;
            case AKEYCODE_S: activate(shift ? Action::SaveAs : Action::Save); return true;
            case AKEYCODE_SPACE: if (!m_home) { activate(Action::PlaybackStop); return true; } break;
            case AKEYCODE_W:
                if ((modifiers & editorModifierMask) == AMETA_CTRL_ON) {
                    activate(Action::CloseScore);
                    return true;
                }
                break;
            case AKEYCODE_Y: activate(Action::Redo); return true;
            case AKEYCODE_B: activate(Action::AppendMeasure); return true;
            case AKEYCODE_3: activate(Action::Triplet); return true;
            case AKEYCODE_I:
                if (shift) {
                    activate(Action::NoteInput, int(NoteEntryMethod::REPITCH));
                    return true;
                }
                break;
            default: break;
            }
        }
        if (key == AKEYCODE_F1 && !(modifiers & (AMETA_CTRL_ON | AMETA_ALT_ON | AMETA_META_ON))) {
            activate(Action::HomeHelp);
            return true;
        }
        if (ctrl || m_home || (modifiers & (AMETA_ALT_ON | AMETA_META_ON))) {
            return false;
        }
        if (!m_editEnabled && ((key >= AKEYCODE_A && key <= AKEYCODE_Z) || (key >= AKEYCODE_0 && key <= AKEYCODE_9))) {
            return true;
        }
        if (!shift && key >= AKEYCODE_A && key <= AKEYCODE_Z && m_score.enterDrumShortcut(static_cast<char16_t>(u'A' + key - AKEYCODE_A))) {
            stopAudio();
            audition();
            scheduleRealtime();
            followInput();
            requestFrame();
            return true;
        }
        if (key >= AKEYCODE_A && key <= AKEYCODE_G) {
            stopAudio();
            m_score.enterNote((key - AKEYCODE_A + 5) % 7, shift, m_page);
            audition();
            scheduleRealtime();
            followInput();
            requestFrame();
            return true;
        }
        if (key >= AKEYCODE_1 && key <= AKEYCODE_9) {
            constexpr Pad pads[] { Pad::NOTE64, Pad::NOTE32, Pad::NOTE16, Pad::NOTE8, Pad::NOTE4,
                                   Pad::NOTE2, Pad::NOTE1, Pad::NOTE0, Pad::NOTE00 };
            activate(Action::Pad, int(pads[key - AKEYCODE_1]));
            return true;
        }
        switch (key) {
        case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER:
            if (!m_score.realtimeIntervalMs()) {
                return false;
            }
            activate(Action::RealtimeAdvance);
            return true;
        case AKEYCODE_N: activate(Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME)); return true;
        case AKEYCODE_M: activate(Action::NoteInput, int(NoteEntryMethod::BY_DURATION)); return true;
        case AKEYCODE_0:
            stopAudio();
            m_score.enterRest(m_page);
            followInput();
            requestFrame();
            return true;
        case AKEYCODE_PERIOD: activate(Action::Pad, int(Pad::DOT)); return true;
        case AKEYCODE_T: activate(Action::Tie); return true;
        case AKEYCODE_S: activate(Action::Slur); return true;
        case AKEYCODE_X: activate(Action::Flip); return true;
        case AKEYCODE_LEFT_BRACKET:
        case AKEYCODE_RIGHT_BRACKET:
            if (shift && m_score.canStretchMeasure()) {
                activate(Action::MeasureStretch, key == AKEYCODE_RIGHT_BRACKET ? 1 : -1);
                return true;
            }
            return false;
        case AKEYCODE_FORWARD_DEL: case AKEYCODE_DEL: activate(Action::Delete); return true;
        case AKEYCODE_DPAD_UP: activate(Action::PitchUp); return true;
        case AKEYCODE_DPAD_DOWN: activate(Action::PitchDown); return true;
        case AKEYCODE_SPACE: activate(shift ? Action::PlayFromSelection : Action::Play); return true;
        case AKEYCODE_F10: activate(Action::Mixer); return true;
        case AKEYCODE_F12: activate(Action::Timeline); return true;
        case AKEYCODE_F7: activate(Action::PanelToggle, int(Panel::Layout)); return true;
        case AKEYCODE_F8: activate(Action::Properties); return true;
        case AKEYCODE_F9: activate(shift ? Action::PaletteMaster : Action::Palettes); return true;
#ifdef MUSE_LINUX_UI
        case AKEYCODE_F11: activate(Action::FullScreen); return true;
#endif
        case AKEYCODE_I: activate(Action::AddInstruments); return true;
        case AKEYCODE_P: activate(Action::PanelToggle, int(Panel::Piano)); return true;
        case AKEYCODE_O: activate(Action::PanelToggle, int(Panel::Percussion)); return true;
        case AKEYCODE_DPAD_LEFT: navigateSelection(-1, shift); return true;
        case AKEYCODE_DPAD_RIGHT: navigateSelection(1, shift); return true;
        case AKEYCODE_PLUS: case AKEYCODE_EQUALS: activate(Action::Enlarge); return true;
        case AKEYCODE_MINUS: activate(Action::Shrink); return true;
        default: return false;
        }
    }

    // A fixed header grip launches the existing, fully functional expanded
    // transport window into the same drag model used by every other panel.
    bool handleCompactToolbarMotion(AInputEvent* event,int action,const PointF& point,size_t count)
    {
        if(action==AMOTION_EVENT_ACTION_DOWN) {
            m_compactToolbarPress.reset();
            m_compactToolbarDragging=false;
            if(m_compactToolbarOverflow<=0.||!m_compactToolbarViewport.contains(point)||dismissAction()||m_menu!=Menu::None||m_deck.mode()
               ||visiblePanelAt(point)
               ||(AMotionEvent_getButtonState(event)&(AMOTION_EVENT_BUTTON_SECONDARY|AMOTION_EVENT_BUTTON_TERTIARY)))return false;
            m_scroll.begin(windowClock());
            m_compactToolbarPress=point;
            m_compactToolbarLast=point;
            m_list={ListArea::CompactToolbars,Panel::Count,point};
            return false; // an ordinary tap still follows the standard button route
        }
        if(!m_compactToolbarPress)return false;
        if(action==AMOTION_EVENT_ACTION_MOVE&&count==1) {
            const auto travel=point-*m_compactToolbarPress;
            if(!m_compactToolbarDragging&&std::hypot(travel.x(),travel.y())<6.)return false;
            const double dx=point.x()-m_compactToolbarLast.x();
            m_compactToolbarLast=point;
            m_compactToolbarDragging=true;
            const double delta=-dx;
            m_scroll.drag(PointF(delta,0.),windowClock());
            applyListScroll(PointF(delta,0.));
            requestFrame();return true;
        }
        if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL||action==AMOTION_EVENT_ACTION_POINTER_DOWN) {
            const bool consumed=m_compactToolbarDragging||action!=AMOTION_EVENT_ACTION_UP;
            if(action==AMOTION_EVENT_ACTION_UP&&m_compactToolbarDragging)m_scroll.release(windowClock(),m_deck.reducedMotion());
            else if(consumed)m_scroll.stop();
            m_compactToolbarPress.reset();m_compactToolbarDragging=false;
            if(consumed)requestFrame();
            return consumed;
        }
        return false;
    }

    bool handleHeaderPlaybackMotion(AInputEvent* event, int action, const PointF& point, size_t count, bool mouse)
    {
        const double now=windowClock();
        if(action==AMOTION_EVENT_ACTION_DOWN) {
            if(!m_headerPlaybackGrip.isValid()||!m_headerPlaybackGrip.contains(point)
               ||!headerPlaybackVisible()||m_home||m_publish||dismissAction()||m_menu!=Menu::None
               ||m_deck.mode()||visiblePanelAt(point)
               ||(AMotionEvent_getButtonState(event)&(AMOTION_EVENT_BUTTON_SECONDARY|AMOTION_EVENT_BUTTON_TERTIARY))) return false;
            cancelScoreGesture();
            m_scroll.stop(); m_list={}; m_scrollPanel.reset();
            m_scrolling=m_scrollingPartTabs=false;
            m_compactToolbarPress.reset(); m_compactToolbarDragging=false;
            m_headerPlaybackGesture=HeaderPlaybackGesture{point,!mouse,true};
            return true;
        }
        if(!m_headerPlaybackGesture)return false;
        auto& state=*m_headerPlaybackGesture;
        if(action==AMOTION_EVENT_ACTION_MOVE&&count==1&&!state.cancelled) {
            if(!state.active) {
                const auto delta=point-state.origin;
                if(startsHeaderPlaybackDrag(delta.x(),delta.y(),state.touch)) {
                    state.active=m_deck.beginExternalDrag(Panel::Playback,point,state.touch,now);
                } else if(state.touch&&(std::abs(delta.x())>8.||delta.y()<-5.)) state.cancelled=true;
            } else if(m_deck.inputPanel()==Panel::Playback) {
                m_deck.update(point,now);
            }
            requestFrame();return true;
        }
        if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL
           ||action==AMOTION_EVENT_ACTION_POINTER_DOWN||action==AMOTION_EVENT_ACTION_POINTER_UP) {
            const bool cancelled=state.cancelled||action!=AMOTION_EVENT_ACTION_UP;
            if(state.active) {
                if(m_deck.inputPanel()==Panel::Playback)m_deck.finish(point,now,cancelled);
                if(cancelled||acceptsHeaderDock(Panel::Playback,point))
                    setPanelOpen(Panel::Playback,false);
                state.active=false;
                saveWorkspace();
            }
            if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL)m_headerPlaybackGesture.reset();
            else state.cancelled=true;
            requestFrame();
        }
        return true;
    }

    bool handleHeaderScoreControlsMotion(AInputEvent* event, int action, const PointF& point, size_t count, bool mouse)
    {
        const double now = windowClock();
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            if (!m_headerScoreControlsGrip.isValid() || !m_headerScoreControlsGrip.contains(point)
                || m_home || m_publish || dismissAction() || m_menu != Menu::None || m_deck.mode()
                || visiblePanelAt(point)
                || (AMotionEvent_getButtonState(event) & (AMOTION_EVENT_BUTTON_SECONDARY | AMOTION_EVENT_BUTTON_TERTIARY))) return false;
            cancelScoreGesture();
            m_scroll.stop(); m_list = {}; m_scrollPanel.reset();
            m_scrolling = m_scrollingPartTabs = false;
            m_headerScoreControlsGesture = HeaderPlaybackGesture { point, !mouse, true };
            requestFrame();
            return true;
        }
        if (!m_headerScoreControlsGesture) return false;
        auto& state = *m_headerScoreControlsGesture;
        if (action == AMOTION_EVENT_ACTION_MOVE && count == 1 && !state.cancelled) {
            if (!state.active) {
                const auto delta = point - state.origin;
                if (startsHeaderPlaybackDrag(delta.x(), delta.y(), state.touch)) {
                    state.active = m_deck.beginExternalDrag(Panel::ScoreControls, point, state.touch, now);
                    m_controlsLastTap = -1000.;
                } else if (state.touch && (std::abs(delta.x()) > 8. || delta.y() < -5.)) state.cancelled = true;
            } else if (m_deck.inputPanel() == Panel::ScoreControls) m_deck.update(point, now);
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
            || action == AMOTION_EVENT_ACTION_POINTER_DOWN || action == AMOTION_EVENT_ACTION_POINTER_UP) {
            const bool cancelled = state.cancelled || action != AMOTION_EVENT_ACTION_UP;
            if (state.active) {
                if (m_deck.inputPanel() == Panel::ScoreControls) m_deck.finish(point, now, cancelled);
                if (cancelled || acceptsHeaderDock(Panel::ScoreControls,point)) m_deck.dockScoreControls(now);
                state.active = false;
                saveWorkspace();
            } else if (!cancelled && std::hypot(point.x()-state.origin.x(), point.y()-state.origin.y()) < 6.) {
                if (now - m_controlsLastTap < 350.) {
                    setPanelOpen(Panel::ScoreControls, false);
                    saveWorkspace();
                    m_controlsLastTap = -1000.;
                } else m_controlsLastTap = now;
            } else m_controlsLastTap = -1000.;
            if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) m_headerScoreControlsGesture.reset();
            else state.cancelled = true;
            requestFrame();
        }
        return true;
    }

    bool handleDeckMotion(AInputEvent* event, int action, const PointF& point, size_t count, double density)
    {
        if ((action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP)
            && count == 1 && !m_activeFader && !m_draggingSeek && !m_paletteDrop) {
            if (action == AMOTION_EVENT_ACTION_MOVE && m_deck.checkTouchGrip(point)) {
                m_palettePress.reset();
                m_scrollPanel.reset();
                m_scroll.stop();
            }
            m_deck.checkEdgeHold(point, windowClock());
            if (m_deck.mode() == PanelDeck::Mode::Resize) {
                m_palettePress.reset();
                m_scrollPanel.reset();
                m_scroll.stop();
            }
        }
        const auto mode = m_deck.mode();
        if (!mode || action == AMOTION_EVENT_ACTION_DOWN || action == AMOTION_EVENT_ACTION_SCROLL) {
            return false;
        }
        const double now = windowClock();
        const auto second = [&] {
            return logicalMotionPoint(event,1,density);
        };
        if (m_palettePress) {
            const auto travel = point - m_pressed;
            const bool mouse = AMotionEvent_getToolType(event, 0) == AMOTION_EVENT_TOOL_TYPE_MOUSE;
            // A vertical finger swipe inside the palette scrolls it. A deliberate horizontal
            // drag, a mouse drag, or leaving the palette for the score begins symbol placement.
            const bool beginDrag = startsPaletteDrag(travel, mouse, m_scoreCanvas.contains(point) && !visiblePanelAt(point));
            if (action == AMOTION_EVENT_ACTION_MOVE && count == 1 && *mode == PanelDeck::Mode::Body
                && (m_paletteDrop || beginDrag)) {
                m_scrollPanel.reset();
                m_scroll.stop();
                m_paletteDrop = point;
                m_dragging = true;
                if (const auto target = paletteTargetAt(point)) {
                    m_palettePreview.update(m_score, m_palettePress, target->page, target->local, paletteDropRadius / pageScale());
                    if (!m_scoreLens || m_scoreLens->page != target->page) {
                        m_scoreLens = ScoreLens { target->page, point, point, now, now, 1. };
                    } else {
                        m_scoreLens->target = m_scoreLens->position = point;
                    }
                } else {
                    m_palettePreview.clearTarget();
                    m_scoreLens.reset();
                }
                requestFrame();
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP && m_paletteDrop) {
                const auto cell = std::exchange(m_palettePress, {});
                m_paletteDrop.reset();
                m_palettePreview.reset();
                m_scoreLens.reset();
                m_deck.finish(point, now, true);
                m_scrollPanel.reset();
                if (const auto target = paletteTargetAt(point); target && target->item) {
                    if (m_score.selectItem(target->page, target->local, paletteDropRadius / pageScale(), false)) {
                        setCurrentPage(target->page);
                        applyPaletteCell(cell);
                    }
                }
                requestFrame();
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                const bool wasDragging = m_paletteDrop.has_value();
                m_palettePress.reset();
                m_paletteDrop.reset();
                m_palettePreview.reset();
                m_scoreLens.reset();
                if (wasDragging && action == AMOTION_EVENT_ACTION_CANCEL) {
                    m_deck.finish(point, now, true);
                    m_scrollPanel.reset();
                    requestFrame();
                    return true;
                }
            }
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_DOWN && count == 2 && m_deckTouch) {
            m_scrollPanel.reset();
            m_draggingSeek = false;
            m_seekPreview.reset();
            m_activeFader.reset();
            m_deck.beginPinch(point, second());
            m_dragging = true;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE) {
            if (*mode == PanelDeck::Mode::Pinch && count == 2) {
                m_deck.pinch(point, second());
            } else if (*mode != PanelDeck::Mode::Body) {
                m_deck.update(point, now);
            } else if (!m_draggingSeek && !m_activeFader) {
                m_deck.update(point, now);
                if (m_scrollPanel && m_deck.moved()) {
                    auto delta = m_last - point;
                    if (*m_scrollPanel == Panel::NoteInput || (*m_scrollPanel == Panel::Navigator && m_deck.navigatorHorizontalDocked())) {
                        delta.setY(0.);
                    } else if (*m_scrollPanel != Panel::Timeline && *m_scrollPanel != Panel::Mixer) {
                        delta.setX(0.);
                    }
                    m_scroll.drag(delta, now);
                    m_last = point;
                    scrollPanel(*m_scrollPanel, delta);
                }
            } else {
                return false;
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_UP) {
            if (*mode == PanelDeck::Mode::Pinch && count == 2) {
                m_deck.pinch(point, second());
                m_deck.hold();
                requestFrame();
            }
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            const bool cancelled = action == AMOTION_EVENT_ACTION_CANCEL;
            const bool moved = m_deck.moved();
            const auto owner = *m_deck.inputPanel();
            const bool wasOpen = panelOpen(owner);
            if (!cancelled && *mode == PanelDeck::Mode::Body && m_scrollPanel && moved) {
                m_scroll.release(now, m_deck.reducedMotion());
            }
            m_scrollPanel.reset();
            m_deck.finish(point, now, cancelled);
            if (!cancelled && owner == Panel::ScoreControls && *mode == PanelDeck::Mode::Move && moved
                && acceptsHeaderDock(owner,point)) {
                m_deck.dockScoreControls(now);
            }
            if (!cancelled && owner == Panel::Playback && *mode == PanelDeck::Mode::Move && moved
                && acceptsHeaderDock(owner,point)) {
                // Returning to the toolbar hides the expanded floating panel
                // and restores its fixed controls.
                setPanelOpen(Panel::Playback, false);
            }
            if (!cancelled && (m_deckLayerChanged || (*mode == PanelDeck::Mode::Resize || (moved && *mode != PanelDeck::Mode::Body)) || wasOpen != panelOpen(owner))) {
                saveWorkspace();
            }
            requestFrame();
            return *mode != PanelDeck::Mode::Body || moved || wasOpen != panelOpen(owner);
        }
        return false;
    }

    void updateResizePointer(int shape)
    {
        if (m_resizePointer == shape) {
            return;
        }
#ifdef MUSE_LINUX_UI
        linux_ui::setPointer(shape);
        m_resizePointer = shape;
#else
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto update = type ? env->GetMethodID(type, "setResizePointer", "(I)V") : nullptr;
        if (update) {
            env->CallVoidMethod(m_activity->clazz, update, shape);
            if (!env->ExceptionCheck()) {
                m_resizePointer = shape;
            }
        }
#endif
    }

    WindowEdges mouseResizeEdges(const PointF& point)
    {
        if (dismissAction()) {
            if (const auto* window = activeDialog()) {
                return window->resizeEdges(point);
            }
        } else if (!m_home) {
            if (const auto panel = visiblePanelAt(point)) {
                return m_deck.resizeEdges(*panel, point);
            }
        }
        return {};
    }

    bool handleEffectKnobMotion(AInputEvent* event,int action,const PointF& point,size_t count)
    {
        if(!m_reverbOpen||m_textPurpose!=TextPurpose::None)return false;
        if(action==AMOTION_EVENT_ACTION_DOWN)m_effectKnobReset.pointerDown();
        if(action==AMOTION_EVENT_ACTION_CANCEL||action==AMOTION_EVENT_ACTION_POINTER_DOWN) {
            const bool consumed=m_activeEffectKnob.has_value();
            m_activeEffectKnob.reset();m_effectKnobReset.cancel();
            return consumed;
        }
        if(action==AMOTION_EVENT_ACTION_SCROLL) {
            m_effectKnobReset.cancel();
            const auto target=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){
                return (b.action==Action::MixerFxKnob||b.action==Action::MixerFxInput)&&b.bounds.contains(point);
            });
            if(target==m_buttons.rend())return false;
            const auto params=effectParameters();
            const auto index=size_t(target->argument);
            if(index>=params.size()||!params[index].writable)return true;
            const double y=AMotionEvent_getAxisValue(event,AMOTION_EVENT_AXIS_VSCROLL,0);
            const double x=AMotionEvent_getAxisValue(event,AMOTION_EVENT_AXIS_HSCROLL,0);
            const double wheel=y!=0.?y:x;
            if(wheel!=0.)setEffectParameter(index,params[index].value+std::copysign(std::max(1.,std::round(std::abs(wheel))),wheel)*params[index].step);
            requestFrame();return true;
        }
        if(action==AMOTION_EVENT_ACTION_DOWN) {
            if(AMotionEvent_getButtonState(event)&(AMOTION_EVENT_BUTTON_SECONDARY|AMOTION_EVENT_BUTTON_TERTIARY))return false;
            const auto target=std::find_if(m_buttons.rbegin(),m_buttons.rend(),[&](const auto& b){return b.action==Action::MixerFxKnob&&b.bounds.contains(point);});
            if(target==m_buttons.rend())return false;
            const auto params=effectParameters();const auto index=size_t(target->argument);
            if(index>=params.size()||!params[index].writable)return true;
            m_scroll.stop();m_activeEffectKnob=ActiveEffectKnob{index,point,params[index].value,false};
            m_effectKnobReset.arm(m_reverbTrack*mixerSlots+m_reverbSlot,int(index),point.x(),point.y(),AMotionEvent_getEventTime(event));
            requestFrame();return true;
        }
        if(!m_activeEffectKnob)return false;
        auto& active=*m_activeEffectKnob;
        const auto update=[&] {
            const auto params=effectParameters();
            if(active.index>=params.size())return;
            const auto& p=params[active.index];const auto delta=point-active.start;
            setEffectParameter(active.index,effectKnobDragValue(active.initial,delta.x(),delta.y(),p.low,p.high,p.step));
        };
        if(action==AMOTION_EVENT_ACTION_MOVE&&count==1) {
            active.moved=m_effectKnobReset.move(point.x(),point.y());
            if(active.moved)update();
            requestFrame();return true;
        }
        if(action==AMOTION_EVENT_ACTION_UP) {
            const bool dragged=active.moved||m_effectKnobReset.move(point.x(),point.y());
            if(m_effectKnobReset.release(point.x(),point.y(),AMotionEvent_getEventTime(event)))resetEffectParameter(active.index);
            else if(dragged)update();
            m_activeEffectKnob.reset();requestFrame();return true;
        }
        return true;
    }

    PointF logicalMotionPoint(AInputEvent* event,size_t index,double density) const
    {
        return imeLogicalPoint(AMotionEvent_getX(event,index)-m_cutoutViewport.left(),AMotionEvent_getY(event,index)-m_cutoutViewport.top(),
                               density,m_imePan,m_density);
    }

    bool handleMotion(AInputEvent* event)
    {
        if (!m_launchFinished) return splashMotion(event);
        if (m_filePicker) {
            return true;
        }
        const int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        const double density = m_preferencesOpen ? m_preferencesDensity : m_density;
        const PointF physical(AMotionEvent_getX(event,0),AMotionEvent_getY(event,0));
        const bool camera=std::any_of(m_adaptiveCutoutBounds.begin(),m_adaptiveCutoutBounds.end(),[&](const auto& cut){return cut.contains(physical);});
        if(action==AMOTION_EVENT_ACTION_DOWN)m_cutoutBlockedGesture=camera||!m_cutoutViewport.contains(physical);
        if(m_cutoutBlockedGesture) {
            if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL)m_cutoutBlockedGesture=false;
            return true;
        }
        if((action==AMOTION_EVENT_ACTION_SCROLL||action==AMOTION_EVENT_ACTION_HOVER_MOVE)&&(camera||!m_cutoutViewport.contains(physical)))return true;
        const PointF point=logicalMotionPoint(event,0,density);
        const auto count = AMotionEvent_getPointerCount(event);
        const bool mouse = AMotionEvent_getToolType(event, 0) == AMOTION_EVENT_TOOL_TYPE_MOUSE;
        const bool touch = AMotionEvent_getToolType(event, 0) == AMOTION_EVENT_TOOL_TYPE_FINGER;
        if(m_adjustInterfaceScale) {
            const double x=(AMotionEvent_getX(event,0)-m_cutoutViewport.left())/m_scalePreviewDragDensity;
            if(action==AMOTION_EVENT_ACTION_MOVE||action==AMOTION_EVENT_ACTION_UP)
                setInterfaceScale(interfaceScaleAt(m_interfaceScaleDragTrack,x));
            if(action==AMOTION_EVENT_ACTION_UP||action==AMOTION_EVENT_ACTION_CANCEL||action==AMOTION_EVENT_ACTION_POINTER_DOWN) {
                endInterfaceScalePreview(action==AMOTION_EVENT_ACTION_CANCEL);
                if(action==AMOTION_EVENT_ACTION_POINTER_DOWN)m_ignoreDialogRelease=true;
            }
            return true;
        }
        if(m_preferencesOpen&&m_scalePreviewFade.active(windowClock()))return true;
        if (action == AMOTION_EVENT_ACTION_DOWN) m_mixerReset.pointerDown();
        else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN
                 || action == AMOTION_EVENT_ACTION_SCROLL) m_mixerReset.cancel();
        if (m_reader&&!m_soundLibraryOpen) return handleReaderMotion(event, action, point, count, touch);
        if(handleEffectKnobMotion(event,action,point,count))return true;
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            m_scroll.begin(windowClock());
            m_list = listAt(point);
        } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            m_scroll.stop();
            m_list = {};
        }
        if (m_score.scoreTextActive()) {
            const auto text = m_score.scoreTextPosition();
            const double scale = pageScale();
            const auto local = text ? (point - pageOffset(text->page, scale)) * (1. / scale) : PointF();
            if (action == AMOTION_EVENT_ACTION_DOWN) {
                m_pressed = point;
                const bool onToolbar=std::any_of(m_buttons.begin(),m_buttons.end(),[&](const auto& button){return button.bounds.contains(point);});
                m_inlineDrag = !onToolbar && text && pageAt(point) == text->page && m_score.moveScoreTextCursor(text->page, local, false);
                if (m_inlineDrag) {
                    if (touch) {
                        startScoreLens(text->page, point);
                    }
                    syncKeyboardSelection(*m_score.scoreTextState());
                    requestFrame();
                }
            } else if (action == AMOTION_EVENT_ACTION_MOVE && text && m_inlineDrag && count == 1) {
                const auto delta = point - m_pressed;
                moveScoreLens(point, std::hypot(delta.x(), delta.y()) >= 5.);
                if (m_score.moveScoreTextCursor(text->page, local, true)) {
                    syncKeyboardSelection(*m_score.scoreTextState());
                }
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_UP) {
                cancelScoreGesture();
                requestFrame();
                const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const auto& entry) {
                    return entry.bounds.contains(m_pressed) && entry.bounds.contains(point);
                });
                if (hit != m_buttons.rend() && (hit->action == Action::InlineDone || hit->action == Action::InlineCancel
                                               || hit->action == Action::InlineFormat || hit->action == Action::InlineAdvance
                                               || hit->action == Action::InlineKeyboard)) {
                    activate(hit->action, hit->argument);
                }
            } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                cancelScoreGesture();
                requestFrame();
            }
            return true;
        }
        if (m_textPurpose != TextPurpose::None) {
            if (action == AMOTION_EVENT_ACTION_SCROLL && m_textEntry.containsField(point)) {
                m_textEntry.scroll(-35. * AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0));
                requestFrame();
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_DOWN && m_textEntry.containsField(point)) {
                m_last = m_pressed = point;
                m_textScrollbarDrag = m_textEntry.scrollbarAt(point);
                m_textFieldDrag = !m_textScrollbarDrag;
                if (m_textFieldDrag) {
                    m_textEntry.placeCaret(point, (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON) != 0);
                    if (m_imeActive) {
                        showAndroidKeyboard();
                        syncKeyboardSelection(m_textEntry.selectionStart(), m_textEntry.selectionEnd());
                    }
                }
                requestFrame();
                return true;
            }
            if (m_textFieldDrag || m_textScrollbarDrag) {
                if (action == AMOTION_EVENT_ACTION_MOVE && count == 1) {
                    if (m_textScrollbarDrag) m_textEntry.dragScrollbar(point.y() - m_last.y());
                    else {
                        m_textEntry.placeCaret(point, true);
                        syncKeyboardSelection(m_textEntry.selectionStart(), m_textEntry.selectionEnd());
                    }
                    m_last = point;
                } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                    m_textFieldDrag = m_textScrollbarDrag = false;
                }
                requestFrame();
                return true;
            }
        }
        // Scroll rails are real input targets, not decoration. Reuse the last
        // rendered hit list so floating windows, clipping and modal stacking
        // use the same coordinate system as their ordinary controls.
        if (m_scrollRailDrag > 0.) {
            if (action == AMOTION_EVENT_ACTION_MOVE && count == 1) {
                applyListScroll({ 0., (point.y() - m_last.y()) * m_scrollRailDrag });
                m_last = point;
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
                       || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                m_scrollRailDrag = 0.;
                m_list = {};
                requestFrame();
            }
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_DOWN && m_list.area != ListArea::None
            && !(AMotionEvent_getButtonState(event) & (AMOTION_EVENT_BUTTON_SECONDARY | AMOTION_EVENT_BUTTON_TERTIARY))) {
            const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                return entry.bounds.contains(point);
            });
            if (hit != m_buttons.rend() && hit->scrollFactor > 0.) {
                m_scrollRailDrag = hit->scrollFactor;
                m_scroll.stop();
                m_scrollPanel.reset();
                m_scrolling = false;
                m_last = m_pressed = point;
                requestFrame();
                return true;
            }
        }
        if (mouse && (action == AMOTION_EVENT_ACTION_HOVER_ENTER || action == AMOTION_EVENT_ACTION_HOVER_MOVE
                      || action == AMOTION_EVENT_ACTION_HOVER_EXIT)) {
            if (action == AMOTION_EVENT_ACTION_HOVER_EXIT || !hoverMenu(point)) {
                updateResizePointer(action == AMOTION_EVENT_ACTION_HOVER_EXIT ? 0 : mouseResizeEdges(point).pointerShape());
            }
            return true;
        }
        if (m_preferencesOpen && m_preferencesView.channelDrag >= 0) {
            if (action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) {
                setColorChannel(m_preferencesView.channelDrag, 0, point.x());
            }
            if (action != AMOTION_EVENT_ACTION_MOVE) {
                m_preferencesView.channelDrag = -1;
            }
            return true;
        }
        if (handleHeaderPlaybackMotion(event, action, point, count, mouse)
            || handleHeaderScoreControlsMotion(event, action, point, count, mouse)
            || handleCompactToolbarMotion(event,action,point,count)
            || handleDialogMotion(event, action, point, count, density) || handleDeckMotion(event, action, point, count, density)) {
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_SCROLL) {
            const double wheel = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
            const double horizontal = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
            const auto target = listAt(point);
            if (target.area != ListArea::None) {
                if (target.area != m_list.area || target.panel != m_list.panel
                    || (target.area == ListArea::Catalog && std::abs(point.x() - m_list.origin.x()) > 70.)) {
                    m_scroll.stop();
                }
                m_list = target;
                const bool across = target.area == ListArea::CompactToolbars || target.area == ListArea::Tabs || target.panel == Panel::NoteInput || (target.panel == Panel::Navigator && m_deck.navigatorHorizontalDocked());
                const bool shift = (target.panel == Panel::Timeline || target.panel == Panel::Mixer) && (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON);
                const PointF delta(across ? -38. * (horizontal ? horizontal : wheel) : -38. * (horizontal + (shift ? wheel : 0.)),
                                   across || shift ? 0. : -38. * wheel);
                if (m_deck.reducedMotion()) {
                    applyListScroll(delta);
                } else {
                    m_scroll.wheel(delta, windowClock());
                }
            } else if (!dismissAction() && !m_home && !visiblePanelAt(point) && m_score.pageCount() && m_scoreCanvas.contains(point)) {
                scrollScore(point, horizontal, wheel, AMotionEvent_getMetaState(event));
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            m_palettePress.reset();
            m_paletteDrop.reset();
            m_palettePreview.reset();
            m_pressed = point;
            m_last = point;
            m_dragging = false;
            m_partTabDrag.reset();
            cancelScoreGesture();
            const int buttons = AMotionEvent_getButtonState(event);
            m_secondaryPointer = (buttons & AMOTION_EVENT_BUTTON_SECONDARY) != 0;
            m_middlePointer = (buttons & AMOTION_EVENT_BUTTON_TERTIARY) != 0;
            if (m_preferencesOpen && m_preferencesView.body.contains(point)) {
                for (size_t i = 0; i < m_preferencesView.colorTracks.size(); ++i) {
                    const auto& track = m_preferencesView.colorTracks[i];
                    if (track.isValid() && track.padded(4.).contains(point)) {
                        m_preferencesView.channelDrag = int(i);
                        setColorChannel(int(i), 0, point.x());
                        return true;
                    }
                }
            }
            if (m_preferencesOpen && m_interfaceSlider.isValid() && m_preferencesView.body.contains(point) && m_interfaceSlider.padded(7.).contains(point)) {
                m_interfaceScaleBeforeDrag=m_preferences.scale;
                m_scalePreviewDragDensity=m_preferencesDensity;
                m_scalePreviewPanel=activeDialog()?activeDialog()->bounds():RectF();
                m_scalePreviewFade.begin(0.,windowClock(),!m_deck.reducedMotion());
                m_interfaceScaleDragTrack=RectF(m_interfaceSlider.left(),m_interfaceSlider.center().y()-15.,m_interfaceSlider.width(),30.);
                m_adjustInterfaceScale=true;
                setInterfaceScale(interfaceScaleAt(m_interfaceScaleDragTrack,point.x()));
                m_scroll.stop();
                m_list={};
                requestFrame();
                return true;
            }
            const auto dismiss = dismissAction();
            if (auto* window = activeDialog(); window && !m_secondaryPointer
                && (window->bounds().contains(point) || window->resizeEdges(point, touch))) {
                const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                    return entry.bounds.contains(point);
                });
                const bool allowTitleDrag = hit == m_buttons.rend() || hit->action == Action::BlockInput;
                m_dialogInput.emplace(*dismiss, window);
                const bool freeEdge = !window->bounds().contains(point);
                const auto mode = window->begin(point, !mouse, windowClock(), allowTitleDrag, allowTitleDrag || freeEdge);
                // Wake the renderer even if the finger remains completely still.
                requestFrame();
                if (mode != PanelDeck::Mode::Body) {
                    return true;
                }
            }
            const bool clear = !dismiss;
            m_scrollPanel.reset();
            if (clear && !m_home) {
                if (const auto panel = visiblePanelAt(point, touch)) {
                    if (m_secondaryPointer) {
                        m_dragging = true;
                        return true;
                    }
                    const double now = windowClock();
                    m_deckTouch = AMotionEvent_getToolType(event, 0) == AMOTION_EVENT_TOOL_TYPE_FINGER;
                    m_deckLayerChanged = m_deck.active() != panel;
                    const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                        return entry.bounds.contains(point);
                    });
                    const bool allowEdge = !m_deck.bounds(*panel).contains(point) || hit == m_buttons.rend()
                                           || hit->action == Action::BlockInput;
                    const auto mode = m_deck.begin(*panel, point, !mouse, now, true, allowEdge);
                    m_scrolling = false;
                    if (mode == PanelDeck::Mode::Body) {
                        if (*panel == Panel::Palettes && !m_paletteEditing && m_editEnabled && !m_middlePointer) {
                            const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                                return entry.bounds.contains(point);
                            });
                            if (hit != m_buttons.rend() && hit->action == Action::PaletteApply
                                && hit->argument >= 0 && static_cast<size_t>(hit->argument) < m_paletteHits.size()) {
                                m_palettePress = m_paletteHits[hit->argument].cell;
                            }
                        }
                        if (panelCanScroll(*panel, point)) {
                            m_scrollPanel = panel;
                        }
                        if (*panel == Panel::Playback && m_transportTrack.isValid() && m_transportTrack.contains(point)) {
                            m_draggingSeek = true;
                            m_deck.cancelEdgeHold();
                            previewSeek(point);
                        } else if (*panel == Panel::Mixer) {
                            const auto fader = std::find_if(m_mixerFaders.begin(), m_mixerFaders.end(), [&](const MixerFader& entry) {
                                return entry.bounds.contains(point);
                            });
                            if (fader != m_mixerFaders.end()) {
                                m_activeFader = *fader;
                                m_deck.cancelEdgeHold();
                                if (!m_mixerReset.arm(fader->track, fader->kind, point.x(), point.y(),
                                                     AMotionEvent_getEventTime(event))) {
                                    setMixerControl(*fader, point);
                                }
                            }
                        }
                    }
                    requestFrame();
                    return true;
                }
            }
            m_scrolling = clear && m_scoreCanvas.contains(point);
            const bool entering = m_score.inputState() && m_score.inputState()->noteEntryMode();
            // While playing, score gestures are navigation/seek only. Do
            // not select or arm an element for a drag that would stop audio.
            if (m_scrolling && !m_audio.playing() && m_editEnabled && !m_secondaryPointer && !m_middlePointer && !entering && m_selectionMode == SelectionMode::Single
                && !(AMotionEvent_getMetaState(event) & (AMETA_SHIFT_ON | AMETA_CTRL_ON))) {
                if (touch) {
                    m_scoreTouchDrag.begin(AMotionEvent_getEventTime(event));
                    beginScoreDrag(point, true, true);
                } else {
                    beginScoreDrag(point, false);
                }
            }
            m_scrollingPartTabs = clear && m_partTabs.contains(point);
            if (m_scrollingPartTabs && m_preferences.windowGestures) {
                const auto tab = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                    return entry.action == Action::PartOpen && entry.bounds.contains(point);
                });
                if (tab != m_buttons.rend()) {
                    m_partTabDrag = PartTabDrag { tab->argument };
                }
            }
            return true;
        }
        if (m_scoreTouchDrag.pending()) {
            if (action == AMOTION_EVENT_ACTION_MOVE && count == 1) {
                using Decision = ScoreTouchDragGate::Decision;
                auto decision = Decision::Waiting;
                // Android may batch historical MOVE samples. Check these in
                // order so an early swipe cannot be misclassified by a late
                // sample/dispatch after the hold timeout.
#ifndef MUSE_LINUX_UI
                for (size_t i = 0; i < AMotionEvent_getHistorySize(event) && decision == Decision::Waiting; ++i) {
                    const PointF sample(AMotionEvent_getHistoricalX(event, 0, i) / density,
                                        AMotionEvent_getHistoricalY(event, 0, i) / density);
                    const auto delta = sample - m_pressed;
                    decision = m_scoreTouchDrag.move(std::hypot(delta.x(), delta.y()), AMotionEvent_getHistoricalEventTime(event, i));
                }
#endif
                if (decision == Decision::Waiting) {
                    const auto delta = point - m_pressed;
                    decision = m_scoreTouchDrag.move(std::hypot(delta.x(), delta.y()), AMotionEvent_getEventTime(event));
                }
                if (decision == Decision::Waiting) {
                    // A tiny jitter is not a swipe and should not shift the
                    // pan origin or start an undo operation.
                    return true;
                }
                m_scoreTouchDrag.cancel();
                if (decision == Decision::Element) {
                    beginScoreDrag(m_pressed, true);
                }
                if (!m_scoreDrag) {
                    // Hand the entire gesture to ordinary score scrolling;
                    // never arm another element drag during this swipe.
                    m_scoreLens.reset();
                    m_lastScoreTapTime = 0;
                    m_dragging = true;
                    m_last = m_pressed;
                    requestFrame();
                }
            } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
                       || action == AMOTION_EVENT_ACTION_POINTER_DOWN || action == AMOTION_EVENT_ACTION_POINTER_UP) {
                m_scoreTouchDrag.cancel();
                const auto delta = point - m_pressed;
                if (action != AMOTION_EVENT_ACTION_UP || std::hypot(delta.x(), delta.y()) >= ScoreTouchDragGate::slop) {
                    // Do not turn an interrupted touch or release-only swipe into a tap.
                    m_dragging = true;
                    m_lastScoreTapTime = 0;
                }
            }
        }
        if (m_scoreDrag) {
            if (action == AMOTION_EVENT_ACTION_MOVE && count == 1) {
                const PointF delta = point - m_pressed;
                const bool moved = std::hypot(delta.x(), delta.y()) >= 5.;
                if (!m_dragging && moved) {
                    stopAudio();
                    m_dragging = m_score.beginSelectionDrag(m_scoreDrag->page, m_scoreDrag->origin, m_scoreDrag->grip);
                }
                if (m_dragging) {
                    m_scoreDrag->delta = delta * (1. / m_scoreDrag->scale);
                }
                moveScoreLens(point, m_dragging);
                requestFrame();
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP) {
                const auto drag = *std::exchange(m_scoreDrag, std::nullopt);
                if (m_dragging) {
                    m_score.updateSelectionDrag((point - m_pressed) * (1. / drag.scale));
                    m_score.finishSelectionDrag(true);
                    m_scoreLens.reset();
                    m_scrolling = false;
                    m_lastScoreTapTime = 0;
                    requestFrame();
                    return true;
                }
            } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                cancelScoreGesture();
                if (action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                    m_dragging = true;
                }
                requestFrame();
            }
        }
        if (m_scoreLens && (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
                            || action == AMOTION_EVENT_ACTION_POINTER_DOWN || action == AMOTION_EVENT_ACTION_POINTER_UP)) {
            m_scoreLens.reset();
            requestFrame();
        }
        if (m_draggingSeek) {
            if (action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) {
                previewSeek(point);
                if (action == AMOTION_EVENT_ACTION_UP) {
                    m_draggingSeek = false;
                    applySeek();
                }
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                m_draggingSeek = false;
                m_seekPreview.reset();
                requestFrame();
            }
            return true;
        }
        if (m_activeFader) {
            if (action == AMOTION_EVENT_ACTION_MOVE) {
                m_mixerReset.move(point.x(), point.y());
                if (!m_mixerReset.deferValue()) setMixerControl(*m_activeFader, point);
            } else if (action == AMOTION_EVENT_ACTION_UP) {
                if (m_mixerReset.release(point.x(), point.y(), AMotionEvent_getEventTime(event))) {
                    resetMixerControl(*m_activeFader);
                } else {
                    setMixerControl(*m_activeFader, point);
                }
                m_activeFader.reset();
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                m_mixerReset.cancel();
                m_activeFader.reset();
                requestFrame();
            }
            return true;
        }
        if (m_partTabDrag && action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            m_partTabDrag.reset();
            m_scrollingPartTabs = false;
            m_dragging = true;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            if (std::exchange(m_pinching, false)) {
                requestFrame();
            }
            if (m_partTabDrag) {
                m_partTabDrag.reset();
                requestFrame();
            }
            m_scrolling = false;
            m_scrollingPartTabs = false;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_partTabDrag) {
            const auto delta = point - m_pressed;
            if (m_partTabDrag->axis == PartTabDrag::Axis::Undecided && std::hypot(delta.x(), delta.y()) > 8.) {
                m_partTabDrag->axis = isUpwardTabSwipe(delta, 8.) ? PartTabDrag::Axis::Close
                                      : std::abs(delta.x()) >= std::abs(delta.y()) ? PartTabDrag::Axis::Scroll
                                      : PartTabDrag::Axis::Ignore;
                m_dragging = true;
            }
            if (m_partTabDrag->axis == PartTabDrag::Axis::Close) {
                m_partTabDrag->offset = std::clamp(delta.y(), -partTabHeight, 0.);
                requestFrame();
                return true;
            }
            if (m_partTabDrag->axis != PartTabDrag::Axis::Scroll) {
                return true;
            }
        }
        if (m_list.area != ListArea::None && m_list.area != ListArea::Panel) {
            const auto layoutArea = layoutScrollArea(m_list.area);
            const bool draggingScrollbar = m_layoutDialog && layoutArea != LayoutDialog::ScrollArea::None
                                           && m_layoutDialog->scrollbarAt(layoutArea, m_list.origin);
            if (action == AMOTION_EVENT_ACTION_MOVE) {
                const bool horizontal = m_list.area == ListArea::Tabs;
                const auto distance = point - m_pressed;
                m_dragging |= std::abs(horizontal ? distance.x() : distance.y()) > 4.;
                if (m_dragging) {
                    const auto travel = m_last - point;
                    const PointF delta(horizontal ? travel.x() : 0., horizontal ? 0. : travel.y());
                    if (draggingScrollbar) {
                        m_scroll.stop();
                        m_layoutDialog->dragScrollbar(layoutArea, -delta.y());
                    } else {
                        m_scroll.drag(delta, windowClock());
                        applyListScroll(delta);
                    }
                    requestFrame();
                }
                m_last = point;
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP && m_dragging) {
                if (!draggingScrollbar) m_scroll.release(windowClock(), m_deck.reducedMotion());
                requestFrame();
            }
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_scrolling) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 4.;
            if (m_dragging) {
                m_scoreLens.reset();
            }
            if (count >= 2) {
                const PointF second=logicalMotionPoint(event,1,m_density);
                const double distance = std::hypot(second.x() - point.x(), second.y() - point.y());
                if (m_pinching && m_pinchDistance > 0.) {
                    setZoom(m_zoom * distance / m_pinchDistance, (point + second) * .5);
                }
                m_pinching = true;
                m_pinchDistance = distance;
                m_dragging = true;
            } else if (m_dragging) {
                panScore(point - m_last);
            }
            m_last = point;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP) {
            if (m_partTabDrag) {
                const auto drag = *m_partTabDrag;
                m_partTabDrag.reset();
                const bool canClose = drag.axis == PartTabDrag::Axis::Close || drag.axis == PartTabDrag::Axis::Undecided;
                if (canClose && isUpwardTabSwipe(point - m_pressed)) {
                    m_scrollingPartTabs = false;
                    activate(Action::PartTabClose, drag.index);
                    return true;
                }
                if (drag.offset != 0.) {
                    requestFrame();
                }
            }
            if (!m_dragging && !m_middlePointer) {
                const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const auto& entry) {
                    return entry.bounds.contains(m_pressed) && entry.bounds.contains(point);
                });
                if (hit != m_buttons.rend()) {
                    if (hit->action == Action::TimelineMeasure) {
                        const bool shift = (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON) != 0;
                        activateTimelineCell(point, shift);
                    } else {
                        activate(hit->action, hit->argument);
                    }
                } else if (m_audio.playing() && !m_publish) {
                    // A tap seeks without changing selection, the loop or
                    // the active part. A swipe/pinch stays on the pan path.
                    m_lastScoreTapTime = 0;
                    const auto travel = point - m_pressed;
                    if (m_scrolling && !m_secondaryPointer && count == 1 && std::hypot(travel.x(), travel.y()) < 5.) {
                        if (const auto page = pageAt(point)) {
                            const double scale = pageScale();
                            const PointF local = (point - pageOffset(*page, scale)) * (1. / scale);
                            const auto events = m_score.playbackEvents();
                            if (const auto seconds = m_score.notePlaybackSecondsAt(*page, local, (touch ? 12. : 8.) / scale,
                                                                                  activePlaybackLoop(events));
                                seconds && m_audio.seek(events, *seconds)) {
                                setCurrentPage(*page);
                                if (m_followPlayback) {
                                    if (const auto cursor = m_score.playbackCursor(*seconds)) {
                                        revealCursor(cursor->page, cursor->rect);
                                    }
                                }
                                requestFrame();
                            }
                        }
                    }
                } else if (!m_selectEnabled && !m_editEnabled) {
                    // The drag/pinch path above remains available in navigation mode.
                    m_lastScoreTapTime = 0;
                } else if (const auto page = pageAt(point)) {
                    setCurrentPage(*page);
                    const double scale = pageScale();
                    const PointF local = (point - pageOffset(*page, scale)) * (1. / scale);
                    const int modifiers = AMotionEvent_getMetaState(event);
                    const bool context = m_secondaryPointer || (m_scrolling &&
                        AMotionEvent_getEventTime(event) - AMotionEvent_getDownTime(event) >= 500000000);
                    if (context && m_scrolling && m_editEnabled) {
                        if (m_score.selectItem(*page, local, 8. / scale, false, SelectionMode::Context)
                            || m_score.selectContextMeasure(*page, local)) {
                            m_contextMenuOrigin = point;
                            activate(Action::Menu, int(Menu::ScoreContext));
                        }
                    } else if (const auto* input = m_score.inputState(); m_editEnabled && input && input->noteEntryMode()) {
                        stopAudio();
                        const bool addToChord = m_chordInput || (modifiers & AMETA_SHIFT_ON);
                        auto target = local;
                        if (m_chordInput) {
                            if (const auto anchor = m_score.chordAnchor(*page); anchor && std::abs(anchor->x() - local.x()) * scale < 12.) {
                                target.setX(anchor->x());
                            }
                        }
                        if (m_score.putNote(*page, target, addToChord)) {
                            audition();
                            scheduleRealtime();
                            followInput();
                        }
                    } else {
                        const auto mode = !m_selectEnabled ? SelectionMode::Single
                                          : (modifiers & AMETA_SHIFT_ON) ? SelectionMode::Range
                                          : (modifiers & AMETA_CTRL_ON) ? SelectionMode::Add : m_selectionMode;
                        const bool pair = mode == SelectionMode::Range && m_selectionMode == SelectionMode::Range
                                          && !(modifiers & AMETA_SHIFT_ON);
                        if (pair && !m_rangeAnchored) {
                            m_score.clearSelection();
                        }
                        bool selected = m_score.selectItem(*page, local, (touch ? 12. : 8.) / scale, false, mode);
                        if (pair && selected) {
                            m_rangeAnchored = !m_rangeAnchored;
                            m_notice = m_rangeAnchored ? uiText(u"Tap the last measure") : uiText(u"Range selected");
                        } else if (mode == SelectionMode::Single && !selected && m_selectEnabled) {
                            // A blank part of the staff selects its whole measure.
                            selected = m_score.selectContextMeasure(*page, local);
                        }
                        m_timelineAnchor.reset();
                        const auto time = AMotionEvent_getEventTime(event);
                        const auto moved = point - m_lastScoreTap;
                        const bool doubleTap = m_editEnabled && selected && mode == SelectionMode::Single && m_lastScoreTapTime > 0
                                               && time - m_lastScoreTapTime < 350000000 && std::hypot(moved.x(), moved.y()) < 12.;
                        m_lastScoreTap = point;
                        m_lastScoreTapTime = doubleTap ? 0 : time;
                        if (doubleTap && m_score.fretDiagramState()) {
                            activate(Action::FretOpen);
                        } else if (doubleTap && m_score.canAddScoreText(ScoreTextKind::Edit)) {
                            activate(Action::ScoreText, int(ScoreTextKind::Edit));
                        }
                    }
                    requestFrame();
                } else if (m_scrolling && !m_secondaryPointer && m_selectEnabled) {
                    m_score.clearSelection();
                    m_rangeAnchored = false;
                    m_timelineAnchor.reset();
                    requestFrame();
                }
            }
            m_pinching = false;
            m_scrolling = false;
            m_scrollingPartTabs = false;
            return true;
        }
        return action == AMOTION_EVENT_ACTION_POINTER_DOWN;
    }

    int readInput()
    {
        AInputEvent* event = nullptr;
        while (AInputQueue_getEvent(m_input, &event) >= 0) {
            if (AInputQueue_preDispatchEvent(m_input, event)) {
                continue;
            }
            bool handled = false;
            if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
                handled = handleKey(event);
            } else if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
                handled = handleMotion(event);
            }
            AInputQueue_finishEvent(m_input, event, handled);
        }
        return 1;
    }

    ANativeActivity* m_activity;
    AInputQueue* m_input = nullptr;
    ALooper* m_looper = nullptr;
    int m_audioNotification = -1;
    Surface m_surface;
    std::shared_ptr<GlesPainter> m_provider;
    std::array<ScorePageCache, 16> m_pageCaches;
    std::optional<uint64_t> m_lastNoteInputPaint;
    PanelDeck m_deck;
    bool m_systemReducedMotion=false;
    GLuint m_outlineTexture=0;
    Size m_outlineTextureSize;
    std::array<PanelImage, panelIndex(Panel::Count)> m_closingPanels {};
    bool m_deckTouch = false;
    bool m_deckLayerChanged = false;
    std::array<RectF, panelIndex(Panel::Count)> m_panelBodies {};
    std::array<double, panelIndex(Panel::Count)> m_panelScroll {};
    std::optional<Panel> m_scrollPanel;
    KineticScroll m_scroll;
    ScrollTarget m_list;
    double m_scrollRailDrag = 0.;
    RectF m_instrumentViewport;
    int m_pianoOctave = 4;
    bool m_launchFinished = false;
    bool m_engravingStarted = false;
    bool m_engineBackgroundReady=false, m_startupWorkspaceReady=false, m_splashDepartRequested=false;
    StartupProgress m_startupProgress;
    double m_startupReadyAt=0.;
    std::future<Ret> m_startupWorker;
    Pixmap m_splashProgressAtlas;
    double m_startupVisualAt=0.,m_startupVisualFraction=0.,m_startupLabelAt=0.;
    std::optional<StartupModule> m_startupLabelModule;
    StartupModule m_startupLabelPrevious=StartupModule::Index;
    bool m_introFramePresented=false;
    std::optional<std::tuple<int,int,int,int,bool>> m_frozenSplashFrame;
    std::optional<double> m_introStarted;
    splash::Scene m_splashScene;
    SplashForeground m_splashForeground{},m_splashForegroundPlan{};
    RectF m_splashForegroundWorkspace;
    std::vector<RectF> m_splashForegroundCuts;
    double m_splashForegroundDensity=0.;
    bool m_splashForegroundReady=false;
    bool m_cutoutGeometryReady=true;
    splash::Renderer m_splashRenderer;
    splash::Audio m_splashAudio;
    Pixmap m_splashBrand,m_splashGithub;
    std::optional<double> m_splashFrameAt,m_splashReplayAt;
    double m_splashLastInput=0,m_splashLastPluck=-1000;
    splash::Vec m_splashLastPluckPoint;
    struct SplashPress {splash::Vec point;double at;int target;bool moved;};
    std::optional<SplashPress> m_splashPress;
    std::vector<double> m_splashTaps;
    bool m_splashFocus=false;
    std::array<std::optional<Pixmap>, wallpaperFiles.size()> m_wallpapers;
    std::unordered_map<std::string, std::optional<Pixmap>> m_customWallpapers;
    int m_wallpaperTarget = 0;
    FrameRequest* m_pendingFrame = nullptr;
    FrameRequest* m_realtimeFrame = nullptr;
    const std::filesystem::path m_soundCache;
    OpenAlPlayback m_audio;
    OpenAlPlayback m_audition;
    HomeScreen m_homeScreen;
    std::set<std::string> m_previewAttempts;
    std::set<uint64_t> m_expandedParts;
    RecentScores m_recovery;
    RecentScores m_backups;
    RecentScores m_recentScores;
    RecentScores m_scoreLibrary;
    WorkspaceLayouts m_workspaces;
    const std::filesystem::path m_interfacePreferencesPath;
    const std::filesystem::path m_shortcutPath;
    const std::filesystem::path m_midiRemotePath;
    MidiInput m_midiInput;
    std::array<bool, 2048> m_midiControllerHigh {};
    String m_midiStatus = u"MIDI Input";
    std::optional<size_t> m_learningMidi;
    std::array<int, midiRemoteCommands.size()> m_midiRemote;
    EditorShortcuts m_shortcuts = defaultEditorShortcuts;
    std::optional<size_t> m_shortcutCapture;
    bool m_shortcutError = false;
    bool m_privateClipboard = false;
    bool m_selectEnabled = true;
    bool m_editEnabled = true;
    bool m_rangeAnchored = false;
    bool m_chordInput = false;
    SelectionMode m_selectionMode = SelectionMode::Single;
    std::optional<ScoreDrag> m_scoreDrag;
    ScoreTouchDragGate m_scoreTouchDrag;
    std::optional<ScoreLens> m_scoreLens;
    bool m_secondaryPointer = false;
    bool m_middlePointer = false;
    std::optional<EditPanel> m_editPanel;
    String m_rehearsalQuery;
    double m_editOffset = 0.;
    RectF m_editList;
    const std::filesystem::path m_colorNotesDisabledPath;
    NativeExtensionLibrary m_extensions;
    size_t m_extensionIndex = 0;
    bool m_brailleOpen = false;
    bool m_brailleInput = false;
    bool m_brailleShortValues = false;
    unsigned m_braillePattern = 0;
    unsigned m_brailleHeld = 0;
    std::string m_systemLanguage;
    bool m_supportOpen = false;
    bool m_supportUpdate = false;
    bool m_checkingUpdate = false;
    jlong m_updateRequest = 0;
    std::string m_latestUpdate;
    String m_graphicsRenderer;
    InterfacePreferences m_preferences;
    InterfacePreferences m_originalPreferences;
    PreferencesView m_preferencesView;
    double m_preferencesDensity = 1.;
    bool m_preferencesOpen = false;
    bool m_adjustInterfaceScale = false;
    RectF m_interfaceSlider,m_interfaceScaleDragTrack,m_scalePreviewPanel;
    double m_scalePreviewDragDensity=1.;
    ScalePreviewFade m_scalePreviewFade;
    int m_interfaceScaleBeforeDrag=0;
    std::optional<PartTabDrag> m_partTabDrag;
    std::unordered_map<Action, DialogWindow> m_dialogs;
    bool m_windowReadback = false;
    Size m_frameSize;
    RectF m_cutoutViewport,m_baseCutoutViewport;
    SystemBarInsets m_systemBarInsets,m_backGestureInsets;
    SystemBarMotion m_systemBarMotion,m_backGestureMotion;
    SizeF m_systemBarsWindowScale{1.,1.};
    Size m_cutoutSurfaceSize;
    std::atomic_bool m_cutoutDirty{true};
    std::vector<RectF> m_adaptiveCutoutBounds;
    CutoutGroupMotion m_cutoutMenuMotion,m_cutoutNavMotion,m_cutoutTabMotion,m_cutoutFooterMotion,m_cutoutPlaybackMotion;
    size_t m_cutoutUnsafeFallbacks=0;
    RectF m_adaptiveCutoutGear;
    int m_appliedCutoutMode=-1;
    bool m_cutoutBlockedGesture=false;
    DialogFrame m_currentDialogFrame;
    DialogFrame m_exitingDialogFrame;
    std::set<Action> m_visibleDialogs, m_previousVisibleDialogs;
    std::optional<Action> m_drawnDialog;
    std::optional<std::pair<Action, DialogWindow*>> m_dialogInput;
    bool m_ignoreDialogRelease = false;
    int m_resizePointer = 0;
    bool m_windowOverview = false;
    bool m_consumedBack = false;
    double m_windowPartScroll = 0.;
    double m_windowPanelScroll = 0.;
    RectF m_windowPartsViewport;
    RectF m_windowPanelsViewport;
    bool m_colorNotesEnabled = true;
    bool m_pluginManagerOpen = false;
    size_t m_workspacePage = 0;
    bool m_workspaceListOpen = false;
    size_t m_instrumentStaff = 0;
    bool m_changeAtSelection = false;
    bool m_shortInstrumentName = false;
    size_t m_partSettingsIndex = 0;
    size_t m_partStaff = 0;
    TextPurpose m_textPurpose = TextPurpose::None;
    MeasureEdit m_pendingMeasureEdit = MeasureEdit::Append;
    bool m_editRehearsalMark = false;
    RepeatField m_repeatField = RepeatField::Text;
    std::optional<double> m_realtimeDue;
    EditorTextEntry m_textEntry;
    bool m_textFieldDrag = false;
    bool m_textScrollbarDrag = false;
    String m_textError;
    jlong m_textSession = 0;
    struct ImeScoreRestore {PointF pan;size_t page;bool updateVisiblePage;};
    std::optional<ImeScoreRestore> m_imeScoreRestore,m_imePendingScoreRestore;
    bool m_inlineImeRestored=false;
    int m_imeOccludedPixels=0;
    double m_frameImeOcclusion=0.,m_imePan=0.;
    bool m_imeActive = false;
    bool m_inlineDrag = false;
    bool m_fretEditor = false;
    bool m_fretBarreMode = false;
    FretDotType m_fretDotType = FretDotType::NORMAL;
    std::optional<ScoreProjectMetadata> m_projectMetadata;
    std::optional<String> m_customMetadataKey;
    int m_customMetadataPage = 0;
    bool m_showCustomMetadata = false;
    InspectorPanel m_inspector;
    std::optional<std::array<int, 2>> m_gridPending;
    ItemProperty m_inspectorField = ItemProperty::FontFamily;
    int m_inspectorFinger = -1;
    std::optional<LayoutDialog> m_layoutDialog;
    size_t m_layoutTextField = 0;
    size_t m_metadataField = 0;
    std::string m_originalUri;
    ByteArray m_originalBytes;
    bool m_originalXml = false;
    bool m_restored = false;
    std::string m_recoveryId;
    std::optional<std::pair<uint64_t, size_t>> m_checkpointRevision;
    FrameRequest* m_recoveryFrame = nullptr;
    std::optional<RecentDocument> m_recentDocument;
    std::optional<RecentDocument> m_midiDocument;
    std::optional<RecentDocument> m_externalDocument;
    MidiImport m_import;
    int m_importPage = 0;
    AudioQuality m_quality;
    std::future<bool> m_installBank;
    bool m_hasFocus = false;
    bool m_resumeOnGain = false;
    int m_output = 0;
    std::vector<EditorMenuChoice> m_outputs;
    std::optional<FileRequest> m_filePicker;
    std::string m_recentId;
    std::string m_libraryId;
    bool m_libraryRemoving = false;
    bool m_downloadListOpen = false;
    size_t m_downloadPage = 0;
    std::vector<DownloadedScore> m_downloads;
    std::optional<PendingSounds> m_pendingSounds;
#ifdef MUSE_PACKAGE_FIXTURE_TEST
    bool m_uiTestPaintedWorkspaceCue=false;
    struct FixtureCutout { std::string shape; RectF safe; std::vector<RectF> bounds; };
    std::optional<FixtureCutout> m_fixtureCutout;
    std::string m_uiTestCapture,m_uiTestPromoDir;
    double m_uiTestPromoAt=0.;
    unsigned m_uiTestPromoIndex=0;
    std::optional<double> m_uiTestStarted;
#endif
    struct PackageTileAnimation {PackageId id;double fraction,at,installedAt;};
    std::vector<PackageTileAnimation> m_packageTileAnimations;
    std::vector<PackageId> m_packageSelection, m_invalidPackages;
    std::shared_ptr<PackageDownload> m_packageJob;
    PackageBatchProgress m_packageBatch;
    std::optional<InterfaceLanguage> m_packageActivate;
    bool m_restoreSystemLanguage=false;
    std::optional<PackageId> m_packageRemoveConfirm;
    bool m_packageRemovalError=false;
    String m_soundLibraryQuery;
    PackageKind m_packageKind = PackageKind::Sound;
    RectF m_packageViewport;
    double m_packageScroll = 0.;
    bool m_packagePauseRequested = false;
    bool m_packageJobHandled = false;
    bool m_soundLibraryOpen = false;
    std::optional<AudioExportJob> m_audioExport;
    std::optional<VideoExportJob> m_videoExport;
    bool m_paused = true;
    std::optional<PlaybackCursor> m_playbackCursor;
    RectF m_transportTrack;
    bool m_followPlayback = true;
    bool m_draggingSeek = false;
    std::optional<double> m_seekPreview;
    bool m_countIn = false;
    std::optional<SelectedPlaybackLoop> m_playbackLoop;
    std::optional<double> m_cuedPosition;
    std::shared_ptr<const ScorePlayback> m_cuedPlayback;
    ScoreSession m_score;
    CatalogPicker m_catalog;
    bool m_exportOpen = false;
    bool m_viewModeMenu = false;
    ExportFormat m_exportFormat = ExportFormat::Pdf;
    bool m_exportOpenFolder=false;
    ExportPicker m_exportPicker = ExportPicker::None;
    RectF m_exportPickerViewport;
    double m_exportPickerScroll=0.;
    std::optional<size_t> m_exportPickerFocus;
    std::set<size_t> m_exportSelectedScores;
    RectF m_exportPartViewport, m_exportSettingsViewport;
    double m_exportPartScroll = 0., m_exportSettingsScroll = 0.;
    MusicXmlExportLayout m_exportMusicXmlLayout = MusicXmlExportLayout::AllLayout;
    bool m_exportMeiLayout = true, m_exportMeiIds = false, m_exportPdfCombined = false;
    bool m_exportMnxBeams = true, m_exportMnxRestPositions = false;
    int m_exportMnxIndent = 4;
    int m_exportVideoHeight = 1080;
    int m_exportVideoMode = 0; // whole page, reflow, full-width camera
    bool m_exportPdfTransparent = false, m_exportSvgTransparent = false;
    bool m_exportPdfGrayscale = false, m_exportPngGrayscale = false;
    unsigned m_exportPdfDpi = 300;
    bool m_expandMidiRepeats = true;
    bool m_exportMidiRpns = true;
    bool m_exportLrcEnhanced = false;
    ExportPageScope m_exportPdfScope = ExportPageScope::All;
    ExportPageScope m_exportImageScope = ExportPageScope::All;
    String m_exportPageRange;
    String m_exportPageError;
    std::vector<size_t> m_exportPageSelection;
    bool m_exportTransparent = false;
    unsigned m_exportDpi = 300;
    std::optional<PageExportJob> m_pageExport;
    bool m_partsOpen = false;
    bool m_selectingParts = false;
    std::unordered_set<size_t> m_selectedParts;
    bool m_revealPartTab = false;
    RectF m_partViewport;
    RectF m_partTabs;
    double m_partScroll = 0.;
    double m_partTabScroll = 0.;
    std::vector<ScoreInstrument> m_partCandidates;
    bool m_staffTypesOpen = false;
    std::optional<LayoutDialog> m_staffReplacementDraft;
    std::optional<PointF> m_gearAnchor;
    int m_lastCatalogRow = -1;
    double m_lastCatalogTap = 0.;
    size_t m_instrumentIndex = 0;
    double m_instrumentScroll = 0.;
    std::shared_ptr<const ScorePlayback> m_mixerScore;
    uint64_t m_mixerOverviewRevision = 0;
    std::vector<MixerTrackSettings> m_mixerTracks;
#ifdef MUSE_VST3_HOST
    std::vector<MixerVst3Settings> m_vstCatalog;
    std::vector<Vst3Parameter> m_vstParameters;
    std::unique_ptr<Vst3Module::Effect> m_vstPreview;
#endif
    bool m_reverbOpen=false;
    struct ActiveEffectKnob {size_t index;PointF start;double initial;bool moved;};
    std::optional<ActiveEffectKnob> m_activeEffectKnob;
    MixerResetGesture m_effectKnobReset;
    size_t m_effectParameterInput=0;
    size_t m_reverbTrack=0,m_reverbSlot=0;
    double m_reverbScroll=0.;
    RectF m_reverbViewport;
    ProjectMixer m_mixerSettings;
    bool m_mixerDirty = false;
    std::vector<MixerFader> m_mixerFaders;
    std::optional<MixerFader> m_activeFader;
    MixerResetGesture m_mixerReset;
    MixerView m_mixerView;
    Ret m_initError;
    String m_error;
    String m_notice;
    RectF m_canvas;
    RectF m_scoreCanvas;
    PageNavigator m_pageNavigator;
    TimelinePane m_timeline;
    std::optional<TimelineCell> m_timelineAnchor;
    RectF m_timelineViewport;
    uint64_t m_toolbarItems = defaultNoteToolbar;
    bool m_toolbarOptions = false;
    bool m_revealToolbarOption = false;
    int m_toolbarOptionsFocus = -1;
    double m_toolbarOptionsScroll = 0.;
    RectF m_toolbarOptionsViewport;
    bool m_zoomOptions = false;
    std::optional<size_t> m_measureEntry;
    std::vector<EditorButton> m_buttons;
    std::vector<SemanticControl> m_semanticControls;
    bool m_accessibilityEnabled = false;
    bool m_keyboardNavigation = false;
    int m_a11yFocus = -1;
    int m_keyboardFocus = -1;
    PointF m_pan;
    bool m_updateVisiblePage = false;
    PointF m_lastScoreTap;
    int64_t m_lastScoreTapTime = 0;
    PointF m_pressed;
    PointF m_last;
    size_t m_page = 0;
    double m_systemDensity = 1.;
    double m_density = 1.;
    double m_zoom = 1.;
    double m_pinchDistance = 0.;
    RectF m_noteToolbar;
    RectF m_paletteViewport;
    double m_headerHeight = toolbarBottom + partTabHeight;
    double m_toolbarScroll = 0.;
    double m_paletteScroll = 0.;
    double m_menuX = 0.;
    struct PaletteHit {
        ScorePalettes::CellPtr cell;
        std::optional<size_t> personal;
    };
    std::optional<ScorePalettes> m_scorePalettes;
    std::optional<size_t> m_palette;
    std::vector<PaletteHit> m_paletteHits;
    std::vector<ScorePalettes::CellPtr> m_paletteMatches;
    ScorePalettes::CellPtr m_palettePress;
    std::optional<PointF> m_paletteDrop;
    PaletteDragPreview m_palettePreview;
    String m_paletteQuery;
    bool m_masterPalette = false;
    bool m_paletteSymbols = false;
    bool m_paletteEditing = false;
    bool m_paletteOptions = false;
    Menu m_menu = Menu::None;
    PointF m_contextMenuOrigin;
    Menu m_submenu = Menu::None;
    MenuPopup m_mainMenuPopup;
    MenuPopup m_submenuPopup;
    std::array<Menu,mixerCascadeCapacity-1> m_mixerCascadeMenus{};
    std::array<MenuPopup,mixerCascadeCapacity-1> m_mixerCascadePopups{};
    size_t m_mixerCascadeDepth=0;
    bool m_mixerCascadeLeft=false;
    bool m_statusBar = true;
    bool m_playbackToolbar = true;
    std::optional<Action> m_pendingDocument;
    struct ReaderReturnState {
        LayoutMode mode;
        size_t page;
        PointF pan;
        double zoom;
    };
    std::optional<ReaderReturnState> m_reader;
    ReaderAxis m_readerAxis = ReaderAxis::Vertical;
    ReaderPageLayout m_readerLayout;
    RectF m_readerViewport;
    ReaderOverlay m_readerOverlay;
    FrameRequest* m_readerHideFrame = nullptr;
    RectF m_readerControls, m_readerTempoPanel, m_readerTempoTrack;
    bool m_readerTempoOpen = false;
    std::optional<int> m_readerTempoDrag;
    bool m_readerFollow = true, m_readerAnchor = false, m_readerPressedScore = false, m_readerMoved = false;
    PointF m_readerPressed, m_readerLast;
    double m_readerPinch = 0.;
    bool m_home = true;
    bool m_publish = false;
    bool m_publishEdit = true;
    bool m_publishSelect = true;
    bool m_headerWide = false;
    struct HeaderPlaybackGesture {
        PointF origin;
        bool touch = false;
        bool wasOpen = false;
        bool active = false;
        bool cancelled = false;
    };
    std::optional<HeaderPlaybackGesture> m_headerScoreControlsGesture, m_headerPlaybackGesture;
    double m_controlsExtraHeight = 0., m_playbackExtraHeight = 0., m_controlsLastTap = -1000.;
    RectF m_scoreControlsScrollViewport;
    bool m_compactToolbars=false,m_compactToolbarDragging=false;
    double m_compactToolbarScroll=0.,m_compactToolbarOverflow=0.;
    RectF m_compactToolbarViewport;
    std::optional<PointF> m_compactToolbarPress;
    PointF m_compactToolbarLast;
    RectF m_headerScoreControlsGrip, m_headerScoreControlsDockTarget, m_headerPlaybackGrip;
    PlaybackHeaderDockTarget m_headerPlaybackDockTarget;
    PointF m_publishEditorPan;
    double m_publishEditorZoom = 1.;
    size_t m_publishEditorPage = 0;
    String m_publishEditorNotice;
    bool m_followInput = false;
    bool m_scrollingPartTabs = false;
    bool m_scrolling = false;
    bool m_dragging = false;
    bool m_pinching = false;
};

ScoreActivity& scoreActivity(ANativeActivity* activity)
{
    return *static_cast<ScoreActivity*>(activity->instance);
}

void JNICALL onExternalScore(JNIEnv*, jobject, jlong handle, jobject intent)
{
    if (handle) reinterpret_cast<ScoreActivity*>(handle)->onExternalScore(intent);
}

void JNICALL onFileResult(JNIEnv*, jobject, jlong handle, jint requestCode, jint resultCode, jobject data)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onFileResult(requestCode, resultCode, data);
    }
}

void JNICALL onSystemBarInsets(JNIEnv*,jobject,jlong handle,jint width,jint height,jint left,jint top,jint right,jint bottom,jint phase)
{
    if(handle)reinterpret_cast<ScoreActivity*>(handle)->onSystemBarInsets(width,height,left,top,right,bottom,phase);
}

void JNICALL onBackGestureInsets(JNIEnv*,jobject,jlong handle,jint width,jint height,jint edge,jint safe,jint indicator,jfloat progress,jboolean active)
{
    if(handle)reinterpret_cast<ScoreActivity*>(handle)->onBackGestureInsets(width,height,edge,safe,indicator,progress,active);
}

jboolean JNICALL onPredictiveBackInvoked(JNIEnv*,jobject,jlong handle)
{
    return handle&&reinterpret_cast<ScoreActivity*>(handle)->onPredictiveBackInvoked()?JNI_TRUE:JNI_FALSE;
}

jint JNICALL initialCutoutMode(JNIEnv*,jobject,jlong handle)
{
    return handle?reinterpret_cast<ScoreActivity*>(handle)->initialCutoutMode():InterfacePreferences{}.cutoutMode;
}

void JNICALL onDisplayCutoutChanged(JNIEnv*,jobject,jlong handle)
{
    if(handle)reinterpret_cast<ScoreActivity*>(handle)->onDisplayCutoutChanged();
}

void JNICALL onImeOcclusion(JNIEnv*,jobject,jlong handle,jint pixels)
{
    if(handle)reinterpret_cast<ScoreActivity*>(handle)->onImeOcclusion(pixels);
}

void JNICALL onTextInput(JNIEnv* env, jobject, jlong handle, jlong session, jstring text, jint start, jint end, jboolean done)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onTextInput(env, session, text, start, end, done);
    }
}

void JNICALL onMidiBytes(JNIEnv* env, jobject, jlong handle, jbyteArray bytes)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onMidiBytes(env, bytes);
    }
}

void JNICALL onAudioChange(JNIEnv*, jobject, jlong handle, jint change)
{
    if (handle) {
        reinterpret_cast<ScoreActivity*>(handle)->onAudioChange(change);
    }
}

void JNICALL onMidiStatus(JNIEnv* env, jobject, jlong handle, jstring status)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onMidiStatus(env, status);
    }
}

void JNICALL onUpdateResult(JNIEnv* env, jobject, jlong handle, jlong request, jstring tag)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onUpdateResult(env, request, tag);
    }
}

void JNICALL onAccessibilityChanged(JNIEnv*, jobject, jlong handle, jboolean enabled)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onAccessibilityChanged(enabled);
    }
}

jboolean JNICALL onAccessibleAction(JNIEnv*, jobject, jlong handle, jint id, jboolean perform)
{
    return handle != 0 && reinterpret_cast<ScoreActivity*>(handle)->onAccessibleAction(id, perform);
}

void setFileActivityHandle(ANativeActivity* activity, ScoreActivity* controller)
{
    auto* env = activity->env;
    const JniFrame frame(env);
    const auto type = frame.ready() ? env->GetObjectClass(activity->clazz) : nullptr;
    const auto field = type ? env->GetFieldID(type, "nativeHandle", "J") : nullptr;
    if (!field) {
        return;
    }
    if (controller) {
        const JNINativeMethod methods[] {
            { const_cast<char*>("onUpdateResult"), const_cast<char*>("(JJLjava/lang/String;)V"), reinterpret_cast<void*>(onUpdateResult) },
            { const_cast<char*>("onAccessibilityChanged"), const_cast<char*>("(JZ)V"), reinterpret_cast<void*>(onAccessibilityChanged) },
            { const_cast<char*>("onAccessibleAction"), const_cast<char*>("(JIZ)Z"), reinterpret_cast<void*>(onAccessibleAction) },
            { const_cast<char*>("onExternalScore"), const_cast<char*>("(JLandroid/content/Intent;)V"), reinterpret_cast<void*>(onExternalScore) },
            { const_cast<char*>("onFileResult"), const_cast<char*>("(JIILandroid/content/Intent;)V"), reinterpret_cast<void*>(onFileResult) },
            { const_cast<char*>("onMidiBytes"), const_cast<char*>("(J[B)V"), reinterpret_cast<void*>(onMidiBytes) },
            { const_cast<char*>("onAudioChange"), const_cast<char*>("(JI)V"), reinterpret_cast<void*>(onAudioChange) },
            { const_cast<char*>("onMidiStatus"), const_cast<char*>("(JLjava/lang/String;)V"), reinterpret_cast<void*>(onMidiStatus) },
            { const_cast<char*>("onTextInput"), const_cast<char*>("(JJLjava/lang/String;IIZ)V"), reinterpret_cast<void*>(onTextInput) },
            { const_cast<char*>("onImeOcclusion"), const_cast<char*>("(JI)V"), reinterpret_cast<void*>(onImeOcclusion) },
            { const_cast<char*>("initialCutoutMode"), const_cast<char*>("(J)I"), reinterpret_cast<void*>(initialCutoutMode) },
            { const_cast<char*>("onDisplayCutoutChanged"), const_cast<char*>("(J)V"), reinterpret_cast<void*>(onDisplayCutoutChanged) },
            { const_cast<char*>("onSystemBarInsets"), const_cast<char*>("(JIIIIIII)V"), reinterpret_cast<void*>(onSystemBarInsets) },
            { const_cast<char*>("onBackGestureInsets"), const_cast<char*>("(JIIIIIFZ)V"), reinterpret_cast<void*>(onBackGestureInsets) },
            { const_cast<char*>("onPredictiveBackInvoked"), const_cast<char*>("(J)Z"), reinterpret_cast<void*>(onPredictiveBackInvoked) },
        };
        if (env->RegisterNatives(type, methods, std::size(methods)) != JNI_OK) {
            __android_log_print(ANDROID_LOG_ERROR, logTag, "Could not register Android activity callbacks");
            return;
        }
    }
    env->SetLongField(activity->clazz, field, reinterpret_cast<jlong>(controller));
}
}
}

extern "C" __attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t)
{
    using namespace muse::android;
    activity->instance = new ScoreActivity(activity);
    setFileActivityHandle(activity, &scoreActivity(activity));
    auto* callbacks = activity->callbacks;
    callbacks->onDestroy = [](ANativeActivity* current) {
        setFileActivityHandle(current, nullptr);
        delete &scoreActivity(current);
    };
    callbacks->onPause = [](ANativeActivity* current) { scoreActivity(current).pause(); };
    callbacks->onResume = [](ANativeActivity* current) { scoreActivity(current).resume(); };
    callbacks->onWindowFocusChanged = [](ANativeActivity* current, int) { scoreActivity(current).onWindowFocusChanged(); };
    callbacks->onNativeWindowCreated = [](ANativeActivity* current, ANativeWindow* window) { scoreActivity(current).createWindow(window); };
    callbacks->onNativeWindowResized = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowRedrawNeeded = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowDestroyed = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).releaseWindow(); };
    callbacks->onInputQueueCreated = [](ANativeActivity* current, AInputQueue* queue) { scoreActivity(current).setInputQueue(queue); };
    callbacks->onInputQueueDestroyed = [](ANativeActivity* current, AInputQueue*) { scoreActivity(current).setInputQueue(nullptr); };
}

#ifdef MUSE_LINUX_UI
void muse::android::linux_ui::deliverDocument(ANativeActivity* activity, int request, const std::string& path)
{
    const auto data = reinterpret_cast<jobject>(const_cast<std::string*>(&path));
    scoreActivity(activity).onFileResult(request, path.empty() ? 0 : -1, data);
}

bool muse::android::linux_ui::verifyContextRecreation(ANativeActivity* activity, ANativeWindow* window)
{
    return scoreActivity(activity).verifyContextRecreation(window);
}

#ifdef MUSE_PACKAGE_FIXTURE_TEST
bool muse::android::linux_ui::verifyExportUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyExportUi(output);
}
bool muse::android::linux_ui::verifyNativeFxUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyNativeFxUi(output);
}
bool muse::android::linux_ui::verifyStyleUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyStyleUi(output);
}

bool muse::android::linux_ui::verifyLearnUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyLearnUi(output);
}

bool muse::android::linux_ui::verifyGuitarUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyGuitarUi(output);
}

bool muse::android::linux_ui::verifyCutoutUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyCutoutUi(output);
}

bool muse::android::linux_ui::verifyMotionUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyMotionUi(output);
}

bool muse::android::linux_ui::verifyPackageUi(ANativeActivity* activity,const std::filesystem::path& output)
{
    return scoreActivity(activity).verifyPackageUi(output);
}
#endif
#endif
