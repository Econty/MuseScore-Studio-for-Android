// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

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
    };

    enum class Storage { Recent, Library };
    explicit RecentScores(const char* dataPath, Storage storage = Storage::Recent);
    void refresh();
    const std::vector<Entry>& entries() const { return m_entries; }
    ByteArray read(const Entry& entry) const;
    std::string remember(const ByteArray& contents, const String& title, std::string_view id = {});
    bool touch(const Entry& entry);
    bool removeLibraryScore(std::string_view id);

    static std::string importedId(std::string_view uri);

private:
    const Storage m_storage;
    std::filesystem::path m_directory;
    std::vector<Entry> m_entries;
};
}
