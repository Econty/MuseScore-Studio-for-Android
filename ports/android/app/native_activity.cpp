// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <unordered_map>
#include <utility>

#include <EGL/egl.h>
#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/choreographer.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include "draw/painter.h"
#include "engraving/dom/score.h"

#include "editor_controls.h"
#include "catalog_picker.h"

#include "gles_painter.h"
#include "openal_playback.h"
#include "score_session.h"
#include "score_page_cache.h"
#include "sound_download.h"

namespace muse::android {
namespace {
using namespace draw;
using namespace mu::engraving;
using Icon = ui::IconCode::Code;
constexpr auto logTag = "MuseScoreAndroid";
constexpr size_t maxScoreSize = 64 * 1024 * 1024;

ByteArray readAsset(AAssetManager* manager, const std::string& path)
{
    const std::unique_ptr<AAsset, decltype(&AAsset_close)> asset(AAssetManager_open(manager, path.c_str(), AASSET_MODE_BUFFER), AAsset_close);
    if (!asset) {
        return {};
    }
    const void* bytes = AAsset_getBuffer(asset.get());
    return bytes ? ByteArray(static_cast<const uint8_t*>(bytes), static_cast<size_t>(AAsset_getLength64(asset.get()))) : ByteArray();
}

class JniFrame
{
public:
    explicit JniFrame(JNIEnv* environment) : m_env(environment), m_ready(m_env->PushLocalFrame(24) == 0) {}
    ~JniFrame()
    {
        if (m_env->ExceptionCheck()) {
            m_env->ExceptionClear();
        }
        if (m_ready) {
            m_env->PopLocalFrame(nullptr);
        }
    }
    bool ready() const { return m_ready; }

private:
    JNIEnv* m_env;
    bool m_ready;
};

// NativeActivity hands us the launch intent on the Android UI thread.
ByteArray readLaunchScore(ANativeActivity* activity, bool& hasUri)
{
    JNIEnv* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready()) {
        return {};
    }
    const jclass activityClass = env->GetObjectClass(activity->clazz);
    const jmethodID getIntent = env->GetMethodID(activityClass, "getIntent", "()Landroid/content/Intent;");
    const jobject intent = env->CallObjectMethod(activity->clazz, getIntent);
    if (!intent || env->ExceptionCheck()) {
        return {};
    }
    const auto intentClass = env->GetObjectClass(intent);
    const auto getData = env->GetMethodID(intentClass, "getData", "()Landroid/net/Uri;");
    const jobject uri = env->CallObjectMethod(intent, getData);
    hasUri = uri != nullptr;
    if (!hasUri || env->ExceptionCheck()) {
        return {};
    }
    const auto getResolver = env->GetMethodID(activityClass, "getContentResolver", "()Landroid/content/ContentResolver;");
    const jobject resolver = env->CallObjectMethod(activity->clazz, getResolver);
    if (!resolver || env->ExceptionCheck()) {
        return {};
    }
    const auto openFile = env->GetMethodID(env->GetObjectClass(resolver), "openFileDescriptor",
                                           "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;");
    const jobject parcel = env->CallObjectMethod(resolver, openFile, uri, env->NewStringUTF("r"));
    if (!parcel || env->ExceptionCheck()) {
        return {};
    }
    const auto detachFd = env->GetMethodID(env->GetObjectClass(parcel), "detachFd", "()I");
    const int fd = env->CallIntMethod(parcel, detachFd);
    if (fd < 0 || env->ExceptionCheck()) {
        return {};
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
        if (result.size() + static_cast<size_t>(count) > maxScoreSize) {
            result.clear();
            break;
        }
        result.push_back(chunk.data(), static_cast<size_t>(count));
    }
    close(fd);
    return result;
}

bool saveDownload(ANativeActivity* activity, const ByteArray& score, const char* filename, const char* contentType)
{
    JNIEnv* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready() || score.empty()) {
        return false;
    }

    const auto activityClass = env->GetObjectClass(activity->clazz);
    const auto getResolver = env->GetMethodID(activityClass, "getContentResolver", "()Landroid/content/ContentResolver;");
    const jobject resolver = env->CallObjectMethod(activity->clazz, getResolver);
    if (!resolver || env->ExceptionCheck()) {
        return false;
    }

    const auto downloads = env->FindClass("android/provider/MediaStore$Downloads");
    const auto getCollection = env->GetStaticMethodID(downloads, "getContentUri", "(Ljava/lang/String;)Landroid/net/Uri;");
    const jobject collection = env->CallStaticObjectMethod(downloads, getCollection, env->NewStringUTF("external_primary"));
    if (!collection || env->ExceptionCheck()) {
        return false;
    }

    const auto valuesClass = env->FindClass("android/content/ContentValues");
    const auto constructor = env->GetMethodID(valuesClass, "<init>", "()V");
    const auto putString = env->GetMethodID(valuesClass, "put", "(Ljava/lang/String;Ljava/lang/String;)V");
    const auto clear = env->GetMethodID(valuesClass, "clear", "()V");
    const jobject values = env->NewObject(valuesClass, constructor);
    auto put = [&](const char* key, const char* value) {
        const jstring keyString = env->NewStringUTF(key);
        const jstring valString = env->NewStringUTF(value);
        env->CallVoidMethod(values, putString, keyString, valString);
        env->DeleteLocalRef(keyString);
        env->DeleteLocalRef(valString);
    };
    put("_display_name", filename);
    put("mime_type", contentType);
    put("relative_path", "Download/MuseScore/");
    put("is_pending", "1");
    if (env->ExceptionCheck()) {
        return false;
    }

    const auto resolverClass = env->GetObjectClass(resolver);
    const auto insert = env->GetMethodID(resolverClass, "insert",
                                         "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;");
    const auto remove = env->GetMethodID(resolverClass, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I");
    const auto update = env->GetMethodID(resolverClass, "update",
                                         "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/String;)I");
    const auto openFile = env->GetMethodID(resolverClass, "openFileDescriptor",
                                           "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;");
    const jobject uri = env->CallObjectMethod(resolver, insert, collection, values);
    if (!uri || env->ExceptionCheck()) {
        return false;
    }

    const jobject parcel = env->CallObjectMethod(resolver, openFile, uri, env->NewStringUTF("w"));
    int fd = -1;
    if (parcel && !env->ExceptionCheck()) {
        const auto detachFd = env->GetMethodID(env->GetObjectClass(parcel), "detachFd", "()I");
        fd = env->CallIntMethod(parcel, detachFd);
    }
    size_t written = 0;
    if (fd >= 0 && !env->ExceptionCheck()) {
        while (written < score.size()) {
            const ssize_t count = ::write(fd, score.constData() + written, score.size() - written);
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                break;
            }
            written += static_cast<size_t>(count);
        }
        if (close(fd) != 0) {
            written = 0;
        }
    }

