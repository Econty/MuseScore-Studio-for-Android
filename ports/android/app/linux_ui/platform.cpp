// SPDX-License-Identifier: GPL-3.0-only
#include "platform.h"
#include "page_export.h"
#include <dlfcn.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <poll.h>
#include <string_view>
#include <utility>
#include <vector>

#include <android/api-level.h>
#include <android/asset_manager.h>
#include <android/choreographer.h>
#include <android/configuration.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/looper.h>

#include "editor_controls.h"

extern "C" void ANativeActivity_onCreate(ANativeActivity*, void*, size_t);

using Clock = std::chrono::steady_clock;
using muse::ByteArray;

struct AAssetManager { std::filesystem::path directory; };
struct AAsset { ByteArray contents; };
struct AConfiguration {};
struct AInputEvent {
    int type = AINPUT_EVENT_TYPE_MOTION;
    int action = 0;
    int key = AKEYCODE_UNKNOWN;
    int modifiers = 0;
    int buttons = 0;
    int tool = AMOTION_EVENT_TOOL_TYPE_MOUSE;
    int repeat = 0;
    char32_t text = 0;
    float x = 0, y = 0, wheelX = 0, wheelY = 0;
    int64_t down = 0, time = 0;
};
struct AInputQueue {
    AInputEvent* event = nullptr;
    ALooper_callbackFunc callback = nullptr;
    void* user = nullptr;
};
struct ALooper {
    struct Input { int fd; ALooper_callbackFunc callback; void* user; };
    std::vector<Input> inputs;
};
struct AChoreographer {
    struct Frame { Clock::time_point due; AChoreographer_frameCallback64 callback; void* user; };
    std::vector<Frame> frames;
};

namespace {
ALooper looper;
AChoreographer choreographer;
std::string initialScore;
std::optional<std::pair<int, std::string>> documentResult;
std::array<SDL_Cursor*, 8> cursors {};
bool approvedQuitPosted=false;

int64_t timeNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
}

int modifiers(SDL_Keymod mod)
{
    return ((mod & KMOD_CTRL) ? AMETA_CTRL_ON : 0) | ((mod & KMOD_SHIFT) ? AMETA_SHIFT_ON : 0)
           | ((mod & KMOD_ALT) ? AMETA_ALT_ON : 0) | ((mod & KMOD_GUI) ? AMETA_META_ON : 0);
}

int keyCode(SDL_Keycode key)
{
    if (key >= SDLK_a && key <= SDLK_z) {
        return AKEYCODE_A + key - SDLK_a;
    }
    if (key >= SDLK_0 && key <= SDLK_9) {
        return AKEYCODE_0 + key - SDLK_0;
    }
    if (key >= SDLK_F1 && key <= SDLK_F12) {
        return AKEYCODE_F1 + key - SDLK_F1;
    }
    // Android API 36 extended physical function key codes. The port uses
    // NDK r27 headers, so preserve official numeric values on Linux too.
    if(key>=SDLK_F13&&key<=SDLK_F24)return 326+key-SDLK_F13;
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) {
        return AKEYCODE_NUMPAD_1 + key - SDLK_KP_1;
    }
    switch (key) {
    case SDLK_LCTRL: return AKEYCODE_CTRL_LEFT;
    case SDLK_RCTRL: return AKEYCODE_CTRL_RIGHT;
    case SDLK_LSHIFT: return AKEYCODE_SHIFT_LEFT;
    case SDLK_RSHIFT: return AKEYCODE_SHIFT_RIGHT;
    case SDLK_ESCAPE: return AKEYCODE_ESCAPE;
    case SDLK_BACKSPACE: return AKEYCODE_DEL;
    case SDLK_DELETE: return AKEYCODE_FORWARD_DEL;
    case SDLK_RETURN: return AKEYCODE_ENTER;
    case SDLK_KP_ENTER: return AKEYCODE_NUMPAD_ENTER;
    case SDLK_TAB: return AKEYCODE_TAB;
    case SDLK_SPACE: return AKEYCODE_SPACE;
    case SDLK_UP: return AKEYCODE_DPAD_UP;
    case SDLK_DOWN: return AKEYCODE_DPAD_DOWN;
    case SDLK_LEFT: return AKEYCODE_DPAD_LEFT;
    case SDLK_RIGHT: return AKEYCODE_DPAD_RIGHT;
    case SDLK_HOME: return AKEYCODE_MOVE_HOME;
    case SDLK_END: return AKEYCODE_MOVE_END;
    case SDLK_PAGEUP: return AKEYCODE_PAGE_UP;
    case SDLK_PAGEDOWN: return AKEYCODE_PAGE_DOWN;
    case SDLK_INSERT: return AKEYCODE_INSERT;
    case SDLK_EQUALS: return AKEYCODE_EQUALS;
    case SDLK_PLUS: return AKEYCODE_PLUS;
    case SDLK_MINUS: return AKEYCODE_MINUS;
    case SDLK_LEFTBRACKET: return AKEYCODE_LEFT_BRACKET;
    case SDLK_RIGHTBRACKET: return AKEYCODE_RIGHT_BRACKET;
    case SDLK_COMMA: return AKEYCODE_COMMA;
    case SDLK_PERIOD: return AKEYCODE_PERIOD;
    case SDLK_SLASH: return AKEYCODE_SLASH;
    case SDLK_BACKSLASH: return AKEYCODE_BACKSLASH;
    case SDLK_SEMICOLON: return AKEYCODE_SEMICOLON;
    case SDLK_QUOTE: return AKEYCODE_APOSTROPHE;
    case SDLK_BACKQUOTE: return AKEYCODE_GRAVE;
    case SDLK_MENU: return AKEYCODE_MENU;
    case SDLK_KP_0: return AKEYCODE_NUMPAD_0;
    case SDLK_KP_PLUS: return AKEYCODE_NUMPAD_ADD;
    case SDLK_KP_MINUS: return AKEYCODE_NUMPAD_SUBTRACT;
    case SDLK_KP_MULTIPLY: return AKEYCODE_NUMPAD_MULTIPLY;
    case SDLK_KP_DIVIDE: return AKEYCODE_NUMPAD_DIVIDE;
    case SDLK_KP_PERIOD: return AKEYCODE_NUMPAD_DOT;
    default: return AKEYCODE_UNKNOWN;
    }
}

