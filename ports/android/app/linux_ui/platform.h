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

namespace muse::android { struct EditorButton; }

namespace muse::android::linux_ui {
char32_t unicodeKey(const AInputEvent* event);
const std::string& launchScore();
ByteArray readFile(const std::filesystem::path& path, size_t limit);
void documentChosen(int request, std::string path);
void deliverDocument(ANativeActivity* activity, int request, const std::string& path);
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
void fixtureKey(AInputQueue* queue,int key);
#endif
void setPointer(int shape);
bool fullScreen();
double displayDpi();
void toggleFullScreen();
void inspectControls(double scale, std::span<const EditorButton> buttons);
}