    if (!env->ExceptionCheck() && written == score.size()) {
        env->CallVoidMethod(values, clear);
        put("is_pending", "0");
        if (!env->ExceptionCheck() && env->CallIntMethod(resolver, update, uri, values, nullptr, nullptr) > 0) {
            return true;
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->CallIntMethod(resolver, remove, uri, nullptr, nullptr);
    return false;
}

class Surface
{
public:
    ~Surface() { close(); }

    bool open(ANativeWindow* window)
    {
        close();
        m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (m_display == EGL_NO_DISPLAY || !eglInitialize(m_display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_ES_API)) {
            close();
            return false;
        }

        EGLConfig config = nullptr;
        EGLint count = 0;
        for (EGLint multisampling : { 1, 0 }) {
            const EGLint attributes[] = {
                EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_STENCIL_SIZE, 8,
                EGL_SAMPLE_BUFFERS, multisampling, EGL_SAMPLES, multisampling ? 4 : 0, EGL_NONE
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
    }

    bool makeCurrent() const
    {
        return m_context != EGL_NO_CONTEXT && m_surface != EGL_NO_SURFACE
               && eglMakeCurrent(m_display, m_surface, m_surface, m_context);
    }

    Size size() const
    {
        EGLint width = 0, height = 0;
        if (m_surface != EGL_NO_SURFACE) {
            eglQuerySurface(m_display, m_surface, EGL_WIDTH, &width);
            eglQuerySurface(m_display, m_surface, EGL_HEIGHT, &height);
        }
        return Size(width, height);
    }

    bool swap() const { return eglSwapBuffers(m_display, m_surface); }

    void close()
    {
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
    }

private:
    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLContext m_context = EGL_NO_CONTEXT;
    EGLSurface m_surface = EGL_NO_SURFACE;
};

class ScoreActivity
{
public:
    explicit ScoreActivity(ANativeActivity* activity)
        : m_activity(activity),
        m_soundCache(std::filesystem::path(activity->internalDataPath) / "sounds" / soundPackRelease),
        m_audio(m_soundCache)
    {
        const std::unique_ptr<AConfiguration, decltype(&AConfiguration_delete)> config(AConfiguration_new(), AConfiguration_delete);
        AConfiguration_fromAssetManager(config.get(), activity->assetManager);
        m_density = std::clamp(AConfiguration_getDensity(config.get()) / 160., 1., 4.);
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
        m_initError = initializeEngraving([manager = activity->assetManager](const std::string& path) {
            return readAsset(manager, path);
        }, activity->internalDataPath);
        if (!m_initError) {
            report(m_initError);
            return;
        }
        bool external = false;
        const auto bytes = readLaunchScore(activity, external);
        if (external) {
            report(m_score.openSharedScore(bytes));
        } else {
            report(m_score.openExample());
        }
        __android_log_print(ANDROID_LOG_INFO, logTag, "Loaded score with %zu pages", m_score.pageCount());
    }

    ~ScoreActivity()
    {
        closeSoundDialog();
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

    void createWindow(ANativeWindow* window)
    {
        releaseWindow();
        if (!m_surface.open(window)) {
            __android_log_print(ANDROID_LOG_ERROR, logTag, "EGL setup failed");
            return;
        }
        m_provider = std::make_shared<GlesPainter>();
        render();
    }

    void releaseWindow()
    {
        cancelFrame();
        if (m_provider) {
            m_surface.makeCurrent();
            m_pageCache.release();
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
        cancelFrame();
        m_audio.stop();
    }

    void resume()
    {
        m_paused = false;
        render();
    }

    void requestFrame()
    {
        if (!m_provider || m_pendingFrame) {
            return;
        }
        if (AChoreographer* choreographer = AChoreographer_getInstance()) {
            m_pendingFrame = new FrameRequest { this };
            AChoreographer_postFrameCallback64(choreographer, [](int64_t, void* data) {
                std::unique_ptr<FrameRequest> request(static_cast<FrameRequest*>(data));
                if (auto* activity = request->activity) {
                    activity->m_pendingFrame = nullptr;
                    activity->render();
                }
            }, m_pendingFrame);
        } else {
            render();
        }
    }

    void render()
    {
        const Size size = m_surface.size();
        if (!m_provider || !m_provider->ready() || size.width() <= 0 || size.height() <= 0 || !m_surface.makeCurrent()) {
            return;
        }
        finishSoundDownload();
        const double width = size.width() / m_density;
        const double height = size.height() / m_density;
        m_headerHeight = m_home ? toolbarBottom : scoreHeaderHeight;
        m_noteToolbar = {};
        m_paletteViewport = {};
        m_partTabs = {};
        m_partViewport = {};
        const double sidebar = m_dock == Dock::Hidden ? 0. : std::min(300., width * .245);
        const double properties = m_properties ? std::min(300., width * .25) : 0.;
        const double workHeight = std::max(0., height - m_headerHeight - footerHeight);
        const double mixerHeight = m_mixerOpen && m_mixerScore ? std::min(183., workHeight * .7) : 0.;
        m_mixerFaders.clear();
        m_canvas = m_home ? RectF() : RectF(sidebar, m_headerHeight, std::max(0., width - sidebar - properties),
                                          workHeight - mixerHeight);
        const auto position = m_audio.positionSeconds();
        m_playbackCursor = position && !m_home ? m_score.playbackCursor(*position) : std::nullopt;
        const RectF visible = prepareScoreViewport();
        const bool pageCached = visible.isValid()
                                && m_pageCache.prepare(m_provider, m_score, m_page, visible, pageScale() * m_density, m_pinching);

        m_provider->startFrame(size.width(), size.height(), Color("#E6E9ED"));
        m_buttons.clear();
        Painter painter(m_provider, "MuseScore Studio Android");
        painter.scale(m_density, m_density);
        if (m_home) {
            renderHome(painter, width);
        } else {
            renderScore(painter, visible, pageCached);
            if (m_dock == Dock::Palettes) {
                renderPalettes(painter, sidebar);
            } else if (m_dock == Dock::Pages) {
                renderPages(painter, sidebar);
            } else if (m_dock == Dock::Instruments) {
                renderInstruments(painter, sidebar);
            }
            if (m_properties) {
                renderProperties(painter, width - properties, properties);
            }
            if (mixerHeight > 0.) {
                renderMixer(painter, RectF(0., height - footerHeight - mixerHeight, width, mixerHeight));
            }
            renderFooter(painter, width, height);
        }
        renderHeader(painter, width);
        renderMenu(painter, width, height);
        renderPartsDialog(painter, RectF(0., 0., width, height));
        m_catalog.paint(painter, m_buttons, RectF(0., 0., width, height));
        renderExportDialog(painter, RectF(0., 0., width, height));
        renderSaveDialog(painter, width, height);
        renderSoundDialog(painter, RectF(0., 0., width, height));
        painter.endDraw();
        if (!m_surface.swap()) {
            __android_log_print(ANDROID_LOG_WARN, logTag, "Unable to swap the EGL surface");
        }
    }

private:
    // Choreographer owns the request until its callback runs. Detach when the window disappears.
    struct FrameRequest { ScoreActivity* activity; };
    struct MixerFader { RectF bounds; size_t track; };
    struct PendingSounds {
        std::shared_ptr<const ScorePlayback> playback;
        SoundPlan plan;
        std::shared_ptr<SoundDownload> download;
        std::vector<size_t> missing;
        std::vector<size_t> tracks;
        uint64_t bytes = 0;
        double scroll = 0.;
    };

    void cancelFrame()
    {
        if (m_pendingFrame) {
            m_pendingFrame->activity = nullptr;
            m_pendingFrame = nullptr;
        }
    }

    static constexpr double menuHeight = 24.;
    static constexpr double toolbarBottom = 63.;
    static constexpr double noteToolbarBottom = 103.;
    static constexpr double scoreHeaderHeight = 130.;
    static constexpr double footerHeight = 33.;
    static constexpr double pageMargin = 20.;

    enum class Dock { Hidden, Palettes, Pages, Instruments };
    enum class ExportFormat { MusicXml, CompressedMusicXml, Mei };
    struct ExportOption {
        const char16_t* label;
        const char* filename;
        const char* mimeType;
    };
    static constexpr ExportOption exportOptions[] {
        { u"MusicXML (.musicxml)", "MuseScore score.musicxml", "application/vnd.recordare.musicxml+xml" },
        { u"Compressed MusicXML (.mxl)", "MuseScore score.mxl", "application/vnd.recordare.musicxml" },
        { u"Music Encoding Initiative (.mei)", "MuseScore score.mei", "application/mei+xml" }
    };
    enum class Menu { None, File, Edit, View, Add };
    enum class Palette { Clefs, Keys, Time, Dynamics, Articulations };

    void report(const Ret& result)
    {
        m_error = result ? String() : result.text().empty() ? String(u"Unable to open the score") : String::fromStdString(result.text());
        if (!result) {
            __android_log_print(ANDROID_LOG_WARN, logTag, "Score operation failed (%d): %s", result.code(), result.text().c_str());
        }
    }

    void button(Painter& painter, const RectF& rect, const String& title, Action action, bool active = false,
                int argument = 0, bool enabled = true, bool leftAligned = false, const RectF& clip = {})
    {
        textButton(painter, m_buttons, rect, title, action, argument, active, enabled, leftAligned, clip);
    }

    void tool(Painter& painter, const RectF& rect, Icon icon, Action action, bool active = false, bool enabled = true)
    {
        iconButton(painter, m_buttons, rect, icon, action, 0, active, enabled);
    }

    void renderHeader(Painter& painter, double width)
    {
        painter.fillRect(RectF(0, 0, width, m_headerHeight), Color("#F5F5F6"));
        struct MenuItem { Menu menu; const char16_t* name; double width; };
        constexpr MenuItem menus[] { { Menu::File, u"File", 42 }, { Menu::Edit, u"Edit", 45 },
                                     { Menu::View, u"View", 50 }, { Menu::Add, u"Add", 46 } };
        double menuX = 5.;
        for (const auto& menu : menus) {
            button(painter, RectF(menuX, 1, menu.width, menuHeight - 2.), menu.name,
                   Action::Menu, m_menu == menu.menu, static_cast<int>(menu.menu));
            if (m_menu == menu.menu) {
                m_menuX = menuX;
            }
            menuX += menu.width;
        }
        painter.fillRect(RectF(0, menuHeight - 1., width, 1.), Color("#CED1D4"));

        button(painter, RectF(6, menuHeight + 4, 54, 29), u"Home", Action::Home, m_home);
        button(painter, RectF(62, menuHeight + 4, 56, 29), u"Score", Action::Score, !m_home, 0, m_score.pageCount());
        if (m_home) {
            return;
        }
        double left = 126.;
        tool(painter, RectF(left, menuHeight + 4, 31, 29), Icon::NEW_FILE, Action::NewScore, false, bool(m_initError));
        tool(painter, RectF(left + 34, menuHeight + 4, 31, 29), Icon::SAVE, Action::Save, false, m_score.pageCount());
        if (width >= 490.) {
            button(painter, RectF(left + 72, menuHeight + 4, 70, 29), u"Palettes", Action::Palettes, m_dock == Dock::Palettes);
            button(painter, RectF(left + 146, menuHeight + 4, 82, 29), u"Properties", Action::Properties, m_properties);
        }
        const double right = width - 8.;
        if (width >= 511.) {
            tool(painter, RectF(right - 136, menuHeight + 4, 31, 29), Icon::MIXER, Action::Mixer, m_mixerOpen, m_score.pageCount());
        }
        tool(painter, RectF(right - 102, menuHeight + 4, 31, 29), m_audio.playing() ? Icon::STOP : Icon::PLAY,
             Action::Play, m_audio.playing(), m_score.pageCount());
        tool(painter, RectF(right - 68, menuHeight + 4, 31, 29), Icon::UNDO, Action::Undo, false, m_score.canUndo());
        tool(painter, RectF(right - 34, menuHeight + 4, 31, 29), Icon::REDO, Action::Redo, false, m_score.canRedo());
        painter.fillRect(RectF(0, toolbarBottom - 1., width, 1.), Color("#CED1D4"));

        m_noteToolbar = RectF(0, toolbarBottom, width, noteToolbarBottom - toolbarBottom);
        m_toolbarScroll = std::clamp(m_toolbarScroll, 0., std::max(0., noteInputToolbarWidth() - width));
        drawNoteInputToolbar(painter, m_buttons, m_score, m_noteToolbar, m_toolbarScroll);
        renderPartTabs(painter, width);
        painter.fillRect(RectF(0, scoreHeaderHeight - 1., width, 1.), Color("#CED1D4"));
    }

    void renderPartTabs(Painter& painter, double width)
    {
        const double height = scoreHeaderHeight - noteToolbarBottom;
        painter.fillRect(RectF(0., noteToolbarBottom, width, height), Color("#E6E9ED"));
        const auto names = m_score.partNames();
        const auto active = m_score.activePart();
        const double scoreWidth = std::min(218., width * .5);
        constexpr double partWidth = 124.;
        m_partTabs = RectF(0., noteToolbarBottom, std::max(0., width - 62.), height);
        if (std::exchange(m_revealPartTab, false)) {
            const double begin = active ? scoreWidth + *active * partWidth : 0.;
            const double end = begin + (active ? partWidth : scoreWidth);
            const double firstVisible = std::clamp(end - m_partTabs.width(), 0., begin);
            m_partTabScroll = std::clamp(m_partTabScroll, firstVisible, begin);
        }
        m_partTabScroll = std::clamp(m_partTabScroll, 0., std::max(0., scoreWidth + names.size() * partWidth - m_partTabs.width()));
        painter.save();
        painter.setClipRect(m_partTabs);
        auto tab = [&](double x, double w, const String& labelText, int index, bool selected) {
            const RectF rect(x - m_partTabScroll, noteToolbarBottom, w, height);
            const auto clip = rect.intersected(m_partTabs);
            if (!clip.isValid()) {
                return;
            }
            painter.save();
            painter.setClipRect(clip);
            if (selected) {
                painter.fillRect(rect, Color("#F5F5F6"));
            }
            button(painter, rect, labelText, Action::PartOpen, false, index, true, true, clip);
            painter.restore();
        };
        const String title = m_score.title() + (m_score.hasUnsavedChanges() ? u" *" : u"");
        tab(0., scoreWidth, title, -1, !active);
        for (size_t index = 0; index < names.size(); ++index) {
            tab(scoreWidth + index * partWidth, partWidth, names[index], static_cast<int>(index), active == index);
        }
        painter.restore();
        button(painter, RectF(width - 61., noteToolbarBottom, 60., height), u"Parts…", Action::Parts, m_partsOpen, 0, m_score.pageCount());
    }

    void renderHome(Painter& painter, double width)
    {
        const double inset = std::clamp(width * .06, 18., 52.);
        const double card = std::min(178., (width - 2. * inset - 16.) / 2.);
        button(painter, RectF(inset, m_headerHeight + 18., card, 32.), u"New score…", Action::NewScore,
               true, 0, bool(m_initError));
        for (int i = 0; i < 2; ++i) {
            const RectF option(inset + i * (card + 12.), m_headerHeight + 60., card, 51.);
            painter.fillRect(option, Color::WHITE);
            button(painter, option, i == 0 ? u"Treble Clef" : u"Piano", i == 0 ? Action::NewTreble : Action::NewPiano,
                   false, 0, bool(m_initError));
        }
        label(painter, RectF(inset, m_headerHeight + 127., width - 2. * inset, 27.), u"Example scores", 17, Color("#111132"));
        const RectF example(inset, m_headerHeight + 160., card, 38.);
        painter.fillRect(example, Color::WHITE);
        button(painter, example, u"Amazing Grace", Action::Example, false, 0, bool(m_initError));
    }

    void renderMenu(Painter& painter, double width, double height)
    {
        if (m_menu == Menu::None) {
            return;
        }
        struct Choice { const char16_t* name; Action action; bool enabled = true; bool checked = false; };
        const bool open = m_score.pageCount() != 0;
        std::vector<Choice> choices;
        switch (m_menu) {
        case Menu::File:
            choices = { { u"New Score…", Action::NewScore, bool(m_initError) }, { u"Save a Copy…", Action::Save, open },
                        { u"Export Part as MSCZ…", Action::PartExport, m_score.activePart().has_value() },
                        { u"Export…", Action::Export, open } };
            break;
        case Menu::Edit:
            choices = { { u"Undo", Action::Undo, m_score.canUndo() }, { u"Redo", Action::Redo, m_score.canRedo() },
                        { u"Delete", Action::Delete, m_score.hasSelection() } };
            break;
        case Menu::View:
            choices = { { u"Parts…", Action::Parts, open }, { u"Instruments", Action::Instruments, open, m_dock == Dock::Instruments },
                        { u"Palettes", Action::Palettes, open, m_dock == Dock::Palettes },
                        { u"Properties", Action::Properties, open, m_properties },
                        { u"Mixer", Action::Mixer, open, m_mixerOpen }, { u"Pages", Action::Pages, open, m_dock == Dock::Pages },
                        { u"Fit page width", Action::Fit, open } };
            break;
        case Menu::Add:
            choices = { { u"Append one measure", Action::AppendMeasure, open },
                        { u"Triplet", Action::Triplet, m_score.hasSelection() },
                        { u"Tie", Action::Tie, m_score.hasSelectedNote() }, { u"Slur", Action::Slur, m_score.hasSelectedNote() } };
            break;
        default: break;
        }
        m_buttons.push_back({ RectF(0, menuHeight, width, height - menuHeight), Action::Cancel });
        const RectF menu(std::clamp(m_menuX, 0., std::max(0., width - 204.)), menuHeight, std::min(204., width), choices.size() * 29. + 8.);
        painter.fillRect(menu.adjusted(0, 0, 1, 2), Color("#CED1D4"));
        painter.fillRect(menu, Color("#F5F5F6"));
        double y = menu.top() + 4.;
        for (const auto& item : choices) {
            button(painter, RectF(menu.left() + 4., y, menu.width() - 8., 29.), item.name, item.action,
                   item.checked, 0, item.enabled, true);
            y += 29.;
        }
    }

    void renderPartsDialog(Painter& painter, const RectF& screen)
    {
        if (!m_partsOpen) {
            return;
        }
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(screen.width() - 24., 540.);
        const RectF dialog((screen.width() - width) / 2., 10., width, screen.height() - 20.);
        painter.fillRect(dialog, Color("#F5F5F6"));
        const double left = dialog.left() + 10.;
        const double right = dialog.right() - 10.;
        const auto parts = m_score.partNames();
        m_partCandidates = m_score.availableParts();
        const auto active = m_score.activePart();
        label(painter, RectF(left, dialog.top() + 3., width - 22., 30.), u"Parts", 19, Color("#111132"));
        const double footer = dialog.bottom() - 38.;
        m_partViewport = RectF(left, dialog.top() + 38., right - left, std::max(0., footer - dialog.top() - 43.));
        if (m_partViewport.isValid()) {
            constexpr double rowHeight = 31.;
            const size_t total = 1 + parts.size() + m_partCandidates.size();
            m_partScroll = std::clamp(m_partScroll, 0., std::max(0., total * rowHeight - m_partViewport.height()));
            painter.fillRect(m_partViewport, Color::WHITE);
            painter.save();
            painter.setClipRect(m_partViewport);
            for (size_t row = static_cast<size_t>(m_partScroll / rowHeight); row < total; ++row) {
                const double y = m_partViewport.top() + row * rowHeight - m_partScroll;
                if (y >= m_partViewport.bottom()) {
                    break;
                }
                const RectF name(left, y, right - left - 64., rowHeight);
                if (row == 0) {
                    button(painter, name, u"Full score", Action::PartOpen, !active, -1, true, true, m_partViewport);
                } else if (row <= parts.size()) {
                    const int index = static_cast<int>(row - 1);
                    button(painter, name, parts[row - 1], Action::PartOpen, active == row - 1, index, true, true, m_partViewport);
                    iconButton(painter, m_buttons, RectF(right - 33., y, 32., rowHeight), Icon::DELETE_TANK,
                               Action::PartRemove, index, false, m_score.canChangeParts(), m_partViewport);
                } else {
                    const size_t index = row - parts.size() - 1;
                    label(painter, name.adjusted(9., 0., -4., 0.), m_partCandidates[index].name, 13, Color("#111132"));
                    button(painter, RectF(right - 65., y, 64., rowHeight), u"Create", Action::PartCreate,
                           false, static_cast<int>(index), true, false, m_partViewport);
                }
            }
            painter.restore();
        }
        button(painter, RectF(left, footer, 103., 30.), u"Create all", Action::PartsCreateAll, false, 0, !m_partCandidates.empty());
        if (active) {
            button(painter, RectF(left + 109., footer, 103., 30.), u"Export MSCZ", Action::PartExport);
        }
        button(painter, RectF(right - 70., footer, 69., 30.), u"Close", Action::PartsClose);
    }

    void renderSaveDialog(Painter& painter, double width, double height)
    {
        if (!m_pendingDocument) {
            return;
        }
        const RectF screen(0, 0, width, height);
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.push_back({ screen, Action::Cancel });
        const double dialogWidth = std::min(width - 22., 380.);
        const RectF dialog((width - dialogWidth) / 2., (height - 127.) / 2., dialogWidth, 127.);
        painter.fillRect(dialog, Color("#F5F5F6"));
        label(painter, RectF(dialog.x() + 16., dialog.y() + 9., dialog.width() - 32., 30.), u"Save changes to your score?", 16, Color("#111132"));
        label(painter, RectF(dialog.x() + 16., dialog.y() + 43., dialog.width() - 32., 25.), m_score.title(), 13, Color("#111132"));
        const double slot = (dialog.width() - 36.) / 3.;
        button(painter, RectF(dialog.left() + 12., dialog.bottom() - 43., slot, 30.), u"Cancel", Action::Cancel);
        button(painter, RectF(dialog.left() + 18. + slot, dialog.bottom() - 43., slot, 30.), u"Discard", Action::Discard);
        button(painter, RectF(dialog.left() + 24. + 2. * slot, dialog.bottom() - 43., slot, 30.), u"Save", Action::ConfirmSave, true);
    }

    void renderExportDialog(Painter& painter, const RectF& screen)
    {
        if (!m_exportOpen) {
            return;
        }
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(screen.width() - 24., 395.);
        const RectF panel((screen.width() - width) / 2., (screen.height() - 172.) / 2., width, 172.);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, panel.adjusted(12., 6., -12., -133.), u"Export", 18, Color("#111132"));
        for (size_t i = 0; i < std::size(exportOptions); ++i) {
            const RectF row(panel.left() + 9., panel.top() + 43. + i * 27., panel.width() - 18., 27.);
            button(painter, row, exportOptions[i].label, Action::ExportFormat, i == static_cast<size_t>(m_exportFormat),
                   static_cast<int>(i), true, true);
        }
        button(painter, RectF(panel.right() - 157., panel.bottom() - 40., 70., 30.), u"Cancel", Action::ExportCancel);
        button(painter, RectF(panel.right() - 81., panel.bottom() - 40., 70., 30.), u"Export", Action::ExportSubmit, true);
    }

    void startAudio(std::shared_ptr<const ScorePlayback> playback, SoundPlan plan)
    {
        if (m_mixerScore) {
            updateMixerScore(playback);
        }
        m_audio.play(std::move(playback), std::move(plan), [fd = m_audioNotification] {
            if (fd >= 0) {
                const uint64_t count = 1;
                const auto written = ::write(fd, &count, sizeof(count));
                (void)written;
            }
        });
    }

    void updateMissingSounds(PendingSounds& pending)
    {
        pending.missing = missingSoundPacks(m_soundCache, pending.plan);
        pending.tracks.clear();
        pending.bytes = 0;
        pending.scroll = 0.;
        std::array<bool, soundPackCount> missing {};
        for (const auto pack : pending.missing) {
            missing[pack] = true;
            pending.bytes += soundPacks[pack].bytes;
        }
        std::vector<bool> affected(pending.playback->trackNames.size());
        for (const auto& change : pending.plan.changes) {
            if (change.preset && missing[change.preset->pack]) {
                const auto& event = pending.playback->events[change.event];
                const auto track = pending.playback->channels[event.channel].track;
                if (track < affected.size()) {
                    affected[track] = true;
                }
            }
        }
        for (size_t track = 0; track < affected.size(); ++track) {
            if (affected[track]) {
                pending.tracks.push_back(track);
            }
        }
    }

    void prepareAudio()
    {
        auto playback = m_score.playbackEvents();
        if (!playback || playback->events.empty()) {
            return;
        }
        PendingSounds pending;
        pending.playback = std::move(playback);
        pending.plan = planSounds(*pending.playback);
        updateMissingSounds(pending);
        m_notice.clear();
        if (pending.missing.empty()) {
            startAudio(std::move(pending.playback), std::move(pending.plan));
        } else {
            m_pendingSounds = std::move(pending);
        }
    }

    void downloadSounds()
    {
        if (!m_pendingSounds || (m_pendingSounds->download && m_pendingSounds->download->status() == SoundDownload::Status::Running)) {
            return;
        }
        auto& pending = *m_pendingSounds;
        updateMissingSounds(pending);
        if (pending.missing.empty()) {
            auto ready = std::move(pending);
            m_pendingSounds.reset();
            startAudio(std::move(ready.playback), std::move(ready.plan));
            return;
        }
        pending.download = SoundDownload::start(m_activity->vm, m_soundCache, pending.missing, m_audioNotification);
    }

    void closeSoundDialog()
    {
        if (m_pendingSounds && m_pendingSounds->download) {
            m_pendingSounds->download->cancel();
        }
        m_pendingSounds.reset();
    }

    void finishSoundDownload()
    {
        if (m_paused || !m_pendingSounds || !m_pendingSounds->download
            || m_pendingSounds->download->status() != SoundDownload::Status::Ready) {
            return;
        }
        auto ready = std::move(*m_pendingSounds);
        m_pendingSounds.reset();
        startAudio(std::move(ready.playback), std::move(ready.plan));
    }

    void renderSoundDialog(Painter& painter, const RectF& screen)
    {
        if (!m_pendingSounds) {
            return;
        }
        auto& pending = *m_pendingSounds;
        using Status = SoundDownload::Status;
        const auto status = pending.download ? pending.download->status() : Status::Cancelled;
        const bool running = status == Status::Running;
        const bool ready = status == Status::Ready;
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(screen.width() - 24., 420.);
        const double height = std::min(screen.height() - 18., 235.);
        const RectF panel((screen.width() - width) / 2., (screen.height() - height) / 2., width, height);
        painter.fillRect(panel, Color("#F5F5F6"));
        const Color ink("#111132");
        label(painter, RectF(panel.left() + 14., panel.top() + 8., panel.width() - 28., 28.), u"Missing sounds", 18, ink);
        const auto tenthsMiB = std::max<uint64_t>(1, (pending.bytes * 10 + 524288) / 1048576);
        String summary = String::number(static_cast<int>(tenthsMiB / 10)) + u"." + String::number(static_cast<int>(tenthsMiB % 10)) + u" MiB";
        if (running) {
            const auto percent = pending.download->received() * 100 / pending.bytes;
            summary += u"  ·  " + String::number(static_cast<int>(percent)) + u"%";
        }
        label(painter, RectF(panel.left() + 14., panel.top() + 37., panel.width() - 28., 23.), summary, 13, ink);

        constexpr double rowHeight = 21.;
        m_soundTrackViewport = RectF(panel.left() + 14., panel.top() + 63., panel.width() - 28., std::max(0., height - 142.));
        const auto& tracks = pending.playback->trackNames;
        const double trackHeight = pending.tracks.size() * rowHeight;
        pending.scroll = std::clamp(pending.scroll, 0., std::max(0., trackHeight - m_soundTrackViewport.height()));
        if (m_soundTrackViewport.isValid()) {
            painter.save();
            painter.setClipRect(m_soundTrackViewport);
            for (size_t row = static_cast<size_t>(pending.scroll / rowHeight); row < pending.tracks.size(); ++row) {
                const double top = m_soundTrackViewport.top() + row * rowHeight - pending.scroll;
                if (top >= m_soundTrackViewport.bottom()) {
                    break;
                }
                const RectF line(m_soundTrackViewport.left(), top, m_soundTrackViewport.width() - 10., rowHeight);
                label(painter, line, String::fromStdString(tracks[pending.tracks[row]]), 13, ink);
            }
            if (trackHeight > m_soundTrackViewport.height()) {
                const double step = m_soundTrackViewport.height() / trackHeight;
                const double thumb = std::max(5., m_soundTrackViewport.height() * step);
                const double offset = pending.scroll / (trackHeight - m_soundTrackViewport.height())
                                      * std::max(0., m_soundTrackViewport.height() - thumb);
                painter.fillRect(RectF(m_soundTrackViewport.right() - 3., m_soundTrackViewport.top() + offset, 3., thumb),
                                 Color("#868796"));
            }
            painter.restore();
        }

        String message;
        switch (status) {
        case Status::Running: message = u"Downloading…"; break;
        case Status::Ready: message = u"Sounds downloaded"; break;
        case Status::NetworkError: message = u"Download failed. Check your connection."; break;
        case Status::StorageError: message = u"Could not save the sounds. Check storage."; break;
        case Status::IntegrityError: message = u"Downloaded sounds failed verification."; break;
        case Status::Cancelled: break;
        }
        label(painter, RectF(panel.left() + 14., panel.bottom() - 72., panel.width() - 28., 25.), message, 13, ink);
        const double buttonWidth = std::min(190., panel.width() - 108.);
        button(painter, RectF(panel.right() - buttonWidth - 11., panel.bottom() - 40., buttonWidth, 30.),
               pending.download && !running && !ready ? u"Retry download" : u"Download missing sounds",
               Action::SoundDownload, true, 0, !running && !ready);
        button(painter, RectF(panel.left() + 11., panel.bottom() - 40., 77., 30.), u"Cancel", Action::SoundCancel);
    }

    void renderFooter(Painter& painter, double width, double height)
    {
        const double top = height - footerHeight;
        painter.fillRect(RectF(0, top, width, footerHeight), Color("#F5F5F6"));
        painter.fillRect(RectF(0, top, width, 1.), Color("#CED1D4"));
        const auto pageNumber = m_score.pageCount() ? String::number(m_page + 1) + u" / " + String::number(m_score.pageCount()) : String();
        tool(painter, RectF(6, top + 4, 29, 25), Icon::CHEVRON_LEFT, Action::Previous, false, m_page > 0);
        label(painter, RectF(38, top, 67, footerHeight), pageNumber, 12, Color("#111132"), AlignCenter);
        tool(painter, RectF(108, top + 4, 29, 25), Icon::CHEVRON_RIGHT, Action::Next, false, m_page + 1 < m_score.pageCount());
        const String status = m_audio.failed() ? String(u"Audio playback unavailable") : m_notice;
        label(painter, RectF(145, top, std::max(0., width - 277.), footerHeight), status, 12, Color("#111132"));
        const String zoom = String::number(static_cast<int>(std::lround(100. * m_zoom))) + u"%";
        tool(painter, RectF(width - 116., top + 4., 30., 25.), Icon::ZOOM_OUT, Action::Shrink);
        button(painter, RectF(width - 84., top + 4., 50., 25.), zoom, Action::Fit);
        tool(painter, RectF(width - 32., top + 4., 30., 25.), Icon::ZOOM_IN, Action::Enlarge);
    }

    void renderMixer(Painter& painter, const RectF& panel)
    {
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(0., panel.top(), panel.width(), 1.), Color("#CED1D4"));
        label(painter, RectF(10., panel.top(), 75., 25.), u"Mixer", 14, Color("#111132"));
        constexpr double stripWidth = 103.;
        const size_t visible = std::max<size_t>(1, static_cast<size_t>(panel.width() / stripWidth));
        const size_t count = m_mixerTracks.size();
        const size_t last = count > visible ? count - visible : 0;
        m_mixerFirst = std::min(m_mixerFirst, last);
        iconButton(painter, m_buttons, RectF(panel.right() - 62., panel.top() + 1., 28., 23.), Icon::CHEVRON_LEFT,
                   Action::MixerScroll, -1, false, m_mixerFirst != 0);
        iconButton(painter, m_buttons, RectF(panel.right() - 33., panel.top() + 1., 28., 23.), Icon::CHEVRON_RIGHT,
                   Action::MixerScroll, 1, false, m_mixerFirst < last);
        for (size_t i = m_mixerFirst; i < std::min(count, m_mixerFirst + visible); ++i) {
            const double x = (i - m_mixerFirst) * stripWidth;
            const RectF strip(x + 4., panel.top() + 26., stripWidth - 4., panel.height() - 29.);
            const auto& track = m_mixerTracks[i];
            painter.fillRect(strip, Color("#E6E9ED"));
            painter.save();
            painter.setClipRect(strip);
            label(painter, RectF(strip.left() + 4., strip.top(), strip.width() - 8., 20.),
                  String::fromStdString(m_mixerScore->trackNames[i]), 12, Color("#111132"), AlignCenter);
            const RectF fader(strip.center().x() - 21., strip.top() + 23., 42., strip.height() - 49.);
            if (fader.isValid()) {
                m_mixerFaders.push_back({ fader, i });
                const double y = fader.bottom() - track.volume * fader.height();
                painter.fillRect(RectF(fader.center().x() - 1., fader.top(), 2., fader.height()), Color("#868796"));
                painter.fillRect(RectF(fader.center().x() - 13., y - 3., 26., 6.), Color("#111132"));
            }
            button(painter, RectF(strip.left() + 4., strip.bottom() - 23., 43., 22.), u"Mute", Action::MixerMute, track.muted, int(i));
            button(painter, RectF(strip.right() - 47., strip.bottom() - 23., 43., 22.), u"Solo", Action::MixerSolo, track.solo, int(i));
            painter.restore();
        }
    }

    void updateMixerScore(const std::shared_ptr<const ScorePlayback>& playback)
    {
        if (m_mixerScore != playback) {
            m_activeFader.reset();
            std::vector<MixerTrackSettings> tracks(playback ? playback->trackNames.size() : 0);
            if (m_mixerScore) {
                const auto& previousIds = m_mixerScore->trackIds;
                for (size_t i = 0; i < std::min(previousIds.size(), m_mixerTracks.size()); ++i) {
                    m_mixerSettings[previousIds[i]] = m_mixerTracks[i];
                }
            }
            if (playback) {
                for (size_t i = 0; i < playback->trackIds.size(); ++i) {
                    if (const auto stored = m_mixerSettings.find(playback->trackIds[i]); stored != m_mixerSettings.end()) {
                        tracks[i] = stored->second;
                    }
                }
            }
            m_mixerScore = playback;
            m_mixerTracks = std::move(tracks);
            m_audio.setMix(m_mixerTracks);
        }
    }

    void setMixerVolume(const MixerFader& fader, double y)
    {
        auto& track = m_mixerTracks[fader.track];
        const float volume = static_cast<float>(std::clamp((fader.bounds.bottom() - y) / fader.bounds.height(), 0., 1.));
        if (track.volume != volume) {
            track.volume = volume;
            m_audio.setMix(m_mixerTracks);
            requestFrame();
        }
    }

    void renderPages(Painter& painter, double width)
    {
        const RectF panel(0, m_headerHeight, width, m_canvas.height());
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(width - 1, panel.top(), 1, panel.height()), Color("#CED1D4"));
        label(painter, RectF(13, panel.top(), width - 20, 33), u"Pages", 14, Color("#111132"));
        constexpr double rowHeight = 30.;
        const auto rows = static_cast<size_t>(std::max(0., std::floor((panel.height() - 37.) / rowHeight)));
        const auto first = m_page >= rows && rows ? m_page - rows + 1 : 0;
        for (size_t page = first; page < m_score.pageCount() && page - first < rows; ++page) {
            button(painter, RectF(8, panel.top() + 34 + (page - first) * rowHeight, width - 16, rowHeight - 3),
                   String(u"Page ") + String::number(page + 1), Action::Page, page == m_page, static_cast<int>(page));
        }
    }

    void renderInstruments(Painter& painter, double width)
    {
        const RectF panel(0., m_headerHeight, width, m_canvas.height());
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(width - 1., panel.top(), 1., panel.height()), Color("#CED1D4"));
        painter.save();
        painter.setClipRect(panel);
        const auto parts = m_score.scoreInstruments();
        const bool editable = m_score.canEditInstruments();
        label(painter, RectF(8., panel.top(), width - 33., 30.), u"Instruments", 14, Color("#111132"));
        tool(painter, RectF(width - 30., panel.top(), 29., 29.), Icon::PLUS, Action::AddInstruments, false, editable);
        if (parts.empty()) {
            painter.restore();
            return;
        }

        m_instrumentIndex = std::min(m_instrumentIndex, parts.size() - 1);
        const double controls = panel.top() + 31.;
        const double cell = width / 4.;
        button(painter, RectF(0., controls, cell, 28.), parts[m_instrumentIndex].visible ? u"Hide" : u"Show",
               Action::InstrumentShow, false, 0, editable);
        button(painter, RectF(cell, controls, cell, 28.), u"↑", Action::InstrumentUp, false, 0, editable && m_instrumentIndex > 0);
        button(painter, RectF(2. * cell, controls, cell, 28.), u"↓", Action::InstrumentDown, false, 0,
               editable && m_instrumentIndex + 1 < parts.size());
        tool(painter, RectF(3. * cell, controls, cell, 28.), Icon::DELETE_TANK, Action::InstrumentRemove, false,
             editable && parts.size() > 1);

        m_paletteViewport = panel.adjusted(2., 61., -2., 0.);
        if (m_paletteViewport.isValid()) {
            constexpr double rowHeight = 31.;
            const double maximum = std::max(0., parts.size() * rowHeight - m_paletteViewport.height());
            m_instrumentScroll = std::clamp(m_instrumentScroll, 0., maximum);
            painter.setClipRect(m_paletteViewport);
            for (size_t index = static_cast<size_t>(m_instrumentScroll / rowHeight); index < parts.size(); ++index) {
                const double y = m_paletteViewport.top() + index * rowHeight - m_instrumentScroll;
                if (y >= m_paletteViewport.bottom()) {
                    break;
                }
                const String name = parts[index].visible ? parts[index].name : parts[index].name + u" (hidden)";
                button(painter, RectF(2., y, width - 4., rowHeight), name, Action::InstrumentSelect, index == m_instrumentIndex,
                       static_cast<int>(index), true, true, m_paletteViewport);
            }
        }
        painter.restore();
    }

    void renderPalettes(Painter& painter, double width)
    {
        const RectF panel(0, m_headerHeight, width, m_canvas.height());
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(width - 1., panel.top(), 1., panel.height()), Color("#CED1D4"));
        label(painter, RectF(12, panel.top(), width - 21., 32.), u"Palettes", 15, Color("#111132"));
        m_paletteViewport = panel.adjusted(0, 33., 0, 0);
        if (!m_paletteViewport.isValid()) {
            return;
        }
        painter.save();
        painter.setClipRect(m_paletteViewport);
        constexpr const char16_t* groups[] { u"Clefs", u"Key signatures", u"Time signatures", u"Dynamics", u"Articulations" };
        constexpr double row = 28.;
        const int expandedRows = !m_palette ? 0 : *m_palette == Palette::Keys || *m_palette == Palette::Dynamics ? 3 : 2;
        const double maxScroll = std::max(0., (std::size(groups) + expandedRows) * row - m_paletteViewport.height());
        m_paletteScroll = std::clamp(m_paletteScroll, 0., maxScroll);
        double y = m_paletteViewport.top() - m_paletteScroll;
        for (size_t group = 0; group < std::size(groups); ++group) {
            const bool expanded = m_palette == static_cast<Palette>(group);
            painter.fillRect(RectF(5, y, width - 10., row - 2), Color("#E6E9ED"));
            button(painter, RectF(5, y, width - 10., row - 2.), groups[group], Action::PaletteGroup,
                   expanded, static_cast<int>(group), true, true, m_paletteViewport);
            y += row;
            if (!expanded) {
                continue;
            }
            struct Item { const char16_t* label; Action action; int argument; };
            std::vector<Item> items;
            switch (*m_palette) {
            case Palette::Clefs:
                items = { { u"Treble", Action::Clef, int(ClefType::G) }, { u"Bass", Action::Clef, int(ClefType::F) },
                          { u"Alto", Action::Clef, int(ClefType::C3) }, { u"Tenor", Action::Clef, int(ClefType::C4) } };
                break;
            case Palette::Keys:
                items = { { u"C", Action::KeySignature, 0 }, { u"G", Action::KeySignature, 1 }, { u"D", Action::KeySignature, 2 },
                          { u"A", Action::KeySignature, 3 }, { u"F", Action::KeySignature, -1 }, { u"B♭", Action::KeySignature, -2 } };
                break;
            case Palette::Time:
                items = { { u"2/4", Action::TimeSignature, 24 }, { u"3/4", Action::TimeSignature, 34 },
                          { u"4/4", Action::TimeSignature, 44 }, { u"6/8", Action::TimeSignature, 68 } };
                break;
            case Palette::Dynamics:
                items = { { u"pp", Action::Dynamic, int(DynamicType::PP) }, { u"p", Action::Dynamic, int(DynamicType::P) },
                          { u"mp", Action::Dynamic, int(DynamicType::MP) }, { u"mf", Action::Dynamic, int(DynamicType::MF) },
                          { u"f", Action::Dynamic, int(DynamicType::F) }, { u"ff", Action::Dynamic, int(DynamicType::FF) } };
                break;
            case Palette::Articulations:
                items = { { u"Accent", Action::Articulation, int(SymId::articAccentAbove) },
                          { u"Staccato", Action::Articulation, int(SymId::articStaccatoAbove) },
                          { u"Tenuto", Action::Articulation, int(SymId::articTenutoAbove) },
                          { u"Marcato", Action::Articulation, int(SymId::articMarcatoAbove) } };
                break;
            }
            const double cell = (width - 16.) / 2.;
            for (size_t i = 0; i < items.size(); ++i) {
                const RectF rect(7. + (i % 2) * cell, y + (i / 2) * row, cell, row - 1.);
                button(painter, rect, items[i].label, items[i].action, false, items[i].argument, m_score.hasSelection(), false,
                       m_paletteViewport);
            }
            y += ((items.size() + 1) / 2) * row;
        }
        painter.restore();
    }

    void renderProperties(Painter& painter, double x, double width)
    {
        const RectF panel(x, m_headerHeight, width, m_canvas.height());
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(x, panel.top(), 1., panel.height()), Color("#CED1D4"));
        painter.save();
        painter.setClipRect(panel);
        label(painter, RectF(x + 13, panel.top(), width - 20, 32), u"Properties", 15, Color("#111132"));
        if (m_score.hasSelection()) {
            label(painter, RectF(x + 13., panel.top() + 36., width - 20., 25.), m_score.selectedItemName(), 14, Color("#111132"));
            button(painter, RectF(x + 8., panel.top() + 67., width - 16., 28.), u"Toggle visibility", Action::Visibility);
            if (m_score.hasSelectedNote()) {
                button(painter, RectF(x + 8., panel.top() + 100., (width - 16.) / 2., 28.), u"Pitch ↓", Action::PitchDown);
                button(painter, RectF(x + width / 2., panel.top() + 100., (width - 16.) / 2., 28.), u"Pitch ↑", Action::PitchUp);
            }
        } else {
            label(painter, RectF(x + 13., panel.top() + 38., width - 20., 25.), u"No selection", 13, Color("#575766"));
        }
        painter.restore();
    }