char32_t keyText(SDL_Keycode key, SDL_Keymod mod)
{
    if (key < 32 || key > 126 || (mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI))) {
        return 0;
    }
    if (mod & KMOD_SHIFT) {
        if (key >= SDLK_a && key <= SDLK_z) {
            return 'A' + key - SDLK_a;
        }
        constexpr std::string_view plain = "`1234567890-=[]\\;',./";
        constexpr std::string_view shifted = "~!@#$%^&*()_+{}|:\"<>?";
        if (const auto index = plain.find(static_cast<char>(key)); index != plain.npos) {
            return shifted[index];
        }
    }
    return key;
}

int mouseButtons(Uint32 buttons)
{
    return ((buttons & SDL_BUTTON_LMASK) ? AMOTION_EVENT_BUTTON_PRIMARY : 0)
           | ((buttons & SDL_BUTTON_RMASK) ? AMOTION_EVENT_BUTTON_SECONDARY : 0)
           | ((buttons & SDL_BUTTON_MMASK) ? AMOTION_EVENT_BUTTON_TERTIARY : 0);
}

void dispatch(AInputQueue& queue, AInputEvent& event)
{
    if (queue.callback) {
        queue.event = &event;
        queue.callback(-1, ALOOPER_EVENT_INPUT, queue.user);
        queue.event = nullptr;
    }
}

