// SPDX-License-Identifier: GPL-3.0-only
#include "sound_download.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace muse::android {
namespace {
constexpr char packOrigin[] = "https://raw.githubusercontent.com/Econty/MuseScore-Studio-for-Android/refs/tags/";
constexpr jint timeoutMillis = 8000;
constexpr jint bufferSize = 128 * 1024;
constexpr size_t concurrentPacks = 4;
using Status = SoundDownload::Status;
using namespace std::chrono_literals;

bool failed(JNIEnv* env)
{
    if (!env->ExceptionCheck()) {
        return false;
    }
    env->ExceptionClear();
    return true;
}

struct LocalFrame {
    JNIEnv* env;
    bool valid = env->PushLocalFrame(32) == 0;
    ~LocalFrame()
    {
        failed(env);
        if (valid) {
            env->PopLocalFrame(nullptr);
        }
    }
};

struct HttpsTransfer {
    JNIEnv* env;
    jobject connection = nullptr;
    jobject input = nullptr;
    jmethodID disconnect = nullptr;
    jmethodID close = nullptr;

    ~HttpsTransfer()
    {
        failed(env);
        if (input && close) {
            env->CallVoidMethod(input, close);
            failed(env);
        }
        if (connection && disconnect) {
            env->CallVoidMethod(connection, disconnect);
            failed(env);
        }
    }
};

struct File {
    const int fd;
    ~File()
    {
        if (fd >= 0) {
            ::close(fd);
        }
    }
};

enum class TransferResult { Complete, Retry, Unavailable, StorageError, Cancelled };

TransferResult receive(JNIEnv* env, const std::string& url, const File& file, uint64_t offset, uint64_t size,
                       const std::atomic<bool>& cancelled, std::atomic<uint64_t>& received, auto notify, std::vector<uint8_t>* cover = nullptr)
{
    const LocalFrame frame { env };
    if (!frame.valid) {
        return TransferResult::Unavailable;
    }
    HttpsTransfer transfer { env };
    const auto urlClass = env->FindClass("java/net/URL");
    const auto connectionClass = env->FindClass("javax/net/ssl/HttpsURLConnection");
    const auto streamClass = env->FindClass("java/io/InputStream");
    if (failed(env) || !urlClass || !connectionClass || !streamClass) {
        return TransferResult::Unavailable;
    }

    const auto create = env->GetMethodID(urlClass, "<init>", "(Ljava/lang/String;)V");
    const auto open = env->GetMethodID(urlClass, "openConnection", "()Ljava/net/URLConnection;");
    const auto redirects = env->GetMethodID(connectionClass, "setInstanceFollowRedirects", "(Z)V");
    const auto connectTimeout = env->GetMethodID(connectionClass, "setConnectTimeout", "(I)V");
    const auto readTimeout = env->GetMethodID(connectionClass, "setReadTimeout", "(I)V");
    const auto setHeader = env->GetMethodID(connectionClass, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V");
    const auto getHeader = env->GetMethodID(connectionClass, "getHeaderField", "(Ljava/lang/String;)Ljava/lang/String;");
    const auto response = env->GetMethodID(connectionClass, "getResponseCode", "()I");
    const auto input = env->GetMethodID(connectionClass, "getInputStream", "()Ljava/io/InputStream;");
    transfer.disconnect = env->GetMethodID(connectionClass, "disconnect", "()V");
    transfer.close = env->GetMethodID(streamClass, "close", "()V");
    const auto read = env->GetMethodID(streamClass, "read", "([B)I");
    if (failed(env)) {
        return TransferResult::Unavailable;
    }

    const auto urlString = env->NewStringUTF(url.c_str());
    if (failed(env) || !urlString) {
        return TransferResult::Unavailable;
    }
    const auto address = env->NewObject(urlClass, create, urlString);
    if (failed(env) || !address) {
        return TransferResult::Unavailable;
    }
    transfer.connection = env->CallObjectMethod(address, open);
    if (failed(env) || !transfer.connection) {
        return TransferResult::Retry;
    }
    env->CallVoidMethod(transfer.connection, redirects, JNI_FALSE);
    env->CallVoidMethod(transfer.connection, connectTimeout, timeoutMillis);
    env->CallVoidMethod(transfer.connection, readTimeout, timeoutMillis);
    const auto encoding = env->NewStringUTF("Accept-Encoding");
    const auto identity = env->NewStringUTF("identity");
    if (failed(env) || !encoding || !identity) {
        return TransferResult::Unavailable;
    }
    env->CallVoidMethod(transfer.connection, setHeader, encoding, identity);
    if (offset) {
        const auto range = env->NewStringUTF("Range");
        const auto value = env->NewStringUTF(("bytes=" + std::to_string(offset) + '-' + std::to_string(size - 1)).c_str());
        if (failed(env) || !range || !value) {
            return TransferResult::Unavailable;
        }
        env->CallVoidMethod(transfer.connection, setHeader, range, value);
    }
    if (failed(env)) {
        return TransferResult::Unavailable;
    }
    const jint code = env->CallIntMethod(transfer.connection, response);
    if (failed(env) || code < 0 || code == 403 || code == 408 || code == 429 || code >= 500) {
        return TransferResult::Retry;
    }
    if (code == 206) {
        const auto key = env->NewStringUTF("Content-Range");
        if (failed(env) || !key) {
            return TransferResult::Unavailable;
        }
        const auto header = static_cast<jstring>(env->CallObjectMethod(transfer.connection, getHeader, key));
        if (failed(env) || !header) {
            return TransferResult::Unavailable;
        }
        const char* value = env->GetStringUTFChars(header, nullptr);
        const auto expected = "bytes " + std::to_string(offset) + '-' + std::to_string(size - 1) + '/' + std::to_string(size);
        const bool valid = value && expected == value;
        if (value) {
            env->ReleaseStringUTFChars(header, value);
        }
        if (!valid) {
            return TransferResult::Unavailable;
        }
    } else if (code != 200 || offset) {
        return TransferResult::Unavailable;
    }

    transfer.input = env->CallObjectMethod(transfer.connection, input);
    if (failed(env) || !transfer.input) {
        return TransferResult::Retry;
    }
    const auto javaBuffer = env->NewByteArray(bufferSize);
    if (failed(env) || !javaBuffer) {
        return TransferResult::Unavailable;
    }
    std::array<jbyte, bufferSize> buffer;
    auto lastUpdate = std::chrono::steady_clock::now();
    notify(true);
    while (offset < size && !cancelled) {
        const int count = env->CallIntMethod(transfer.input, read, javaBuffer);
        if (cover && count == -1 && !failed(env) && !cover->empty()) {
            return TransferResult::Complete;
        }
        if (failed(env) || count <= 0) {
            return TransferResult::Retry;
        }
        if (count > bufferSize || static_cast<uint64_t>(count) > size - offset) {
            return TransferResult::Unavailable;
        }
        env->GetByteArrayRegion(javaBuffer, 0, count, buffer.data());
        if (failed(env)) {
            return TransferResult::Unavailable;
        }
        if (cover) {
            cover->insert(cover->end(), buffer.data(), buffer.data() + count);
            offset += count;
            continue;
        }
        for (int position = 0; position < count;) {
            const auto written = ::write(file.fd, buffer.data() + position, count - position);
            if (written < 0 && errno == EINTR) {
                continue;
            }
            if (written <= 0) {
                return TransferResult::StorageError;
            }
            position += written;
            offset += written;
            received += written;
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - lastUpdate >= 100ms) {
            notify(true);
            lastUpdate = now;
        }
    }
    return cancelled ? TransferResult::Cancelled : TransferResult::Complete;
}

bool hashMatches(JNIEnv* env, const File& file, const char* expected)
{
    const LocalFrame frame { env };
    if (!frame.valid || ::lseek(file.fd, 0, SEEK_SET) < 0) {
        return false;
    }
    const auto type = env->FindClass("java/security/MessageDigest");
    if (failed(env) || !type) {
        return false;
    }
    const auto instance = env->GetStaticMethodID(type, "getInstance", "(Ljava/lang/String;)Ljava/security/MessageDigest;");
    const auto update = env->GetMethodID(type, "update", "([BII)V");
    const auto digest = env->GetMethodID(type, "digest", "()[B");
    const auto algorithm = env->NewStringUTF("SHA-256");
    if (failed(env) || !algorithm) {
        return false;
    }
    const auto hash = env->CallStaticObjectMethod(type, instance, algorithm);
    const auto block = env->NewByteArray(bufferSize);
    if (failed(env) || !hash || !block) {
        return false;
    }
    std::array<jbyte, bufferSize> buffer;
    for (;;) {
        const auto count = ::read(file.fd, buffer.data(), buffer.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            return false;
        }
        if (!count) {
            break;
        }
        env->SetByteArrayRegion(block, 0, count, buffer.data());
        if (failed(env)) {
            return false;
        }
        env->CallVoidMethod(hash, update, block, 0, static_cast<jint>(count));
        if (failed(env)) {
            return false;
        }
    }
    const auto bytes = static_cast<jbyteArray>(env->CallObjectMethod(hash, digest));
    if (failed(env) || !bytes || env->GetArrayLength(bytes) != 32) {
        return false;
    }
    std::array<jbyte, 32> result;
    env->GetByteArrayRegion(bytes, 0, result.size(), result.data());
    if (failed(env)) {
        return false;
    }
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < result.size(); ++i) {
        const auto byte = static_cast<uint8_t>(result[i]);
        if (expected[2 * i] != digits[byte >> 4] || expected[2 * i + 1] != digits[byte & 15]) {
            return false;
        }
    }
    return true;
}
}