    double pageScale() const
    {
        const auto size = m_score.pageSize(m_page);
        return size.width() > 0. && size.height() > 0. ? std::max(1., m_canvas.width() - 2. * pageMargin) / size.width() * m_zoom : 1.;
    }

    void clampPan()
    {
        const auto page = m_score.pageSize(m_page);
        const double maximumX = std::max(0., (page.width() * pageScale() + 2. * pageMargin - m_canvas.width()) / 2.);
        const double minimumY = std::min(0., m_canvas.height() - page.height() * pageScale() - 2. * pageMargin);
        m_pan.setX(std::clamp(m_pan.x(), -maximumX, maximumX));
        m_pan.setY(std::clamp(m_pan.y(), minimumY, 0.));
    }

    RectF prepareScoreViewport()
    {
        if (!m_score.pageCount() || !m_canvas.isValid()) {
            return {};
        }
        m_page = std::min(m_page, m_score.pageCount() - 1);
        if (m_playbackCursor && !m_scrolling && !m_pinching && !m_partsOpen && !m_catalog.isOpen() && !m_pendingDocument && !m_exportOpen) {
            followPlayback(*m_playbackCursor);
        } else if (!m_playbackCursor && std::exchange(m_followInput, false)) {
            if (const auto cursor = m_score.noteInputCursor()) {
                if (cursor->page != m_page) {
                    m_page = cursor->page;
                    m_pan = {};
                }
                const double bottom = m_canvas.top() + pageMargin + m_pan.y() + cursor->rect.bottom() * pageScale();
                if (bottom > m_canvas.bottom() - pageMargin) {
                    m_pan.setY(m_pan.y() - (bottom - m_canvas.bottom() + pageMargin));
                }
            }
        }
        clampPan();
        const SizeF page = m_score.pageSize(m_page);
        const double scale = pageScale();
        m_pageOffset = PointF(m_canvas.center().x() - page.width() * scale / 2. + m_pan.x(),
                              m_canvas.top() + pageMargin + m_pan.y());
        return m_canvas.translated(-m_pageOffset).scaled(SizeF(1. / scale, 1. / scale))
               .intersected(RectF(0, 0, page.width(), page.height()));
    }

