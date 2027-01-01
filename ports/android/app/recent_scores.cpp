// SPDX-License-Identifier: GPL-3.0-only
#include "recent_scores.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include "gles_image_provider.h"
#include "global/io/buffer.h"
#include "global/serialization/zipreader.h"

namespace muse::android {
namespace {
namespace fs = std::filesystem;
constexpr size_t maxRecentEntries = 32;
constexpr size_t maxBackups = 8;
constexpr size_t maxLibraryEntries = 128;
constexpr uintmax_t maxStoredBytes = 128 * 1024 * 1024;
constexpr uintmax_t maxLibraryBytes = 512 * 1024 * 1024;
constexpr size_t maxTitleBytes = 4096;
constexpr uint32_t previewFlag = 1u << 31;
constexpr size_t maxPreviewBytes = 96 * 1024;
constexpr int previewSide = 288;
constexpr char archivePreviewPath[] = "Thumbnails/thumbnail.png";
constexpr auto extension = ".recent";

struct Record
{
    std::string id;
    String title;
    fs::file_time_type modified;
    uintmax_t bytes = 0;
    draw::Pixmap preview;
};

struct RecordHeader {
    String title;
    draw::Pixmap preview;
};

Size pngSize(const ByteArray& png, uint32_t limit)
{
    if (png.size() < 24 || std::memcmp(png.constData(), "\x89PNG\r\n\x1a\n\x00\x00\x00\x0dIHDR", 16) != 0) {
        return {};
    }
    const auto sizeAt = [&](size_t index) -> uint32_t {
        const auto* p = png.constData() + index;
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    };
    const auto width = sizeAt(16), height = sizeAt(20);
    return width && height && width <= limit && height <= limit ? Size(int(width), int(height)) : Size();
}

ByteArray archivePreview(const ByteArray& contents)
{
    if (contents.size() < 4 || contents.size() > maxRecentScoreSize || std::memcmp(contents.constData(), "PK\x03\x04", 4) != 0) {
        return {};
    }
    io::Buffer input(ByteArray::fromRawData(contents.constData(), contents.size()));
    if (!input.open(io::IODevice::ReadOnly)) {
        return {};
    }
    ZipReader archive(&input);
    for (const auto& entry : archive.fileInfoList()) {
        if (entry.filePath == archivePreviewPath) {
            if (!entry.isFile || entry.size > 1024 * 1024) {
                return {};
            }
            const auto png = archive.fileData(archivePreviewPath);
            if (!pngSize(png, 4096).width()) {
                return {};
            }
            auto preview = encodeScorePreview(png, previewSide);
            return hasPrintableScorePreview(preview, previewSide) ? preview : ByteArray();
        }
    }
    return {};
}

RecordHeader readHeader(std::ifstream& file, bool loadPreview)
{
    uint32_t size = 0;
    if (!file.read(reinterpret_cast<char*>(&size), sizeof(size))) {
        return {};
    }
    const bool hasPreview = (size & previewFlag) != 0;
    size &= ~previewFlag;
    if (!size || size > maxTitleBytes) {
        return {};
    }
    std::string text(size, '\0');
    if (!file.read(text.data(), size)) {
        return {};
    }
    RecordHeader header { String::fromUtf8(text), {} };
    if (hasPreview) {
        uint32_t previewSize = 0;
        if (!file.read(reinterpret_cast<char*>(&previewSize), sizeof(previewSize)) || !previewSize || previewSize > maxPreviewBytes) {
            return {};
        }
        if (!loadPreview) {
            return file.seekg(previewSize, std::ios::cur) ? header : RecordHeader {};
        }
        ByteArray data(previewSize);
        if (!file.read(reinterpret_cast<char*>(data.data()), previewSize)) {
            return {};
        }
        if (const auto bounds = pngSize(data, previewSide); bounds.width() > 0 && hasPrintableScorePreview(data, previewSide)) {
            header.preview = draw::Pixmap(data, bounds);
        }
    }
    return header;
}

std::vector<Record> records(const fs::path& directory, bool loadPreviews = false)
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
        auto header = readHeader(file, loadPreviews);
        result.push_back({ item->path().stem().string(), std::move(header.title), modified, bytes, std::move(header.preview) });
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

void RecentScores::cachePreview(const Entry& entry, const ByteArray& png)
{
    if (m_directory.empty() || !validId(entry.id) || png.empty() || png.size() > maxPreviewBytes) { return; }
    const auto bounds = pngSize(png, previewSide);
    if (!bounds.width() || !hasPrintableScorePreview(png, previewSide)) { return; }
    const CacheLock lock(m_directory);
    std::error_code error;
    if (!lock || fs::last_write_time(m_directory / (entry.id + extension), error) != entry.modified || error) { return; }
    const auto path = m_directory / (entry.id + ".png");
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(png.constChar(), png.size());
    out.close();
    if (out) {
        fs::last_write_time(path, entry.modified, error);
        for (auto& current : m_entries) {
            if (current.id == entry.id && current.modified == entry.modified) { current.preview = draw::Pixmap(png, bounds); }
        }
    }
}

void RecentScores::refresh()
{
    m_entries.clear();
    m_manualOrder=false;
    if (m_directory.empty()) {
        return;
    }
    const auto maxEntries = m_storage == Storage::Library ? maxLibraryEntries : m_storage == Storage::Backups ? maxBackups : maxRecentEntries;
    for (auto& record : records(m_directory, true)) {
        if (validId(record.id) && !record.title.empty()) {
            if (record.preview.isNull()) {
                const auto path = m_directory / (record.id + ".png");
                std::error_code error;
                if (fs::last_write_time(path, error) == record.modified && !error) {
                    const auto size = fs::file_size(path, error);
                    if (!error && size && size <= maxPreviewBytes) {
                        ByteArray data(size);
                        std::ifstream in(path, std::ios::binary);
                        if (in.read(reinterpret_cast<char*>(data.data()), size)) {
                            const auto bounds = pngSize(data, previewSide);
                            // Reject old dark-theme cached images and regenerate from
                            // the original record without changing the score or its date.
                            if (bounds.width() && hasPrintableScorePreview(data, previewSide)) {
                                record.preview = draw::Pixmap(data, bounds);
                            }
                        }
                    }
                }
            }
            m_entries.push_back({ std::move(record.id), std::move(record.title), std::move(record.preview), record.modified });
            if (m_entries.size() == maxEntries) {
                break;
            }
        }
    }
    if(m_storage!=Storage::Backups) {
        const auto saved=readGalleryOrder(m_directory/".gallery-order");
        m_manualOrder=!saved.empty();
        if(m_manualOrder){
            GalleryIds natural;for(const auto& entry:m_entries)natural.push_back(entry.id);
            const auto order=mergeGalleryOrder(natural,saved);
            std::stable_sort(m_entries.begin(),m_entries.end(),[&](const auto& a,const auto& b){
                return std::find(order.begin(),order.end(),a.id)<std::find(order.begin(),order.end(),b.id);
            });
        }
    }
}

bool RecentScores::setManualOrder(const GalleryIds& order)
{
    if(m_storage==Storage::Backups||m_directory.empty())return false;
    const CacheLock lock(m_directory);
    if(!lock)return false;
    refresh();
    if(order.size()!=m_entries.size()||std::any_of(m_entries.begin(),m_entries.end(),[&](const auto& e){return !galleryHas(order,e.id);}))return false;
    if(!saveGalleryOrder(m_directory/".gallery-order",order))return false;
    refresh();return true;
}

bool RecentScores::removeSelected(const std::vector<Entry>& expected)
{
    if(m_storage==Storage::Backups||m_directory.empty()||expected.empty())return false;
    const CacheLock lock(m_directory);
    if(!lock)return false;
    // Verify every selected record is still the same revision before removing any.
    for(const auto& e:expected){
        std::error_code error;
        if(!validId(e.id)||fs::last_write_time(m_directory/(e.id+extension),error)!=e.modified||error)return false;
    }
    bool removed=true;
    for(const auto& e:expected){
        std::error_code error;
        removed=fs::remove(m_directory/(e.id+extension),error)&&!error&&removed;
        std::error_code ignored;fs::remove(m_directory/(e.id+".png"),ignored);
    }
    refresh();
    // Stale IDs are harmless; persist the remaining order to keep the file tidy.
    if(m_manualOrder){GalleryIds ids;for(const auto& e:m_entries)ids.push_back(e.id);saveGalleryOrder(m_directory/".gallery-order",ids);}
    return removed;
}

ByteArray RecentScores::read(const Entry& entry) const
{
    if (m_directory.empty() || !validId(entry.id)) {
        return {};
    }
    std::ifstream file(m_directory / (entry.id + extension), std::ios::binary | std::ios::ate);
    const auto end = file.tellg();
    if (end < 0 || end > std::streamoff(maxRecentScoreSize + 2 * sizeof(uint32_t) + maxTitleBytes + maxPreviewBytes)) {
        return {};
    }
    file.seekg(0);
    if (readHeader(file, false).title.empty()) {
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
    return rememberRecord(contents, title, id, archivePreview(contents));
}

std::string RecentScores::rememberRecord(const ByteArray& contents, const String& title, std::string_view id,
                                         ByteArray preview, const Entry* expected)
{
    if (m_directory.empty() || contents.empty() || contents.size() > maxRecentScoreSize || (!id.empty() && !validId(id))) {
        return {};
    }
    if (preview.size() > maxPreviewBytes) {
        preview.clear();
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
    if (expected) {
        const auto modified = fs::last_write_time(m_directory / (expected->id + extension), error);
        if (error || modified != expected->modified) {
            return {};
        }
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
        const uintmax_t available = maxLibraryBytes - sizeof(uint32_t) - label.size() - contents.size()
                                    - (preview.empty() ? 0 : sizeof(uint32_t) + preview.size());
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
    const auto size = static_cast<uint32_t>(label.size()) | (preview.empty() ? 0u : previewFlag);
    const auto previewSize = static_cast<uint32_t>(preview.size());
    bool written = false;
    if (std::FILE* file = fdopen(fd, "wb")) {
        written = std::fwrite(&size, sizeof(size), 1, file) == 1
                  && std::fwrite(label.data(), 1, label.size(), file) == label.size()
                  && (preview.empty() || (std::fwrite(&previewSize, sizeof(previewSize), 1, file) == 1
                                          && std::fwrite(preview.constData(), 1, preview.size(), file) == preview.size()))
                  && std::fwrite(contents.constData(), 1, contents.size(), file) == contents.size();
        written = std::fclose(file) == 0 && written;
    } else {
        close(fd);
    }
    if (!written || std::rename(temporary.c_str(), destination.c_str()) != 0) {
        ::unlink(temporary.c_str());
        return {};
    }

    // A replacement may have the same filesystem timestamp as the old score.
    std::error_code ignored;
    fs::remove(m_directory / (storedId + ".png"), ignored);
    if (m_storage == Storage::Library) {
        refresh();
        return storedId;
    }

    size_t count = 0;
    uintmax_t storedBytes = 0;
    for (const auto& record : records(m_directory)) {
        if (record.title.empty() || count >= (m_storage == Storage::Backups ? maxBackups : maxRecentEntries) || record.bytes > maxStoredBytes - storedBytes) {
            std::error_code removal;
            fs::remove(m_directory / (record.id + extension), removal);
            fs::remove(m_directory / (record.id + ".png"), removal);
        } else {
            ++count;
            storedBytes += record.bytes;
        }
    }
    refresh();
    return storedId;
}

bool RecentScores::touch(const Entry& entry, const ByteArray& openedScore)
{
    if (m_directory.empty() || !validId(entry.id)) {
        return false;
    }
    if (entry.preview.isNull()) {
        auto preview = archivePreview(openedScore);
        if (!preview.empty() && !rememberRecord(openedScore, entry.title, entry.id, std::move(preview), &entry).empty()) {
            return true;
        }
    }
    const CacheLock lock(m_directory);
    if (!lock) {
        return false;
    }
    std::error_code error;
    const auto stamp = fs::file_time_type::clock::now();
    fs::last_write_time(m_directory / (entry.id + extension), stamp, error);
    std::error_code ignored;
    const auto cached = m_directory / (entry.id + ".png");
    if (!error && fs::last_write_time(cached, ignored) == entry.modified && !ignored) {
        fs::last_write_time(cached, stamp, ignored);
    }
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
    if (removed) {
        std::error_code ignored;
        fs::remove(m_directory / (std::string(id) + ".png"), ignored);
    }
    refresh();
    return removed && !error;
}

bool RecentScores::clearRecentScores()
{
    if (m_storage != Storage::Recent || m_directory.empty()) {
        return false;
    }
    const CacheLock lock(m_directory);
    if (!lock) {
        return false;
    }
    std::error_code scanError;
    bool cleared = true;
    for (auto item = fs::directory_iterator(m_directory, scanError); !scanError && item != fs::directory_iterator();
         item.increment(scanError)) {
        const auto& path = item->path();
        if ((path.extension() == extension || path.extension() == ".png") && validId(path.stem().string())) {
            std::error_code removal;
            fs::remove(path, removal);
            cleared &= !removal;
        }
    }
    if(cleared&&!scanError){std::error_code ignored;fs::remove(m_directory/".gallery-order",ignored);}
    refresh();
    return cleared && !scanError;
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
