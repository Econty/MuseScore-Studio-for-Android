// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <functional>
#include <thread>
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
#include <fcntl.h>

#include "android_documents.h"
#include "draw/painter.h"
#include "engraving/dom/score.h"

#include "editor_controls.h"
#include "editor_text_entry.h"
#include "editor_navigation.h"
#include "timeline_pane.h"
#include "editor_menus.h"
#include "editor_shortcuts.h"
#include "layout_dialog.h"
#include "catalog_picker.h"

#include "gles_painter.h"
#include "home_screen.h"
#include "openal_playback.h"
#include "page_export.h"
#include "score_session.h"
#include "score_page_cache.h"
#include "sound_download.h"
#include "audio_export.h"
#include "window_controls.h"

namespace muse::android {
namespace {
using namespace draw;
using namespace mu::engraving;
using Icon = ui::IconCode::Code;
constexpr auto logTag = "MuseScoreAndroid";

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
}

bool openHandbook(ANativeActivity* activity)
{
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
    const auto url = env->NewStringUTF("https://handbook.musescore.org/");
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

ByteArray readScoreUri(JNIEnv* env, jobject resolver, jobject uri, std::string& origin, size_t limit = maxRecentScoreSize)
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
ByteArray readLaunchScore(ANativeActivity* activity, bool& hasUri, std::string& origin)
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
    return readScoreUri(env, contentResolver(activity), uri, origin);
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
                        || title.endsWith(u".mei", CaseInsensitive)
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

ByteArray readDownloadedScore(ANativeActivity* activity, int64_t id, std::string& origin)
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
    return readScoreUri(env, resolver, uri, origin);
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
        m_audio(m_soundCache),
        m_recentScores(activity->internalDataPath),
        m_scoreLibrary(activity->internalDataPath, RecentScores::Storage::Library),
        m_workspaces(std::filesystem::path(activity->internalDataPath) / "workspaces.cfg"),
        m_interfacePreferencesPath(std::filesystem::path(activity->internalDataPath) / "interface.cfg"),
        m_shortcutPath(std::filesystem::path(activity->internalDataPath) / "editor-shortcuts.cfg"),
        m_colorNotesDisabledPath(std::filesystem::path(activity->internalDataPath) / "color-notes.disabled")
    {
        const std::unique_ptr<AConfiguration, decltype(&AConfiguration_delete)> config(AConfiguration_new(), AConfiguration_delete);
        AConfiguration_fromAssetManager(config.get(), activity->assetManager);
        m_systemDensity = std::clamp(AConfiguration_getDensity(config.get()) / 160., 1., 4.);
        m_preferences = loadInterfacePreferences(m_interfacePreferencesPath);
        m_shortcuts = readEditorShortcuts(m_shortcutPath);
        m_density = m_systemDensity * m_preferences.scale / 100.;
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
        applyWorkspace(m_workspaces.current());
        std::error_code pluginStatus;
        m_colorNotesEnabled = !std::filesystem::exists(m_colorNotesDisabledPath, pluginStatus);
        bool external = false;
        std::string origin;
        const auto bytes = readLaunchScore(activity, external, origin);
        if (external) {
            const Ret opened = m_score.openSharedScore(bytes);
            report(opened);
            if (opened) {
                m_recentId = m_recentScores.remember(bytes, m_score.title(), origin);
                m_home = false;
                if (m_mixerOpen) {
                    updateMixerScore(m_score.playbackEvents());
                }
            } else {
                m_notice = m_error;
            }
        }
        __android_log_print(ANDROID_LOG_INFO, logTag, "Loaded score with %zu pages", m_score.pageCount());
    }

    ~ScoreActivity()
    {
        if (m_audioExport) {
            m_audioExport->stopAndJoin();
            if (m_audioExport->status != AudioExportJob::Status::Saved) {
                discardOutput(m_audioExport->destination);
            }
        }
        m_audioExport.reset();
        if (m_pageExport) {
            discardOutput(m_pageExport->destination);
        }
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
            m_pageNavigator.release();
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
        m_scoreDrag.reset();
        closeAndroidKeyboard();
        m_adjustInterfaceScale = false;
        m_partTabDrag.reset();
        m_sheetDrag.reset();
        if (m_panelDrag && m_panelDrag->resizing) {
            restorePanelSize(m_panelDrag->previous);
        }
        m_panelDrag.reset();
        cancelViewSheetResize();
        cancelFrame();
        stopAudio();
    }

    void resume()
    {
        m_paused = false;
        render();
    }

    void onFileResult(int requestCode, int resultCode, jobject data)
    {
        if (!m_filePicker || static_cast<int>(*m_filePicker) != requestCode) {
            return;
        }
        const auto request = *m_filePicker;
        m_filePicker.reset();
        if (resultCode != -1) { // Activity.RESULT_OK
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
        if (request == FileRequest::ImportStyle || request == FileRequest::ImportDrumset) {
            const JniFrame frame(m_activity->env);
            const auto source = frame.ready() ? parseDocumentUri(m_activity->env, uri) : nullptr;
            std::string origin;
            const size_t limit = request == FileRequest::ImportStyle ? 2 * 1024 * 1024 : maxDrumsetFileSize;
            const auto contents = readScoreUri(m_activity->env, source ? contentResolver(m_activity) : nullptr, source, origin, limit);
            if (request == FileRequest::ImportStyle) {
                stopAudio();
                m_notice = m_score.importStyle(contents) ? u"Style loaded" : u"Could not load the selected style";
            } else if (m_layoutDialog) {
                m_layoutDialog->importDrumset(contents);
            }
            requestFrame();
            return;
        }
        DocumentDestination destination { std::move(uri), request == FileRequest::ExportFolder };
        switch (request) {
        case FileRequest::Save:
        case FileRequest::SaveCopy:
        case FileRequest::SaveBeforeSwitch:
            if (saveScoreTo(destination, request == FileRequest::SaveCopy) && request == FileRequest::SaveBeforeSwitch) {
                finishDocumentDialog(false);
            }
            break;
        case FileRequest::Part:
            m_notice = saveDocument(m_activity, destination, m_score.exportPart(), scoreMime)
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
        case FileRequest::ImportStyle:
        case FileRequest::ImportDrumset:
        case FileRequest::Open:
            break;
        }
        requestFrame();
    }

    void onTextInput(JNIEnv* env, jlong session, jstring text, bool done)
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
        m_textEntry.replace(value);
        m_textError.clear();
        if (done) {
            activate(Action::TextConfirm);
        } else {
            requestFrame();
        }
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
        finishAudioExport();
        advancePageExport();
        const double width = size.width() / m_density;
        const double height = size.height() / m_density;
        const double editorHeight = height - toolbarBottom - partTabHeight - footerHeight;
        m_visibleNoteToolbarHeight = std::min(m_noteToolbarHeight, std::max(39., editorHeight * .36));
        m_headerHeight = m_home ? toolbarBottom : partTabTop() + partTabHeight;
        m_panelControls.clear();
        m_viewSheetControls.clear();
        m_noteToolbar = {};
        m_paletteViewport = {};
        m_partTabs = {};
        m_partViewport = {};
        m_sheetHandle.reset();
        m_interfaceSlider = {};
        m_windowPartsViewport = {};
        m_windowPanelsViewport = {};
        const double sidebar = m_dock == Dock::Hidden ? 0. : std::min(360., width * m_leftDockFraction);
        const double properties = m_properties ? std::min(360., width * m_rightDockFraction) : 0.;
        const auto playback = !m_home && m_transportOpen ? m_score.playbackEvents() : nullptr;
        m_transportTrack = {};
        m_workHeight = std::max(0., height - m_headerHeight - footerHeight);
        if (m_timelineOpen && !m_home) {
            m_timeline.update(m_score);
        }
        const double automaticTimeline = m_timeline.requestedHeight(m_workHeight) + panelGripHeight;
        m_bottomHeights = fitBottomPanels(m_workHeight, {
            m_timelineOpen && !m_home ? (m_preferredBottomHeights[TimelinePanel] > 0.
                                         ? m_preferredBottomHeights[TimelinePanel] : automaticTimeline) : 0.,
            m_mixerOpen && m_mixerScore && !m_home ? m_preferredBottomHeights[MixerPanel] : 0.,
            playback ? m_preferredBottomHeights[PlaybackPanel] : 0.,
        });
        const auto [timelineHeight, mixerHeight, transport] = m_bottomHeights;
        const RectF timelinePanel(0., height - footerHeight - transport - mixerHeight - timelineHeight, width, timelineHeight);
        m_timelineViewport = panelBody(timelinePanel);
        m_mixerFaders.clear();
        const double dockHeight = std::max(0., m_workHeight - transport - mixerHeight - timelineHeight);
        m_dockArea = m_home ? RectF() : RectF(0., m_headerHeight, width, dockHeight);
        m_floatingSidebarPanel = sidebar > 0. ? floatingDockBounds(m_sidebarFloat, sidebar) : RectF();
        m_floatingPropertiesPanel = properties > 0. ? floatingDockBounds(m_propertiesFloat, properties) : RectF();
        const double sidebarReserved = m_floatingSidebarPanel.isValid() ? 0. : sidebar;
        const double propertiesReserved = m_floatingPropertiesPanel.isValid() ? 0. : properties;
        m_canvas = m_home ? RectF() : RectF(m_docksSwapped ? propertiesReserved : sidebarReserved, m_headerHeight,
                                          std::max(0., width - sidebarReserved - propertiesReserved), dockHeight);
        auto position = m_seekPreview ? m_seekPreview : m_audio.positionSeconds();
        if (!position && playback && playback == m_cuedPlayback) {
            position = m_cuedPosition;
        }
        m_playbackCursor = position && !m_home ? m_score.playbackCursor(*position) : std::nullopt;
        if (m_timelineOpen && !m_home) {
            m_timeline.sync(m_score.timelineSelection(), m_playbackCursor ? std::optional(m_playbackCursor->tick) : std::nullopt,
                            (m_followPlayback || m_seekPreview.has_value()) && !m_scrollingTimeline && !m_scrolling);
        }
        const RectF visible = prepareScoreViewport();
        const bool pageCached = visible.isValid()
                                && m_pageCache.prepare(m_provider, m_score, m_page, visible, pageScale() * m_density, m_pinching);

        const RectF sidebarDock(m_docksSwapped ? width - sidebar : 0., m_headerHeight, sidebar, dockHeight);
        const RectF propertiesDock(m_docksSwapped ? 0. : width - properties, m_headerHeight, properties, dockHeight);
        const RectF sidebarPanel = m_floatingSidebarPanel.isValid()
                                   ? m_floatingSidebarPanel.adjusted(1., floatHandleHeight, -1., -1.) : panelBody(sidebarDock);
        const RectF propertiesPanel = m_floatingPropertiesPanel.isValid()
                                      ? m_floatingPropertiesPanel.adjusted(1., floatHandleHeight, -1., -1.) : panelBody(propertiesDock);
        if (!m_home && m_dock == Dock::Pages) {
            m_pageNavigator.prepare(m_provider, m_score, sidebarPanel, m_density);
        } else {
            m_pageNavigator.release();
        }

        m_provider->startFrame(size.width(), size.height(), Color("#E6E9ED"));
        m_buttons.clear();
        Painter painter(m_provider, "MuseScore Studio Android");
        painter.scale(m_density, m_density);
        if (m_home) {
            m_homeScreen.paint(painter, m_buttons, RectF(0., m_headerHeight, width, height - m_headerHeight),
                               m_recentScores.entries(), m_scoreLibrary.entries(), bool(m_initError), m_notice.empty() ? m_error : m_notice);
        } else {
            renderScore(painter, visible, pageCached);
            const auto paintSidebar = [&]() {
                if (m_floatingSidebarPanel.isValid()) {
                    const String title = m_dock == Dock::Pages ? u"Navigator" : m_dock == Dock::Instruments ? u"Instruments" : u"Palettes";
                    drawFloatingDockFrame(painter, m_floatingSidebarPanel, title, Action::WindowSidebar);
                }
                if (m_dock == Dock::Pages) {
                    m_pageNavigator.paint(painter, *m_provider, m_buttons, sidebarPanel, m_page);
                } else if (m_dock != Dock::Hidden && sidebarPanel.isValid()) {
                    const size_t firstButton = m_buttons.size();
                    painter.save();
                    painter.translate(sidebarPanel.left(), 0.);
                    const RectF local(0., sidebarPanel.top(), sidebarPanel.width(), sidebarPanel.height());
                    if (m_dock == Dock::Palettes) {
                        renderPalettes(painter, local);
                    } else {
                        renderInstruments(painter, local);
                    }
                    painter.restore();
                    if (m_paletteViewport.isValid()) {
                        m_paletteViewport.translate(sidebarPanel.left(), 0.);
                    }
                    for (size_t i = firstButton; i < m_buttons.size(); ++i) {
                        m_buttons[i].bounds.translate(sidebarPanel.left(), 0.);
                    }
                }
                if (sidebar > 0.) {
                    drawDockControls(painter, sidebarDock, m_floatingSidebarPanel, Action::WindowSidebar, m_docksSwapped);
                }
            };
            const auto paintProperties = [&]() {
                if (m_properties && propertiesPanel.isValid()) {
                    if (m_floatingPropertiesPanel.isValid()) {
                        drawFloatingDockFrame(painter, m_floatingPropertiesPanel, u"Properties", Action::Properties);
                    }
                    renderProperties(painter, propertiesPanel);
                }
                if (properties > 0.) {
                    drawDockControls(painter, propertiesDock, m_floatingPropertiesPanel, Action::Properties, !m_docksSwapped);
                }
            };
            if (!m_floatingSidebarPanel.isValid()) {
                paintSidebar();
            }
            if (!m_floatingPropertiesPanel.isValid()) {
                paintProperties();
            }
            if (m_floatingSidebarPanel.isValid()) {
                paintSidebar();
            }
            if (m_floatingPropertiesPanel.isValid()) {
                paintProperties();
            }
            m_timeline.paint(painter, m_buttons, m_timelineViewport);
            drawPanelControls(painter, timelinePanel, Action::Timeline, PanelResize::Top, TimelinePanel);
            if (mixerHeight > 0.) {
                const RectF panel(0., height - footerHeight - transport - mixerHeight, width, mixerHeight);
                if (const auto body = panelBody(panel); body.isValid()) {
                    renderMixer(painter, body);
                }
                drawPanelControls(painter, panel, Action::Mixer, PanelResize::Top, MixerPanel);
            }
            if (transport > 0.) {
                const RectF panel(0., height - footerHeight - transport, width, transport);
                if (const auto body = panelBody(panel); body.isValid()) {
                    renderTransport(painter, body, playback->durationSeconds, position.value_or(0.));
                }
                drawPanelControls(painter, panel, Action::PlaybackControls, PanelResize::Top, PlaybackPanel);
            }
            renderFooter(painter, width, height);
        }
        renderHeader(painter, width);
        renderMenu(painter, width, height);
        renderViewModeMenu(painter, width, height);
        renderPartsDialog(painter, RectF(0., 0., width, height));
        if (m_catalog.isOpen()) {
            const Action close = m_catalog.editingDetails() ? Action::CatalogDetailsBack : Action::CatalogCancel;
            const RectF panel = m_catalog.paint(painter, m_buttons, RectF(0., 0., width, height),
                                               sheetOffset(close));
            addSheetHandle(painter, panel, close);
        }
        renderExportDialog(painter, RectF(0., 0., width, height));
        renderSaveDialog(painter, width, height);
        renderSoundDialog(painter, RectF(0., 0., width, height));
        renderAudioExport(painter, RectF(0., 0., width, height));
        renderPageExport(painter, RectF(0., 0., width, height));
        const RectF screen(0., 0., width, height);
        if (m_toolbarOptions) {
            constexpr Action close = Action::ToolbarClose;
            const SizeF minimum(215., 142.);
            const auto panel = viewSheetBounds(screen, close, SizeF(470., 385.), minimum);
            m_toolbarOptionsViewport = drawNoteToolbarOptions(painter, m_buttons, screen, panel,
                                                               m_toolbarItems, m_toolbarOptionsScroll, m_toolbarOptionsFocus,
                                                               std::exchange(m_revealToolbarOption, false));
            addViewSheetControls(painter, screen, panel, close, minimum);
        }
        if (m_measureEntry) {
            renderMeasureDialog(painter, m_buttons, screen, *m_measureEntry,
                                *m_measureEntry > 0 && m_score.measureIndexForNumber(static_cast<int>(*m_measureEntry)).has_value());
        } else if (m_zoomOptions) {
            constexpr Action close = Action::ZoomCancel;
            const SizeF minimum(196., 125.);
            const auto panel = viewSheetBounds(screen, close, SizeF(310., 160.), minimum);
            renderZoomDialog(painter, m_buttons, screen, panel);
            addViewSheetControls(painter, screen, panel, close, minimum);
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
            const RectF panel = drawScoreMetadata(painter, m_buttons, RectF(0., 0., width, height), *m_projectMetadata,
                                                  false, sheetOffset(Action::ProjectPropertiesCancel));
            addSheetHandle(painter, panel, Action::ProjectPropertiesCancel);
        }
        if (m_layoutDialog) {
            const RectF panel = m_layoutDialog->paint(painter, m_buttons, RectF(0., 0., width, height),
                                                      sheetOffset(Action::LayoutCancel), m_score);
            addSheetHandle(painter, panel, Action::LayoutCancel);
        }
        if (m_textPurpose != TextPurpose::None) {
            const String title = m_textPurpose == TextPurpose::SearchLibrary ? u"Search library"
                                 : m_textPurpose == TextPurpose::Rehearsal ? u"Find rehearsal mark"
                                 : m_textPurpose == TextPurpose::Metadata ? scoreMetadataFields[m_metadataField].label
                                 : m_textPurpose == TextPurpose::Layout && m_layoutDialog ? m_layoutDialog->textLabel(m_layoutTextField)
                                 : m_textPurpose == TextPurpose::NewWorkspace ? u"New workspace" : u"Rename workspace";
            m_textEntry.paint(painter, m_buttons, RectF(0., 0., width, height), title,
                              m_textPurpose == TextPurpose::SearchLibrary ? u"Search" : u"Done", m_textError, m_imeActive);
        }
        if (m_editPanel && m_textPurpose == TextPurpose::None) {
            renderEditPanel(painter, screen);
        }
        if (m_windowOverview) {
            renderWindowOverview(painter, RectF(0., 0., width, height));
        }
        if (m_preferencesOpen) {
            painter.save();
            const double scale = m_preferencesDensity / m_density;
            painter.scale(scale, scale);
            const auto interaction = drawPreferences(painter, m_buttons, RectF(0., 0., width / scale, height / scale),
                                                     m_preferencesTab, m_preferences, sheetOffset(Action::PreferencesDone));
            painter.restore();
            m_interfaceSlider = interaction.slider;
            rememberSheet(interaction.handle, Action::PreferencesDone);
        }
        painter.endDraw();
        if (!m_surface.swap()) {
            __android_log_print(ANDROID_LOG_WARN, logTag, "Unable to swap the EGL surface");
        }
    }

private:
    // Choreographer owns the request until its callback runs. Detach when the window disappears.
    struct FrameRequest { ScoreActivity* activity; };
    struct ScoreDrag {
        PointF origin;
        PointF delta;
        RectF bounds;
        std::optional<size_t> grip;
    };
    struct EditPanelRow {
        String title;
        Action action;
        int argument = 0;
        bool checked = false;
        bool enabled = true;
    };
    struct MixerFader { RectF bounds; size_t track; };
    struct SheetHandle { RectF bounds; Action close; };
    struct SheetDrag { Action close; double displacement = 0.; };
    struct PanelControls {
        Action close;
        RectF panel;
        PanelResize edge;
        RectF closeGrip;
        RectF resizeGrip;
        std::optional<BottomPanel> bottomPanel;
    };
    struct PanelDrag {
        PanelControls controls;
        bool resizing;
        WorkspaceLayout previous;
        BottomPanelHeights bottomHeights;
        double swipe = 0.;
    };
    struct ViewSheetControls {
        Action close;
        RectF bounds;
        RectF resizeGrip;
        SizeF minimum;
        SizeF maximum;
    };
    struct ViewSheetDrag {
        ViewSheetControls controls;
        SizeF previous;
    };
    struct PartTabDrag {
        enum class Axis { Undecided, Scroll, Close, Ignore };
        int index;
        Axis axis = Axis::Undecided;
        double offset = 0.;
    };
    enum class FileRequest {
        Open = 0x4101, Save, SaveCopy, SaveBeforeSwitch, Part, ExportFile, ExportFolder, ImportStyle, SaveStyle, ImportDrumset, SaveDrumset
    };
    static constexpr char scoreMime[] = "application/vnd.musescore.mscz";
    struct PendingSounds {
        std::shared_ptr<const ScorePlayback> playback;
        SoundPlan plan;
        std::shared_ptr<SoundDownload> download;
        std::vector<size_t> missing;
        std::vector<size_t> tracks;
        uint64_t bytes = 0;
        double scroll = 0.;
        double startSeconds = 0.;
        bool startPaused = false;
        std::optional<AudioExportFormat> exportFormat;
        DocumentDestination destination;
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
    static constexpr double partTabHeight = 27.;
    static constexpr double footerHeight = 33.;
    static constexpr double pageMargin = 20.;
    static constexpr double floatHandleHeight = 27. + panelGripHeight;

    double partTabTop() const { return toolbarBottom + (m_noteToolbarVisible ? m_visibleNoteToolbarHeight : 0.); }

    void setInterfaceScale(int percent)
    {
        if (m_preferences.scale == percent) {
            return;
        }
        m_preferences.scale = percent;
        const double nextDensity = m_systemDensity * percent / 100.;
        m_pan = m_pan * (m_density / nextDensity);
        m_density = nextDensity;
        requestFrame();
    }

    void finishPreferences(bool save)
    {
        if (!m_preferencesOpen) {
            return;
        }
        if (!save) {
            setInterfaceScale(m_originalPreferences.scale);
            m_preferences = m_originalPreferences;
        } else if (m_preferences != m_originalPreferences && !saveInterfacePreferences(m_interfacePreferencesPath, m_preferences)) {
            m_notice = u"Could not save interface preferences";
        }
        m_preferencesOpen = false;
    }

    double sheetOffset(Action close) const
    {
        return m_sheetDrag && m_sheetDrag->close == close ? m_sheetDrag->displacement : 0.;
    }

    void rememberSheet(const RectF& handle, Action close)
    {
        m_sheetHandle.reset();
        if (handle.isValid()) {
            m_sheetHandle = SheetHandle { handle, close };
        }
    }

    void addSheetHandle(Painter& painter, const RectF& panel, Action close)
    {
        rememberSheet(m_preferences.windowGestures ? drawSheetHandle(painter, m_buttons, panel, close) : RectF(), close);
    }

    static SizeF viewSheetMaximum(const RectF& screen)
    {
        return { std::max(1., std::min(960., screen.width() - 18.)), std::max(1., screen.height() - 18.) };
    }

    static SizeF clampViewSheet(const SizeF& size, const SizeF& minimum, const SizeF& maximum)
    {
        return { std::clamp(size.width(), std::min(minimum.width(), maximum.width()), maximum.width()),
                 std::clamp(size.height(), std::min(minimum.height(), maximum.height()), maximum.height()) };
    }

    RectF viewSheetBounds(const RectF& screen, Action close, const SizeF& preferred, const SizeF& minimum) const
    {
        const auto saved = m_viewSheetSizes.find(close);
        const SizeF size = clampViewSheet(saved == m_viewSheetSizes.end() ? preferred : saved->second, minimum, viewSheetMaximum(screen));
        return RectF(screen.center().x() - size.width() / 2., screen.center().y() - size.height() / 2. + sheetOffset(close),
                     size.width(), size.height());
    }

    void addViewSheetResize(Painter& painter, const RectF& screen, const RectF& panel, Action close, const SizeF& minimum)
    {
        const auto grip = drawPanelResizeGrip(painter, panel, PanelResize::Corner).intersected(screen);
        m_viewSheetControls.push_back({ close, panel, grip, minimum, viewSheetMaximum(screen) });
    }

    void addViewSheetControls(Painter& painter, const RectF& screen, const RectF& panel, Action close, const SizeF& minimum)
    {
        addSheetHandle(painter, panel, close);
        addViewSheetResize(painter, screen, panel, close, minimum);
    }

    bool beginViewSheetResize(const PointF& point, std::optional<Action> dismiss)
    {
        for (const auto& controls : m_viewSheetControls) {
            if (dismiss == controls.close && controls.resizeGrip.isValid() && controls.resizeGrip.contains(point)) {
                const auto previous = m_viewSheetSizes.find(controls.close);
                const SizeF size = previous == m_viewSheetSizes.end() ? SizeF() : previous->second;
                m_viewSheetDrag = ViewSheetDrag { controls, size };
                return true;
            }
        }
        return false;
    }

    void cancelViewSheetResize()
    {
        if (m_viewSheetDrag) {
            const auto& drag = *m_viewSheetDrag;
            if (drag.previous.width() > 0.) {
                m_viewSheetSizes[drag.controls.close] = drag.previous;
            } else {
                m_viewSheetSizes.erase(drag.controls.close);
            }
            m_viewSheetDrag.reset();
        }
    }

    bool handleViewSheetResize(int action, const PointF& point)
    {
        if (!m_viewSheetDrag) {
            return false;
        }
        const auto& controls = m_viewSheetDrag->controls;
        if (action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) {
            const auto delta = point - m_pressed;
            if (m_dragging || std::hypot(delta.x(), delta.y()) >= 3.) {
                const SizeF size(controls.bounds.width() + 2. * delta.x(), controls.bounds.height() + 2. * delta.y());
                m_viewSheetSizes[controls.close] = clampViewSheet(size, controls.minimum, controls.maximum);
                m_dragging = true;
            }
            if (action == AMOTION_EVENT_ACTION_UP) {
                m_viewSheetDrag.reset();
            }
            requestFrame();
        } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            cancelViewSheetResize();
            m_dragging = true;
            requestFrame();
        }
        return true;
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
        const WindowPanel panels[] {
            { u"Sidebar", Action::WindowSidebar, m_dock != Dock::Hidden },
            { u"Properties", Action::Properties, m_properties },
            { u"Mixer", Action::Mixer, m_mixerOpen },
            { u"Timeline", Action::Timeline, m_timelineOpen },
            { u"Playback controls", Action::PlaybackControls, m_transportOpen },
            { u"Note input toolbar", Action::ShowNoteToolbar, m_noteToolbarVisible },
        };
        constexpr Action close = Action::WindowOverviewClose;
        const SizeF minimum(290., 179.);
        const auto panel = viewSheetBounds(screen, close, SizeF(590., 274.), minimum);
        const auto interaction = drawWindowOverview(painter, m_buttons, screen, m_score.title(), parts, panels,
                                                    m_windowPartScroll, m_windowPanelScroll, sheetOffset(close),
                                                    m_preferences.windowGestures, panel.size());
        m_windowPartsViewport = interaction.scrollArea;
        m_windowPanelsViewport = interaction.panelScrollArea;
        rememberSheet(interaction.handle, close);
        addViewSheetResize(painter, screen, interaction.bounds, close, minimum);
    }

    void scrollWindowOverview(const PointF& origin, double distance)
    {
        if (m_windowPartsViewport.contains(origin)) {
            m_windowPartScroll += distance;
        } else if (m_windowPanelsViewport.contains(origin)) {
            m_windowPanelScroll += distance;
        } else {
            return;
        }
        requestFrame();
    }

    enum class TextPurpose { None, NewWorkspace, RenameWorkspace, SearchLibrary, Rehearsal, Metadata, Layout };
    enum class ExportFormat { MusicXml, CompressedMusicXml, Mei, Lrc, Midi, Wave, Flac, Mp3, Ogg, Pdf, Png, Svg };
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
        size_t first = 0;
        size_t next = 0;
        size_t end = 0;
        unsigned dpi = 300;
        bool transparent = false;
        int fd = -1;
        std::unique_ptr<PdfWriter> pdf;
        DocumentDestination destination;
    };
    struct ExportOption {
        const char16_t* label;
        const char* filename;
        const char* mimeType;
    };
    static constexpr ExportOption exportOptions[] {
        { u"MusicXML (.musicxml)", "MuseScore score.musicxml", "application/vnd.recordare.musicxml+xml" },
        { u"MusicXML compressed (.mxl)", "MuseScore score.mxl", "application/vnd.recordare.musicxml" },
        { u"MEI (.mei)", "MuseScore score.mei", "application/mei+xml" },
        { u"Lyrics (.lrc)", "MuseScore lyrics.lrc", "text/plain" },
        { u"MIDI (.mid)", "MuseScore score.mid", "audio/midi" },
        { u"WAV audio (.wav)", "MuseScore audio.wav", "audio/wav" },
        { u"FLAC audio (.flac)", "MuseScore audio.flac", "audio/flac" },
        { u"MP3 audio (.mp3)", "MuseScore audio.mp3", "audio/mpeg" },
        { u"Ogg Opus (.ogg)", "MuseScore audio.ogg", "audio/ogg" },
        { u"PDF document (.pdf)", "MuseScore score.pdf", "application/pdf" },
        { u"PNG image (.png)", "MuseScore score.png", "image/png" },
        { u"SVG vector image (.svg)", "MuseScore score.svg", "image/svg+xml" },
    };
    using Menu = EditorMenu;
    enum class Palette { Clefs, Keys, Time, Dynamics, Articulations, Tremolos };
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
        double nominalWidth = 0.;
        for (const auto& menu : editorMenuTabs) {
            nominalWidth += menu.width;
        }
        const double scale = std::clamp((width - 48.) / nominalWidth, 0., 1.);
        double menuX = 5.;
        for (const auto& menu : editorMenuTabs) {
            const double tabWidth = menu.width * scale;
            button(painter, RectF(menuX, 1, tabWidth, menuHeight - 2.), menu.title,
                   Action::Menu, m_menu == menu.menu, static_cast<int>(menu.menu));
            if (m_menu == menu.menu) {
                m_menuX = menuX;
            }
            menuX += tabWidth;
        }
        tool(painter, RectF(width - 39., 0., 37., menuHeight), Icon::SETTINGS_COG, Action::Preferences, m_preferencesOpen);
        painter.fillRect(RectF(0, menuHeight - 1., width, 1.), Color("#CED1D4"));

