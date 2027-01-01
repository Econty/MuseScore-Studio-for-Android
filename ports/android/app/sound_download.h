// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <map>

#include <jni.h>

#include "package_transfer.h"

namespace muse::android {
// Startup prefetch; the worker holds no Activity or GL objects.
class LessonCovers
{
public:
    using Images = std::map<int, std::vector<uint8_t>>;
    static std::shared_ptr<LessonCovers> start(JavaVM* vm, std::vector<std::string> ids, int frameFd, std::filesystem::path cache);
    bool finished() const { return m_finished.load(); }
    Images take();

private:
    Images m_images;
    std::mutex m_mutex;
    std::atomic<bool> m_finished = false;
};

class PackageDownload
{
public:
    using Status = PackageStatus;

    static std::shared_ptr<PackageDownload> start(JavaVM* vm, std::filesystem::path appRoot, std::vector<PackageId> packs, int frameFd);
    // Existing automatic playback/export workflow uses the same job.
    static std::shared_ptr<PackageDownload> start(JavaVM* vm, std::filesystem::path soundCache, std::vector<size_t> packs, int frameFd);
    ~PackageDownload();
    void cancel() { m_cancelled = true; }
    Status status() const { return m_status.load(); }
    bool reconnecting() const;
    uint64_t received() const;
    std::vector<PackageProgress> snapshots() const;
    // Read only an exact verified installed language package from the private
    // versioned cache. Empty is unavailable/corrupt; never activate on size alone.
    static std::vector<uint8_t> readLanguage(JavaVM* vm,const std::filesystem::path& appRoot,InterfaceLanguage language);
    // Detect verified current/old caches once on Components entry.
    static std::vector<uint8_t> readCurrentLanguage(JavaVM* vm,const std::filesystem::path& appRoot,InterfaceLanguage language);
    static std::vector<uint8_t> readLegacyLanguage(JavaVM* vm,const std::filesystem::path& appRoot,InterfaceLanguage language);

private:
    struct Item {
        PackageId id;
        uint64_t bytes;
        std::atomic<uint64_t> received{0};
        std::atomic<PackagePhase> phase{PackagePhase::Queued};
        std::atomic<PackageStatus> result{PackageStatus::Running};
        explicit Item(PackageSpec spec):id(spec.id),bytes(spec.bytes){}
    };
    explicit PackageDownload(int frameFd);
    void notifyFrame() const;
    Status run(JavaVM* vm, const std::filesystem::path& appRoot);
    Status download(JNIEnv* env, const std::filesystem::path& appRoot, Item& item);

    const int m_frameFd;
    std::atomic<bool> m_cancelled = false;
    std::vector<std::unique_ptr<Item>> m_items;
    std::atomic<Status> m_status = Status::Running;
};
using SoundDownload = PackageDownload;
}
