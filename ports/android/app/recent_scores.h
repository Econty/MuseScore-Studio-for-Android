// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "draw/types/pixmap.h"
#include "home_gallery_selection.h"
#include "types/bytearray.h"
#include "types/string.h"

namespace muse::android {
inline constexpr size_t maxRecentScoreSize = 64 * 1024 * 1024;

class RecentScores
{
public:
    struct Entry {
        std::string id;
        String title;
        draw::Pixmap preview {};
        std::filesystem::file_time_type modified {};
    };

    enum class Storage { Recent, Library, Backups };
    explicit RecentScores(const char* dataPath, Storage storage = Storage::Recent);
    void refresh();
    void cachePreview(const Entry& entry, const ByteArray& png);
    const std::vector<Entry>& entries() const { return m_entries; }
    ByteArray read(const Entry& entry) const;
    std::string remember(const ByteArray& contents, const String& title, std::string_view id = {});
    bool touch(const Entry& entry, const ByteArray& openedScore);
    bool clearRecentScores();
    bool removeLibraryScore(std::string_view id);
    bool manualOrder() const { return m_manualOrder; }
    bool setManualOrder(const GalleryIds& order);
    // Erase only records in this app-private collection, not external files.
    bool removeSelected(const std::vector<Entry>& expected);

    static std::string importedId(std::string_view uri);

private:
    std::string rememberRecord(const ByteArray& contents, const String& title, std::string_view id,
                               ByteArray preview, const Entry* expected = nullptr);
    const Storage m_storage;
    std::filesystem::path m_directory;
    std::vector<Entry> m_entries;
    bool m_manualOrder=false;
};
}
