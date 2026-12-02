// SPDX-License-Identifier: GPL-3.0-only
#include "sound_download.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <utility>
#include <thread>
#include <unistd.h>

namespace muse::android {
namespace {
constexpr char packOrigin[] = "https://raw.githubusercontent.com/Econty/MuseScore-Studio-for-Android/refs/tags/";
constexpr jint timeoutMillis = 8000;
constexpr jint bufferSize = 64 * 1024;

bool failed(JNIEnv* env)
{
    if (!env->ExceptionCheck()) {
        return false;
    }
    env->ExceptionClear();
    return true;
}

// Each transfer owns its local JNI references, connection and input stream.
struct HttpsTransfer {
    explicit HttpsTransfer(JNIEnv* environment) : env(environment), frame(env->PushLocalFrame(32) == 0) {}
    ~HttpsTransfer()
    {
        failed(env);
        if (input) {
            env->CallVoidMethod(input, close);
            failed(env);
        }
        if (connection) {
            env->CallVoidMethod(connection, disconnect);
            failed(env);
        }
        if (frame) {
            env->PopLocalFrame(nullptr);
        }
    }
    JNIEnv* env;
    const bool frame;
    jobject connection = nullptr;
    jobject input = nullptr;
    jmethodID disconnect = nullptr;
    jmethodID close = nullptr;
};

struct PendingFile {
    explicit PendingFile(const std::filesystem::path& target) : name(target.string() + ".part.XXXXXX")
    {
        const int fd = mkstemp(name.data());
        if (fd >= 0) {
            created = true;
            file = fdopen(fd, "wb");
            if (!file) {
                ::close(fd);
            }
        }
    }
    ~PendingFile()
    {
        if (file) {
            std::fclose(file);
        }
        if (created) {
            ::unlink(name.c_str());
        }
    }
    bool install(const std::filesystem::path& target)
    {
        auto* output = std::exchange(file, nullptr);
        return std::fclose(output) == 0 && std::rename(name.c_str(), target.c_str()) == 0;
    }
    std::string name;
    bool created = false;
    std::FILE* file = nullptr;
};
}

SoundDownload::SoundDownload(int frameFd) : m_frameFd(frameFd >= 0 ? fcntl(frameFd, F_DUPFD_CLOEXEC, 0) : -1)
{
}

SoundDownload::~SoundDownload()
{
    if (m_frameFd >= 0) {
        ::close(m_frameFd);
    }
}

std::shared_ptr<SoundDownload> SoundDownload::start(JavaVM* vm, std::filesystem::path cache, std::vector<size_t> packs, int frameFd)
{
    auto job = std::shared_ptr<SoundDownload>(new SoundDownload(frameFd));
    // The worker retains only its own state. Destroying an Activity can cancel
    // immediately even if the network is blocked in a timed read.
    try {
        std::thread([job, vm, cache = std::move(cache), packs = std::move(packs)] {
            JNIEnv* env = nullptr;
            Status result = Status::NetworkError;
            if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
                result = job->run(env, cache, packs);
                vm->DetachCurrentThread();
            }
            job->m_status = result;
            job->notifyFrame();
        }).detach();
    } catch (const std::system_error&) {
        job->m_status = Status::NetworkError;
    }
    return job;
}

void SoundDownload::notifyFrame() const
{
    if (m_frameFd >= 0) {
        const uint64_t value = 1;
        const auto written = ::write(m_frameFd, &value, sizeof(value));
        (void)written;
    }
}

SoundDownload::Status SoundDownload::run(JNIEnv* env, const std::filesystem::path& cache, const std::vector<size_t>& packs)
{
    std::error_code error;
    std::filesystem::create_directories(cache, error);
    if (error) {
        return Status::StorageError;
    }
    uint64_t completed = 0;
    for (const size_t pack : packs) {
        if (m_cancelled) {
            return Status::Cancelled;
        }
        if (!soundPackInstalled(cache, pack)) {
            const Status status = download(env, cache, pack, completed);
            if (status != Status::Ready) {
                return status;
            }
        }
        completed += soundPacks[pack].bytes;
        m_received = completed;
        notifyFrame();
    }
    return Status::Ready;
}

