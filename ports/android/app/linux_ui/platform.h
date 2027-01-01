// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <span>
#include <string>

#include <SDL.h>
#include <android/input.h>
#include <android/native_activity.h>

#include "global/types/bytearray.h"

struct ANativeWindow {
    SDL_Window* window;
};

namespace muse::android { struct EditorButton; class PdfWriter; }

namespace muse::android::linux_ui {
char32_t unicodeKey(const AInputEvent* event);
const std::string& launchScore();
ByteArray readFile(const std::filesystem::path& path, size_t limit);
void documentChosen(int request, std::string path);
void deliverDocument(ANativeActivity* activity, int request, const std::string& path);
void deliverDroppedDocument(ANativeActivity* activity,const std::string& path);
bool verifyContextRecreation(ANativeActivity* activity, ANativeWindow* window);
#ifdef MUSE_PACKAGE_FIXTURE_TEST
bool verifyPackageUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyLearnUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyStyleUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyExportUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyNativeFxUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyGuitarUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyMotionUi(ANativeActivity* activity,const std::filesystem::path& output);
bool verifyCutoutUi(ANativeActivity* activity,const std::filesystem::path& output);
void fixtureTouch(AInputQueue* queue,int action,float x,float y);
void fixtureMouse(AInputQueue* queue,int action,float x,float y,uint8_t button=SDL_BUTTON_LEFT,SDL_Keymod mods=KMOD_NONE,float wheelX=0.,float wheelY=0.);
bool verifyMouseUi(ANativeActivity* activity,const std::filesystem::path& output);
void fixtureKey(AInputQueue* queue,int key);
#endif
void setPointer(int shape);
bool fullScreen();
double displayDpi();
void toggleFullScreen();
bool requestApplicationExit();
void requestQuitFromWindow(ANativeActivity* activity);
void inspectControls(double scale, std::span<const EditorButton> buttons);
enum class PrintResult { Unavailable, Cancelled, Submitted };
bool printAvailable();
PrintResult printPdf(const PdfWriter& writer,int sourceFd,int subsetFd,size_t currentPage,const std::string& title);
}