LessonCovers::Images LessonCovers::take()
{
    std::lock_guard lock(m_mutex);
    Images images;
    images.swap(m_images);
    return images;
}

std::shared_ptr<LessonCovers> LessonCovers::start(JavaVM* vm, std::vector<std::string> ids, int frameFd)
{
    auto result = std::make_shared<LessonCovers>();
    const int fd = frameFd < 0 ? -1 : fcntl(frameFd, F_DUPFD_CLOEXEC, 0);
    try {
        std::thread([vm, fd, owner = std::weak_ptr(result), ids = std::move(ids)] {
            const File notification { fd };
            JNIEnv* env = nullptr;
            if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
                return;
            }
            std::atomic<bool> cancelled = false;
            std::atomic<uint64_t> received = 0;
            int failures = 0;
            for (size_t i = 0; i < ids.size() && !owner.expired() && failures < 3; ++i) {
                const auto url = "https://i.ytimg.com/vi/" + ids[i] + "/mqdefault.jpg";
                std::vector<uint8_t> bytes;
                constexpr size_t limit = 128 * 1024;
                if (receive(env, url, File { -1 }, 0, limit, cancelled, received, [](bool) {}, &bytes) != TransferResult::Complete
                    || bytes.size() >= limit || bytes.size() < 4 || bytes[0] != 0xff || bytes[1] != 0xd8) {
                    ++failures;
                    continue;
                }
                failures = 0;
                if (auto target = owner.lock()) {
                    std::lock_guard lock(target->m_mutex);
                    target->m_images.emplace(int(i), std::move(bytes));
                    const uint64_t one = 1;
                    if (fd >= 0) {
                        const auto written = ::write(fd, &one, sizeof(one));
                        (void)written;
                    }
                }
            }
            vm->DetachCurrentThread();
        }).detach();
    } catch (const std::system_error&) {
        if (fd >= 0) {
            ::close(fd);
        }
    }
    return result;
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
    try {
        std::thread([job, vm, cache = std::move(cache), packs = std::move(packs)]() mutable {
            job->m_status = job->run(vm, cache, packs);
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

Status SoundDownload::run(JavaVM* vm, const std::filesystem::path& cache, std::vector<size_t>& packs)
{
    if (!vm) {
        return Status::NetworkError;
    }
    std::error_code error;
    std::filesystem::create_directories(cache, error);
    if (error) {
        return Status::StorageError;
    }
    std::sort(packs.begin(), packs.end());
    packs.erase(std::unique(packs.begin(), packs.end()), packs.end());
    if (!packs.empty() && packs.back() >= soundPackCount) {
        return Status::IntegrityError;
    }
    std::stable_sort(packs.begin(), packs.end(), [](size_t a, size_t b) { return soundPacks[a].bytes > soundPacks[b].bytes; });

    std::atomic<size_t> next = 0;
    std::atomic<Status> result = Status::Ready;
    const auto fail = [&](Status status) {
        Status expected = Status::Ready;
        result.compare_exchange_strong(expected, status);
        m_cancelled = true;
    };
    const auto worker = [&] {
        JNIEnv* env = nullptr;
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            fail(Status::NetworkError);
            return;
        }
        while (!m_cancelled) {
            const auto index = next.fetch_add(1);
            if (index >= packs.size()) {
                break;
            }
            const auto status = download(env, cache, packs[index]);
            if (status != Status::Ready) {
                if (status != Status::Cancelled) {
                    fail(status);
                }
                break;
            }
        }
        vm->DetachCurrentThread();
    };
    std::vector<std::thread> workers;
    try {
        for (size_t i = 1, count = std::min(concurrentPacks, packs.size()); i < count; ++i) {
            workers.emplace_back(worker);
        }
        if (!packs.empty()) {
            worker();
        }
    } catch (const std::system_error&) {
        fail(Status::NetworkError);
    }
    for (auto& thread : workers) {
        thread.join();
    }
    return result != Status::Ready ? result.load() : m_cancelled ? Status::Cancelled : Status::Ready;
}

Status SoundDownload::download(JNIEnv* env, const std::filesystem::path& cache, size_t pack)
{
    const auto& info = soundPacks[pack];
    const auto path = soundPackPath(cache, pack);
    const File lock { ::open((path.string() + ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600) };
    if (lock.fd < 0) {
        return Status::StorageError;
    }
    while (!m_cancelled && ::flock(lock.fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno != EWOULDBLOCK && errno != EINTR) {
            return Status::StorageError;
        }
        std::this_thread::sleep_for(100ms);
    }
    if (m_cancelled) {
        return Status::Cancelled;
    }
    if (soundPackInstalled(cache, pack)) {
        m_received += info.bytes;
        notifyFrame();
        return Status::Ready;
    }

    const auto partial = path.string() + '.' + info.sha256 + ".part";
    const File output { ::open(partial.c_str(), O_CREAT | O_RDWR | O_APPEND | O_CLOEXEC, 0600) };
    struct stat fileInfo {};
    if (output.fd < 0 || ::fstat(output.fd, &fileInfo) != 0) {
        return Status::StorageError;
    }
    if (static_cast<uint64_t>(fileInfo.st_size) > info.bytes) {
        if (::ftruncate(output.fd, 0) != 0) {
            return Status::StorageError;
        }
        fileInfo.st_size = 0;
    }
    auto offset = static_cast<uint64_t>(fileInfo.st_size);
    m_received += offset;
    notifyFrame();

    const auto url = std::string(packOrigin) + soundPackRelease + '/' + info.filename;
    auto delay = 500ms;
    bool waiting = false;
    const auto report = [&](bool connected) {
        if (waiting && connected) {
            --m_waiting;
            waiting = false;
        }
        notifyFrame();
    };
    while (offset < info.bytes && !m_cancelled) {
        const auto attempt = receive(env, url, output, offset, info.bytes, m_cancelled, m_received, report);
        if (waiting) {
            --m_waiting;
            waiting = false;
        }
        switch (attempt) {
        case TransferResult::Complete: offset = info.bytes; continue;
        case TransferResult::Unavailable: return Status::NetworkError;
        case TransferResult::StorageError: return Status::StorageError;
        case TransferResult::Cancelled: return Status::Cancelled;
        case TransferResult::Retry: break;
        }
        if (::fstat(output.fd, &fileInfo) != 0) {
            return Status::StorageError;
        }
        if (static_cast<uint64_t>(fileInfo.st_size) > offset) {
            delay = 500ms;
            offset = fileInfo.st_size;
        }
        ++m_waiting;
        waiting = true;
        notifyFrame();
        for (auto elapsed = 0ms; elapsed < delay && !m_cancelled; elapsed += 100ms) {
            std::this_thread::sleep_for(100ms);
        }
        delay = std::min(delay * 2, 8000ms);
    }
    if (waiting) {
        --m_waiting;
    }
    if (m_cancelled) {
        return Status::Cancelled;
    }

    if (!hashMatches(env, output, info.sha256)) {
        ::unlink(partial.c_str());
        return Status::IntegrityError;
    }
    if (::fsync(output.fd) != 0 || ::rename(partial.c_str(), path.c_str()) != 0) {
        return Status::StorageError;
    }
    notifyFrame();
    return Status::Ready;
}
}