    void followPlayback(const PlaybackCursor& cursor)
    {
        if (cursor.page != m_page) {
            m_page = cursor.page;
            m_pan = {};
        }
        const double scale = pageScale();
        const auto page = m_score.pageSize(m_page);
        const double margin = std::min({ pageMargin, m_canvas.width() / 4., m_canvas.height() / 4. });
        const double x = m_canvas.center().x() + m_pan.x() + (cursor.rect.center().x() - page.width() / 2.) * scale;
        m_pan.setX(m_pan.x() + std::clamp(x, m_canvas.left() + margin, m_canvas.right() - margin) - x);
        const double top = m_canvas.top() + pageMargin + m_pan.y() + cursor.rect.top() * scale;
        const double bottom = top + cursor.rect.height() * scale;
        if (top < m_canvas.top() + margin) {
            m_pan.setY(m_pan.y() + m_canvas.top() + margin - top);
        } else if (bottom > m_canvas.bottom() - margin) {
            const double shift = std::min(top - m_canvas.top() - margin, bottom - m_canvas.bottom() + margin);
            m_pan.setY(m_pan.y() - shift);
        }
    }

    void renderScore(Painter& painter, const RectF& visible, bool cached)
    {
        if (!m_score.pageCount()) {
            label(painter, m_canvas.adjusted(14, 14, -14, -14), m_error, 16, Color("#28384B"), AlignCenter);
            return;
        }
        if (!visible.isValid()) {
            return;
        }
        const SizeF page = m_score.pageSize(m_page);
        const double scale = pageScale();
        painter.save();
        painter.setClipRect(m_canvas);
        painter.fillRect(RectF(m_pageOffset.x() - 1, m_pageOffset.y() - 1, page.width() * scale + 2, page.height() * scale + 2),
                         Color("#C0C9D6"));
        painter.translate(m_pageOffset);
        painter.scale(scale, scale);
        if (cached) {
            m_pageCache.paint(*m_provider);
        } else {
            m_score.paintPage(painter, m_page, visible);
        }
        if (m_playbackCursor && m_playbackCursor->page == m_page) {
            const RectF& line = m_playbackCursor->rect;
            painter.fillRect(RectF(line.x(), line.y(), std::max(line.width(), 1.5 / scale), line.height()), Color(59, 132, 227, 178));
        } else if (const auto cursor = m_score.noteInputCursor(); !m_playbackCursor && cursor && cursor->page == m_page) {
            constexpr Color colors[] { Color(0, 101, 191), Color(0, 127, 0), Color(197, 63, 0), Color(195, 25, 137) };
            auto color = colors[std::min(cursor->voice, std::size(colors) - 1)];
            color.setAlpha(50);
            painter.fillRect(cursor->rect, color);
            color.setAlpha(170);
            painter.fillRect(RectF(cursor->rect.left(), cursor->rect.top(), 1.5 / scale, cursor->rect.height()), color);
        }
        painter.restore();
    }

