// SPDX-License-Identifier: GPL-3.0-only
#include "recent_scores.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace muse::android {
namespace {
namespace fs = std::filesystem;
constexpr size_t maxRecentEntries = 8;
constexpr size_t maxLibraryEntries = 128;
constexpr uintmax_t maxStoredBytes = 128 * 1024 * 1024;
constexpr uintmax_t maxLibraryBytes = 512 * 1024 * 1024;
constexpr size_t maxTitleBytes = 4096;
constexpr auto extension = ".recent";

struct Record
{
    std::string id;
    String title;
    fs::file_time_type modified;
    uintmax_t bytes = 0;
};

String readTitle(std::ifstream& file)
{
    uint32_t size = 0;
    if (!file.read(reinterpret_cast<char*>(&size), sizeof(size)) || !size || size > maxTitleBytes) {
        return {};
    }
    std::string text(size, '\0');
    return file.read(text.data(), size) ? String::fromUtf8(text) : String();
}

std::vector<Record> records(const fs::path& directory)
{
    std::vector<Record> result;
    std::error_code error;
    for (auto item = fs::directory_iterator(directory, error); !error && item != fs::directory_iterator(); item.increment(error)) {
        if (item->path().extension() != extension) {
            continue;
        }
        std::error_code status;
        const auto modified = item->last_write_time(status);
        if (status) {
            continue;
        }
        const auto bytes = item->file_size(status);
        if (status) {
            continue;
        }
        std::ifstream file(item->path(), std::ios::binary);
        result.push_back({ item->path().stem().string(), readTitle(file), modified, bytes });
    }
    std::sort(result.begin(), result.end(), [](const auto& first, const auto& second) {
        return first.modified != second.modified ? first.modified > second.modified : first.id > second.id;
    });
    return result;
}

class CacheLock
{
public:
    explicit CacheLock(const fs::path& directory)
        : m_fd(::open((directory / ".lock").c_str(), O_CREAT | O_CLOEXEC | O_RDWR, 0600))
    {
        if (m_fd >= 0) {
            m_locked = flock(m_fd, LOCK_EX) == 0;
        }
    }

    ~CacheLock()
    {
        if (m_fd >= 0) {
            close(m_fd);
        }
    }

    explicit operator bool() const { return m_locked; }

private:
    int m_fd;
    bool m_locked = false;
};

bool validId(std::string_view id)
{
    constexpr std::string_view allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
    return !id.empty() && id.size() <= 32 && id.find_first_not_of(allowed) == std::string_view::npos;
}
}

RecentScores::RecentScores(const char* dataPath, Storage storage) : m_storage(storage)
{
    if (dataPath && *dataPath) {
        m_directory = fs::path(dataPath) / (storage == Storage::Library ? "score-library-v1" : "recent-scores-v1");
        refresh();
    }
}

void RecentScores::refresh()
{
    m_entries.clear();
    if (m_directory.empty()) {
        return;
    }
    const auto maxEntries = m_storage == Storage::Library ? maxLibraryEntries : maxRecentEntries;
    for (auto& record : records(m_directory)) {
        if (validId(record.id) && !record.title.empty()) {
            m_entries.push_back({ std::move(record.id), std::move(record.title) });
            if (m_entries.size() == maxEntries) {
                break;
            }
        }
    }
}

ByteArray RecentScores::read(const Entry& entry) const
{
    if (m_directory.empty() || !validId(entry.id)) {
        return {};
    }
    std::ifstream file(m_directory / (entry.id + extension), std::ios::binary | std::ios::ate);
    const auto end = file.tellg();
    if (end < 0 || end > std::streamoff(maxRecentScoreSize + sizeof(uint32_t) + maxTitleBytes)) {
        return {};
    }
    file.seekg(0);
    if (readTitle(file).empty()) {
        return {};
    }
    const auto bytes = end - file.tellg();
    if (bytes <= 0 || bytes > std::streamoff(maxRecentScoreSize)) {
        return {};
    }
    ByteArray contents;
    contents.resize(static_cast<size_t>(bytes));
    return file.read(reinterpret_cast<char*>(contents.data()), bytes) ? contents : ByteArray();
}