void dispatchInput(AInputQueue& queue, const SDL_Event& input, double scaleX, double scaleY)
{
    static int64_t down = 0;
    static int lastButtons = 0;
    AInputEvent event;
    event.time = timeNs();
    event.modifiers = modifiers(SDL_GetModState());
    if (input.type == SDL_TEXTINPUT) {
        event.type = AINPUT_EVENT_TYPE_KEY;
        event.action = AKEY_EVENT_ACTION_DOWN;
        for (const auto character : muse::String::fromUtf8(input.text.text).toStdU32String()) {
            if (character > 127) {
                event.text = character;
                dispatch(queue, event);
            }
        }
        return;
    }
    switch (input.type) {
    case SDL_KEYDOWN: case SDL_KEYUP: {
        const auto keyModifiers = static_cast<SDL_Keymod>(input.key.keysym.mod);
        event.type = AINPUT_EVENT_TYPE_KEY;
        event.action = input.type == SDL_KEYDOWN ? AKEY_EVENT_ACTION_DOWN : AKEY_EVENT_ACTION_UP;
        event.key = keyCode(input.key.keysym.sym);
        event.modifiers = modifiers(keyModifiers);
        event.repeat = input.key.repeat;
        event.text = keyText(input.key.keysym.sym, keyModifiers);
        break;
    }
    case SDL_WINDOWEVENT:
        if(input.window.event!=SDL_WINDOWEVENT_LEAVE)return;
        event.action=AMOTION_EVENT_ACTION_HOVER_EXIT;
        break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
        if (input.button.which == SDL_TOUCH_MOUSEID) {
            event.tool = AMOTION_EVENT_TOOL_TYPE_FINGER;
        }
        if (input.type == SDL_MOUSEBUTTONDOWN) {
            down = event.time;
            lastButtons = mouseButtons(SDL_GetMouseState(nullptr, nullptr) | SDL_BUTTON(input.button.button));
        }
        event.action = input.type == SDL_MOUSEBUTTONDOWN ? AMOTION_EVENT_ACTION_DOWN : AMOTION_EVENT_ACTION_UP;
        event.buttons = lastButtons;
        event.x = input.button.x;
        event.y = input.button.y;
        break;
    case SDL_MOUSEMOTION:
        if (input.motion.which == SDL_TOUCH_MOUSEID) {
            event.tool = AMOTION_EVENT_TOOL_TYPE_FINGER;
        }
        event.action = input.motion.state ? AMOTION_EVENT_ACTION_MOVE : AMOTION_EVENT_ACTION_HOVER_MOVE;
        event.buttons = mouseButtons(input.motion.state);
        event.x = input.motion.x;
        event.y = input.motion.y;
        break;
    case SDL_MOUSEWHEEL: {
        event.action = AMOTION_EVENT_ACTION_SCROLL;
        event.x = input.wheel.mouseX;
        event.y = input.wheel.mouseY;
        const int direction = input.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        event.wheelX = input.wheel.preciseX * direction;
        event.wheelY = input.wheel.preciseY * direction;
        break;
    }
    default: return;
    }
    event.x *= scaleX;
    event.y *= scaleY;
    event.down = down;
    dispatch(queue, event);
}

// SDL's external drag payload owns a heap allocation supplied by SDL.
// Deliver only file paths to the normal document-opening pipeline. Plain
// text/remote URI drops are intentionally not interpreted as local files.
bool dispatchDrop(ANativeActivity* activity,const SDL_Event& event)
{
    if(event.type==SDL_DROPFILE||event.type==SDL_DROPTEXT){
        if(event.type==SDL_DROPFILE&&event.drop.file)
            muse::android::linux_ui::deliverDroppedDocument(activity,event.drop.file);
        SDL_free(event.drop.file);
        return true;
    }
    return event.type==SDL_DROPBEGIN||event.type==SDL_DROPCOMPLETE;
}

void deliverFrames()
{
    for (;;) {
        const auto earliest = std::min_element(choreographer.frames.begin(), choreographer.frames.end(),
                                               [](const auto& a, const auto& b) { return a.due < b.due; });
        if (earliest == choreographer.frames.end() || earliest->due > Clock::now()) {
            return;
        }
        const auto frame = *earliest;
        choreographer.frames.erase(earliest);
        frame.callback(timeNs(), frame.user);
    }
}
}

