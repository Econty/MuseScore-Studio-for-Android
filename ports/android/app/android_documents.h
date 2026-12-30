// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <string>
#include <string_view>

#include <android/native_activity.h>

#include "global/types/bytearray.h"

namespace muse::android {
class JniFrame
{
public:
    explicit JniFrame(JNIEnv* environment) : m_env(environment), m_ready(m_env && m_env->PushLocalFrame(32) == 0) {}
    ~JniFrame()
    {
        if (m_env && m_env->ExceptionCheck()) {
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

enum class DocumentPicker { Open, Create, Folder };

struct DocumentDestination {
    std::string uri;
    bool folder = false;
};

jobject contentResolver(JNIEnv* env, jobject context);
jobject parseDocumentUri(JNIEnv* env, const std::string& uri);
int openDocumentFd(JNIEnv* env, jobject resolver, jobject uri, const char* mode);
bool showDocumentPicker(ANativeActivity* activity, DocumentPicker picker, int requestCode,
                        const char* mime = nullptr, std::u16string_view title = {});
std::string documentResultUri(JNIEnv* env, jobject resultIntent);

bool replaceDocument(ANativeActivity* activity, const std::string& uri, const ByteArray& bytes, const ByteArray& original);
bool saveDocument(ANativeActivity* activity, const DocumentDestination& destination, const ByteArray& bytes,
                  const char* mime, const char* filename = nullptr);
bool copyDocument(JNIEnv* env, jobject context, const DocumentDestination& destination, int source,
                  const std::atomic_bool* cancelled = nullptr, const char* mime = nullptr, const char* filename = nullptr);
void discardDocument(JNIEnv* env, jobject context, const DocumentDestination& destination);
int createTemporaryDocument(const std::string& directory);
#ifdef MUSE_LINUX_UI
// Only reveal an already-successfully exported file's actual directory on
// desktop. Android SAF document providers do not offer this generic action.
bool canRevealExportFolder();
bool revealExportFolder(const DocumentDestination& destination);
#endif
}
