// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <map>

#include <jni.h>

#include "sound_packs.h"

namespace muse::android {
// Only requested on opening Learn. The worker holds no Activity or GL objects.
class LessonCovers
{
public:
    using Images = std::map<int, std::vector<uint8_t>>;
    static std::shared_ptr<LessonCovers> start(JavaVM* vm, std::vector<std::string> ids, int frameFd);
    Images take();

private:
    Images m_images;
    std::mutex m_mutex;
};

class SoundDownload
{
public:
    enum class Status { Running, Ready, NetworkError, StorageError, IntegrityError, Cancelled };

    static std::shared_ptr<SoundDownload> start(JavaVM* vm, std::filesystem::path cache, std::vector<size_t> packs, int frameFd);
    ~SoundDownload();
    void cancel() { m_cancelled = true; }
    Status status() const { return m_status.load(); }
    bool reconnecting() const { return m_waiting.load() > 0; }
    uint64_t received() const { return m_received.load(); }

private:
    explicit SoundDownload(int frameFd);
    void notifyFrame() const;
    Status run(JavaVM* vm, const std::filesystem::path& cache, std::vector<size_t>& packs);
    Status download(JNIEnv* env, const std::filesystem::path& cache, size_t pack);

    const int m_frameFd;
    std::atomic<bool> m_cancelled = false;
    std::atomic<int> m_waiting = 0;
    std::atomic<uint64_t> m_received = 0;
    std::atomic<Status> m_status = Status::Running;
};
}