namespace muse::android::linux_ui {
void* gtkPrintLibrary()
{
    static void* gtk=dlopen("libgtk-3.so.0",RTLD_NOW|RTLD_LOCAL);return gtk;
}
bool printAvailable()
{
    static const bool available=[](){
        auto* gtk=gtkPrintLibrary();if(!gtk)return false;
        const char* required[]{"gtk_init_check","gtk_print_unix_dialog_new","gtk_dialog_run","gtk_widget_destroy",
            "gtk_print_unix_dialog_get_selected_printer","gtk_print_unix_dialog_get_settings","gtk_print_unix_dialog_get_page_setup",
            "gtk_printer_accepts_pdf","gtk_print_unix_dialog_set_manual_capabilities","gtk_print_unix_dialog_set_current_page",
            "gtk_print_settings_get_print_pages","gtk_print_settings_get_page_ranges","gtk_print_settings_set_print_pages",
            "gtk_print_job_new","gtk_print_job_set_source_file","gtk_print_job_send","g_object_unref","g_free","g_error_free","g_main_context_iteration"};
        for(const char* symbol:required)if(!dlsym(gtk,symbol))return false;
        auto init=reinterpret_cast<int(*)(int*,char***)>(dlsym(gtk,"gtk_init_check"));return init&&init(nullptr,nullptr);
    }();return available;
}
// GTK is optional at runtime, so the normal Qt-free binary has no additional
// toolkit dependency. No queue submission until the user accepts GTK's dialog.
PrintResult printPdf(const PdfWriter& writer,int sourceFd,int subsetFd,size_t currentPage,const std::string& title)
{
    if(!writer.pageCount()||sourceFd<0||subsetFd<0)return PrintResult::Unavailable;
    if(!printAvailable())return PrintResult::Unavailable;
    auto* gtk=gtkPrintLibrary();
    auto sym=[&](const char* name){return dlsym(gtk,name);};
    using Init=int(*)(int*,char***);using Dialog=void*(*)(const char*,void*);using Ptr=void*(*)(void*);
    using VoidPtr=void(*)(void*);using IntPtr=int(*)(void*);using SetInt=void(*)(void*,int);
    struct Range{int start,end;};using GetRanges=Range*(*)(void*,int*);
    using NewJob=void*(*)(const char*,void*,void*,void*);using SourceFile=int(*)(void*,const char*,void**);
    using Completion=void(*)(void*,void*,void*);using Send=void(*)(void*,Completion,void*,void(*)(void*));
    using Iterate=int(*)(void*,int);
    const auto init=reinterpret_cast<Init>(sym("gtk_init_check"));
    const auto dialogNew=reinterpret_cast<Dialog>(sym("gtk_print_unix_dialog_new"));
    const auto run=reinterpret_cast<IntPtr>(sym("gtk_dialog_run"));
    const auto destroy=reinterpret_cast<VoidPtr>(sym("gtk_widget_destroy"));
    const auto printer=reinterpret_cast<Ptr>(sym("gtk_print_unix_dialog_get_selected_printer"));
    const auto settings=reinterpret_cast<Ptr>(sym("gtk_print_unix_dialog_get_settings"));
    const auto setup=reinterpret_cast<Ptr>(sym("gtk_print_unix_dialog_get_page_setup"));
    const auto accepts=reinterpret_cast<IntPtr>(sym("gtk_printer_accepts_pdf"));
    const auto caps=reinterpret_cast<SetInt>(sym("gtk_print_unix_dialog_set_manual_capabilities"));
    const auto setCurrent=reinterpret_cast<SetInt>(sym("gtk_print_unix_dialog_set_current_page"));
    const auto pageMode=reinterpret_cast<IntPtr>(sym("gtk_print_settings_get_print_pages"));
    const auto getRanges=reinterpret_cast<GetRanges>(sym("gtk_print_settings_get_page_ranges"));
    const auto setMode=reinterpret_cast<SetInt>(sym("gtk_print_settings_set_print_pages"));
    const auto jobNew=reinterpret_cast<NewJob>(sym("gtk_print_job_new"));
    const auto source=reinterpret_cast<SourceFile>(sym("gtk_print_job_set_source_file"));
    const auto send=reinterpret_cast<Send>(sym("gtk_print_job_send"));
    const auto unref=reinterpret_cast<VoidPtr>(sym("g_object_unref"));
    const auto gfree=reinterpret_cast<VoidPtr>(sym("g_free"));
    const auto errorFree=reinterpret_cast<VoidPtr>(sym("g_error_free"));
    const auto iterate=reinterpret_cast<Iterate>(sym("g_main_context_iteration"));
    if(!init||!dialogNew||!run||!destroy||!printer||!settings||!setup||!accepts||!caps||!setCurrent||!pageMode||!getRanges||!setMode||!jobNew||!source||!send||!unref||!gfree||!errorFree||!iterate||!init(nullptr,nullptr))return PrintResult::Unavailable;
    auto* dialog=dialogNew(title.c_str(),nullptr);if(!dialog)return PrintResult::Unavailable;
    // GTK_PRINT_CAPABILITY_GENERATE_PDF; no fake scaling/layout capabilities.
    caps(dialog,1<<6);setCurrent(dialog,int(std::min(currentPage,writer.pageCount()-1)));
    constexpr int gtkResponseOk=-5;
    if(run(dialog)!=gtkResponseOk){destroy(dialog);return PrintResult::Cancelled;}
    auto* selected=printer(dialog);auto* config=settings(dialog);auto* paper=setup(dialog);
    if(!selected||!config||!paper||!accepts(selected)){if(config)unref(config);destroy(dialog);return PrintResult::Unavailable;}
    std::vector<size_t> pages;const int mode=pageMode(config);
    if(mode==1)pages.push_back(std::min(currentPage,writer.pageCount()-1));
    else if(mode==2){
        int n=0;auto* ranges=getRanges(config,&n);
        for(int i=0;ranges&&i<n;i++)for(int page=std::max(0,ranges[i].start);page<=ranges[i].end&&size_t(page)<writer.pageCount();page++)pages.push_back(size_t(page));
        if(ranges)gfree(ranges);
        std::sort(pages.begin(),pages.end());pages.erase(std::unique(pages.begin(),pages.end()),pages.end());
    }
    int fd=sourceFd;
    if(mode!=0){
        if(pages.empty()||!writer.writeSelectedPages(subsetFd,pages)){unref(config);destroy(dialog);return PrintResult::Unavailable;}
        fd=subsetFd;setMode(config,0); // range already materialized, never double-filter
    }
    auto* job=jobNew(title.c_str(),selected,config,paper);unref(config);destroy(dialog);
    if(!job)return PrintResult::Unavailable;
    void* error=nullptr;
    const std::string path="/proc/self/fd/"+std::to_string(fd);
    if(!source(job,path.c_str(),&error)){
        if(error)errorFree(error);unref(job);return PrintResult::Unavailable;
    }
    struct Result{bool done=false,success=false;}result;
    send(job,[](void*,void* data,void* error){auto& r=*static_cast<Result*>(data);r.success=!error;r.done=true;},&result,nullptr);
    while(!result.done)iterate(nullptr,1);
    unref(job);return result.success?PrintResult::Submitted:PrintResult::Unavailable;
}

const std::string& launchScore() { return initialScore; }
char32_t unicodeKey(const AInputEvent* event) { return event->text; }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
void fixtureKey(AInputQueue* queue,int key)
{
    if (!queue) return;
    AInputEvent event;
    event.type=AINPUT_EVENT_TYPE_KEY;
    event.key=key; event.time=timeNs(); event.down=event.time;
    event.action=AKEY_EVENT_ACTION_DOWN; dispatch(*queue,event);
    event.action=AKEY_EVENT_ACTION_UP; dispatch(*queue,event);
}
void fixtureMouse(AInputQueue* queue,int action,float x,float y,uint8_t button,SDL_Keymod mods,float wheelX,float wheelY)
{
    if(!queue)return;
    SDL_Event e{};
    const auto previous=SDL_GetModState();SDL_SetModState(mods);
    if(action==AMOTION_EVENT_ACTION_SCROLL){
        e.type=SDL_MOUSEWHEEL;e.wheel.mouseX=int(x);e.wheel.mouseY=int(y);e.wheel.preciseX=wheelX;e.wheel.preciseY=wheelY;
    }else if(action==AMOTION_EVENT_ACTION_MOVE||action==AMOTION_EVENT_ACTION_HOVER_MOVE){
        e.type=SDL_MOUSEMOTION;e.motion.x=int(x);e.motion.y=int(y);
        e.motion.state=action==AMOTION_EVENT_ACTION_MOVE?SDL_BUTTON(button):0;
    }else{
        e.type=action==AMOTION_EVENT_ACTION_DOWN?SDL_MOUSEBUTTONDOWN:SDL_MOUSEBUTTONUP;
        e.button.button=button;e.button.x=int(x);e.button.y=int(y);
    }
    // Same real SDL-to-Android input conversion as mouse hardware.
    dispatchInput(*queue,e,1.,1.);SDL_SetModState(previous);
}
void fixtureTouch(AInputQueue* queue,int action,float x,float y)
{
    if(!queue)return;
    static int64_t down=0;
    AInputEvent event;
    event.type=AINPUT_EVENT_TYPE_MOTION;
    event.tool=AMOTION_EVENT_TOOL_TYPE_FINGER;
    event.action=action;
    event.x=x;event.y=y;event.time=timeNs();
    if(action==AMOTION_EVENT_ACTION_DOWN)down=event.time;
    event.down=down;
    event.buttons=action==AMOTION_EVENT_ACTION_UP?0:AMOTION_EVENT_BUTTON_PRIMARY;
    dispatch(*queue,event);
}
#endif


ByteArray readFile(const std::filesystem::path& path, size_t limit)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0 || static_cast<uint64_t>(size) > limit) {
        return {};
    }
    ByteArray bytes(static_cast<size_t>(size));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.data()), size);
    return input ? bytes : ByteArray();
}