std::string RecentScores::remember(const ByteArray& contents, const String& title, std::string_view id)
{
    if (m_directory.empty() || contents.empty() || contents.size() > maxRecentScoreSize || (!id.empty() && !validId(id))) {
        return {};
    }
    std::error_code error;
    fs::create_directories(m_directory, error);
    if (error) {
        return {};
    }
    const CacheLock lock(m_directory);
    if (!lock) {
        return {};
    }

    // Writers hold the same lock across Activities. A leftover temporary file
    // can only be from an interrupted write.
    for (auto item = fs::directory_iterator(m_directory, error); !error && item != fs::directory_iterator(); item.increment(error)) {
        if (item->path().filename().string().starts_with(".tmp-")) {
            std::error_code removal;
            fs::remove(item->path(), removal);
        }
    }

    std::string label = title.left(256).toStdString();
    if (label.empty()) {
        label = "Untitled score";
    }
    if (m_storage == Storage::Library) {
        const uintmax_t available = maxLibraryBytes - sizeof(uint32_t) - label.size() - contents.size();
        uintmax_t total = 0;
        size_t count = 0;
        for (const auto& record : records(m_directory)) {
            if (record.id == id) {
                continue;
            }
            if (++count >= maxLibraryEntries || record.bytes > available - total) {
                return {};
            }
            total += record.bytes;
        }
    }

    std::string temporary = (m_directory / ".tmp-XXXXXX").string();
    const int fd = mkstemp(temporary.data());
    if (fd < 0) {
        return {};
    }
    const std::string storedId = id.empty() ? fs::path(temporary).filename().string().substr(5) : std::string(id);
    const fs::path destination = m_directory / (storedId + extension);
    const auto size = static_cast<uint32_t>(label.size());
    bool written = false;
    if (std::FILE* file = fdopen(fd, "wb")) {
        written = std::fwrite(&size, sizeof(size), 1, file) == 1
                  && std::fwrite(label.data(), 1, size, file) == size
                  && std::fwrite(contents.constData(), 1, contents.size(), file) == contents.size();
        written = std::fclose(file) == 0 && written;
    } else {
        close(fd);
    }
    if (!written || std::rename(temporary.c_str(), destination.c_str()) != 0) {
        ::unlink(temporary.c_str());
        return {};
    }

    if (m_storage == Storage::Library) {
        refresh();
        return storedId;
    }

    size_t count = 0;
    uintmax_t storedBytes = 0;
    for (const auto& record : records(m_directory)) {
        if (record.title.empty() || count >= maxRecentEntries || record.bytes > maxStoredBytes - storedBytes) {
            std::error_code removal;
            fs::remove(m_directory / (record.id + extension), removal);
        } else {
            ++count;
            storedBytes += record.bytes;
        }
    }
    refresh();
    return storedId;
}

bool RecentScores::touch(const Entry& entry)
{
    if (m_directory.empty() || !validId(entry.id)) {
        return false;
    }
    const CacheLock lock(m_directory);
    if (!lock) {
        return false;
    }
    std::error_code error;
    fs::last_write_time(m_directory / (entry.id + extension), fs::file_time_type::clock::now(), error);
    refresh();
    return !error;
}

bool RecentScores::removeLibraryScore(std::string_view id)
{
    if (m_storage != Storage::Library || m_directory.empty() || !validId(id)) {
        return false;
    }
    const CacheLock lock(m_directory);
    if (!lock) {
        return false;
    }
    std::error_code error;
    const bool removed = fs::remove(m_directory / (std::string(id) + extension), error);
    refresh();
    return removed && !error;
}

std::string RecentScores::importedId(std::string_view uri)
{
    if (uri.empty()) {
        return {};
    }
    // Stable key for a source URI without keeping the URI itself on disk.
    uint64_t hash = 14695981039346656037ull;
    for (const unsigned char character : uri) {
        hash = (hash ^ character) * 1099511628211ull;
    }
    std::array<char, 16> digits;
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), hash, 16).ptr;
    return "source-" + std::string(digits.data(), end);
}
}