        button(painter, RectF(6, menuHeight + 4, 54, 29), u"Home", Action::Home, m_home);
        button(painter, RectF(62, menuHeight + 4, 56, 29), u"Score", Action::Score, !m_home, 0, m_score.pageCount());
        if (m_home) {
            if (m_score.pageCount()) {
                button(painter, RectF(126., menuHeight + 4., 82., 29.), u"Windows", Action::WindowOverview, m_windowOverview);
            }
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
        if (width >= 548.) {
            tool(painter, RectF(right - 170., menuHeight + 4., 31., 29.), Icon::LIST, Action::WindowOverview,
                 m_windowOverview, m_score.pageCount());
        }
        if (width >= 511.) {
            tool(painter, RectF(right - 136, menuHeight + 4, 31, 29), Icon::MIXER, Action::Mixer, m_mixerOpen, m_score.pageCount());
        }
        tool(painter, RectF(right - 102, menuHeight + 4, 31, 29), m_audio.playing() ? Icon::PAUSE : Icon::PLAY,
             Action::Play, m_audio.playing(), m_score.pageCount());
        tool(painter, RectF(right - 68, menuHeight + 4, 31, 29), Icon::UNDO, Action::Undo, false, m_score.canUndo());
        tool(painter, RectF(right - 34, menuHeight + 4, 31, 29), Icon::REDO, Action::Redo, false, m_score.canRedo());
        painter.fillRect(RectF(0, toolbarBottom - 1., width, 1.), Color("#CED1D4"));

        if (m_noteToolbarVisible) {
            const RectF panel(0., toolbarBottom, width, m_visibleNoteToolbarHeight);
            m_noteToolbar = panelBody(panel);
            m_toolbarScroll = std::clamp(m_toolbarScroll, 0., std::max(0., noteInputToolbarWidth(m_toolbarItems) - width));
            drawNoteInputToolbar(painter, m_buttons, m_score, m_noteToolbar, m_toolbarScroll, m_toolbarItems);
            drawPanelControls(painter, panel, Action::ShowNoteToolbar, PanelResize::Top);
        }
        renderPartTabs(painter, width);
        painter.fillRect(RectF(0, m_headerHeight - 1., width, 1.), Color("#CED1D4"));
    }