void documentChosen(int request, std::string path) { documentResult.emplace(request, std::move(path)); }

void setPointer(int shape)
{
    constexpr std::array types { SDL_SYSTEM_CURSOR_ARROW, SDL_SYSTEM_CURSOR_SIZEWE, SDL_SYSTEM_CURSOR_SIZENS,
                                 SDL_SYSTEM_CURSOR_SIZENWSE, SDL_SYSTEM_CURSOR_SIZENESW,
                                 SDL_SYSTEM_CURSOR_HAND, SDL_SYSTEM_CURSOR_NO, SDL_SYSTEM_CURSOR_SIZEALL };
    if (shape >= 0 && static_cast<size_t>(shape) < types.size()) {
        if (!cursors[shape]) {
            cursors[shape] = SDL_CreateSystemCursor(types[shape]);
        }
        SDL_SetCursor(cursors[shape]);
    }
}

bool fullScreen()
{
    auto* window = SDL_GL_GetCurrentWindow();
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
}

double displayDpi()
{
    auto* window = SDL_GL_GetCurrentWindow();
    const int display = window ? SDL_GetWindowDisplayIndex(window) : -1;
    float dpi = 0.f;
    if (display >= 0 && SDL_GetDisplayDPI(display, &dpi, nullptr, nullptr) == 0 && dpi >= 48.f && dpi <= 600.f) {
        return dpi;
    }
    return 96.;
}

