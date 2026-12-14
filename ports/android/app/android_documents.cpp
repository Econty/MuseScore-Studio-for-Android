// SPDX-License-Identifier: GPL-3.0-only
#include "android_documents.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <utility>
#include <fcntl.h>
#include <unistd.h>

namespace muse::android {
namespace {
constexpr jint grantRead = 1;
constexpr jint grantWrite = 2;

std::string stringFromJava(JNIEnv* env, jstring value)
{
    if (!value || env->ExceptionCheck()) {
        return {};
    }
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) {
        return {};
    }
    std::string text(chars);
    env->ReleaseStringUTFChars(value, chars);
    return text;
}

bool writeBytes(int fd, const uint8_t* bytes, size_t length)
{
    while (length) {
        const ssize_t count = ::write(fd, bytes, length);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        bytes += count;
        length -= count;
    }
    return true;
}

void deleteDocument(JNIEnv* env, jobject resolver, jobject uri)
{
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    const auto contract = env->FindClass("android/provider/DocumentsContract");
    const auto remove = contract ? env->GetStaticMethodID(contract, "deleteDocument",
                                                           "(Landroid/content/ContentResolver;Landroid/net/Uri;)Z") : nullptr;
    if (remove) {
        env->CallStaticBooleanMethod(contract, remove, resolver, uri);
    }
}

jobject createChildDocument(JNIEnv* env, jobject resolver, jobject tree, const char* mime, const char* name)
{
    if (!tree || !mime || !name) {
        return nullptr;
    }
    const auto contract = env->FindClass("android/provider/DocumentsContract");
    if (!contract) {
        return nullptr;
    }
    const auto getTreeId = env->GetStaticMethodID(contract, "getTreeDocumentId", "(Landroid/net/Uri;)Ljava/lang/String;");
    const auto buildUri = env->GetStaticMethodID(contract, "buildDocumentUriUsingTree", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/net/Uri;");
    const auto create = env->GetStaticMethodID(contract, "createDocument",
                                               "(Landroid/content/ContentResolver;Landroid/net/Uri;Ljava/lang/String;Ljava/lang/String;)Landroid/net/Uri;");
    if (!getTreeId || !buildUri || !create || env->ExceptionCheck()) {
        return nullptr;
    }
    const auto id = env->CallStaticObjectMethod(contract, getTreeId, tree);
    if (!id || env->ExceptionCheck()) {
        return nullptr;
    }
    const auto folder = env->CallStaticObjectMethod(contract, buildUri, tree, id);
    if (!folder || env->ExceptionCheck()) {
        return nullptr;
    }
    const auto type = env->NewStringUTF(mime);
    const auto filename = env->NewStringUTF(name);
    return type && filename && !env->ExceptionCheck() ? env->CallStaticObjectMethod(contract, create, resolver, folder, type, filename)
           : nullptr;
}

template<typename Write>
bool writeDocument(JNIEnv* env, jobject context, const DocumentDestination& destination,
                   const char* mime, const char* filename, const Write& write)
{
    const JniFrame frame(env);
    if (!frame.ready()) {
        return false;
    }
    const auto resolver = contentResolver(env, context);
    auto uri = resolver && !env->ExceptionCheck() ? parseDocumentUri(env, destination.uri) : nullptr;
    if (destination.folder && uri && !env->ExceptionCheck()) {
        uri = createChildDocument(env, resolver, uri, mime, filename);
    }
    if (!uri || env->ExceptionCheck()) {
        return false;
    }

    // The picker and createDocument both supply a new document. A cloud provider may return a pipe.
    const int fd = openDocumentFd(env, resolver, uri, "w");
    const bool written = fd >= 0 && write(fd);
    const bool closed = fd >= 0 && ::close(fd) == 0;
    if (!written || !closed) {
        deleteDocument(env, resolver, uri);
    }
    return written && closed;
}
}

jobject contentResolver(JNIEnv* env, jobject context)
{
    const auto type = env->GetObjectClass(context);
    const auto get = type ? env->GetMethodID(type, "getContentResolver", "()Landroid/content/ContentResolver;") : nullptr;
    return get ? env->CallObjectMethod(context, get) : nullptr;
}

jobject parseDocumentUri(JNIEnv* env, const std::string& uri)
{
    if (!uri.starts_with("content://")) {
        return nullptr;
    }
    const auto type = env->FindClass("android/net/Uri");
    const auto parse = type ? env->GetStaticMethodID(type, "parse", "(Ljava/lang/String;)Landroid/net/Uri;") : nullptr;
    const auto text = parse ? env->NewStringUTF(uri.c_str()) : nullptr;
    return text && !env->ExceptionCheck() ? env->CallStaticObjectMethod(type, parse, text) : nullptr;
}

int openDocumentFd(JNIEnv* env, jobject resolver, jobject uri, const char* mode)
{
    if (!resolver || !uri || env->ExceptionCheck()) {
        return -1;
    }
    const auto type = env->GetObjectClass(resolver);
    const auto open = type ? env->GetMethodID(type, "openFileDescriptor", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;")
                      : nullptr;
    const auto flags = open ? env->NewStringUTF(mode) : nullptr;
    const auto descriptor = flags && !env->ExceptionCheck() ? env->CallObjectMethod(resolver, open, uri, flags) : nullptr;
    if (!descriptor || env->ExceptionCheck()) {
        return -1;
    }
    const auto descriptorType = env->GetObjectClass(descriptor);
    const auto detach = descriptorType ? env->GetMethodID(descriptorType, "detachFd", "()I") : nullptr;
    const int fd = detach ? env->CallIntMethod(descriptor, detach) : -1;
    return env->ExceptionCheck() ? -1 : fd;
}

bool showDocumentPicker(ANativeActivity* activity, DocumentPicker picker, int requestCode, const char* mime, std::u16string_view title)
{
    auto* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready()) {
        return false;
    }
    const char* action = picker == DocumentPicker::Open ? "android.intent.action.OPEN_DOCUMENT"
                         : picker == DocumentPicker::Create ? "android.intent.action.CREATE_DOCUMENT" : "android.intent.action.OPEN_DOCUMENT_TREE";
    const auto intentType = env->FindClass("android/content/Intent");
    if (!intentType) {
        return false;
    }
    const auto ctor = env->GetMethodID(intentType, "<init>", "(Ljava/lang/String;)V");
    const auto addCategory = env->GetMethodID(intentType, "addCategory", "(Ljava/lang/String;)Landroid/content/Intent;");
    const auto setType = env->GetMethodID(intentType, "setType", "(Ljava/lang/String;)Landroid/content/Intent;");
    const auto addFlags = env->GetMethodID(intentType, "addFlags", "(I)Landroid/content/Intent;");
    const auto putExtra = env->GetMethodID(intentType, "putExtra",
                                           "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
    if (!ctor || !addCategory || !setType || !addFlags || !putExtra || env->ExceptionCheck()) {
        return false;
    }
    const auto intent = env->NewObject(intentType, ctor, env->NewStringUTF(action));
    if (!intent || env->ExceptionCheck()) {
        return false;
    }
    if (picker != DocumentPicker::Folder) {
        env->CallObjectMethod(intent, addCategory, env->NewStringUTF("android.intent.category.OPENABLE"));
        // Score files often have a generic MIME type. The engraving reader identifies the format from the contents.
        env->CallObjectMethod(intent, setType, env->NewStringUTF(mime ? mime : "*/*"));
    }
    env->CallObjectMethod(intent, addFlags, grantRead | grantWrite);
    if (picker == DocumentPicker::Create && !title.empty()) {
        const auto name = env->NewString(reinterpret_cast<const jchar*>(title.data()), static_cast<jsize>(title.size()));
        env->CallObjectMethod(intent, putExtra, env->NewStringUTF("android.intent.extra.TITLE"), name);
    }
    if (env->ExceptionCheck()) {
        return false;
    }
    const auto activityType = env->GetObjectClass(activity->clazz);
    const auto start = activityType ? env->GetMethodID(activityType, "startActivityForResult", "(Landroid/content/Intent;I)V") : nullptr;
    const auto handle = activityType && !env->ExceptionCheck() ? env->GetFieldID(activityType, "nativeHandle", "J") : nullptr;
    if (!start || !handle || env->ExceptionCheck() || !env->GetLongField(activity->clazz, handle)) {
        return false;
    }
    env->CallVoidMethod(activity->clazz, start, intent, requestCode);
    return !env->ExceptionCheck();
}

std::string documentResultUri(JNIEnv* env, jobject resultIntent)
{
    const JniFrame frame(env);
    if (!frame.ready() || !resultIntent) {
        return {};
    }
    const auto intentType = env->GetObjectClass(resultIntent);
    const auto getData = intentType ? env->GetMethodID(intentType, "getData", "()Landroid/net/Uri;") : nullptr;
    const auto uri = getData ? env->CallObjectMethod(resultIntent, getData) : nullptr;
    if (!uri || env->ExceptionCheck()) {
        return {};
    }
    const auto type = env->GetObjectClass(uri);
    const auto toString = type ? env->GetMethodID(type, "toString", "()Ljava/lang/String;") : nullptr;
    auto text = stringFromJava(env, toString ? static_cast<jstring>(env->CallObjectMethod(uri, toString)) : nullptr);
    return text.starts_with("content://") ? std::move(text) : std::string();
}

// An existing document must never go through the new-file cleanup path.
bool replaceDocument(ANativeActivity* activity, const std::string& path, const ByteArray& bytes, const ByteArray& original)
{
    auto* env = activity->env;
    const JniFrame frame(env);
    if (!frame.ready() || bytes.empty() || original.empty()) {
        return false;
    }
    const auto resolver = contentResolver(env, activity->clazz);
    const auto uri = resolver && !env->ExceptionCheck() ? parseDocumentUri(env, path) : nullptr;
    const int fd = uri && !env->ExceptionCheck() ? openDocumentFd(env, resolver, uri, "rw") : -1;
    if (fd < 0) {
        return false;
    }
    // Reject pipes and non-truncatable providers before changing any bytes.
    bool ok = lseek(fd, 0, SEEK_END) == static_cast<off_t>(original.size())
              && ftruncate(fd, original.size()) == 0;
    const auto store = [&](const ByteArray& data) {
        return lseek(fd, 0, SEEK_SET) == 0 && writeBytes(fd, data.constData(), data.size())
               && ftruncate(fd, data.size()) == 0 && fsync(fd) == 0;
    };
    if (ok && !store(bytes)) {
        store(original);
        ok = false;
    }
    return close(fd) == 0 && ok;
}

bool saveDocument(ANativeActivity* activity, const DocumentDestination& destination, const ByteArray& bytes,
                  const char* mime, const char* filename)
{
    if (bytes.empty()) {
        discardDocument(activity->env, activity->clazz, destination);
        return false;
    }
    return writeDocument(activity->env, activity->clazz, destination, mime, filename, [&](int fd) {
        return writeBytes(fd, bytes.constData(), bytes.size());
    });
}

bool copyDocument(JNIEnv* env, jobject context, const DocumentDestination& destination, int source, const std::atomic_bool* cancelled)
{
    if (::lseek(source, 0, SEEK_SET) != 0) {
        discardDocument(env, context, destination);
        return false;
    }
    return writeDocument(env, context, destination, nullptr, nullptr, [&](int fd) {
        std::array<uint8_t, 64 * 1024> block;
        while (!cancelled || !cancelled->load()) {
            const ssize_t count = ::read(source, block.data(), block.size());
            if (count == 0) {
                return true;
            }
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count < 0 || !writeBytes(fd, block.data(), static_cast<size_t>(count))) {
                return false;
            }
        }
        return false;
    });
}

void discardDocument(JNIEnv* env, jobject context, const DocumentDestination& destination)
{
    if (destination.folder || destination.uri.empty()) {
        return;
    }
    const JniFrame frame(env);
    if (frame.ready()) {
        const auto resolver = contentResolver(env, context);
        const auto uri = resolver && !env->ExceptionCheck() ? parseDocumentUri(env, destination.uri) : nullptr;
        if (uri && !env->ExceptionCheck()) {
            deleteDocument(env, resolver, uri);
        }
    }
}

int createTemporaryDocument(const std::string& directory)
{
    std::string path = directory + "/document-export-XXXXXX";
    const int fd = mkstemp(path.data());
    if (fd >= 0) {
        (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
        unlink(path.c_str());
    }
    return fd;
}
}