    void setZoom(double value, const PointF& anchor)
    {
        const double old = m_zoom;
        m_zoom = std::clamp(value, .4, 4.);
        const double change = m_zoom / old;
        const PointF origin(m_canvas.center().x(), m_canvas.top() + pageMargin);
        m_pan = anchor - origin - (anchor - origin - m_pan) * change;
    }

    bool saveCopy()
    {
        const ByteArray archive = m_score.saveScore();
        const bool saved = saveDownload(m_activity, archive, "MuseScore score.mscz", "application/vnd.musescore.mscz");
        if (saved) {
            m_score.markSaved(archive);
        }
        m_notice = saved ? u"Saved in Download/MuseScore" : u"Could not save the score";
        return saved;
    }

    void exportScore()
    {
        m_audio.stop();
        const auto& option = exportOptions[static_cast<size_t>(m_exportFormat)];
        const ByteArray contents = m_exportFormat == ExportFormat::Mei ? m_score.exportMei()
                                   : m_score.exportMusicXml(m_exportFormat == ExportFormat::CompressedMusicXml);
        m_notice = saveDownload(m_activity, contents, option.filename, option.mimeType)
                   ? u"Exported to Download/MuseScore" : u"Could not export the score";
        m_exportOpen = false;
    }

    void openDocument(Action action)
    {
        if (!m_initError) {
            return;
        }
        m_audio.stop();
        Ret opened;
        if (action == Action::CatalogDone) {
            opened = m_catalog.usingTemplate() ? m_score.newScoreFromTemplate(m_catalog.selectedTemplate())
                     : m_score.newScoreFromInstruments(m_catalog.instruments(), m_catalog.settings());
        } else {
            opened = action == Action::Example ? m_score.openExample()
                     : m_score.newScore(action == Action::NewPiano ? ScoreTemplate::Piano : ScoreTemplate::TrebleClef);
        }
        report(opened);
        if (opened) {
            m_catalog.close();
            m_partsOpen = false;
            m_partTabScroll = 0.;
            m_home = false;
            m_page = 0;
            m_pan = {};
            m_zoom = 1.;
            m_notice.clear();
            m_mixerFirst = 0;
            m_mixerTracks.clear();
            m_mixerSettings.clear();
            updateMixerScore(m_mixerOpen ? m_score.playbackEvents() : nullptr);
            m_instrumentIndex = 0;
            m_instrumentScroll = 0.;
            if (action == Action::CatalogDone) {
                m_dock = Dock::Instruments;
            }
        } else {
            m_catalog.close();
            m_notice = m_error;
        }
    }

