// SPDX-License-Identifier: GPL-3.0-only
#include "sound_download.h"
#include "windows_compat.h"

#include <winhttp.h>
#include <bcrypt.h>
#include <array>
#include <chrono>
#include <fstream>
#include <thread>

namespace muse::android {
namespace {
using Status = SoundDownload::Status;
using namespace std::chrono_literals;
constexpr wchar_t host[] = L"raw.githubusercontent.com";
constexpr wchar_t origin[] = L"/Econty/MuseScore-Studio-for-Android/refs/tags/";
std::wstring widen(const char* text) { return std::wstring(text, text + std::strlen(text)); }
struct Internet {
    HINTERNET handle = nullptr;
    ~Internet() { if (handle) WinHttpCloseHandle(handle); }
    explicit operator bool() const { return handle != nullptr; }
};
struct FileLock {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~FileLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
bool hashMatches(const std::filesystem::path& path, const char* expected)
{
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::array<unsigned char, 32> digest{};
    DWORD size = 0, bytes = 0;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    bool ok = BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&size), sizeof(size), &bytes, 0) >= 0;
    std::vector<unsigned char> object(ok ? size : 0);
    if (ok) ok = BCryptCreateHash(algorithm, &hash, object.data(), size, nullptr, 0, 0) >= 0;
    std::ifstream input(path, std::ios::binary);
    ok = ok && bool(input);
    std::array<unsigned char, 128 * 1024> block{};
    while (ok && input) {
        input.read(reinterpret_cast<char*>(block.data()), block.size());
        if (!input.gcount()) break;
        ok = BCryptHashData(hash, block.data(), static_cast<ULONG>(input.gcount()), 0) >= 0;
    }
    ok = ok && input.eof() && !input.bad() && BCryptFinishHash(hash, digest.data(), digest.size(), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) return false;
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < digest.size(); ++i) {
        if (expected[2*i] != digits[digest[i] >> 4] || expected[2*i+1] != digits[digest[i] & 15]) return false;
    }
    return true;
}
enum class Transfer { Complete, Retry, Restart, Unavailable, Storage, Cancelled };
Transfer receive(const SoundPack& pack, const std::filesystem::path& part, uint64_t offset,
                 const std::atomic<bool>& cancelled, std::atomic<uint64_t>& received, auto notify)
{
    Internet session{WinHttpOpen(L"MuseScore-Studio-Port/Windows", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session) return Transfer::Retry;
    WinHttpSetTimeouts(session.handle, 8000, 8000, 8000, 8000);
    Internet connection{WinHttpConnect(session.handle, host, INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection) return Transfer::Retry;
    const std::wstring path = std::wstring(origin) + widen(soundPackRelease) + L"/" + widen(pack.filename);
    Internet request{WinHttpOpenRequest(connection.handle, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    if (!request) return Transfer::Retry;
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!WinHttpSetOption(request.handle, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect))) return Transfer::Unavailable;
    std::wstring headers = L"Accept-Encoding: identity\r\n";
    if (offset) headers += L"Range: bytes=" + std::to_wstring(offset) + L"-" + std::to_wstring(pack.bytes-1) + L"\r\n";
    if (!WinHttpSendRequest(request.handle, headers.c_str(), static_cast<DWORD>(headers.size()), nullptr, 0, 0, 0)
        || !WinHttpReceiveResponse(request.handle, nullptr)) return Transfer::Retry;
    DWORD code = 0, length = sizeof(code);
    if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &code, &length, WINHTTP_NO_HEADER_INDEX)) return Transfer::Retry;
    if (code == 403 || code == 408 || code == 429 || code >= 500) return Transfer::Retry;
    if (offset && (code == 200 || code == 416)) return Transfer::Restart;
    if (code == 206) {
        wchar_t range[128]{};
        length = sizeof(range);
        const auto expected = L"bytes " + std::to_wstring(offset) + L"-" + std::to_wstring(pack.bytes-1) + L"/" + std::to_wstring(pack.bytes);
        if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_CONTENT_RANGE, WINHTTP_HEADER_NAME_BY_INDEX,
                                 range, &length, WINHTTP_NO_HEADER_INDEX) || expected != range) return Transfer::Unavailable;
    } else if (code != 200) return Transfer::Unavailable;
    std::ofstream output(part, std::ios::binary | std::ios::app);
    if (!output) return Transfer::Storage;
    std::array<char, 128 * 1024> block{};
    notify();
    while (offset < pack.bytes && !cancelled) {
        DWORD count = 0;
        if (!WinHttpReadData(request.handle, block.data(), static_cast<DWORD>(block.size()), &count) || !count) return Transfer::Retry;
        if (count > pack.bytes-offset) return Transfer::Unavailable;
        output.write(block.data(), count);
        output.flush();
        if (!output) return Transfer::Storage;
        offset += count;
        received += count;
        notify();
    }
    if (cancelled) return Transfer::Cancelled;
    DWORD extra = 0;
    if (!WinHttpReadData(request.handle, block.data(), 1, &extra)) return Transfer::Retry;
    return extra ? Transfer::Unavailable : Transfer::Complete;
}
}