bool requestApplicationExit()
{
    SDL_Event quit{};quit.type=SDL_QUIT;
    if(SDL_PushEvent(&quit)!=1)return false;
    approvedQuitPosted=true;
    return true;
}

void toggleFullScreen()
{
    if (auto* window = SDL_GL_GetCurrentWindow()) {
        SDL_SetWindowFullscreen(window, fullScreen() ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
}

void inspectControls(double scale, std::span<const EditorButton> buttons)
{
    static const char* path = std::getenv("MUSE_LINUX_UI_CONTROLS");
    if (!path || !*path) {
        return;
    }
    const std::string pending = std::string(path) + ".tmp";
    std::ofstream file(pending);
    for (const auto& button : buttons) {
        if (button.bounds.isValid()) {
            file << int(button.action) << ' ' << button.argument << ' ' << button.bounds.left() * scale << ' '
                 << button.bounds.top() * scale << ' ' << button.bounds.width() * scale << ' ' << button.bounds.height() * scale
                 << ' ' << std::quoted(button.title.toStdString()) << '\n';
        }
    }
    file.close();
    if (file) {
        std::rename(pending.c_str(), path);
    }
}
}

AAsset* AAssetManager_open(AAssetManager* manager, const char* filename, int)
{
    auto file = muse::android::linux_ui::readFile(manager->directory / filename, 128 * 1024 * 1024);
    return file.empty() ? nullptr : new AAsset { std::move(file) };
}
void AAsset_close(AAsset* asset) { delete asset; }
const void* AAsset_getBuffer(AAsset* asset) { return asset->contents.constData(); }
off64_t AAsset_getLength64(AAsset* asset) { return asset->contents.size(); }
AConfiguration* AConfiguration_new() { return new AConfiguration; }
void AConfiguration_delete(AConfiguration* configuration) { delete configuration; }
void AConfiguration_fromAssetManager(AConfiguration*, AAssetManager*) {}
int32_t AConfiguration_getDensity(AConfiguration*) { return 160; }
void AConfiguration_getLanguage(AConfiguration*, char* language)
{
    const char* locale = std::getenv("LC_ALL");
    if (!locale || !*locale) locale = std::getenv("LC_MESSAGES");
    if (!locale || !*locale) locale = std::getenv("LANG");
    const std::string_view code = locale ? std::string_view(locale) : std::string_view();
    language[0] = code.size() >= 2 ? code[0] : 'e';
    language[1] = code.size() >= 2 ? code[1] : 'n';
}

void AConfiguration_getCountry(AConfiguration*, char* country)
{
    const char* locale = std::getenv("LC_ALL");
    if (!locale || !*locale) locale = std::getenv("LC_MESSAGES");
    if (!locale || !*locale) locale = std::getenv("LANG");
    const std::string_view code = locale ? std::string_view(locale) : std::string_view();
    const auto split = code.find_first_of("_-");
    country[0] = split != std::string_view::npos && code.size() > split + 2 ? code[split+1] : 0;
    country[1] = split != std::string_view::npos && code.size() > split + 2 ? code[split+2] : 0;
}

int android_get_device_api_level() { return 0; }
int __android_log_print(int priority, const char* tag, const char* format, ...)
{
    std::fprintf(stderr, "%s (%d) ", tag, priority);
    va_list args;
    va_start(args, format);
    const int size = std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
    return size;
}

ALooper* ALooper_forThread() { return &looper; }
int ALooper_addFd(ALooper* owner, int fd, int, int, ALooper_callbackFunc callback, void* data)
{
    owner->inputs.push_back({ fd, callback, data });
    return 1;
}
int ALooper_removeFd(ALooper* owner, int fd)
{
    return std::erase_if(owner->inputs, [fd](const auto& input) { return input.fd == fd; }) ? 1 : 0;
}
AChoreographer* AChoreographer_getInstance() { return &choreographer; }
void AChoreographer_postFrameCallbackDelayed64(AChoreographer* owner, AChoreographer_frameCallback64 cb, void* data, uint32_t delay)
{
    owner->frames.push_back({ Clock::now() + std::chrono::milliseconds(std::max(delay, 16u)), cb, data });
}

void AInputQueue_attachLooper(AInputQueue* queue, ALooper*, int, ALooper_callbackFunc callback, void* data)
{
    queue->callback = callback;
    queue->user = data;
}
void AInputQueue_detachLooper(AInputQueue* queue) { queue->callback = nullptr; }
int32_t AInputQueue_getEvent(AInputQueue* queue, AInputEvent** event)
{
    *event = std::exchange(queue->event, nullptr);
    return *event ? 0 : -1;
}
int32_t AInputQueue_preDispatchEvent(AInputQueue*, AInputEvent*) { return 0; }
void AInputQueue_finishEvent(AInputQueue*, AInputEvent*, int) {}
int32_t AInputEvent_getType(const AInputEvent* event) { return event->type; }
int32_t AInputEvent_getDeviceId(const AInputEvent*) { return 0; }
int32_t AKeyEvent_getAction(const AInputEvent* event) { return event->action; }
int32_t AKeyEvent_getKeyCode(const AInputEvent* event) { return event->key; }
int32_t AKeyEvent_getRepeatCount(const AInputEvent* event) { return event->repeat; }
int32_t AKeyEvent_getMetaState(const AInputEvent* event) { return event->modifiers; }
int32_t AMotionEvent_getAction(const AInputEvent* event) { return event->action; }
int32_t AMotionEvent_getButtonState(const AInputEvent* event) { return event->buttons; }
int32_t AMotionEvent_getMetaState(const AInputEvent* event) { return event->modifiers; }
int64_t AMotionEvent_getDownTime(const AInputEvent* event) { return event->down; }
int64_t AMotionEvent_getEventTime(const AInputEvent* event) { return event->time; }
size_t AMotionEvent_getPointerCount(const AInputEvent*) { return 1; }
int32_t AMotionEvent_getToolType(const AInputEvent* event, size_t) { return event->tool; }
float AMotionEvent_getX(const AInputEvent* event, size_t) { return event->x; }
float AMotionEvent_getY(const AInputEvent* event, size_t) { return event->y; }
float AMotionEvent_getAxisValue(const AInputEvent* event, int32_t axis, size_t)
{
    return axis == AMOTION_EVENT_AXIS_VSCROLL ? event->wheelY : axis == AMOTION_EVENT_AXIS_HSCROLL ? event->wheelX : 0.f;
}

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4) {
        std::cerr << "Usage: musescore_linux ASSETS DATA_DIRECTORY [SCORE]\n";
        return 2;
    }
    AAssetManager assets { argv[1] };
    const auto data = std::filesystem::absolute(argv[2]).string();
    if (!std::filesystem::exists(assets.directory / "engraving-assets.txt")) {
        std::cerr << "Missing engraving-assets.txt in " << assets.directory << '\n';
        return 2;
    }
    std::error_code error;
    std::filesystem::create_directories(data, error);
    if (error) {
        std::cerr << error.message() << '\n';
        return 2;
    }
    if (argc == 4) {
        initialScore = std::filesystem::absolute(argv[3]).string();
    }
    SDL_SetHint(SDL_HINT_VIDEO_X11_FORCE_EGL, "1");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    ANativeWindow window {};
    int testWidth=1280,testHeight=800;