SoundDownload::Status SoundDownload::download(JNIEnv* env, const std::filesystem::path& cache, size_t pack, uint64_t completed)
{
    const auto& info = soundPacks[pack];
    HttpsTransfer transfer(env);
    if (!transfer.frame) {
        return Status::NetworkError;
    }
    const auto urlClass = env->FindClass("java/net/URL");
    if (!urlClass) {
        return Status::NetworkError;
    }
    const auto connectionClass = env->FindClass("javax/net/ssl/HttpsURLConnection");
    if (!connectionClass) {
        return Status::NetworkError;
    }
    const auto streamClass = env->FindClass("java/io/InputStream");
    if (!streamClass) {
        return Status::NetworkError;
    }
    const auto digestClass = env->FindClass("java/security/MessageDigest");

    if (!digestClass) {
        return Status::IntegrityError;
    }

    const auto urlConstructor = env->GetMethodID(urlClass, "<init>", "(Ljava/lang/String;)V");
    const auto open = env->GetMethodID(urlClass, "openConnection", "()Ljava/net/URLConnection;");
    const auto redirects = env->GetMethodID(connectionClass, "setInstanceFollowRedirects", "(Z)V");
    const auto connectTimeout = env->GetMethodID(connectionClass, "setConnectTimeout", "(I)V");
    const auto readTimeout = env->GetMethodID(connectionClass, "setReadTimeout", "(I)V");
    const auto response = env->GetMethodID(connectionClass, "getResponseCode", "()I");
    const auto input = env->GetMethodID(connectionClass, "getInputStream", "()Ljava/io/InputStream;");
    transfer.disconnect = env->GetMethodID(connectionClass, "disconnect", "()V");
    transfer.close = env->GetMethodID(streamClass, "close", "()V");
    const auto read = env->GetMethodID(streamClass, "read", "([B)I");
    const auto digestFactory = env->GetStaticMethodID(digestClass, "getInstance", "(Ljava/lang/String;)Ljava/security/MessageDigest;");
    const auto digestUpdate = env->GetMethodID(digestClass, "update", "([BII)V");
    const auto digestFinish = env->GetMethodID(digestClass, "digest", "()[B");

    const std::string address = std::string(packOrigin) + soundPackRelease + '/' + info.filename;
    const auto urlString = env->NewStringUTF(address.c_str());
    if (failed(env) || !urlString) {
        return Status::NetworkError;
    }
    const auto url = env->NewObject(urlClass, urlConstructor, urlString);
    if (failed(env) || !url) {
        return Status::NetworkError;
    }
    transfer.connection = env->CallObjectMethod(url, open);
    if (failed(env) || !transfer.connection) {
        return Status::NetworkError;
    }
    env->CallVoidMethod(transfer.connection, redirects, JNI_FALSE);
    if (failed(env)) {
        return Status::NetworkError;
    }
    env->CallVoidMethod(transfer.connection, connectTimeout, timeoutMillis);
    if (failed(env)) {
        return Status::NetworkError;
    }
    env->CallVoidMethod(transfer.connection, readTimeout, timeoutMillis);
    if (failed(env)) {
        return Status::NetworkError;
    }
    const jint code = env->CallIntMethod(transfer.connection, response);
    if (failed(env) || code != 200) {
        return Status::NetworkError;
    }
    transfer.input = env->CallObjectMethod(transfer.connection, input);
    if (failed(env) || !transfer.input) {
        return Status::NetworkError;
    }

    const auto algorithm = env->NewStringUTF("SHA-256");
    if (failed(env) || !algorithm) {
        return Status::IntegrityError;
    }
    const auto digest = env->CallStaticObjectMethod(digestClass, digestFactory, algorithm);
    if (failed(env) || !digest) {
        return Status::IntegrityError;
    }
    const auto javaBuffer = env->NewByteArray(bufferSize);
    if (failed(env) || !javaBuffer) {
        return Status::NetworkError;
    }
    const auto path = soundPackPath(cache, pack);
    PendingFile output(path);
    if (!output.file) {
        return Status::StorageError;
    }

    std::array<jbyte, bufferSize> buffer;
    uint64_t size = 0;
    using Clock = std::chrono::steady_clock;
    auto lastUpdate = Clock::now();
    const auto deadline = lastUpdate + std::chrono::minutes(10);
    for (;;) {
        if (m_cancelled) {
            return Status::Cancelled;
        }
        if (Clock::now() > deadline) {
            return Status::NetworkError;
        }
        const int count = env->CallIntMethod(transfer.input, read, javaBuffer);
        if (failed(env)) {
            return Status::NetworkError;
        }
        if (count < 0) {
            break;
        }
        if (count > bufferSize || size + count > info.bytes) {
            return Status::IntegrityError;
        }
        env->GetByteArrayRegion(javaBuffer, 0, count, buffer.data());
        if (failed(env)) {
            return Status::NetworkError;
        }
        if (std::fwrite(buffer.data(), 1, count, output.file) != static_cast<size_t>(count)) {
            return Status::StorageError;
        }
        env->CallVoidMethod(digest, digestUpdate, javaBuffer, 0, count);
        if (failed(env)) {
            return Status::IntegrityError;
        }
        size += count;
        m_received = completed + size;
        const auto now = Clock::now();
        if (now - lastUpdate >= std::chrono::milliseconds(100)) {
            notifyFrame();
            lastUpdate = now;
        }
    }
    if (size != info.bytes) {
        return Status::IntegrityError;
    }

    const auto hash = static_cast<jbyteArray>(env->CallObjectMethod(digest, digestFinish));
    if (failed(env) || !hash || env->GetArrayLength(hash) != 32) {
        return Status::IntegrityError;
    }
    std::array<jbyte, 32> bytes;
    env->GetByteArrayRegion(hash, 0, bytes.size(), bytes.data());
    if (failed(env)) {
        return Status::IntegrityError;
    }
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < bytes.size(); ++i) {
        const auto byte = static_cast<uint8_t>(bytes[i]);
        if (info.sha256[2 * i] != hex[byte >> 4] || info.sha256[2 * i + 1] != hex[byte & 15]) {
            return Status::IntegrityError;
        }
    }
    if (m_cancelled) {
        return Status::Cancelled;
    }
    return output.install(path) ? Status::Ready : Status::StorageError;
}
}