    void renderPartTabs(Painter& painter, double width)
    {
        const double height = partTabHeight;
        const double top = partTabTop();
        painter.fillRect(RectF(0., top, width, height), Color("#E6E9ED"));
        const auto names = m_score.partNames();
        const auto active = m_score.activePart();
        std::vector<size_t> visibleParts;
        for (size_t index = 0; index < names.size(); ++index) {
            if (m_score.isPartTabOpen(index)) {
                visibleParts.push_back(index);
            }
        }
        const double scoreWidth = std::min(218., width * .5);
        constexpr double partWidth = 124.;
        m_partTabs = RectF(0., top, std::max(0., width - 62.), height);
        if (std::exchange(m_revealPartTab, false)) {
            const auto current = active ? std::find(visibleParts.begin(), visibleParts.end(), *active) : visibleParts.end();
            const double begin = current != visibleParts.end() ? scoreWidth + (current - visibleParts.begin()) * partWidth : 0.;
            const double end = begin + (current != visibleParts.end() ? partWidth : scoreWidth);
            const double firstVisible = std::clamp(end - m_partTabs.width(), 0., begin);
            m_partTabScroll = std::clamp(m_partTabScroll, firstVisible, begin);
        }
        m_partTabScroll = std::clamp(m_partTabScroll, 0., std::max(0., scoreWidth + visibleParts.size() * partWidth - m_partTabs.width()));
        painter.save();
        painter.setClipRect(m_partTabs);
        auto tab = [&](double x, double w, const String& labelText, int index, bool selected) {
            const double offset = m_partTabDrag && m_partTabDrag->index == index ? m_partTabDrag->offset : 0.;
            const RectF rect(x - m_partTabScroll, top + offset, w, height);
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
        for (size_t slot = 0; slot < visibleParts.size(); ++slot) {
            const size_t index = visibleParts[slot];
            tab(scoreWidth + slot * partWidth, partWidth, names[index], static_cast<int>(index), active == index);
        }
        painter.restore();
        button(painter, RectF(width - 61., top, 60., height), u"Parts…", Action::Parts, m_partsOpen, 0, m_score.pageCount());
    }

    std::vector<EditorMenuChoice> currentMenuChoices() const
    {
        auto choices = editorMenuChoices(m_menu, {
            .canCreateScore = bool(m_initError),
            .scoreOpen = m_score.pageCount() != 0,
            .libraryScoreOpen = !m_libraryId.empty(),
            .scoreVisible = !m_home && m_score.pageCount() != 0,
            .partOpen = m_score.activePart().has_value(),
            .canUndo = m_score.canUndo(),
            .canRedo = m_score.canRedo(),
            .hasSelection = m_score.hasSelection(),
            .hasClipboard = m_menu == Menu::Edit && canPasteClipboard(),
            .canSelectSection = m_score.canSelectSection(),
            .hasSelectedNote = m_score.hasSelectedNote(),
            .canAddInstruments = m_score.canEditInstruments(),
            .canStretchMeasure = m_score.canStretchMeasure(),
            .canResetMeasureStretch = m_score.canResetMeasureStretch(),
            .canChangeLayout = !m_home && m_score.canChangeLayout(),
            .hasMeasure = !m_home && m_score.measureSettings().has_value(),
            .hasStaff = !m_home && m_score.staffSettings().has_value(),
            .hasHarpPedal = !m_home && m_score.harpPedals().has_value(),
            .hasStringTuning = !m_home && m_score.stringTuningSettings().has_value(),
            .hasDrumset = !m_home && m_menu == Menu::Format && m_score.drumset(),
            .hasCapo = !m_home && m_menu == Menu::Format && m_score.capoSettings().has_value(),
            .canLockSystems = !m_home && m_score.canRunLayoutCommand(LayoutCommand::LockAllSystems),
            .parts = m_partsOpen,
            .instruments = m_dock == Dock::Instruments,
            .palettes = m_dock == Dock::Palettes,
            .properties = m_properties,
            .mixer = m_mixerOpen,
            .navigator = m_dock == Dock::Pages,
            .timeline = m_timelineOpen,
            .playing = m_audio.playing(),
            .playbackActive = m_audio.active(),
            .transport = m_transportOpen,
            .followPlayback = m_followPlayback,
            .showInvisible = m_score.showsInvisible(),
            .showUnprintable = m_score.showsUnprintable(),
            .noteToolbar = m_noteToolbarVisible,
            .workspace = m_workspaces.active(),
            .floatSidebar = m_sidebarFloat.visible,
            .floatProperties = m_propertiesFloat.visible,
            .colorNotesEnabled = m_colorNotesEnabled,
        });
        for (auto& choice : choices) {
            const auto shortcut = std::find_if(m_shortcuts.begin(), m_shortcuts.end(), [&](const auto& entry) {
                return entry.action == choice.action && entry.argument == choice.argument;
            });
            if (shortcut != m_shortcuts.end()) {
                choice.shortcut = keyChordLabel(shortcut->chord);
            }
        }
        return choices;
    }

    void renderMenu(Painter& painter, double width, double height)
    {
        m_menuViewport = {};
        if (m_menu == Menu::None) {
            return;
        }
        const auto choices = currentMenuChoices();
        m_buttons.push_back({ RectF(0, menuHeight, width, height - menuHeight), Action::Cancel });
        const double menuWidth = std::min(320., width - 2.);
        const double menuHeightAvailable = std::max(0., height - menuHeight - 2.);
        const double contentHeight = choices.size() * editorMenuRowHeight + 2. * editorMenuPadding;
        m_menuViewport = RectF(std::clamp(m_menuX, 0., std::max(0., width - menuWidth - 2.)), menuHeight,
                               menuWidth, std::min(menuHeightAvailable, contentHeight));
        m_menuScroll = std::clamp(m_menuScroll, 0., editorMenuMaxScroll(choices.size(), m_menuViewport.height()));
        drawEditorMenu(painter, m_buttons, m_menuViewport, choices, m_menuScroll, m_menuFocus);
    }

    void moveMenuFocus(int direction)
    {
        const auto choices = currentMenuChoices();
        const int count = static_cast<int>(choices.size());
        if (count == 0) {
            return;
        }
        int next = m_menuFocus ? static_cast<int>(*m_menuFocus) : direction > 0 ? -1 : 0;
        for (int i = 0; i < count; ++i) {
            next = (next + direction + count) % count;
            if (choices[next].enabled) {
                m_menuFocus = static_cast<size_t>(next);
                const double top = editorMenuPadding + next * editorMenuRowHeight;
                m_menuScroll = std::max(top + editorMenuRowHeight - m_menuViewport.height(), std::min(m_menuScroll, top));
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
        switch (key) {
        case AKEYCODE_DPAD_DOWN: moveMenuFocus(1); break;
        case AKEYCODE_DPAD_UP: moveMenuFocus(-1); break;
        case AKEYCODE_DPAD_LEFT:
        case AKEYCODE_DPAD_RIGHT: {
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
            if (!m_menuFocus) {
                moveMenuFocus(1);
            }
            const auto choices = currentMenuChoices();
            if (m_menuFocus && *m_menuFocus < choices.size() && choices[*m_menuFocus].enabled) {
                const auto& choice = choices[*m_menuFocus];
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
        const double width = std::min(screen.width() - 24., 540.);
        const RectF dialog((screen.width() - width) / 2., 10. + sheetOffset(Action::PartsClose), width, screen.height() - 20.);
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
        addSheetHandle(painter, dialog, Action::PartsClose);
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
        const double width = std::min(screen.width() - 24., 525.);
        const size_t rows = (std::size(exportOptions) + 1) / 2;
        const bool pageExport = m_exportFormat == ExportFormat::Pdf || m_exportFormat == ExportFormat::Png
                                || m_exportFormat == ExportFormat::Svg;
        const bool settings = pageExport || m_exportFormat == ExportFormat::Midi;
        const size_t count = rows + (settings ? 1 : 0);
        const double rowHeight = std::clamp((screen.height() - 96.) / count, 18., 29.);
        const double height = 88. + rowHeight * count;
        const RectF panel((screen.width() - width) / 2., (screen.height() - height) / 2. + sheetOffset(Action::ExportCancel), width, height);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 12., panel.top() + 6., panel.width() - 24., 33.), u"Export", 18, Color("#111132"));
        const double column = (panel.width() - 18.) / 2.;
        for (size_t i = 0; i < std::size(exportOptions); ++i) {
            const RectF row(panel.left() + 9. + (i % 2) * column, panel.top() + 40. + (i / 2) * rowHeight, column - 2., rowHeight);
            button(painter, row, exportOptions[i].label, Action::ExportFormat, i == static_cast<size_t>(m_exportFormat),
                   static_cast<int>(i), true, true);
        }
        const double settingsTop = panel.top() + 40. + rows * rowHeight;
        if (m_exportFormat == ExportFormat::Midi) {
            const RectF row(panel.left() + 9., settingsTop, panel.width() - 18., rowHeight);
            button(painter, row, m_expandMidiRepeats ? u"Expand repeats: On" : u"Expand repeats: Off", Action::ExportRepeats,
                   m_expandMidiRepeats, 0, true, true);
        }
        if (pageExport) {
            const bool pdf = m_exportFormat == ExportFormat::Pdf;
            const bool all = pdf ? m_exportPdfAllPages : m_exportImagesAllPages;
            const double cell = (panel.width() - 18.) / 3.;
            button(painter, RectF(panel.left() + 9., settingsTop, cell, rowHeight), all ? u"All pages" : u"Current page",
                   Action::ExportPageScope, all, 0, true, true);
            if (m_exportFormat == ExportFormat::Png) {
                button(painter, RectF(panel.left() + 9. + cell, settingsTop, cell, rowHeight), m_exportDpi == 300 ? u"300 dpi" : u"150 dpi",
                       Action::ExportDpi, false, 0, true, true);
            }
            if (!pdf) {
                button(painter, RectF(panel.left() + 9. + 2. * cell, settingsTop, cell, rowHeight),
                       m_exportTransparent ? u"Transparent" : u"White background", Action::ExportTransparency,
                       m_exportTransparent, 0, true, true);
            }
        }
        button(painter, RectF(panel.right() - 157., panel.bottom() - 40., 70., 30.), u"Cancel", Action::ExportCancel);
        button(painter, RectF(panel.right() - 81., panel.bottom() - 40., 70., 30.), u"Export", Action::ExportSubmit, true);
        addSheetHandle(painter, panel, Action::ExportCancel);
    }

    void stopAudio()
    {
        m_audio.stop();
        m_cuedPlayback.reset();
        m_cuedPosition.reset();
        m_seekPreview.reset();
        m_draggingSeek = false;
    }

    void startAudio(std::shared_ptr<const ScorePlayback> playback, SoundPlan plan, double start, bool paused)
    {
        m_cuedPlayback.reset();
        m_cuedPosition.reset();
        if (m_mixerScore) {
            updateMixerScore(playback);
        }
        m_audio.play(std::move(playback), std::move(plan), [fd = m_audioNotification] {
            if (fd >= 0) {
                const uint64_t count = 1;
                const auto written = ::write(fd, &count, sizeof(count));
                (void)written;
            }
        }, start, paused);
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
                                       tracks = m_mixerTracks, vm = m_activity->vm, activity = m_activity->clazz,
                                       directory = std::string(m_activity->internalDataPath), notify, encoding] {
                bool saved = false;
                const int fd = createTemporaryDocument(directory);
                if (fd >= 0) {
                    try {
                        const bool encoded = writeAudio(fd, encoding, *playback, plan, cache, tracks, state->cancelled, [&](unsigned progress) {
                            state->progress = progress;
                            notify();
                        });
                        JNIEnv* env = nullptr;
                        if (encoded && !state->cancelled && vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
                            saved = copyDocument(env, activity, state->destination, fd, &state->cancelled);
                            vm->DetachCurrentThread();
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
        const double width = std::min(screen.width() - 24., 375.);
        const RectF panel((screen.width() - width) / 2., (screen.height() - 126.) / 2., width, 126.);
        painter.fillRect(panel, Color("#F5F5F6"));
        const Color ink("#111132");
        label(painter, RectF(panel.left() + 14., panel.top() + 8., panel.width() - 28., 31.), u"Export Audio", 18, ink);
        const String status = stopping ? String(u"Cancelling…")
                              : progress == 0 ? String(u"Preparing sounds…") : String::number(static_cast<int>(progress)) + u"%";
        label(painter, RectF(panel.left() + 14., panel.top() + 39., panel.width() - 28., 22.), status, 13, ink);
        const RectF bar(panel.left() + 14., panel.top() + 61., panel.width() - 28., 5.);
        painter.fillRect(bar, Color("#D7D7DC"));
        painter.fillRect(RectF(bar.left(), bar.top(), bar.width() * progress / 100., bar.height()), Color("#4969C0"));
        button(painter, RectF(panel.right() - 88., panel.bottom() - 41., 75., 30.), u"Cancel", Action::AudioExportCancel,
               false, 0, !stopping);
        if (m_audioNotification < 0) {
            requestFrame();
        }
    }

    void startPreparedAudio(PendingSounds pending)
    {
        if (pending.exportFormat) {
            startAudioExport(std::move(pending.playback), std::move(pending.plan), *pending.exportFormat,
                             std::move(pending.destination));
        } else {
            startAudio(std::move(pending.playback), std::move(pending.plan), pending.startSeconds, pending.startPaused);
        }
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

    void prepareAudio(double start = 0., bool paused = false, std::optional<AudioExportFormat> exportFormat = std::nullopt,
                      DocumentDestination destination = {})
    {
        auto playback = m_score.playbackEvents();
        if (!playback || playback->events.empty()) {
            if (exportFormat) {
                discardOutput(destination);
                m_notice = u"No playback events to export";
            }
            return;
        }
        if (!exportFormat) {
            m_transportOpen = true;
        }
        PendingSounds pending;
        pending.playback = std::move(playback);
        pending.plan = planSounds(*pending.playback);
        pending.startSeconds = start;
        pending.startPaused = paused;
        pending.exportFormat = exportFormat;
        pending.destination = std::move(destination);
        updateMissingSounds(pending);
        m_notice.clear();
        if (pending.missing.empty()) {
            startPreparedAudio(std::move(pending));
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
            startPreparedAudio(std::move(ready));
            return;
        }
        pending.download = SoundDownload::start(m_activity->vm, m_soundCache, pending.missing, m_audioNotification);
    }

    void closeSoundDialog()
    {
        if (m_pendingSounds) {
            if (m_pendingSounds->download) {
                m_pendingSounds->download->cancel();
            }
            discardOutput(m_pendingSounds->destination);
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
        startPreparedAudio(std::move(ready));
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

    void renderViewModeMenu(Painter& painter, double width, double height)
    {
        if (!m_viewModeMenu) {
            return;
        }
        constexpr Action close = Action::ViewModeMenu;
        const SizeF minimum(162., 133.);
        const RectF screen(0., 0., width, height);
        const auto panel = viewSheetBounds(screen, close, SizeF(245., 223.), minimum);
        painter.fillRect(screen, Color(17, 17, 50, 65));
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 12., panel.top() + 10., panel.width() - 24., 27.), u"Display Mode", 16, Color("#111132"));
        const double rowHeight = std::max(1., (panel.height() - 54.) / std::size(viewModes));
        for (size_t i = 0; i < std::size(viewModes); ++i) {
            const auto& choice = viewModes[i];
            button(painter, RectF(panel.left() + 7., panel.top() + 38. + i * rowHeight, panel.width() - 14., rowHeight),
                   choice.name, Action::ViewMode, m_score.layoutMode() == choice.mode, static_cast<int>(choice.mode), true, true);
        }
        addViewSheetControls(painter, screen, panel, close, minimum);
    }

    static String transportTime(double seconds)
    {
        const auto total = static_cast<int>(std::clamp(seconds, 0., double(24 * 60 * 60 - 1)));
        const auto remaining = total % 60;
        return String::number(total / 60) + (remaining < 10 ? u":0" : u":") + String::number(remaining);
    }

    void renderTransport(Painter& painter, const RectF& panel, double duration, double position)
    {
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(panel.left(), panel.top(), panel.width(), 1.), Color("#CED1D4"));
        const double buttonHeight = std::min(29., panel.height());
        const double buttonTop = panel.center().y() - buttonHeight / 2.;
        tool(painter, RectF(5., buttonTop, 38., buttonHeight), m_audio.playing() ? Icon::PAUSE : Icon::PLAY, Action::Play);
        tool(painter, RectF(47., buttonTop, 38., buttonHeight), Icon::STOP, Action::PlaybackStop);
        const bool details = panel.width() >= 445.;
        String status = transportTime(std::min(position, duration)) + u" / " + transportTime(duration);
        if (details && m_playbackCursor) {
            status += u"   " + m_score.playbackBeat(m_playbackCursor->tick);
        }
        const double statusWidth = details ? 141. : 102.;
        label(painter, RectF(panel.right() - statusWidth, panel.top(), statusWidth - 4., panel.height()),
              status, 12, Color("#111132"), AlignCenter);
        m_transportTrack = RectF(97., panel.top() + 4., panel.width() - 109. - statusWidth, panel.height() - 8.);
        if (m_transportTrack.isValid() && duration > 0.) {
            const double progress = std::clamp(position / duration, 0., 1.);
            const auto left = m_transportTrack.left();
            const auto y = m_transportTrack.center().y();
            const auto width = m_transportTrack.width();
            painter.fillRect(RectF(left, y - 2., width, 4.), Color("#C7CEDB"));
            painter.fillRect(RectF(left, y - 2., width * progress, 4.), Color("#0065BF"));
            painter.fillRect(RectF(left + width * progress - 4., y - 7., 8., 14.), Color("#0065BF"));
        } else {
            m_transportTrack = {};
        }
    }

    void previewSeek(const PointF& point)
    {
        if (const auto playback = m_score.playbackEvents(); playback && m_transportTrack.isValid()) {
            const double fraction = std::clamp((point.x() - m_transportTrack.left()) / m_transportTrack.width(), 0., 1.);
            m_seekPreview = playback->durationSeconds * fraction;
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
        const double statusRight = width - (width >= 385. ? 167. : 122.);
        label(painter, RectF(145, top, std::max(0., statusRight - 145.), footerHeight), status, 12, Color("#111132"));
        if (width >= 385.) {
            const auto current = std::find_if(std::begin(viewModes), std::end(viewModes),
                                              [this](const auto& mode) { return mode.mode == m_score.layoutMode(); });
            tool(painter, RectF(width - 160., top + 4., 35., 25.), current == std::end(viewModes) ? Icon::PAGE_VIEW : current->icon,
                 Action::ViewModeMenu, m_viewModeMenu, m_score.pageCount() > 0);
        }
        const String zoom = String::number(static_cast<int>(std::lround(100. * m_zoom))) + u"%";
        tool(painter, RectF(width - 116., top + 4., 30., 25.), Icon::ZOOM_OUT, Action::Shrink);
        button(painter, RectF(width - 84., top + 4., 50., 25.), zoom, Action::ZoomOptions);
        tool(painter, RectF(width - 32., top + 4., 30., 25.), Icon::ZOOM_IN, Action::Enlarge);
    }

    void renderMixer(Painter& painter, const RectF& panel)
    {
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(0., panel.top(), panel.width(), 1.), Color("#CED1D4"));
        const bool compact = panel.height() < 79.;
        const double stripWidth = compact ? 155. : 103.;
        const double arrowsWidth = 63.;
        const double tracksWidth = panel.width() - (compact ? arrowsWidth : 0.);
        const size_t visible = std::max<size_t>(1, static_cast<size_t>(std::max(0., tracksWidth) / stripWidth));
        const size_t count = m_mixerTracks.size();
        const size_t last = count > visible ? count - visible : 0;
        m_mixerFirst = std::min(m_mixerFirst, last);
        const double arrowHeight = std::min(23., panel.height());
        const double arrowTop = compact ? panel.center().y() - arrowHeight / 2. : panel.top() + 1.;
        if (!compact) {
            label(painter, RectF(10., panel.top(), 75., 25.), u"Mixer", 14, Color("#111132"));
        }
        iconButton(painter, m_buttons, RectF(panel.right() - 62., arrowTop, 28., arrowHeight), Icon::CHEVRON_LEFT,
                   Action::MixerScroll, -1, false, m_mixerFirst != 0, panel);
        iconButton(painter, m_buttons, RectF(panel.right() - 33., arrowTop, 28., arrowHeight), Icon::CHEVRON_RIGHT,
                   Action::MixerScroll, 1, false, m_mixerFirst < last, panel);
        for (size_t i = m_mixerFirst; i < std::min(count, m_mixerFirst + visible); ++i) {
            const double x = panel.left() + (i - m_mixerFirst) * stripWidth;
            const RectF strip = compact ? RectF(x + 4., panel.top(), std::min(stripWidth - 4., tracksWidth - 4.), panel.height())
                                        : RectF(x + 4., panel.top() + 26., stripWidth - 4., panel.height() - 29.);
            if (!strip.isValid()) {
                continue;
            }
            const auto& track = m_mixerTracks[i];
            painter.fillRect(strip, Color("#E6E9ED"));
            if (compact) {
                const double top = strip.center().y() - arrowHeight / 2.;
                label(painter, strip.adjusted(4., 0., -54., 0.), String::fromStdString(m_mixerScore->trackNames[i]), 12, Color("#111132"));
                textButton(painter, m_buttons, RectF(strip.right() - 52., top, 25., arrowHeight), u"M", Action::MixerMute,
                           int(i), track.muted, true, false, strip);
                textButton(painter, m_buttons, RectF(strip.right() - 25., top, 25., arrowHeight), u"S", Action::MixerSolo,
                           int(i), track.solo, true, false, strip);
                continue;
            }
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

    RectF floatingDockBounds(const FloatingDock& dock, double preferredWidth) const
    {
        if (!dock.visible || !m_dockArea.isValid() || m_dockArea.height() < floatHandleHeight + 12.) {
            return {};
        }
        const double width = std::min(m_dockArea.width(), std::max(122., dock.width > 0. ? dock.width : preferredWidth));
        const double preferredHeight = dock.height > 0. ? dock.height : std::min(360., m_dockArea.height() * .85);
        const double height = std::min(m_dockArea.height(), std::max(72., preferredHeight));
        return RectF(m_dockArea.left() + (m_dockArea.width() - width) * dock.x,
                     m_dockArea.top() + (m_dockArea.height() - height) * dock.y, width, height);
    }

    RectF floatingDockHideButton(const RectF& bounds) const
    {
        return RectF(bounds.right() - 52., bounds.top() + panelGripHeight, 51., floatHandleHeight - panelGripHeight);
    }

    void drawFloatingDockFrame(Painter& painter, const RectF& bounds, const String& title, Action close)
    {
        painter.fillRect(bounds, Color("#758196"));
        const RectF handle = bounds.adjusted(1., panelGripHeight, -1., floatHandleHeight - bounds.height());
        painter.fillRect(handle, Color("#DAE6F4"));
        label(painter, handle.adjusted(8., 0., -54., 0.), title, 12, Color("#111132"));
        m_buttons.push_back({ bounds, Action::BlockInput });
        button(painter, floatingDockHideButton(bounds), u"Hide", close);
    }

    bool beginFloatingDrag(const PointF& position)
    {
        for (const bool properties : { true, false }) {
            const auto& bounds = properties ? m_floatingPropertiesPanel : m_floatingSidebarPanel;
            if (!bounds.isValid() || !bounds.contains(position)) {
                continue;
            }
            if (position.y() < bounds.top() + floatHandleHeight && !floatingDockHideButton(bounds).contains(position)) {
                m_floatDragProperties = properties;
                m_floatDragOffset = position - bounds.topLeft();
            }
            return m_floatDragProperties.has_value();
        }
        return false;
    }

    void moveFloatingDock(const PointF& position)
    {
        const bool properties = *m_floatDragProperties;
        const auto& bounds = properties ? m_floatingPropertiesPanel : m_floatingSidebarPanel;
        auto& dock = properties ? m_propertiesFloat : m_sidebarFloat;
        const auto origin = position - m_floatDragOffset - m_dockArea.topLeft();
        const double maxX = m_dockArea.width() - bounds.width();
        const double maxY = m_dockArea.height() - bounds.height();
        if (maxX > 0.) {
            dock.x = std::clamp(origin.x() / maxX, 0., 1.);
        }
        if (maxY > 0.) {
            dock.y = std::clamp(origin.y() / maxY, 0., 1.);
        }
    }

    static RectF panelBody(const RectF& panel)
    {
        return panel.adjusted(0., std::min(panelGripHeight, panel.height()), 0., 0.);
    }

    void drawPanelControls(Painter& painter, const RectF& panel, Action close, PanelResize edge,
                           std::optional<BottomPanel> bottomPanel = std::nullopt)
    {
        if (!panel.isValid()) {
            return;
        }
        const double stripHeight = std::min(panelGripHeight, panel.height());
        painter.fillRect(RectF(panel.left(), panel.top(), panel.width(), stripHeight), Color("#E9EDF3"));
        painter.fillRect(RectF(panel.left(), panel.top(), panel.width(), 1.), Color("#CED1D4"));
        const double swipe = m_panelDrag && m_panelDrag->controls.close == close ? m_panelDrag->swipe : 0.;
        const RectF handle = m_preferences.windowGestures ? drawPanelCloseGrip(painter, panel, swipe) : RectF();
        const RectF resize = drawPanelResizeGrip(painter, panel, edge);
        m_panelControls.push_back({ close, panel, edge, handle, resize.intersected(RectF(0., panel.top(), m_dockArea.width(), panel.height())),
                                    bottomPanel });
    }

    void drawDockControls(Painter& painter, const RectF& dock, const RectF& floating, Action close, bool rightSide)
    {
        if (floating.isValid()) {
            drawPanelControls(painter, floating, close, PanelResize::Corner);
        } else {
            drawPanelControls(painter, dock, close, rightSide ? PanelResize::Left : PanelResize::Right);
        }
    }

    bool beginPanelDrag(const PointF& point)
    {
        for (auto it = m_panelControls.rbegin(); it != m_panelControls.rend(); ++it) {
            const bool resizing = it->resizeGrip.isValid() && it->resizeGrip.contains(point);
            if (resizing || (it->closeGrip.isValid() && it->closeGrip.contains(point))) {
                m_panelDrag = PanelDrag { *it, resizing, workspaceLayout(), m_bottomHeights };
                return true;
            }
            if (it->panel.contains(point) && it->edge == PanelResize::Corner) {
                break;
            }
        }
        return false;
    }

    void resizeEditorPanel(const PanelDrag& drag, const PointF& delta)
    {
        const auto& control = drag.controls;
        const RectF& panel = control.panel;
        if (control.bottomPanel) {
            const auto index = *control.bottomPanel;
            const auto resized = resizeBottomPanel(m_workHeight, drag.bottomHeights, index, panel.height() - delta.y());
            for (size_t i = 0; i < resized.size(); ++i) {
                if (resized[i] > 0. && (i == index || resized[i] != drag.bottomHeights[i])) {
                    m_preferredBottomHeights[i] = resized[i];
                } else {
                    m_preferredBottomHeights[i] = drag.previous.bottomHeights[i];
                }
            }
        } else if (control.close == Action::ShowNoteToolbar) {
            m_noteToolbarHeight = std::clamp(panel.height() + delta.y(), 39., 100.);
        } else if (control.edge == PanelResize::Corner) {
            auto& dock = control.close == Action::Properties ? m_propertiesFloat : m_sidebarFloat;
            const double availableWidth = m_dockArea.right() - panel.left();
            const double availableHeight = m_dockArea.bottom() - panel.top();
            dock.width = std::clamp(panel.width() + delta.x(), std::min(122., availableWidth), std::min(4096., availableWidth));
            dock.height = std::clamp(panel.height() + delta.y(), std::min(72., availableHeight), std::min(4096., availableHeight));
            const double freeWidth = m_dockArea.width() - dock.width;
            const double freeHeight = m_dockArea.height() - dock.height;
            dock.x = freeWidth > 0. ? std::clamp((panel.left() - m_dockArea.left()) / freeWidth, 0., 1.) : 0.;
            dock.y = freeHeight > 0. ? std::clamp((panel.top() - m_dockArea.top()) / freeHeight, 0., 1.) : 0.;
        } else {
            const bool properties = control.close == Action::Properties;
            const double movement = control.edge == PanelResize::Right ? delta.x() : -delta.x();
            double& fraction = properties ? m_rightDockFraction : m_leftDockFraction;
            const double width = std::max(1., m_dockArea.width());
            const double limit = std::min(properties ? .35 : .40, std::max(.16, 360. / width));
            fraction = std::clamp((panel.width() + movement) / width, .16, limit);
        }
    }

    void restorePanelSize(const WorkspaceLayout& saved)
    {
        m_leftDockFraction = saved.sidebarFraction;
        m_rightDockFraction = saved.propertiesFraction;
        m_sidebarFloat = saved.sidebarFloat;
        m_propertiesFloat = saved.propertiesFloat;
        m_noteToolbarHeight = saved.noteToolbarHeight;
        m_preferredBottomHeights = saved.bottomHeights;
    }

    bool handlePanelDrag(int action, const PointF& point)
    {
        if (!m_panelDrag) {
            return false;
        }
        auto& drag = *m_panelDrag;
        const PointF delta = point - m_pressed;
        if (action == AMOTION_EVENT_ACTION_MOVE) {
            if (drag.resizing && (m_dragging || std::hypot(delta.x(), delta.y()) >= 3.)) {
                m_dragging = true;
                resizeEditorPanel(drag, delta);
            } else if (!drag.resizing) {
                drag.swipe = isWindowSwipe(delta, SwipeDirection::Down, 4.) ? delta.y() : 0.;
            }
            requestFrame();
        } else if (action == AMOTION_EVENT_ACTION_UP) {
            if (drag.resizing && (m_dragging || std::hypot(delta.x(), delta.y()) >= 3.)) {
                resizeEditorPanel(drag, delta);
                saveWorkspace();
            }
            const Action close = drag.controls.close;
            const bool dismiss = !drag.resizing && isWindowSwipe(delta, SwipeDirection::Down);
            m_panelDrag.reset();
            if (dismiss) {
                activate(close);
            } else {
                requestFrame();
            }
        } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            if (drag.resizing) {
                restorePanelSize(drag.previous);
            }
            m_panelDrag.reset();
            m_dragging = true;
            requestFrame();
        }
        return true;
    }

    void renderInstruments(Painter& painter, const RectF& panel)
    {
        const double width = panel.width();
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

    void renderPalettes(Painter& painter, const RectF& panel)
    {
        const double width = panel.width();
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(width - 1., panel.top(), 1., panel.height()), Color("#CED1D4"));
        label(painter, RectF(12, panel.top(), width - 21., 32.), u"Palettes", 15, Color("#111132"));
        m_paletteViewport = panel.adjusted(0, 33., 0, 0);
        if (!m_paletteViewport.isValid()) {
            return;
        }
        painter.save();
        painter.setClipRect(m_paletteViewport);
        constexpr const char16_t* groups[] { u"Clefs", u"Key signatures", u"Time signatures", u"Dynamics", u"Articulations", u"Tremolos" };
        constexpr double row = 28.;
        constexpr int paletteRows[] { 2, 3, 2, 3, 2, 3 };
        const int expandedRows = m_palette ? paletteRows[static_cast<size_t>(*m_palette)] : 0;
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
            case Palette::Tremolos:
                items = { { u"1 stroke", Action::Tremolo, int(TremoloType::R8) }, { u"2 strokes", Action::Tremolo, int(TremoloType::R16) },
                          { u"3 strokes", Action::Tremolo, int(TremoloType::R32) }, { u"4 strokes", Action::Tremolo, int(TremoloType::R64) },
                          { u"Buzz roll", Action::Tremolo, int(TremoloType::BUZZ_ROLL) } };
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

    void renderProperties(Painter& painter, const RectF& panel)
    {
        const double x = panel.left();
        const double width = panel.width();
        painter.fillRect(panel, Color("#F5F5F6"));
        painter.fillRect(RectF(x, panel.top(), 1., panel.height()), Color("#CED1D4"));
        painter.save();
        painter.setClipRect(panel);
        label(painter, RectF(x + 13, panel.top(), width - 20, 32), u"Properties", 15, Color("#111132"));
        if (m_score.hasSelection()) {
            const auto name = m_score.selectedItemName();
            label(painter, RectF(x + 13., panel.top() + 36., width - 20., 25.), name.empty() ? String(u"Selection") : name, 14, Color("#111132"));
            button(painter, RectF(x + 8., panel.top() + 67., width - 16., 28.), u"Element properties…", Action::LayoutDialog,
                   false, int(LayoutDialogKind::Elements), m_score.canChangeLayout(), false, panel);
            if (m_score.hasSelectedNote()) {
                button(painter, RectF(x + 8., panel.top() + 100., (width - 16.) / 2., 28.), u"Pitch ↓", Action::PitchDown, false, 0, true, false, panel);
                button(painter, RectF(x + width / 2., panel.top() + 100., (width - 16.) / 2., 28.), u"Pitch ↑", Action::PitchUp, false, 0, true, false, panel);
            }
        } else {
            label(painter, RectF(x + 13., panel.top() + 38., width - 20., 25.), u"No selection", 13, Color("#575766"));
        }
        painter.restore();
    }

    double basePageScale() const
    {
        const double width = m_score.paperSize().width();
        return width > 0. ? std::max(1., m_canvas.width() - 2. * pageMargin) / width : 1.;
    }

    double pageScale() const
    {
        return basePageScale() * m_zoom;
    }

    PointF pageOrigin(double scale) const
    {
        const double insetX = std::max(pageMargin, (m_canvas.width() - m_score.pageSize(m_page).width() * scale) / 2.);
        return PointF(m_canvas.left() + insetX, m_canvas.top() + pageMargin);
    }

    void clampPan()
    {
        const auto page = m_score.pageSize(m_page);
        const double scale = pageScale();
        const double minimumX = std::min(0., m_canvas.width() - page.width() * scale - 2. * pageMargin);
        const double minimumY = std::min(0., m_canvas.height() - page.height() * scale - 2. * pageMargin);
        m_pan.setX(std::clamp(m_pan.x(), minimumX, 0.));
        m_pan.setY(std::clamp(m_pan.y(), minimumY, 0.));
    }

    void navigateTo(size_t page, std::optional<PointF> local = std::nullopt)
    {
        if (page >= m_score.pageCount()) {
            return;
        }
        m_page = page;
        if (m_dock == Dock::Pages) {
            m_pageNavigator.reveal(page);
        }
        const double scale = pageScale();
        m_pan = local ? m_canvas.center() - pageOrigin(scale) - *local * scale : PointF();
        clampPan();
    }

    RectF prepareScoreViewport()
    {
        if (!m_score.pageCount() || !m_canvas.isValid()) {
            return {};
        }
        m_page = std::min(m_page, m_score.pageCount() - 1);
        if (m_playbackCursor && (m_followPlayback || m_seekPreview) && !m_scrolling && !m_pinching && !m_partsOpen && !m_catalog.isOpen() && !m_pendingDocument && !m_exportOpen
            && !m_viewModeMenu && !m_measureEntry && !m_zoomOptions) {
            revealCursor(m_playbackCursor->page, m_playbackCursor->rect);
        } else if (!m_playbackCursor && std::exchange(m_followInput, false)) {
            if (const auto cursor = m_score.noteInputCursor()) {
                revealCursor(cursor->page, cursor->rect);
            }
        }
        clampPan();
        const SizeF page = m_score.pageSize(m_page);
        const double scale = pageScale();
        m_pageOffset = pageOrigin(scale) + m_pan;
        return m_canvas.translated(-m_pageOffset).scaled(SizeF(1. / scale, 1. / scale))
               .intersected(RectF(0, 0, page.width(), page.height()));
    }

    void revealCursor(size_t page, const RectF& rect)
    {
        if (page != m_page) {
            navigateTo(page);
        }
        const double scale = pageScale();
        const PointF origin = pageOrigin(scale) + m_pan;
        const double margin = std::min({ pageMargin, m_canvas.width() / 4., m_canvas.height() / 4. });
        const double x = origin.x() + rect.center().x() * scale;
        m_pan.setX(m_pan.x() + std::clamp(x, m_canvas.left() + margin, m_canvas.right() - margin) - x);
        const double top = origin.y() + rect.top() * scale;
        const double bottom = origin.y() + rect.bottom() * scale;
        if (top < m_canvas.top() + margin) {
            m_pan.setY(m_pan.y() + m_canvas.top() + margin - top);
        } else if (bottom > m_canvas.bottom() - margin) {
            const double shift = std::min(top - m_canvas.top() - margin, bottom - m_canvas.bottom() + margin);
            m_pan.setY(m_pan.y() - shift);
        }
    }

    void beginScoreDrag(const PointF& point)
    {
        const double scale = pageScale();
        const PointF origin = (point - m_pageOffset) * (1. / scale);
        const auto grips = m_score.selectionGrips(m_page);
        const auto hit = std::min_element(grips.begin(), grips.end(), [&](const PointF& lhs, const PointF& rhs) {
            return std::hypot(lhs.x() - origin.x(), lhs.y() - origin.y()) < std::hypot(rhs.x() - origin.x(), rhs.y() - origin.y());
        });
        if (hit != grips.end() && std::hypot(hit->x() - origin.x(), hit->y() - origin.y()) <= 12. / scale) {
            const double half = 4. / scale;
            const RectF bounds(hit->x() - half, hit->y() - half, 2. * half, 2. * half);
            m_scoreDrag = ScoreDrag { origin, {}, bounds, static_cast<size_t>(hit - grips.begin()) };
        } else if (const auto bounds = m_score.draggableSelection(m_page); bounds.isValid() && bounds.padded(4. / scale).contains(origin)) {
            m_scoreDrag = ScoreDrag { origin, {}, bounds, std::nullopt };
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
        if (m_selectionMode == SelectionMode::Single && !(m_score.inputState() && m_score.inputState()->noteEntryMode())) {
            for (const auto& point : m_score.selectionGrips(m_page)) {
                const double size = 7. / scale;
                painter.fillRect(RectF(point.x() - size / 2., point.y() - size / 2., size, size), Color("#0065BF"));
            }
        }
        if (m_scoreDrag && m_dragging) {
            painter.fillRect(m_scoreDrag->bounds.translated(m_scoreDrag->delta), Color(41, 99, 189, 100));
        }
        painter.restore();
    }

    void setZoom(double value, const PointF& anchor)
    {
        const double oldScale = pageScale();
        const PointF local = (anchor - pageOrigin(oldScale) - m_pan) * (1. / oldScale);
        m_zoom = std::clamp(value, .15, 4.);
        const double scale = pageScale();
        m_pan = anchor - pageOrigin(scale) - local * scale;
        clampPan();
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
            m_notice = u"Android’s file picker is unavailable";
            return false;
        }
        return true;
    }

    void openPickedScore(const std::string& uriText)
    {
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto uri = frame.ready() ? parseDocumentUri(env, uriText) : nullptr;
        const auto resolver = uri && !env->ExceptionCheck() ? contentResolver(m_activity) : nullptr;
        std::string origin;
        auto contents = readScoreUri(env, resolver, uri, origin);
        if (contents.empty()) {
            m_notice = u"Could not read the selected score";
            return;
        }
        m_recentDocument = RecentDocument { { std::move(origin), {} }, std::move(contents) };
        if (m_score.hasUnsavedChanges()) {
            m_pendingDocument = Action::OpenScore;
        } else {
            openDocument(Action::OpenScore);
        }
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
        const ByteArray archive = m_score.saveScore();
        const bool saved = saveDocument(m_activity, destination, archive, scoreMime);
        if (saved) {
            const auto id = m_recentScores.remember(archive, m_score.title(), RecentScores::importedId(destination.uri));
            if (!copy) {
                m_score.markSaved(archive);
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
        const auto archive = m_score.saveScore();
        const auto id = m_scoreLibrary.remember(archive, m_score.title(), m_libraryId);
        if (id.empty()) {
            m_notice = u"Could not save to Library. Check available storage.";
            return false;
        }
        m_libraryId = id;
        m_score.markSaved(archive);
        if (const auto recent = m_recentScores.remember(archive, m_score.title(), m_recentId); !recent.empty()) {
            m_recentId = recent;
        }
        m_notice = u"Saved to Library";
        return true;
    }

    void chooseExportDestination()
    {
        stopAudio();
        m_exportOpen = false;
        if ((m_exportFormat == ExportFormat::Png || m_exportFormat == ExportFormat::Svg) && m_exportImagesAllPages) {
            requestFile(FileRequest::ExportFolder, DocumentPicker::Folder);
            return;
        }
        const auto& option = exportOptions[static_cast<size_t>(m_exportFormat)];
        requestFile(FileRequest::ExportFile, DocumentPicker::Create, option.mimeType, String::fromUtf8(option.filename).toStdU16String());
    }

    void exportScore(DocumentDestination destination)
    {
        stopAudio();
        const auto& option = exportOptions[static_cast<size_t>(m_exportFormat)];
        ByteArray contents;
        switch (m_exportFormat) {
        case ExportFormat::MusicXml: contents = m_score.exportMusicXml(false); break;
        case ExportFormat::CompressedMusicXml: contents = m_score.exportMusicXml(true); break;
        case ExportFormat::Mei: contents = m_score.exportMei(); break;
        case ExportFormat::Lrc: contents = m_score.exportLyrics(); break;
        case ExportFormat::Midi: contents = m_score.exportMidi(m_expandMidiRepeats); break;
        case ExportFormat::Wave: case ExportFormat::Flac: case ExportFormat::Mp3: case ExportFormat::Ogg: {
            constexpr std::array formats { AudioExportFormat::Wave, AudioExportFormat::Flac, AudioExportFormat::Mp3, AudioExportFormat::Ogg };
            const auto format = formats[static_cast<size_t>(m_exportFormat) - static_cast<size_t>(ExportFormat::Wave)];
            m_exportOpen = false;
            prepareAudio(0., false, format, std::move(destination));
            return;
        }
        case ExportFormat::Pdf: case ExportFormat::Png: case ExportFormat::Svg:
            m_exportOpen = false;
            startPageExport(std::move(destination));
            return;
        }
        if (m_exportFormat == ExportFormat::Lrc && contents.empty()) {
            discardOutput(destination);
            m_notice = u"No lyrics in this score or part";
            m_exportOpen = false;
            return;
        }
        m_notice = saveDocument(m_activity, destination, contents, option.mimeType) ? u"Score exported" : u"Could not export the score";
        m_exportOpen = false;
    }

    void startPageExport(DocumentDestination destination)
    {
        auto& job = m_pageExport.emplace();
        job.format = m_exportFormat;
        job.previousLayout = m_score.layoutMode();
        job.previousPage = m_page;
        job.dpi = m_exportDpi;
        job.transparent = m_exportTransparent;
        job.destination = std::move(destination);
        const bool pdf = job.format == ExportFormat::Pdf;
        if (pdf) {
            // The document stays private until its page index and every page have been written.
            job.fd = createTemporaryDocument(m_activity->internalDataPath);
            if (job.fd < 0) {
                finishPageExport(u"Could not create the PDF. Check available storage.");
                return;
            }
            job.pdf = std::make_unique<PdfWriter>(job.fd);
        }
        m_score.setLayoutMode(LayoutMode::PAGE);
        const size_t pages = m_score.pageCount();
        if (!pages) {
            finishPageExport(u"No pages to export");
            return;
        }
        const bool all = pdf ? m_exportPdfAllPages : m_exportImagesAllPages;
        job.first = all ? 0 : std::min(m_page, pages - 1);
        job.next = job.first;
        job.end = all ? pages : job.first + 1;
        m_notice.clear();
    }

    void finishPageExport(const String& message, bool saved = false)
    {
        if (m_pageExport) {
            if (!saved) {
                discardOutput(m_pageExport->destination);
            }
            m_score.setLayoutMode(m_pageExport->previousLayout);
            m_page = m_pageExport->previousPage;
            m_pageExport.reset();
        }
        m_notice = message;
    }

    void advancePageExport()
    {
        if (m_paused || !m_pageExport) {
            return;
        }
        auto& job = *m_pageExport;
        const auto& option = exportOptions[static_cast<size_t>(job.format)];
        bool saved = false;
        try {
            if (job.pdf) {
                const auto vector = renderPdfPage(m_score, job.next);
                RasterPage image;
                if (vector.needsRaster) {
                    image = ScorePageCache::capturePrintedPage(m_provider, m_score, job.next, 300, false);
                }
                saved = job.pdf->addPage(m_score.pageSize(job.next), vector, vector.needsRaster ? &image : nullptr);
            } else {
                const bool svg = job.format == ExportFormat::Svg;
                const auto contents = svg ? renderSvgPage(m_score, job.next, job.transparent)
                                      : encodePng(ScorePageCache::capturePrintedPage(m_provider, m_score, job.next, job.dpi,
                                                                                   job.transparent), job.dpi);
                const std::string name = "MuseScore page " + std::to_string(job.next + 1) + (svg ? ".svg" : ".png");
                saved = saveDocument(m_activity, job.destination, contents, option.mimeType, name.c_str());
            }
            if (saved && ++job.next == job.end) {
                if (job.pdf) {
                    saved = job.pdf->finish() && copyDocument(m_activity->env, m_activity->clazz, job.destination, job.fd);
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
        if (!saved) {
            finishPageExport(u"Could not export the page. Check available storage or use 150 dpi for PNG.");
        }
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
        const double width = std::min(screen.width() - 24., 360.);
        const RectF panel((screen.width() - width) / 2., (screen.height() - 112.) / 2., width, 112.);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 14., panel.top() + 8., panel.width() - 28., 31.), u"Export pages", 18, Color("#111132"));
        const auto progress = String(u"%1 of %2 pages").arg(job.next - job.first, job.end - job.first);
        label(painter, RectF(panel.left() + 14., panel.top() + 41., panel.width() - 28., 24.), progress, 13, Color("#111132"));
        button(painter, RectF(panel.right() - 88., panel.bottom() - 41., 75., 30.), u"Cancel", Action::PageExportCancel);
        if (!m_paused) {
            requestFrame();
        }
    }

    void resetDocumentView(bool home)
    {
        m_catalog.close();
        m_projectMetadata.reset();
        m_layoutDialog.reset();
        m_partsOpen = false;
        m_windowOverview = false;
        m_timeline.reset();
        m_timelineAnchor.reset();
        m_partTabScroll = 0.;
        m_home = home;
        m_page = 0;
        m_pan = {};
        m_zoom = 1.;
        m_followInput = false;
        m_notice.clear();
        m_mixerFirst = 0;
        m_mixerTracks.clear();
        m_mixerSettings.clear();
        updateMixerScore(m_mixerOpen ? m_score.playbackEvents() : nullptr);
        m_instrumentIndex = 0;
        m_instrumentScroll = 0.;
    }

    void openDocument(Action action)
    {
        if (!m_initError) {
            return;
        }
        stopAudio();
        if (action == Action::CloseScore) {
            m_score.closeScore();
            m_recentId.clear();
            m_libraryId.clear();
            m_error.clear();
            m_homeScreen.show(HomeScreen::Tab::Recent);
            resetDocumentView(true);
            return;
        }
        Ret opened;
        const bool externalFile = action == Action::OpenScore || action == Action::DownloadScore;
        if (action == Action::RecentScore || action == Action::LibraryScore || externalFile) {
            if (!m_recentDocument) {
                return;
            }
            auto document = std::move(*m_recentDocument);
            m_recentDocument.reset();
            opened = m_score.openSharedScore(document.contents);
            if (opened && externalFile) {
                m_libraryId.clear();
                m_recentId = m_recentScores.remember(document.contents, m_score.title(), document.entry.id);
            } else if (opened && action == Action::LibraryScore) {
                m_libraryId = document.entry.id;
                m_scoreLibrary.touch(document.entry);
                m_recentId = m_recentScores.remember(document.contents, m_score.title(),
                                                      RecentScores::importedId("library:" + m_libraryId));
            } else if (opened) {
                m_libraryId.clear();
                m_recentId = document.entry.id;
                if (!m_recentScores.touch(document.entry)) {
                    m_recentScores.remember(document.contents, m_score.title(), m_recentId);
                }
            }
        } else if (action == Action::CatalogDone) {
            opened = m_catalog.usingTemplate() ? m_score.newScoreFromTemplate(m_catalog.selectedTemplate(), m_catalog.metadata())
                     : m_score.newScoreFromInstruments(m_catalog.instruments(), m_catalog.settings(), m_catalog.metadata());
        } else {
            opened = action == Action::Example ? m_score.openExample()
                     : m_score.newScore(action == Action::NewPiano ? ScoreTemplate::Piano : ScoreTemplate::TrebleClef);
        }
        report(opened);
        if (opened) {
            if (action != Action::RecentScore && action != Action::LibraryScore && !externalFile) {
                m_recentId.clear();
                m_libraryId.clear();
            }
            resetDocumentView(false);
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
        if (extend || rangeMode || cell->part) {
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
        double zoom = preset / 100.;
        if (preset <= 0) {
            const auto paper = m_score.paperSize();
            const double scale = basePageScale();
            if (scale <= 0. || paper.width() <= 0. || paper.height() <= 0.) {
                return;
            }
            zoom = (m_canvas.width() - 2. * pageMargin) / (paper.width() * scale);
            if (preset < 0) {
                zoom = std::min(zoom, (m_canvas.height() - 2. * pageMargin) / (paper.height() * scale));
            }
        }
        setZoom(zoom, m_canvas.center());
    }

    void renderDownloadList(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(460., screen.width() - 16.);
        const double height = std::min(348., screen.height() - 16.);
        const RectF panel(screen.center().x() - width / 2., screen.center().y() - height / 2. + sheetOffset(Action::DownloadListClose), width, height);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 9., panel.top(), width - 18., 29.), u"Downloads / MuseScore", 16, Color("#111132"));
        constexpr double rowHeight = 31.;
        const auto count = m_downloads.size();
        const auto rows = static_cast<size_t>(std::max(1., std::floor((height - 103.) / rowHeight)));
        const size_t lastPage = count ? (count - 1) / rows : 0;
        m_downloadPage = std::min(m_downloadPage, lastPage);
        const size_t first = m_downloadPage * rows;
        if (!count) {
            label(painter, RectF(panel.left() + 9., panel.top() + 34., width - 18., 28.),
                  u"No scores saved by this app in Downloads.", 13, Color("#111132"));
        }
        for (size_t index = first; index < std::min(first + rows, count); ++index) {
            const RectF row(panel.left() + 6., panel.top() + 31. + (index - first) * rowHeight, width - 12., rowHeight);
            painter.save();
            painter.setClipRect(row);
            button(painter, row, m_downloads[index].title, Action::DownloadScore, false, static_cast<int>(index), true, true);
            painter.restore();
        }
        const double y = panel.bottom() - 36.;
        if (lastPage) {
            button(painter, RectF(panel.left() + 7., y, 77., 30.), u"Previous", Action::OpenDownloads, -1, false, m_downloadPage > 0);
            button(painter, RectF(panel.left() + 89., y, 77., 30.), u"Next", Action::OpenDownloads, 1, false, m_downloadPage < lastPage);
        }
        button(painter, RectF(panel.right() - 85., y, 78., 30.), u"Cancel", Action::DownloadListClose);
        addSheetHandle(painter, panel, Action::DownloadListClose);
    }

    void renderLibraryRemoval(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(378., screen.width() - 16.);
        const RectF panel(screen.center().x() - width / 2., screen.center().y() - 66., width, 132.);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, panel.adjusted(11., 4., -10., -94.), u"Remove this Library copy?", 17, Color("#111132"));
        label(painter, panel.adjusted(11., 41., -10., -58.), m_score.title(), 13, Color("#111132"));
        button(painter, RectF(panel.left() + 8., panel.bottom() - 39., 80., 31.), u"Cancel", Action::LibraryRemove);
        button(painter, RectF(panel.right() - 100., panel.bottom() - 39., 92., 31.), u"Remove", Action::LibraryConfirmRemove);
    }

    void renderPluginManager(Painter& painter, const RectF& screen)
    {
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, Action::BlockInput });
        const double width = std::min(382., screen.width() - 16.);
        const RectF panel(screen.center().x() - width / 2., screen.center().y() - 73. + sheetOffset(Action::PluginManager), width, 146.);
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, panel.adjusted(11., 4., -9., -112.), u"Built-in extensions", 17, Color("#111132"));
        button(painter, panel.adjusted(8., 39., -8., -74.), m_colorNotesEnabled ? u"✓  Color Notes" : u"Color Notes",
               Action::PluginToggleColorNotes, m_colorNotesEnabled, 0, true, true);
        label(painter, panel.adjusted(11., 75., -9., -47.), u"Color the notes by pitch.", 13, Color("#111132"));
        button(painter, RectF(panel.right() - 86., panel.bottom() - 36., 78., 29.), u"Done", Action::PluginManager, true);
        addSheetHandle(painter, panel, Action::PluginManager);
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
        const auto panel = viewSheetBounds(screen, close, SizeF(416., 345.), minimum);
        const double width = panel.width(), height = panel.height();
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 11., panel.top() + 11., width - 22., 29.), u"Workspaces", 17, Color("#111132"));
        constexpr double rowHeight = 32.;
        const auto count = m_workspaces.entries().size();
        const auto rows = static_cast<size_t>(std::max(1., std::floor((height - 112.) / rowHeight)));
        const size_t lastPage = (count - 1) / rows;
        m_workspacePage = std::min(m_workspacePage, lastPage);
        const size_t first = m_workspacePage * rows;
        for (size_t index = first; index < std::min(first + rows, count); ++index) {
            button(painter, RectF(panel.left() + 8., panel.top() + 41. + (index - first) * rowHeight, width - 16., rowHeight),
                   String::fromUtf8(m_workspaces.entries()[index].name), Action::Workspace,
                   index == m_workspaces.active(), static_cast<int>(index), true, true);
        }
        if (lastPage) {
            const double y = panel.bottom() - 68.;
            button(painter, RectF(panel.left() + 7., y, 78., 28.), u"Previous", Action::WorkspaceList, -1, false, m_workspacePage > 0);
            button(painter, RectF(panel.right() - 85., y, 78., 28.), u"Next", Action::WorkspaceList, 1, false, m_workspacePage < lastPage);
        }
        const double cell = (width - 42.) / 3.;
        const double y = panel.bottom() - 35.;
        button(painter, RectF(panel.left() + 7., y, cell, 29.), u"New…", Action::WorkspaceNew,
               false, 0, count < WorkspaceLayouts::maxCount);
        button(painter, RectF(panel.left() + 14. + cell, y, cell, 29.), u"Rename…", Action::WorkspaceRename,
               false, 0, m_workspaces.active() >= WorkspaceLayouts::builtInCount);
        button(painter, RectF(panel.right() - 21. - cell, y, cell, 29.), u"Close", Action::WorkspaceListClose);
        addViewSheetControls(painter, screen, panel, close, minimum);
    }

    void openTextEntry(TextPurpose purpose, const String& initial)
    {
        m_textPurpose = purpose;
        m_textEntry.open(initial, purpose == TextPurpose::Layout ? 1024 : purpose == TextPurpose::Metadata ? 256 : 48);
        m_textError.clear();
        showAndroidKeyboard();
    }

    void showAndroidKeyboard()
    {
        auto* env = m_activity->env;
        const JniFrame frame(env);
        const auto type = frame.ready() ? env->GetObjectClass(m_activity->clazz) : nullptr;
        const auto begin = type ? env->GetMethodID(type, "beginTextInput", "(JLjava/lang/String;I)Z") : nullptr;
        if (!begin) {
            return;
        }
        const auto value = m_textEntry.value().toStdU16String();
        const auto initial = env->NewString(reinterpret_cast<const jchar*>(value.data()), static_cast<jsize>(value.size()));
        if (initial) {
            if (!m_imeActive) {
                ++m_textSession;
            }
            const bool focused = env->CallBooleanMethod(m_activity->clazz, begin, m_textSession, initial,
                                                        static_cast<jint>(m_textEntry.limit()));
            m_imeActive = focused && !env->ExceptionCheck();
        }
    }

    void closeAndroidKeyboard()
    {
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
        closeAndroidKeyboard();
    }

    void confirmTextEntry()
    {
        const auto value = m_textEntry.value().trimmed();
        switch (m_textPurpose) {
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
            m_editPage = 0;
            break;
        case TextPurpose::SearchLibrary:
            m_homeScreen.setLibraryQuery(value);
            break;
        case TextPurpose::Metadata: {
            auto& metadata = m_projectMetadata ? *m_projectMetadata : m_catalog.metadata();
            metadata.*(scoreMetadataFields[m_metadataField].value) = m_textEntry.value();
            break;
        }
        case TextPurpose::Layout:
            if (m_layoutDialog && !m_layoutDialog->setTextValue(m_layoutTextField, m_textEntry.value(), m_score)) {
                m_textError = u"Check the value and try again";
                return;
            }
            break;
        case TextPurpose::None: break;
        }
        closeTextEntry();
    }

    WorkspaceLayout workspaceLayout() const
    {
        return { m_dock, m_properties, m_mixerOpen, m_timelineOpen, m_docksSwapped, m_noteToolbarVisible,
                 m_leftDockFraction, m_rightDockFraction, m_toolbarItems, m_sidebarFloat, m_propertiesFloat,
                 m_transportOpen, m_noteToolbarHeight, m_preferredBottomHeights };
    }

    void applyWorkspace(const WorkspaceLayout& layout)
    {
        m_dock = layout.dock;
        m_properties = layout.properties;
        m_mixerOpen = layout.mixer;
        m_timelineOpen = layout.timeline;
        m_docksSwapped = layout.swapped;
        m_noteToolbarVisible = layout.noteToolbar;
        m_toolbarItems = layout.toolbarItems;
        m_leftDockFraction = layout.sidebarFraction;
        m_rightDockFraction = layout.propertiesFraction;
        m_sidebarFloat = layout.sidebarFloat;
        m_propertiesFloat = layout.propertiesFloat;
        m_transportOpen = layout.playback;
        m_noteToolbarHeight = layout.noteToolbarHeight;
        m_preferredBottomHeights = layout.bottomHeights;
        m_toolbarScroll = m_paletteScroll = m_instrumentScroll = 0.;
        m_timeline.reset();
        m_timelineAnchor.reset();
        if (m_dock == Dock::Pages) {
            m_pageNavigator.reveal(m_page);
        }
        if (m_mixerOpen && m_score.pageCount()) {
            updateMixerScore(m_score.playbackEvents());
        }
    }

    void saveWorkspace()
    {
        m_workspaces.remember(workspaceLayout());
        if (!m_workspaces.save()) {
            m_notice = u"Could not save the workspace";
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
        return !env->ExceptionCheck() && result > 0 && size_t(result) <= std::size(scoreClipboardTypes) ? result : 0;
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

    void renderEditPanel(Painter& painter, const RectF& screen)
    {
        std::vector<EditPanelRow> rows;
        String title;
        switch (*m_editPanel) {
        case EditPanel::Context:
            title = u"Selection Actions";
            rows = {
                { u"Single selection", Action::SelectMode, int(SelectionMode::Single), m_selectionMode == SelectionMode::Single },
                { u"Add or remove items", Action::SelectMode, int(SelectionMode::Add), m_selectionMode == SelectionMode::Add },
                { u"Range of measures and staves", Action::SelectMode, int(SelectionMode::Range), m_selectionMode == SelectionMode::Range },
                { u"Select All", Action::SelectAll },
                { u"Select Section", Action::SelectSection, 0, false, m_score.canSelectSection() },
                { u"Select Similar", Action::SelectSimilar, 0, false, m_score.hasSelection() },
                { u"Select Similar on This Staff", Action::SelectSimilar, 1, false, m_score.hasSelection() },
                { u"Selection Filter…", Action::EditPanel, int(EditPanel::Filter) },
                { u"Cut", Action::Cut, 0, false, m_score.hasSelection() },
                { u"Copy", Action::Copy, 0, false, m_score.hasSelection() },
                { u"Paste", Action::Paste, 0, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Paste at Half Duration", Action::Paste, -1, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Paste at Double Duration", Action::Paste, 1, false, m_score.hasSelection() && canPasteClipboard() },
                { u"Delete", Action::Delete, 0, false, m_score.hasSelection() },
                { u"Clear Selection", Action::ClearSelection, 0, false, m_score.hasSelection() },
            };
            break;
        case EditPanel::Filter: {
            title = u"Selection Filter";
            const auto filters = m_score.selectionFilters();
            for (size_t index = 0; index < filters.size(); ++index) {
                rows.push_back({ filters[index].label, Action::SelectionFilterToggle, int(index), filters[index].included });
            }
            break;
        }
        case EditPanel::Rehearsal:
            title = u"Go to Rehearsal Mark";
            for (const auto& item : m_score.rehearsalLocations()) {
                if (m_rehearsalQuery.empty() || item.label.contains(m_rehearsalQuery, CaseInsensitive)) {
                    rows.push_back({ item.label + u"  ·  " + String::number(item.number), Action::RehearsalJump, int(item.measure) });
                }
            }
            break;
        case EditPanel::History:
            title = u"Undo History";
            break;
        case EditPanel::Shortcuts:
            title = m_shortcutError && m_shortcutCapture ? String(u"Choose an unused Ctrl shortcut")
                    : m_shortcutCapture ? String(u"Press Ctrl or Ctrl+Shift with a letter") : String(u"Keyboard Shortcuts");
            for (size_t index = 0; index < m_shortcuts.size(); ++index) {
                const auto& binding = m_shortcuts[index];
                rows.push_back({ String(binding.name) + u"  ·  " + keyChordLabel(binding.chord),
                                 Action::ShortcutPick, int(index), m_shortcutCapture == index });
            }
            break;
        }

        constexpr Action close = Action::EditPanelClose;
        const double width = std::min(430., screen.width() - 16.);
        const double height = std::min(365., screen.height() - 18.);
        const RectF panel(screen.center().x() - width / 2., screen.center().y() - height / 2. + sheetOffset(close), width, height);
        painter.fillRect(screen, Color(17, 17, 50, 85));
        m_buttons.clear();
        m_buttons.push_back({ screen, close });
        m_buttons.push_back({ panel, Action::BlockInput });
        painter.fillRect(panel, Color("#F5F5F6"));
        label(painter, RectF(panel.left() + 10., panel.top() + 13., width - 20., 26.), title, 16, Color("#111132"));

        constexpr double rowHeight = 29.;
        m_editList = panel.adjusted(8., 40., -8., -38.);
        const size_t perPage = std::max(1, static_cast<int>((height - 78.) / rowHeight));
        const bool history = *m_editPanel == EditPanel::History;
        const size_t count = history ? m_score.historySize() + 1 : rows.size();
        m_editPage = std::min(m_editPage, count ? (count - 1) / perPage : size_t(0));
        const size_t first = m_editPage * perPage;
        if (history) {
            for (size_t row = first; row < std::min(count, first + perPage); ++row) {
                const size_t index = count - row - 1;
                rows.push_back({ m_score.historyLabel(index), Action::HistoryJump, int(index), index == m_score.historyIndex() });
            }
        }
        if (!count) {
            label(painter, panel.adjusted(10., 42., -10., -42.), u"No rehearsal marks", 13, Color("#536073"), AlignCenter);
        }
        for (size_t index = first; index < std::min(count, first + perPage); ++index) {
            const auto& row = rows[history ? index - first : index];
            const RectF bounds(panel.left() + 8., panel.top() + 40. + rowHeight * (index - first), width - 16., rowHeight);
            button(painter, bounds, row.title, row.action, row.checked, row.argument, row.enabled, true);
        }
        const double y = panel.bottom() - 34.;
        button(painter, RectF(panel.left() + 7., y, 53., 29.), u"Prev", Action::EditPanelPage, false, -1, first > 0);
        button(painter, RectF(panel.left() + 63., y, 53., 29.), u"Next", Action::EditPanelPage, false, 1, first + perPage < count);
        if (*m_editPanel == EditPanel::Rehearsal) {
            button(painter, RectF(panel.right() - 150., y, 78., 29.), u"Find…", Action::RehearsalFind);
        } else if (*m_editPanel == EditPanel::Filter || *m_editPanel == EditPanel::Shortcuts) {
            button(painter, RectF(panel.right() - 134., y, 64., 29.), u"Reset",
                   *m_editPanel == EditPanel::Filter ? Action::SelectionFilterReset : Action::ShortcutReset);
        }
        button(painter, RectF(panel.right() - 65., y, 58., 29.), u"Done", close);
        addSheetHandle(painter, panel, close);
    }

    void navigateSelection(int direction, bool extend)
    {
        if (const auto location = m_score.moveSelection(direction, extend)) {
            const RectF focus(location->center.x() - 8., location->center.y() - 8., 16., 16.);
            revealCursor(location->page, focus);
            m_timelineAnchor.reset();
            requestFrame();
        }
    }

    void resetPartView()
    {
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
        m_mixerFirst = 0;
        if (m_mixerOpen) {
            updateMixerScore(m_score.playbackEvents());
        }
    }

    void finishDocumentDialog(bool save)
    {
        if (!m_pendingDocument) {
            return;
        }
        if (save) {
            chooseSaveLocation(FileRequest::SaveBeforeSwitch);
            return;
        }
        const Action pending = *m_pendingDocument;
        m_pendingDocument.reset();
        openDocument(pending);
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
            m_menuFocus.reset();
            m_menuScroll = 0.;
            requestFrame();
            return;
        }
        m_menu = Menu::None;
        if (m_editPanel == EditPanel::Context && action != Action::EditPanelPage) {
            m_editPanel.reset();
        }
        switch (action) {
        case Action::Menu: break;
        case Action::Home: case Action::HomeRecent: case Action::HomeHelp: case Action::HomeLibrary:
            stopAudio();
            m_home = true;
            m_homeScreen.show(action == Action::HomeHelp ? HomeScreen::Tab::Help
                              : action == Action::HomeLibrary ? HomeScreen::Tab::Library : HomeScreen::Tab::Recent);
            m_recentScores.refresh();
            m_scoreLibrary.refresh();
            break;
        case Action::LibrarySearch: openTextEntry(TextPurpose::SearchLibrary, m_homeScreen.libraryQuery()); break;
        case Action::ProjectProperties:
            if (m_score.pageCount()) {
                m_projectMetadata = m_score.metadata();
            }
            break;
        case Action::ProjectPropertiesSave:
            if (m_projectMetadata) {
                if (*m_projectMetadata != m_score.metadata() && !m_score.setMetadata(*m_projectMetadata)) {
                    m_notice = u"Could not edit project properties";
                }
                m_projectMetadata.reset();
            }
            break;
        case Action::ProjectPropertiesCancel: m_projectMetadata.reset(); break;
        case Action::LayoutDialog: {
            const auto kind = static_cast<LayoutDialogKind>(argument);
            if (!m_score.canChangeLayout() || (kind == LayoutDialogKind::Measure && !m_score.measureSettings())
                || (kind == LayoutDialogKind::Staff && !m_score.staffSettings()) || (kind == LayoutDialogKind::Harp && !m_score.harpPedals())
                || (kind == LayoutDialogKind::Strings && !m_score.stringTuningSettings())
                || (kind == LayoutDialogKind::Drums && !m_score.drumset())
                || (kind == LayoutDialogKind::Capo && !m_score.capoSettings())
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
                if (m_layoutDialog->apply(m_score)) {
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
                const auto& metadata = m_projectMetadata ? *m_projectMetadata : m_catalog.metadata();
                m_metadataField = static_cast<size_t>(argument);
                openTextEntry(TextPurpose::Metadata, metadata.*(scoreMetadataFields[m_metadataField].value));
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
        case Action::PluginManager: m_pluginManagerOpen = !m_pluginManagerOpen; break;
        case Action::PluginToggleColorNotes: toggleColorNotes(); break;
        case Action::PluginColorNotes:
            if (m_colorNotesEnabled) {
                stopAudio();
                m_notice = m_score.colorNotesByPitch() ? String() : String(u"No notes to color");
            }
            break;
        case Action::Handbook:
            if (!openHandbook(m_activity)) {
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
            m_timelineAnchor.reset();
            break;
        case Action::EditPanel:
            if (argument >= int(EditPanel::Context) && argument <= int(EditPanel::Shortcuts)) {
                m_editPanel = static_cast<EditPanel>(argument);
                m_editPage = 0;
                m_rehearsalQuery.clear();
                m_shortcutCapture.reset();
            }
            break;
        case Action::EditPanelClose: m_editPanel.reset(); m_shortcutCapture.reset(); break;
        case Action::EditPanelPage:
            if (argument > 0) {
                ++m_editPage;
            } else if (m_editPage > 0) {
                --m_editPage;
            }
            break;
        case Action::SelectMode:
            if (argument >= int(SelectionMode::Single) && argument <= int(SelectionMode::Range)) {
                m_selectionMode = static_cast<SelectionMode>(argument);
                m_score.endNoteInput();
                if (m_selectionMode == SelectionMode::Range) {
                    m_score.clearSelection();
                }
                m_notice = m_selectionMode == SelectionMode::Range ? String(u"Tap the first and last measures")
                           : m_selectionMode == SelectionMode::Add ? String(u"Tap items to add or remove them") : String();
                m_timelineAnchor.reset();
            }
            break;
        case Action::SelectSimilar:
            m_notice = m_score.selectSimilar(argument != 0) ? String() : String(u"Select one item first");
            break;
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
                m_notice = u"Lyrics copied to Android clipboard";
            } else {
                m_notice = u"Could not copy lyrics";
            }
            break;
        }
        case Action::Paste:
            stopAudio();
            m_notice = readSystemClipboard() && m_score.pasteSelection(argument)
                       ? String() : String(u"Could not paste at the selected position");
            followInput();
            break;
        case Action::NewScore:
            if (m_initError) {
                m_catalog.open(CatalogPicker::Mode::NewScore);
            }
            break;
        case Action::Score: if (m_score.pageCount()) { m_home = false; } break;
        case Action::Preferences:
            if (!m_preferencesOpen) {
                m_preferencesOpen = true;
                m_preferencesDensity = m_density;
                m_originalPreferences = m_preferences;
                m_preferencesTab = PreferencesTab::Appearance;
            }
            break;
        case Action::PreferencesPage: m_preferencesTab = static_cast<PreferencesTab>(argument); break;
        case Action::PreferencesDone: finishPreferences(true); break;
        case Action::PreferencesCancel: finishPreferences(false); break;
        case Action::PreferencesReset:
            setInterfaceScale(defaultInterfaceScale);
            m_preferences.windowGestures = true;
            break;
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
        case Action::WindowSidebar:
            if (m_dock == Dock::Hidden) {
                m_dock = m_lastSidebar;
            } else {
                m_lastSidebar = m_dock;
                m_dock = Dock::Hidden;
            }
            break;
        case Action::Parts:
            m_partsOpen = m_score.pageCount() > 0;
            m_partScroll = 0.;
            break;
        case Action::PartsClose: m_partsOpen = false; break;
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
        case Action::PartRemove: {
            stopAudio();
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
            if (m_score.activePart()) {
                stopAudio();
                requestFile(FileRequest::Part, DocumentPicker::Create, scoreMime, u"MuseScore part.mscz");
            }
            break;
        case Action::Palettes: m_dock = m_dock == Dock::Palettes ? Dock::Hidden : Dock::Palettes; break;
        case Action::Pages:
            m_dock = m_dock == Dock::Pages ? Dock::Hidden : Dock::Pages;
            if (m_dock == Dock::Pages) {
                m_pageNavigator.reveal(m_page);
            }
            break;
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
            stopAudio();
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
                stopAudio();
                if (m_score.addInstruments(m_catalog.instruments())) {
                    m_catalog.close();
                    if (m_mixerOpen) {
                        updateMixerScore(m_score.playbackEvents());
                    }
                }
                break;
            }
            [[fallthrough]];
        case Action::NewTreble: case Action::NewPiano: case Action::Example: case Action::CloseScore:
            if (action == Action::CloseScore && !m_score.pageCount()) {
                break;
            }
            if (m_score.hasUnsavedChanges()) {
                m_pendingDocument = action;
            } else {
                openDocument(action);
            }
            break;
        case Action::OpenScore:
            if (m_initError) {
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
            auto contents = readDownloadedScore(m_activity, row.id, origin);
            m_downloadListOpen = false;
            if (contents.empty()) {
                m_notice = u"Could not read the downloaded score";
                break;
            }
            m_recentDocument = RecentDocument { { std::move(origin), row.title }, std::move(contents) };
            if (m_score.hasUnsavedChanges()) {
                m_pendingDocument = action;
            } else {
                openDocument(action);
            }
            break;
        }
        case Action::RecentScore: case Action::LibraryScore: {
            auto& collection = action == Action::LibraryScore ? m_scoreLibrary : m_recentScores;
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
            if (m_score.hasUnsavedChanges()) {
                m_pendingDocument = action;
            } else {
                openDocument(action);
            }
            break;
        }
        case Action::ConfirmSave: finishDocumentDialog(true); break;
        case Action::Discard: finishDocumentDialog(false); break;
        case Action::Cancel:
            m_pendingDocument.reset();
            m_recentDocument.reset();
            break;
        case Action::PlaybackControls: m_transportOpen = !m_transportOpen; break;
        case Action::PlaybackFollow: m_followPlayback = !m_followPlayback; break;
        case Action::PlaybackStop: stopAudio(); break;
        case Action::PlayFromSelection:
            if (m_score.playbackEvents()) {
                prepareAudio(m_score.selectionPlaybackSeconds().value_or(0.));
            }
            break;
        case Action::Play:
            if (m_audio.active()) {
                m_audio.setPaused(m_audio.playing());
            } else {
                prepareAudio(m_cuedPlayback == m_score.playbackEvents() ? m_cuedPosition.value_or(0.) : 0.);
            }
            break;
        case Action::SoundDownload: downloadSounds(); break;
        case Action::SoundCancel: closeSoundDialog(); break;
        case Action::ViewModeMenu: m_viewModeMenu = !m_viewModeMenu && m_score.pageCount() > 0; break;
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
        case Action::Shrink: setZoom(m_zoom / 1.25, m_canvas.center()); break;
        case Action::Enlarge: setZoom(m_zoom * 1.25, m_canvas.center()); break;
        case Action::Fit: m_zoom = 1.; m_pan = {}; break;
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
            m_sidebarFloat.visible = !m_sidebarFloat.visible;
            if (m_dock == Dock::Hidden) {
                m_dock = Dock::Palettes;
            }
            break;
        case Action::FloatProperties: m_propertiesFloat.visible = !m_propertiesFloat.visible; break;
        case Action::ResetWorkspace:
            applyWorkspace(defaultWorkspace(m_workspaces.active() == static_cast<size_t>(WorkspaceProfile::Review)
                                            ? WorkspaceProfile::Review : WorkspaceProfile::Editing));
            break;
        case Action::SwapDocks: m_docksSwapped = !m_docksSwapped; break;
        case Action::ShowNoteToolbar: m_noteToolbarVisible = !m_noteToolbarVisible; break;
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
        case Action::ShowInvisible: m_score.toggleShowInvisible(); break;
        case Action::ShowUnprintable: m_score.toggleShowUnprintable(); break;
        case Action::Timeline:
            m_timelineOpen = m_score.pageCount() > 0 && !m_timelineOpen;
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
        case Action::Save: chooseSaveLocation(FileRequest::Save); break;
        case Action::SaveCopy: chooseSaveLocation(FileRequest::SaveCopy); break;
        case Action::Export: m_exportOpen = m_score.pageCount() > 0; break;
        case Action::ExportFormat:
            if (static_cast<size_t>(argument) < std::size(exportOptions)) {
                m_exportFormat = static_cast<ExportFormat>(argument);
            }
            break;
        case Action::ExportRepeats: m_expandMidiRepeats = !m_expandMidiRepeats; break;
        case Action::ExportPageScope:
            if (m_exportFormat == ExportFormat::Pdf) {
                m_exportPdfAllPages = !m_exportPdfAllPages;
            } else {
                m_exportImagesAllPages = !m_exportImagesAllPages;
            }
            break;
        case Action::ExportDpi: m_exportDpi = m_exportDpi == 300 ? 150 : 300; break;
        case Action::ExportTransparency: m_exportTransparent = !m_exportTransparent; break;
        case Action::ExportSubmit: chooseExportDestination(); break;
        case Action::ExportCancel: m_exportOpen = false; break;
        case Action::PageExportCancel: finishPageExport(u"Page export cancelled"); break;
        case Action::AudioExportCancel:
            if (m_audioExport) {
                m_audioExport->cancelled = true;
            }
            break;
        case Action::NoteInput: {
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
        case Action::Pad:
            stopAudio();
            m_score.padNote(static_cast<Pad>(argument));
            followInput();
            break;
        case Action::Accidental: stopAudio(); m_score.applyAccidental(static_cast<AccidentalType>(argument)); break;
        case Action::Articulation: stopAudio(); m_score.applyArticulation(static_cast<SymId>(argument)); break;
        case Action::Tremolo: stopAudio(); m_score.applySingleTremolo(static_cast<TremoloType>(argument)); break;
        case Action::Voice: stopAudio(); m_score.changeVoice(static_cast<size_t>(argument)); followInput(); break;
        case Action::Tie: stopAudio(); m_score.addTie(); followInput(); break;
        case Action::Slur: stopAudio(); m_score.addSlur(); break;
        case Action::Triplet: stopAudio(); m_score.addTriplet(); followInput(); break;
        case Action::Flip: m_score.flipSelection(); break;
        case Action::Delete: stopAudio(); m_score.deleteSelection(); followInput(); break;
        case Action::AppendMeasure: stopAudio(); m_score.appendMeasure(); break;
        case Action::Visibility: m_score.toggleVisibility(); break;
        case Action::MeasureStretch: m_score.changeMeasureStretch(argument); break;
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
        case Action::CatalogInstruments: case Action::CatalogTemplates: case Action::CatalogGroup:
        case Action::CatalogEntry: case Action::CatalogRemove: case Action::CatalogMeasures:
        case Action::CatalogSettings: case Action::CatalogBeats: case Action::CatalogBeatUnit:
        case Action::CatalogKey: case Action::CatalogPickup: case Action::CatalogTempo:
        case Action::CatalogCancel: case Action::CatalogDetails: case Action::CatalogDetailsBack: case Action::BlockInput: break;
        }
        switch (action) {
        case Action::Workspace: case Action::ResetWorkspace: case Action::SwapDocks: case Action::ShowNoteToolbar:
        case Action::FloatSidebar: case Action::FloatProperties:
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
            { m_textPurpose != TextPurpose::None, Action::TextCancel },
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
            { m_audioExport.has_value(), Action::AudioExportCancel },
            { m_pendingSounds.has_value(), Action::SoundCancel },
            { m_pendingDocument.has_value(), Action::Cancel },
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

    bool handleKey(AInputEvent* event)
    {
        if (m_filePicker) {
            return true;
        }
        const int key = AKeyEvent_getKeyCode(event);
        const int action = AKeyEvent_getAction(event);
        if (action != AKEY_EVENT_ACTION_DOWN) {
            return key == AKEYCODE_BACK && action == AKEY_EVENT_ACTION_UP && std::exchange(m_consumedBack, false);
        }
        if (key == AKEYCODE_BACK || key == AKEYCODE_ESCAPE) {
            if (key == AKEYCODE_BACK && AKeyEvent_getRepeatCount(event) > 0) {
                return m_consumedBack;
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
                } else if (m_score.hasUnsavedChanges()) {
                    activate(Action::CloseScore);
                } else {
                    m_consumedBack = false;
                }
                return m_consumedBack;
            }
            const bool editing = m_score.inputState() && m_score.inputState()->noteEntryMode();
            m_score.endNoteInput();
            if (!editing && !m_audio.playing()) {
                m_score.clearSelection();
            }
            stopAudio();
            requestFrame();
            return true;
        }
        if (m_editPanel && m_textPurpose == TextPurpose::None) {
            if (m_shortcutCapture) {
                if (key >= AKEYCODE_A && key <= AKEYCODE_Z) {
                    auto updated = m_shortcuts;
                    const bool assigned = assignEditorShortcut(updated, *m_shortcutCapture, { key, AKeyEvent_getMetaState(event) & editorModifierMask });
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
        if (m_preferencesOpen) {
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::PreferencesDone);
            } else if (m_preferencesTab == PreferencesTab::Appearance && (key == AKEYCODE_DPAD_LEFT || key == AKEYCODE_DPAD_RIGHT)) {
                const int step = key == AKEYCODE_DPAD_LEFT ? -interfaceScaleStep : interfaceScaleStep;
                setInterfaceScale(std::clamp(m_preferences.scale + step, minInterfaceScale, maxInterfaceScale));
            } else if (key == AKEYCODE_TAB) {
                activate(Action::PreferencesPage, static_cast<int>(m_preferencesTab == PreferencesTab::Appearance
                                                                   ? PreferencesTab::Windows : PreferencesTab::Appearance));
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
            if (key == AKEYCODE_ENTER || key == AKEYCODE_NUMPAD_ENTER) {
                activate(Action::TextConfirm);
            } else if (key == AKEYCODE_DEL || key == AKEYCODE_FORWARD_DEL) {
                activate(Action::TextErase);
            } else if (const auto character = unicodeKey(m_activity, event)) {
                activate(Action::TextCharacter, static_cast<int>(character));
            }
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
        if (m_pluginManagerOpen) {
            if (key == AKEYCODE_ENTER) {
                activate(Action::PluginManager);
            } else if (key == AKEYCODE_SPACE) {
                activate(Action::PluginToggleColorNotes);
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
                                      || (key == AKEYCODE_TAB && (AKeyEvent_getMetaState(event) & AMETA_SHIFT_ON));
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
        if (m_zoomOptions || m_viewModeMenu || m_pageExport || m_audioExport || m_libraryRemoving) {
            return true;
        }
        if (m_pendingSounds) {
            if (key == AKEYCODE_ENTER) {
                activate(Action::SoundDownload);
            }
            return true;
        }
        const int modifiers = AKeyEvent_getMetaState(event);
        const bool ctrl = (modifiers & AMETA_CTRL_ON) != 0;
        const bool shift = (modifiers & AMETA_SHIFT_ON) != 0;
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
        if (!m_home) {
            const KeyChord chord { key, modifiers & editorModifierMask };
            const auto mapped = std::find_if(m_shortcuts.begin(), m_shortcuts.end(), [&](const auto& binding) {
                return binding.chord == chord;
            });
            if (mapped != m_shortcuts.end()) {
                activate(mapped->action, mapped->argument);
                return true;
            }
            if ((key == AKEYCODE_F10 && shift) || key == AKEYCODE_MENU) {
                activate(Action::EditPanel, int(EditPanel::Context));
                return true;
            }
        }
        if (ctrl) {
            switch (key) {
            case AKEYCODE_N: activate(Action::NewScore); return true;
            case AKEYCODE_O: activate(Action::OpenScore); return true;
            case AKEYCODE_COMMA: activate(Action::Preferences); return true;
            case AKEYCODE_S: activate(Action::Save); return true;
            case AKEYCODE_SPACE: if (!m_home) { activate(Action::PlaybackStop); return true; } break;
            case AKEYCODE_W: activate(Action::CloseScore); return true;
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
        if (!shift && key >= AKEYCODE_A && key <= AKEYCODE_Z && m_score.enterDrumShortcut(static_cast<char16_t>(u'A' + key - AKEYCODE_A))) {
            stopAudio();
            followInput();
            requestFrame();
            return true;
        }
        if (key >= AKEYCODE_A && key <= AKEYCODE_G) {
            stopAudio();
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
        case AKEYCODE_F7: activate(Action::Instruments); return true;
        case AKEYCODE_I: activate(Action::AddInstruments); return true;
        case AKEYCODE_DPAD_LEFT: navigateSelection(-1, shift); return true;
        case AKEYCODE_DPAD_RIGHT: navigateSelection(1, shift); return true;
        case AKEYCODE_PAGE_UP: activate(Action::Previous); return true;
        case AKEYCODE_PAGE_DOWN: activate(Action::Next); return true;
        case AKEYCODE_PLUS: case AKEYCODE_EQUALS: activate(Action::Enlarge); return true;
        case AKEYCODE_MINUS: activate(Action::Shrink); return true;
        default: return false;
        }
    }

    bool handleMotion(AInputEvent* event)
    {
        if (m_filePicker) {
            return true;
        }
        const int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        const double density = m_preferencesOpen ? m_preferencesDensity : m_density;
        const PointF point(AMotionEvent_getX(event, 0) / density, AMotionEvent_getY(event, 0) / density);
        const auto count = AMotionEvent_getPointerCount(event);
        if (m_adjustInterfaceScale) {
            if (action == AMOTION_EVENT_ACTION_MOVE || action == AMOTION_EVENT_ACTION_UP) {
                setInterfaceScale(interfaceScaleAt(m_interfaceSlider, point.x()));
            }
            if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
                || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                m_adjustInterfaceScale = false;
            }
            return true;
        }
        if (handlePanelDrag(action, point) || handleViewSheetResize(action, point)) {
            return true;
        }
        if (m_sheetDrag) {
            const auto delta = point - m_pressed;
            if (action == AMOTION_EVENT_ACTION_MOVE) {
                m_sheetDrag->displacement = isWindowSwipe(delta, SwipeDirection::Down, 4.) ? std::min(delta.y(), 150.) : 0.;
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL
                       || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                const auto close = m_sheetDrag->close;
                m_sheetDrag.reset();
                if (action == AMOTION_EVENT_ACTION_UP && (isWindowSwipe(delta, SwipeDirection::Down)
                                                         || std::hypot(delta.x(), delta.y()) < 6.)) {
                    activate(close);
                } else {
                    requestFrame();
                }
            }
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_SCROLL) {
            if (m_editPanel && dismissAction() == Action::EditPanelClose) {
                const auto wheel = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
                if (wheel != 0.) {
                    activate(Action::EditPanelPage, wheel < 0. ? 1 : -1);
                }
                return true;
            }
            if (m_preferencesOpen || m_windowOverview) {
                scrollWindowOverview(point, -AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0) * 38.);
                return true;
            }
            if (m_exportOpen || m_pageExport || m_audioExport || m_viewModeMenu || m_measureEntry || m_zoomOptions || m_workspaceListOpen
                || m_pluginManagerOpen || m_libraryRemoving || m_downloadListOpen
                || m_textPurpose != TextPurpose::None || m_projectMetadata || m_layoutDialog) {
                return true;
            }
            const double wheel = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
            if (m_toolbarOptions) {
                if (m_toolbarOptionsViewport.contains(point)) {
                    m_toolbarOptionsScroll -= wheel * 34.;
                }
            } else if (m_menu != Menu::None) {
                if (m_menuViewport.contains(point)) {
                    m_menuScroll -= wheel * editorMenuRowHeight;
                    m_menuFocus.reset();
                }
            } else if (m_pendingSounds) {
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
            } else if (m_home && m_menu == Menu::None) {
                m_homeScreen.scroll(point, -wheel * 38.);
            } else if (m_timelineViewport.isValid() && m_timelineViewport.contains(point)) {
                const double horizontal = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
                const bool shift = (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON) != 0;
                m_timeline.scroll(-(horizontal + (shift ? wheel : 0.)) * 38., shift ? 0. : -wheel * 28.);
            } else if (m_floatingPropertiesPanel.isValid() && m_floatingPropertiesPanel.contains(point)) {
                return true;
            } else if (m_dock == Dock::Pages && m_pageNavigator.contains(point)) {
                m_pageNavigator.scroll(-wheel * 54.);
            } else if (m_partTabs.contains(point)) {
                m_partTabScroll -= wheel * 90.;
            } else if (m_paletteViewport.contains(point)) {
                (m_dock == Dock::Instruments ? m_instrumentScroll : m_paletteScroll) -= wheel * 38.;
            } else if (m_noteToolbar.contains(point)) {
                m_toolbarScroll -= wheel * 38.;
            } else {
                const double horizontal = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
                const auto mode = m_score.layoutMode();
                if (mode == LayoutMode::LINE || mode == LayoutMode::HORIZONTAL_FIXED) {
                    m_pan += PointF((horizontal != 0. ? -horizontal : wheel) * 54., 0.);
                } else {
                    m_pan += PointF(horizontal * -54., wheel * 54.);
                }
            }
            requestFrame();
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_DOWN) {
            m_pressed = point;
            m_last = point;
            m_dragging = false;
            m_partTabDrag.reset();
            m_scoreDrag.reset();
            m_secondaryPointer = (AMotionEvent_getButtonState(event) & AMOTION_EVENT_BUTTON_SECONDARY) != 0;
            if (m_preferencesOpen && m_interfaceSlider.isValid() && m_interfaceSlider.padded(7.).contains(point)) {
                m_adjustInterfaceScale = true;
                setInterfaceScale(interfaceScaleAt(m_interfaceSlider, point.x()));
                return true;
            }
            const auto dismiss = dismissAction();
            if (beginViewSheetResize(point, dismiss)) {
                return true;
            }
            if (m_sheetHandle && m_sheetHandle->bounds.contains(point) && dismiss == m_sheetHandle->close) {
                m_sheetDrag = SheetDrag { m_sheetHandle->close };
                return true;
            }
            const bool clear = !dismiss;
            if (clear && !m_home && beginPanelDrag(point)) {
                return true;
            }
            if (clear && m_transportTrack.isValid() && m_transportTrack.contains(point)) {
                m_draggingSeek = true;
                previewSeek(point);
                requestFrame();
                return true;
            }
            const bool overProperties = m_floatingPropertiesPanel.isValid() && m_floatingPropertiesPanel.contains(point);
            const bool overSidebar = m_floatingSidebarPanel.isValid() && m_floatingSidebarPanel.contains(point);
            if (clear && beginFloatingDrag(point)) {
                return true;
            }
            if (clear && !overProperties && !overSidebar) {
                const auto fader = std::find_if(m_mixerFaders.begin(), m_mixerFaders.end(), [&](const MixerFader& entry) {
                    return entry.bounds.contains(point);
                });
                if (fader != m_mixerFaders.end()) {
                    m_activeFader = *fader;
                    setMixerVolume(*fader, point.y());
                    return true;
                }
            }
            m_scrollingNavigator = clear && !overProperties && m_dock == Dock::Pages && m_pageNavigator.contains(point);
            m_scrollingTimeline = clear && m_timelineViewport.isValid() && m_timelineViewport.contains(point);
            m_scrolling = clear && !overProperties && !overSidebar && m_canvas.contains(point);
            const bool entering = m_score.inputState() && m_score.inputState()->noteEntryMode();
            if (m_scrolling && !m_secondaryPointer && !entering && m_selectionMode == SelectionMode::Single
                && !(AMotionEvent_getMetaState(event) & (AMETA_SHIFT_ON | AMETA_CTRL_ON))) {
                beginScoreDrag(point);
            }
            m_scrollingHome = clear && m_home;
            m_scrollingToolbar = clear && m_noteToolbar.contains(point);
            m_scrollingPartTabs = clear && m_partTabs.contains(point);
            if (m_scrollingPartTabs && m_preferences.windowGestures) {
                const auto tab = std::find_if(m_buttons.rbegin(), m_buttons.rend(), [&](const EditorButton& entry) {
                    return entry.action == Action::PartOpen && entry.bounds.contains(point);
                });
                if (tab != m_buttons.rend()) {
                    m_partTabDrag = PartTabDrag { tab->argument };
                }
            }
            m_scrollingPalette = clear && !overProperties && m_paletteViewport.contains(point);
            return true;
        }
        if (m_scoreDrag) {
            if (action == AMOTION_EVENT_ACTION_MOVE && count == 1) {
                const PointF delta = point - m_pressed;
                if (std::hypot(delta.x(), delta.y()) >= 5. || m_dragging) {
                    m_dragging = true;
                    m_scoreDrag->delta = delta * (1. / pageScale());
                    requestFrame();
                }
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP) {
                const auto drag = *std::exchange(m_scoreDrag, std::nullopt);
                if (m_dragging) {
                    stopAudio();
                    m_score.dragSelection(m_page, drag.origin, (point - m_pressed) * (1. / pageScale()), drag.grip);
                    m_scrolling = false;
                    requestFrame();
                    return true;
                }
            } else if (action == AMOTION_EVENT_ACTION_CANCEL || action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                m_scoreDrag.reset();
                if (action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                    m_dragging = true;
                }
                requestFrame();
            }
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
        if (m_floatDragProperties) {
            if (action == AMOTION_EVENT_ACTION_MOVE) {
                moveFloatingDock(point);
                requestFrame();
            } else if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) {
                m_floatDragProperties.reset();
                saveWorkspace();
                requestFrame();
            }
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
            m_scrollingHome = false;
            m_scrollingToolbar = false;
            m_scrollingPartTabs = false;
            m_scrollingPalette = false;
            m_scrollingNavigator = false;
            m_scrollingTimeline = false;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && (m_preferencesOpen || m_windowOverview)) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 5.;
            if (m_dragging) {
                scrollWindowOverview(m_pressed, m_last.y() - point.y());
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_partTabDrag) {
            const auto delta = point - m_pressed;
            if (m_partTabDrag->axis == PartTabDrag::Axis::Undecided && std::hypot(delta.x(), delta.y()) > 8.) {
                m_partTabDrag->axis = isWindowSwipe(delta, SwipeDirection::Up, 8.) ? PartTabDrag::Axis::Close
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
        if (m_editPanel && m_textPurpose == TextPurpose::None && m_editList.contains(m_pressed)) {
            const auto delta = point - m_pressed;
            if (action == AMOTION_EVENT_ACTION_MOVE && std::abs(delta.y()) > 12.) {
                m_dragging = true;
                return true;
            }
            if (action == AMOTION_EVENT_ACTION_UP && m_dragging) {
                if (std::abs(delta.y()) > 35.) {
                    activate(Action::EditPanelPage, delta.y() < 0. ? 1 : -1);
                }
                return true;
            }
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_toolbarOptions) {
            m_dragging |= std::abs(point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_toolbarOptionsViewport.contains(m_pressed)) {
                m_toolbarOptionsScroll += m_last.y() - point.y();
                requestFrame();
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && m_menu != Menu::None) {
            m_dragging |= std::abs(point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_menuViewport.contains(m_pressed)) {
                m_menuScroll += m_last.y() - point.y();
                m_menuFocus.reset();
                requestFrame();
            }
            m_last = point;
            return true;
        }
        if (action == AMOTION_EVENT_ACTION_MOVE && (m_scrollingNavigator || m_scrollingTimeline)) {
            m_dragging |= std::hypot(point.x() - m_pressed.x(), point.y() - m_pressed.y()) > 4.;
            if (m_dragging) {
                if (m_scrollingNavigator) {
                    m_pageNavigator.scroll(m_last.y() - point.y());
                } else {
                    m_timeline.scroll(m_last.x() - point.x(), m_last.y() - point.y());
                }
                requestFrame();
            }
            m_last = point;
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
        if (action == AMOTION_EVENT_ACTION_MOVE && m_scrollingHome) {
            m_dragging |= std::abs(point.y() - m_pressed.y()) > 4.;
            if (m_dragging && m_homeScreen.scroll(m_pressed, m_last.y() - point.y())) {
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
            if (m_partTabDrag) {
                const auto drag = *m_partTabDrag;
                m_partTabDrag.reset();
                const bool canClose = drag.axis == PartTabDrag::Axis::Close || drag.axis == PartTabDrag::Axis::Undecided;
                if (canClose && isWindowSwipe(point - m_pressed, SwipeDirection::Up)) {
                    m_scrollingPartTabs = false;
                    activate(Action::PartTabClose, drag.index);
                    return true;
                }
                if (drag.offset != 0.) {
                    requestFrame();
                }
            }
            if (!m_dragging) {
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
                } else if (m_canvas.contains(point) && m_score.pageCount()) {
                    const double scale = pageScale();
                    const PointF local = (point - m_pageOffset) * (1. / scale);
                    const int modifiers = AMotionEvent_getMetaState(event);
                    const bool context = m_secondaryPointer || (m_scrolling &&
                        AMotionEvent_getEventTime(event) - AMotionEvent_getDownTime(event) >= 500000000);
                    if (context && m_scrolling) {
                        m_score.selectItem(m_page, local, 8. / scale, false, SelectionMode::Context);
                        activate(Action::EditPanel, int(EditPanel::Context));
                    } else if (const auto* input = m_score.inputState(); input && input->noteEntryMode()) {
                        stopAudio();
                        const bool addToChord = (AMotionEvent_getMetaState(event) & AMETA_SHIFT_ON) != 0;
                        if (m_score.putNote(m_page, local, addToChord)) {
                            followInput();
                        }
                    } else {
                        const auto mode = (modifiers & AMETA_SHIFT_ON) ? SelectionMode::Range
                                          : (modifiers & AMETA_CTRL_ON) ? SelectionMode::Add : m_selectionMode;
                        m_score.selectItem(m_page, local, 8. / scale, false, mode);
                        m_timelineAnchor.reset();
                    }
                    requestFrame();
                }
            }
            m_pinching = false;
            m_scrolling = false;
            m_scrollingHome = false;
            m_scrollingToolbar = false;
            m_scrollingPartTabs = false;
            m_scrollingPalette = false;
            m_scrollingNavigator = false;
            m_scrollingTimeline = false;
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
    HomeScreen m_homeScreen;
    RecentScores m_recentScores;
    RecentScores m_scoreLibrary;
    WorkspaceLayouts m_workspaces;
    const std::filesystem::path m_interfacePreferencesPath;
    const std::filesystem::path m_shortcutPath;
    EditorShortcuts m_shortcuts = defaultEditorShortcuts;
    std::optional<size_t> m_shortcutCapture;
    bool m_shortcutError = false;
    bool m_privateClipboard = false;
    SelectionMode m_selectionMode = SelectionMode::Single;
    std::optional<ScoreDrag> m_scoreDrag;
    bool m_secondaryPointer = false;
    std::optional<EditPanel> m_editPanel;
    String m_rehearsalQuery;
    size_t m_editPage = 0;
    RectF m_editList;
    const std::filesystem::path m_colorNotesDisabledPath;
    InterfacePreferences m_preferences;
    InterfacePreferences m_originalPreferences;
    PreferencesTab m_preferencesTab = PreferencesTab::Appearance;
    double m_preferencesDensity = 1.;
    bool m_preferencesOpen = false;
    bool m_adjustInterfaceScale = false;
    RectF m_interfaceSlider;
    std::optional<SheetHandle> m_sheetHandle;
    std::optional<SheetDrag> m_sheetDrag;
    std::optional<PartTabDrag> m_partTabDrag;
    std::vector<PanelControls> m_panelControls;
    std::optional<PanelDrag> m_panelDrag;
    std::vector<ViewSheetControls> m_viewSheetControls;
    std::optional<ViewSheetDrag> m_viewSheetDrag;
    std::unordered_map<Action, SizeF> m_viewSheetSizes;
    bool m_windowOverview = false;
    bool m_consumedBack = false;
    double m_windowPartScroll = 0.;
    double m_windowPanelScroll = 0.;
    RectF m_windowPartsViewport;
    RectF m_windowPanelsViewport;
    Dock m_lastSidebar = Dock::Palettes;
    bool m_colorNotesEnabled = true;
    bool m_pluginManagerOpen = false;
    size_t m_workspacePage = 0;
    bool m_workspaceListOpen = false;
    TextPurpose m_textPurpose = TextPurpose::None;
    EditorTextEntry m_textEntry;
    String m_textError;
    jlong m_textSession = 0;
    bool m_imeActive = false;
    std::optional<ScoreMetadata> m_projectMetadata;
    std::optional<LayoutDialog> m_layoutDialog;
    size_t m_layoutTextField = 0;
    size_t m_metadataField = 0;
    struct RecentDocument {
        RecentScores::Entry entry;
        ByteArray contents;
    };
    std::optional<RecentDocument> m_recentDocument;
    std::optional<FileRequest> m_filePicker;
    std::string m_recentId;
    std::string m_libraryId;
    bool m_libraryRemoving = false;
    bool m_downloadListOpen = false;
    size_t m_downloadPage = 0;
    std::vector<DownloadedScore> m_downloads;
    std::optional<PendingSounds> m_pendingSounds;
    std::optional<AudioExportJob> m_audioExport;
    RectF m_soundTrackViewport;
    bool m_paused = true;
    std::optional<PlaybackCursor> m_playbackCursor;
    RectF m_transportTrack;
    bool m_transportOpen = false;
    bool m_followPlayback = true;
    bool m_draggingSeek = false;
    std::optional<double> m_seekPreview;
    std::optional<double> m_cuedPosition;
    std::shared_ptr<const ScorePlayback> m_cuedPlayback;
    ScoreSession m_score;
    CatalogPicker m_catalog;
    bool m_exportOpen = false;
    bool m_viewModeMenu = false;
    ExportFormat m_exportFormat = ExportFormat::MusicXml;
    bool m_expandMidiRepeats = true;
    bool m_exportPdfAllPages = true;
    bool m_exportImagesAllPages = false;
    bool m_exportTransparent = false;
    unsigned m_exportDpi = 300;
    std::optional<PageExportJob> m_pageExport;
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
    PageNavigator m_pageNavigator;
    TimelinePane m_timeline;
    std::optional<TimelineCell> m_timelineAnchor;
    RectF m_timelineViewport;
    RectF m_dockArea;
    RectF m_floatingSidebarPanel;
    RectF m_floatingPropertiesPanel;
    std::optional<bool> m_floatDragProperties;
    PointF m_floatDragOffset;
    double m_leftDockFraction = .245;
    double m_rightDockFraction = .25;
    bool m_docksSwapped = false;
    FloatingDock m_sidebarFloat;
    FloatingDock m_propertiesFloat;
    bool m_noteToolbarVisible = true;
    double m_noteToolbarHeight = 56.;
    double m_visibleNoteToolbarHeight = 56.;
    BottomPanelHeights m_preferredBottomHeights = WorkspaceLayout().bottomHeights;
    BottomPanelHeights m_bottomHeights {};
    double m_workHeight = 0.;
    uint64_t m_toolbarItems = defaultNoteToolbar;
    bool m_toolbarOptions = false;
    bool m_revealToolbarOption = false;
    int m_toolbarOptionsFocus = -1;
    double m_toolbarOptionsScroll = 0.;
    RectF m_toolbarOptionsViewport;
    bool m_timelineOpen = false;
    bool m_scrollingTimeline = false;
    bool m_scrollingNavigator = false;
    bool m_zoomOptions = false;
    std::optional<size_t> m_measureEntry;
    std::vector<EditorButton> m_buttons;
    PointF m_pan;
    PointF m_pageOffset;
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
    Dock m_dock = Dock::Palettes;
    std::optional<Palette> m_palette = Palette::Clefs;
    Menu m_menu = Menu::None;
    RectF m_menuViewport;
    double m_menuScroll = 0.;
    std::optional<size_t> m_menuFocus;
    std::optional<Action> m_pendingDocument;
    bool m_home = true;
    bool m_scrollingHome = false;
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

void JNICALL onFileResult(JNIEnv*, jobject, jlong handle, jint requestCode, jint resultCode, jobject data)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onFileResult(requestCode, resultCode, data);
    }
}

void JNICALL onTextInput(JNIEnv* env, jobject, jlong handle, jlong session, jstring text, jboolean done)
{
    if (handle != 0) {
        reinterpret_cast<ScoreActivity*>(handle)->onTextInput(env, session, text, done);
    }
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
            { const_cast<char*>("onFileResult"), const_cast<char*>("(JIILandroid/content/Intent;)V"), reinterpret_cast<void*>(onFileResult) },
            { const_cast<char*>("onTextInput"), const_cast<char*>("(JJLjava/lang/String;Z)V"), reinterpret_cast<void*>(onTextInput) },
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
    callbacks->onNativeWindowCreated = [](ANativeActivity* current, ANativeWindow* window) { scoreActivity(current).createWindow(window); };
    callbacks->onNativeWindowResized = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowRedrawNeeded = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).render(); };
    callbacks->onNativeWindowDestroyed = [](ANativeActivity* current, ANativeWindow*) { scoreActivity(current).releaseWindow(); };
    callbacks->onInputQueueCreated = [](ANativeActivity* current, AInputQueue* queue) { scoreActivity(current).setInputQueue(queue); };
    callbacks->onInputQueueDestroyed = [](ANativeActivity* current, AInputQueue*) { scoreActivity(current).setInputQueue(nullptr); };
}