#ifdef MUSE_PACKAGE_FIXTURE_TEST
    if(std::getenv("MUSE_LINUX_UI_VERIFY_CUTOUT")) {
        const auto shape=std::string_view(std::getenv("MUSE_CUTOUT_SHAPE")?std::getenv("MUSE_CUTOUT_SHAPE"):"portrait-center");
        if(shape.starts_with("portrait")){testWidth=720;testHeight=1080;}
    }
    if(std::getenv("MUSE_LINUX_UI_VERIFY_STYLE")) {
        if(const char* width=std::getenv("MUSE_STYLE_TEST_WIDTH"))testWidth=std::clamp(std::atoi(width),480,1600);
    }
#endif
    for (int samples : { 4, 2, 0 }) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
        window.window = SDL_CreateWindow("MuseScore Studio Android port · Linux", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                            testWidth, testHeight, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        if (window.window) {
            break;
        }
    }
    if (!window.window) {
        std::cerr << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window.window, 480, 300);
    SDL_StartTextInput();
    ANativeActivityCallbacks callbacks {};
    ANativeActivity activity {};
    activity.callbacks = &callbacks;
    activity.assetManager = &assets;
    activity.internalDataPath = data.c_str();
    AInputQueue input;
    ANativeActivity_onCreate(&activity, nullptr, 0);
    callbacks.onInputQueueCreated(&activity, &input);
    callbacks.onNativeWindowCreated(&activity, &window);
    callbacks.onResume(&activity);

    bool running = SDL_GL_GetCurrentContext() != nullptr;
    int exitCode = running ? 0 : 1;
    if (running && std::getenv("MUSE_LINUX_UI_VERIFY_RESUME")) {
        exitCode = muse::android::linux_ui::verifyContextRecreation(&activity, &window) ? 0 : 1;
        running = false;
    }