LessonCovers::Images LessonCovers::take()
{
    std::lock_guard lock(m_mutex);
    Images out;
    out.swap(m_images);
    return out;
}
std::shared_ptr<LessonCovers> LessonCovers::start(JavaVM*, std::vector<std::string>, int)
{
    return std::make_shared<LessonCovers>();
}
SoundDownload::SoundDownload(int frameFd) : m_frameFd(frameFd) {}
SoundDownload::~SoundDownload() = default;
void SoundDownload::notifyFrame() const
{
    const uint64_t n = 1;
    if (m_frameFd >= 0) host_write(m_frameFd, &n, sizeof(n));
}
std::shared_ptr<SoundDownload> SoundDownload::start(JavaVM*, std::filesystem::path cache, std::vector<size_t> packs, int fd)
{
    auto job = std::shared_ptr<SoundDownload>(new SoundDownload(fd));
    try {
        std::thread([job, cache = std::move(cache), packs = std::move(packs)]() mutable {
            try { job->m_status = job->run(nullptr, cache, packs); }
            catch (...) { job->m_status = Status::StorageError; }
            job->notifyFrame();
        }).detach();
    } catch (...) { job->m_status = Status::StorageError; job->notifyFrame(); }
    return job;
}
Status SoundDownload::run(JavaVM*, const std::filesystem::path& cache, std::vector<size_t>& packs)
{
    std::error_code error;
    std::filesystem::create_directories(cache, error);
    if (error) return Status::StorageError;
    std::sort(packs.begin(), packs.end());
    packs.erase(std::unique(packs.begin(), packs.end()), packs.end());
    if (!packs.empty() && packs.back() >= soundPackCount) return Status::IntegrityError;
    std::stable_sort(packs.begin(), packs.end(), [](size_t a, size_t b) { return soundPacks[a].bytes > soundPacks[b].bytes; });
    std::atomic<size_t> next{0};
    std::atomic<Status> result{Status::Ready};
    auto worker = [&] {
        while (!m_cancelled) {
            size_t index = next.fetch_add(1);
            if (index >= packs.size()) break;
            Status status;
            try { status = download(nullptr, cache, packs[index]); }
            catch (...) { status = Status::StorageError; }
            if (status != Status::Ready) {
                if (status != Status::Cancelled) { auto expected = Status::Ready; result.compare_exchange_strong(expected, status); }
                m_cancelled = true;
                break;
            }
        }
    };
    std::vector<std::thread> workers;
    try {
        for (size_t i = 1; i < std::min<size_t>(4, packs.size()); ++i) workers.emplace_back(worker);
        worker();
    } catch (...) { result = Status::StorageError; m_cancelled = true; }
    for (auto& thread : workers) thread.join();
    return result != Status::Ready ? result.load() : m_cancelled ? Status::Cancelled : Status::Ready;
}
Status SoundDownload::download(JNIEnv*, const std::filesystem::path& cache, size_t index)
{
    const auto& pack = soundPacks[index];
    auto path = soundPackPath(cache, index);
    auto lockPath = path; lockPath += L".lock";
    FileLock lock;
    while (!m_cancelled) {
        lock.handle = CreateFileW(lockPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lock.handle != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_SHARING_VIOLATION) return Status::StorageError;
        std::this_thread::sleep_for(100ms);
    }
    if (m_cancelled) return Status::Cancelled;
    if (soundPackInstalled(cache, index) && hashMatches(path, pack.sha256)) {
        m_received += pack.bytes; notifyFrame(); return Status::Ready;
    }
    auto part = path; part += L"." + widen(pack.sha256) + L".part";
    std::error_code error;
    uint64_t offset = std::filesystem::file_size(part, error);
    if (error || offset > pack.bytes) {
        std::ofstream reset(part, std::ios::binary | std::ios::trunc);
        if (!reset) return Status::StorageError;
        offset = 0;
    }
    m_received += offset; notifyFrame();
    for (int failures = 0; offset < pack.bytes && !m_cancelled;) {
        const auto transfer = receive(pack, part, offset, m_cancelled, m_received, [this] { notifyFrame(); });
        if (transfer == Transfer::Storage) return Status::StorageError;
        if (transfer == Transfer::Cancelled) return Status::Cancelled;
        if (transfer == Transfer::Unavailable) return Status::NetworkError;
        auto previous = offset;
        offset = std::filesystem::file_size(part, error);
        if (error || offset > pack.bytes) return Status::StorageError;
        if (transfer == Transfer::Restart) {
            std::ofstream reset(part, std::ios::binary | std::ios::trunc);
            if (!reset) return Status::StorageError;
            m_received -= offset;
            offset = 0;
        }
        if (transfer == Transfer::Complete || offset == pack.bytes) break;
        failures = offset > previous ? 0 : failures+1;
        if (failures >= 4) return Status::NetworkError;
        ++m_waiting; notifyFrame();
        for (int i = 0; i < 5 * (1 << failures) && !m_cancelled; ++i) std::this_thread::sleep_for(100ms);
        --m_waiting; notifyFrame();
    }
    if (m_cancelled) return Status::Cancelled;
    if (!hashMatches(part, pack.sha256)) {
        std::filesystem::remove(part, error);
        return Status::IntegrityError;
    }
    if (!MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return Status::StorageError;
    notifyFrame();
    return Status::Ready;
}
}