    void followInput()
    {
        m_followInput = true;
    }

    void resetPartView()
    {
        m_home = false;
        m_page = 0;
        m_pan = {};
        m_zoom = 1.;
        m_followInput = false;
        m_revealPartTab = true;
        m_instrumentIndex = 0;
        m_instrumentScroll = 0.;
        m_mixerFirst = 0;
        if (m_mixerOpen) {
            updateMixerScore(m_score.playbackEvents());
        }
    }

    void finishDocumentDialog(bool save)
    {
        if (m_pendingDocument && (!save || saveCopy())) {
            const Action pending = *m_pendingDocument;
            m_pendingDocument.reset();
            openDocument(pending);
        }
    }

    void activate(Action action, int argument = 0)
    {
        if (m_catalog.isOpen() && m_catalog.activate(action, argument)) {
            requestFrame();
            return;
        }
        if (action == Action::Menu) {
            const auto selected = static_cast<Menu>(argument);
            m_menu = m_menu == selected ? Menu::None : selected;
            requestFrame();
            return;
        }
        m_menu = Menu::None;
        switch (action) {
        case Action::Menu: break;
        case Action::Home: m_home = true; break;
        case Action::NewScore:
            if (m_initError) {
                m_catalog.open(CatalogPicker::Mode::NewScore);
            }
            break;
        case Action::Score: if (m_score.pageCount()) { m_home = false; } break;
        case Action::Parts:
            m_partsOpen = m_score.pageCount() > 0;
            m_partScroll = 0.;
            break;
        case Action::PartsClose: m_partsOpen = false; break;
        case Action::PartOpen: {
            const auto selected = argument < 0 ? std::nullopt : std::optional(static_cast<size_t>(argument));
            const auto before = m_score.activePart();
            if (m_score.switchPart(selected)) {
                m_partsOpen = false;
                if (before != selected) {
                    m_audio.stop();
                    resetPartView();
                } else {
                    m_home = false;
                }
            }
            break;
        }
        case Action::PartCreate:
            if (static_cast<size_t>(argument) < m_partCandidates.size()) {
                m_audio.stop();
                m_score.createParts(m_partCandidates[argument].id);
            }
            break;
        case Action::PartsCreateAll:
            m_audio.stop();
            m_score.createParts();
            break;
        case Action::PartRemove: {
            m_audio.stop();
            const auto before = m_score.activePart();
            if (m_score.removePart(static_cast<size_t>(argument))) {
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
            m_notice = saveDownload(m_activity, m_score.exportPart(), "MuseScore part.mscz", "application/vnd.musescore.mscz")
                       ? u"Part exported to Download/MuseScore" : u"Could not export the part";
            break;
        case Action::Palettes: m_dock = m_dock == Dock::Palettes ? Dock::Hidden : Dock::Palettes; break;
        case Action::Pages: m_dock = m_dock == Dock::Pages ? Dock::Hidden : Dock::Pages; break;
        case Action::Instruments: m_dock = m_dock == Dock::Instruments ? Dock::Hidden : Dock::Instruments; break;
        case Action::AddInstruments:
            if (m_score.canEditInstruments()) {
                m_catalog.open(CatalogPicker::Mode::AddInstruments);
            }
            break;
        case Action::InstrumentSelect: m_instrumentIndex = static_cast<size_t>(argument); break;
        case Action::InstrumentShow: case Action::InstrumentUp: case Action::InstrumentDown: case Action::InstrumentRemove: {
            const auto change = action == Action::InstrumentShow ? InstrumentEdit::ShowHide
                                : action == Action::InstrumentUp ? InstrumentEdit::MoveUp
                                : action == Action::InstrumentDown ? InstrumentEdit::MoveDown : InstrumentEdit::Remove;
            m_audio.stop();
            if (m_score.editInstrument(m_instrumentIndex, change)) {
                if (change == InstrumentEdit::MoveUp) {
                    --m_instrumentIndex;
                } else if (change == InstrumentEdit::MoveDown) {
                    ++m_instrumentIndex;
                }
                if (m_mixerOpen) {
                    updateMixerScore(m_score.playbackEvents());
                }
            }
            break;
        }
        case Action::Properties: m_properties = !m_properties; break;
        case Action::Mixer:
            m_activeFader.reset();
            m_mixerOpen = !m_mixerOpen;
            if (m_mixerOpen) {
                updateMixerScore(m_score.playbackEvents());
            }
            break;
        case Action::MixerMute:
        case Action::MixerSolo: {
            if (static_cast<size_t>(argument) >= m_mixerTracks.size()) {
                break;
            }
            auto& track = m_mixerTracks[static_cast<size_t>(argument)];
            bool& checked = action == Action::MixerMute ? track.muted : track.solo;
            checked = !checked;
            m_audio.setMix(m_mixerTracks);
            break;
        }
        case Action::MixerScroll:
            m_mixerFirst = static_cast<size_t>(std::max(0, static_cast<int>(m_mixerFirst) + argument));
            break;
        case Action::PaletteGroup: {
            const auto selected = static_cast<Palette>(argument);
            m_palette = m_palette == selected ? std::nullopt : std::optional(selected);
            break;
        }
        case Action::CatalogDone:
            if (!m_catalog.canFinish()) {
                break;
            }
            if (m_catalog.addingInstruments()) {
                m_audio.stop();
                if (m_score.addInstruments(m_catalog.instruments())) {
                    m_catalog.close();
                    if (m_mixerOpen) {
                        updateMixerScore(m_score.playbackEvents());
                    }
                }
                break;
            }
            [[fallthrough]];
        case Action::NewTreble: case Action::NewPiano: case Action::Example:
            if (m_score.hasUnsavedChanges()) {
                m_pendingDocument = action;
            } else {
                openDocument(action);
            }
            break;
        case Action::ConfirmSave: finishDocumentDialog(true); break;
        case Action::Discard: finishDocumentDialog(false); break;
        case Action::Cancel: m_pendingDocument.reset(); break;
        case Action::Play:
            if (m_audio.playing()) {
                m_audio.stop();
            } else {
                prepareAudio();
            }
            break;
        case Action::SoundDownload: downloadSounds(); break;
        case Action::SoundCancel: closeSoundDialog(); break;
        case Action::Previous: if (m_page > 0) { --m_page; m_pan = {}; } break;
        case Action::Next: if (m_page + 1 < m_score.pageCount()) { ++m_page; m_pan = {}; } break;
        case Action::Shrink: setZoom(m_zoom / 1.25, m_canvas.center()); break;
        case Action::Enlarge: setZoom(m_zoom * 1.25, m_canvas.center()); break;
        case Action::Fit: m_zoom = 1.; m_pan = {}; break;
        case Action::Page: m_page = static_cast<size_t>(argument); m_pan = {}; break;
        case Action::PitchDown: case Action::PitchUp:
            m_audio.stop();
            m_score.transposeSelectedNote(action == Action::PitchUp);
            break;
        case Action::Undo: case Action::Redo: {
            m_audio.stop();
            const auto parts = m_mixerOpen ? m_score.scoreInstruments() : std::vector<ScoreInstrument>();
            const auto currentPart = m_score.activePart();
            m_score.undoRedo(action == Action::Undo);
            if (currentPart != m_score.activePart()) {
                resetPartView();
            } else if (m_mixerOpen && parts != m_score.scoreInstruments()) {
                updateMixerScore(m_score.playbackEvents());
            }
            followInput();
            break;
        }
        case Action::Save: saveCopy(); break;
        case Action::Export: m_exportOpen = m_score.pageCount() > 0; break;
        case Action::ExportFormat:
            if (static_cast<size_t>(argument) < std::size(exportOptions)) {
                m_exportFormat = static_cast<ExportFormat>(argument);
            }
            break;
        case Action::ExportSubmit: exportScore(); break;
        case Action::ExportCancel: m_exportOpen = false; break;
        case Action::NoteInput: {
            const auto method = static_cast<NoteEntryMethod>(argument);
            if (const auto* input = m_score.inputState(); input && input->noteEntryMode() && input->noteEntryMethod() == method) {
                m_score.endNoteInput();
            } else {
                m_audio.stop();
                m_score.startNoteInput(method, m_page);
                followInput();
            }
            break;
        }
        case Action::Pad:
            m_audio.stop();
            m_score.padNote(static_cast<Pad>(argument));
            followInput();
            break;
        case Action::Accidental: m_audio.stop(); m_score.applyAccidental(static_cast<AccidentalType>(argument)); break;
        case Action::Articulation: m_audio.stop(); m_score.applyArticulation(static_cast<SymId>(argument)); break;
        case Action::Voice: m_audio.stop(); m_score.changeVoice(static_cast<size_t>(argument)); followInput(); break;
        case Action::Tie: m_audio.stop(); m_score.addTie(); followInput(); break;
        case Action::Slur: m_audio.stop(); m_score.addSlur(); break;
        case Action::Triplet: m_audio.stop(); m_score.addTriplet(); followInput(); break;
        case Action::Flip: m_score.flipSelection(); break;
        case Action::Delete: m_audio.stop(); m_score.deleteSelection(); followInput(); break;
        case Action::AppendMeasure: m_audio.stop(); m_score.appendMeasure(); break;
        case Action::Visibility: m_score.toggleVisibility(); break;
        case Action::Clef: m_audio.stop(); m_score.applyClef(static_cast<ClefType>(argument)); break;
        case Action::KeySignature: m_audio.stop(); m_score.applyKeySignature(argument); break;
        case Action::TimeSignature: m_audio.stop(); m_score.applyTimeSignature(argument / 10, argument % 10); break;
        case Action::Dynamic: m_audio.stop(); m_score.applyDynamic(static_cast<DynamicType>(argument)); break;
        case Action::CatalogInstruments: case Action::CatalogTemplates: case Action::CatalogGroup:
        case Action::CatalogEntry: case Action::CatalogRemove: case Action::CatalogMeasures:
        case Action::CatalogSettings: case Action::CatalogBeats: case Action::CatalogBeatUnit:
        case Action::CatalogKey: case Action::CatalogPickup: case Action::CatalogTempo:
        case Action::CatalogCancel: case Action::BlockInput: break;
        }
        requestFrame();
    }

    bool handleKey(AInputEvent* event)
    {
        if (AKeyEvent_getAction(event) != AKEY_EVENT_ACTION_DOWN) {
            return false;
        }
        const int key = AKeyEvent_getKeyCode(event);
        if (m_pendingSounds) {
            if (key == AKEYCODE_ESCAPE || key == AKEYCODE_BACK) {
                activate(Action::SoundCancel);
            } else if (key == AKEYCODE_ENTER) {
                activate(Action::SoundDownload);
            }
            return true;
        }
        const int modifiers = AKeyEvent_getMetaState(event);
        const bool ctrl = (modifiers & AMETA_CTRL_ON) != 0;
        const bool shift = (modifiers & AMETA_SHIFT_ON) != 0;
        if (key == AKEYCODE_ESCAPE) {
            if (m_menu != Menu::None || m_pendingDocument) {
                activate(Action::Cancel);
            } else if (m_catalog.isOpen()) {
                activate(Action::CatalogCancel);
            } else if (m_partsOpen) {
                activate(Action::PartsClose);
            } else if (m_exportOpen) {
                activate(Action::ExportCancel);
            } else {
                m_score.endNoteInput();
                m_audio.stop();
                requestFrame();
            }
            return true;
        }
        if (m_pendingDocument || m_menu != Menu::None) {
            return false;
        }
        if (m_catalog.isOpen()) {
            if (key == AKEYCODE_ENTER && m_catalog.canFinish()) {
                activate(Action::CatalogDone);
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
        if (ctrl) {
            switch (key) {
            case AKEYCODE_N: activate(Action::NewScore); return true;
            case AKEYCODE_S: activate(Action::Save); return true;
            case AKEYCODE_Z: activate(shift ? Action::Redo : Action::Undo); return true;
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
        if (ctrl || m_home || (modifiers & (AMETA_ALT_ON | AMETA_META_ON))) {
            return false;
        }
        if (key >= AKEYCODE_A && key <= AKEYCODE_G) {
            m_audio.stop();
            m_score.enterNote((key - AKEYCODE_A + 5) % 7, shift, m_page);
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
        case AKEYCODE_N: activate(Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME)); return true;
        case AKEYCODE_M: activate(Action::NoteInput, int(NoteEntryMethod::BY_DURATION)); return true;
        case AKEYCODE_0:
            m_audio.stop();
            m_score.enterRest(m_page);
            followInput();
            requestFrame();
            return true;
        case AKEYCODE_PERIOD: activate(Action::Pad, int(Pad::DOT)); return true;
        case AKEYCODE_T: activate(Action::Tie); return true;
        case AKEYCODE_S: activate(Action::Slur); return true;
        case AKEYCODE_X: activate(Action::Flip); return true;
        case AKEYCODE_FORWARD_DEL: case AKEYCODE_DEL: activate(Action::Delete); return true;
        case AKEYCODE_DPAD_UP: activate(Action::PitchUp); return true;
        case AKEYCODE_DPAD_DOWN: activate(Action::PitchDown); return true;
        case AKEYCODE_SPACE: activate(Action::Play); return true;
        case AKEYCODE_F10: activate(Action::Mixer); return true;
        case AKEYCODE_F7: activate(Action::Instruments); return true;
        case AKEYCODE_I: activate(Action::AddInstruments); return true;
        case AKEYCODE_DPAD_LEFT: case AKEYCODE_PAGE_UP: activate(Action::Previous); return true;
        case AKEYCODE_DPAD_RIGHT: case AKEYCODE_PAGE_DOWN: activate(Action::Next); return true;
        case AKEYCODE_PLUS: case AKEYCODE_EQUALS: activate(Action::Enlarge); return true;
        case AKEYCODE_MINUS: activate(Action::Shrink); return true;
        default: return false;
        }
    }

    bool handleMotion(AInputEvent* event)
    {
        const int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        const PointF point(AMotionEvent_getX(event, 0) / m_density, AMotionEvent_getY(event, 0) / m_density);
        const auto count = AMotionEvent_getPointerCount(event);
        if (action == AMOTION_EVENT_ACTION_SCROLL) {
            if (m_exportOpen) {
                return true;
            }
            const double wheel = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
            if (m_pendingSounds) {
                if (m_soundTrackViewport.contains(point)) {
                    m_pendingSounds->scroll -= wheel * 38.;
                }
            } else if (m_catalog.isOpen() || m_pendingDocument) {
                if (!m_pendingDocument) {
                    m_catalog.scroll(point, -wheel * 38.);
                }
            } else if (m_partsOpen) {
                if (m_partViewport.contains(point)) {
                    m_partScroll -= wheel * 38.;
                }
            } else if (m_partTabs.contains(point)) {
                m_partTabScroll -= wheel * 90.;
            } else if (m_paletteViewport.contains(point)) {
                (m_dock == Dock::Instruments ? m_instrumentScroll : m_paletteScroll) -= wheel * 38.;
            } else if (m_noteToolbar.contains(point)) {
                m_toolbarScroll -= wheel * 38.;
            } else {
                m_pan += PointF(0., wheel * 54.);
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            m_pressed = point;
            m_last = point;
            m_dragging = false;
            const bool clear = m_menu == Menu::None && !m_pendingDocument && !m_catalog.isOpen() && !m_partsOpen && !m_exportOpen && !m_pendingSounds;
            if (clear) {
                const auto fader = std::find_if(m_mixerFaders.begin(), m_mixerFaders.end(), [&](const MixerFader& entry) {
                    return entry.bounds.contains(point);
                });
                if (fader != m_mixerFaders.end()) {
                    m_activeFader = *fader;
                    setMixerVolume(*fader, point.y());
                    return true;
                }
            }
            m_scrolling = clear && m_canvas.contains(point);
            m_scrollingToolbar = clear && m_noteToolbar.contains(point);
            m_scrollingPartTabs = clear && m_partTabs.contains(point);
            m_scrollingPalette = clear && m_paletteViewport.contains(point);
            return true;
        }
        if (m_activeFader) {
            if (action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) {
                setMixerVolume(*m_activeFader, point.y());
            }
            if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
                m_activeFader.reset();
            }
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_POINTER_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
            if (std::exchange(m_pinching, false)) {
                requestFrame();
            }
            m_scrolling = false;
            m_scrollingToolbar = false;
            m_scrollingPartTabs = false;
            m_scrollingPalette = false;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_pendingSounds) {
            m_dragging |= std::abs(point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_soundTrackViewport.contains(m_pressed)) {
                m_pendingSounds->scroll += m_last.y() - point.y();
                requestFrame();
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_catalog.isOpen() && !m_pendingDocument) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_catalog.scroll(m_pressed, m_last.y() - point.y())) {
                requestFrame();
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_partsOpen) {
            m_dragging |= std::abs(point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_partViewport.contains(m_pressed)) {
                m_partScroll += m_last.y() - point.y();
                requestFrame();
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && (m_scrollingToolbar || m_scrollingPalette || m_scrollingPartTabs)) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 4.;
            if (m_dragging) {
                if (m_scrollingToolbar) {
                    m_toolbarScroll += m_last.x() - point.x();
                } else if (m_scrollingPartTabs) {
                    m_partTabScroll += m_last.x() - point.x();
                } else {
                    (m_dock == Dock::Instruments ? m_instrumentScroll : m_paletteScroll) += m_last.y() - point.y();
                }
                m_last = point;
                requestFrame();
            }
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_scrolling) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 4.;
            if (count >= 2) {
                const PointF second(AMotionEvent_getX(event, 1) / m_density, AMotionEvent_getY(event, 1) / m_density);
                const double distance = std::hypot(second.x() - point.x(), second.y() - point.y());
                if (m_pinching && m_pinchDistance > 0.) {
                    setZoom(m_zoom * distance / m_pinchDistance, (point + second) * .5);
                }
                m_pinching = true;
                m_pinchDistance = distance;
                m_dragging = true;
            } else if (m_dragging) {
                m_pan += point - m_last;
            }
            m_last = point;
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_UP) {
            if (!m_dragging) {
                const auto hit = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const auto& entry) {
                    return entry.bounds.contains(m_pressed) && entry.bounds.contains(point);
                });
                if (hit != m_buttons.rend()) {
                    activate(hit->action, hit->argument);
                } else if (m_canvas.contains(point) && m_score.pageCount()) {
                    const double scale = pageScale();
                    const PointF local = (point - m_pageOffset) * (1. / scale);
                    if (const auto* input = m_score.inputState(); input && input->noteEntryMode()) {
                        m_audio.stop();
                        const bool addToChord = (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON) != 0;
                        if (m_score.putNote(m_page, local, addToChord)) {
                            followInput();
                        }
                    } else {
                        m_score.selectItem(m_page, local, 8. / scale);
                    }
                    requestFrame();
                }
            }
            m_pinching = false;
            m_scrolling = false;
            m_scrollingToolbar = false;
            m_scrollingPartTabs = false;
            m_scrollingPalette = false;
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
    ScorePageCache m_pageCache;
    FrameRequest* m_pendingFrame = nullptr;
    const std::filesystem::path m_soundCache;
    OpenAlPlayback m_audio;
    std::optional<PendingSounds> m_pendingSounds;
    RectF m_soundTrackViewport;
    bool m_paused = true;
    std::optional<PlaybackCursor> m_playbackCursor;
    ScoreSession m_score;
    CatalogPicker m_catalog;
    bool m_exportOpen = false;
    ExportFormat m_exportFormat = ExportFormat::MusicXml;
    bool m_partsOpen = false;
    bool m_revealPartTab = false;
    RectF m_partViewport;
    RectF m_partTabs;
    double m_partScroll = 0.;
    double m_partTabScroll = 0.;
    std::vector<ScoreInstrument> m_partCandidates;
    size_t m_instrumentIndex = 0;
    double m_instrumentScroll = 0.;
    std::shared_ptr<const ScorePlayback> m_mixerScore;
    std::vector<MixerTrackSettings> m_mixerTracks;
    std::unordered_map<uint64_t, MixerTrackSettings> m_mixerSettings;
    std::vector<MixerFader> m_mixerFaders;
    std::optional<MixerFader> m_activeFader;
    size_t m_mixerFirst = 0;
    bool m_mixerOpen = false;
    Ret m_initError;
    String m_error;
    String m_notice;
    RectF m_canvas;
    std::vector<EditorButton> m_buttons;
    PointF m_pan;
    PointF m_pageOffset;
    PointF m_pressed;
    PointF m_last;
    size_t m_page = 0;
    double m_density = 1.;
    double m_zoom = 1.;
    double m_pinchDistance = 0.;
    RectF m_noteToolbar;
    RectF m_paletteViewport;
    double m_headerHeight = scoreHeaderHeight;
    double m_toolbarScroll = 0.;
    double m_paletteScroll = 0.;
    double m_menuX = 0.;
    Dock m_dock = Dock::Palettes;
    std::optional<Palette> m_palette = Palette::Clefs;
    Menu m_menu = Menu::None;
    std::optional<Action> m_pendingDocument;
    bool m_home = false;
    bool m_followInput = false;
    bool m_scrollingToolbar = false;
    bool m_scrollingPartTabs = false;
    bool m_scrollingPalette = false;
    bool m_properties = false;
    bool m_scrolling = false;
    bool m_dragging = false;
    bool m_pinching = false;
};

ScoreActivity& scoreActivity(ANativeActivity* activity)
{
    return *static_cast<ScoreActivity*>(activity->instance);
}
}
}

extern "C" __attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t)
{
    using namespace muse::android;
    activity->instance = new ScoreActivity(activity);
    auto* callbacks = activity->callbacks;
    callbacks->onDestroy = [](ANativeActivity* current) { delete &scoreActivity(current); };
    callbacks->onPause = [](ANativeActivity* current) { scoreActivity(current).pause(); };
    callbacks->onResume = [](ANativeActivity* current) { scoreActivity(current).resume(); };
    callbacks->onNativeWindowCreated = [](ANativeActivity* current, ANativeWindow* window) { scoreActivity(current).createWindow(window); };
    callbacks->onNativeWindowResized = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowRedrawNeeded = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowDestroyed = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).releaseWindow(); };
    callbacks->onInputQueueCreated = [](ANativeActivity* current, AInputQueue* queue) { scoreActivity(current).setInputQueue(queue); };
    callbacks->onInputQueueDestroyed = [](ANativeActivity* current, AInputQueue*) { scoreActivity(current).setInputQueue(nullptr); };
}