#ifdef MUSE_PACKAGE_FIXTURE_TEST
    if (running) {
        if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_LEARN")) {
            exitCode = muse::android::linux_ui::verifyLearnUi(&activity, output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_STYLE")) {
            exitCode = muse::android::linux_ui::verifyStyleUi(&activity, output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_EXPORT")) {
            exitCode = muse::android::linux_ui::verifyExportUi(&activity,output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_NATIVE_FX")) {
            exitCode = muse::android::linux_ui::verifyNativeFxUi(&activity,output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_MOUSE")) {
            exitCode=muse::android::linux_ui::verifyMouseUi(&activity,output)?0:1;running=false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_GUITAR")) {
            exitCode = muse::android::linux_ui::verifyGuitarUi(&activity, output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_CUTOUT")) {
            exitCode = muse::android::linux_ui::verifyCutoutUi(&activity, output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_MOTION")) {
            exitCode = muse::android::linux_ui::verifyMotionUi(&activity, output) ? 0 : 1;
            running = false;
        } else if (const char* output = std::getenv("MUSE_LINUX_UI_VERIFY_PACKAGES")) {
            exitCode = muse::android::linux_ui::verifyPackageUi(&activity, output) ? 0 : 1;
            running = false;
        }
    }
#endif
    while (running) {
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, 8)) {
            do {
                if (event.type == SDL_QUIT) {
                    if(approvedQuitPosted){running=false;break;}
                    // Window-manager close and Ctrl+Q share the same
                    // per-document save/discard/cancel workflow.
                    muse::android::linux_ui::requestQuitFromWindow(&activity);
                    continue;
                }
                if(dispatchDrop(&activity,event))continue;
                if (event.type == SDL_WINDOWEVENT) {
                    if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || event.window.event == SDL_WINDOWEVENT_EXPOSED
                        || event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
                        callbacks.onNativeWindowResized(&activity, &window);
                    } else if(event.window.event==SDL_WINDOWEVENT_LEAVE) {
                        dispatchInput(input,event,1.,1.);
                    }
                } else {
                    int width = 0, height = 0, drawableWidth = 0, drawableHeight = 0;
                    SDL_GetWindowSize(window.window, &width, &height);
                    SDL_GL_GetDrawableSize(window.window, &drawableWidth, &drawableHeight);
                    dispatchInput(input, event, double(drawableWidth) / std::max(1, width), double(drawableHeight) / std::max(1, height));
                }
            } while (SDL_PollEvent(&event));
        }
        if (const auto result = std::exchange(documentResult, std::nullopt)) {
            muse::android::linux_ui::deliverDocument(&activity, result->first, result->second);
        }
        for (const auto& fd : looper.inputs) {
            pollfd probe { fd.fd, POLLIN, 0 };
            if (poll(&probe, 1, 0) > 0 && (probe.revents & POLLIN)) {
                fd.callback(fd.fd, ALOOPER_EVENT_INPUT, fd.user);
            }
        }
        deliverFrames();
    }

    callbacks.onInputQueueDestroyed(&activity, &input);
    callbacks.onNativeWindowDestroyed(&activity, &window);
    callbacks.onDestroy(&activity);
    for (const auto& frame : choreographer.frames) {
        frame.callback(timeNs(), frame.user);
    }
    SDL_DestroyWindow(window.window);
    for (auto* cursor : cursors) {
        if (cursor) {
            SDL_FreeCursor(cursor);
        }
    }
    SDL_Quit();
    return exitCode;
}
