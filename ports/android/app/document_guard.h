// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "global/types/bytearray.h"

namespace muse::android {
// The picker may return a different file between the initial read and Save.
// Verify the handle used for writing, including same-length external edits.
inline bool matchesDocument(int fd, const ByteArray& expected)
{
    struct stat info {};
    if (expected.empty() || fstat(fd, &info) || !S_ISREG(info.st_mode)
        || info.st_size != static_cast<off_t>(expected.size())) {
        return false;
    }
    std::array<uint8_t, 32768> buffer;
    size_t offset = 0;
    while (offset < expected.size()) {
        const auto n = pread(fd, buffer.data(), std::min(buffer.size(), expected.size() - offset), offset);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0 || std::memcmp(buffer.data(), expected.constData() + offset, n)) {
            return false;
        }
        offset += n;
    }
    return !fstat(fd, &info) && info.st_size == static_cast<off_t>(expected.size());
}

// Android SAF has no atomic replacement operation. Require a seekable,
// non-appending rw descriptor and attempt rollback on any failed commit.
inline bool replaceDocumentBytes(int fd, const ByteArray& bytes, const ByteArray& original)
{
    const int flags = fcntl(fd, F_GETFL);
    if (bytes.empty() || flags < 0 || (flags & (O_ACCMODE | O_APPEND)) != O_RDWR
        || !matchesDocument(fd, original) || ftruncate(fd, original.size())) {
        return false;
    }
    const auto store = [&](const ByteArray& data) {
        size_t offset = 0;
        while (offset < data.size()) {
            const auto n = pwrite(fd, data.constData() + offset, data.size() - offset, offset);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n <= 0) {
                return false;
            }
            offset += n;
        }
        return !ftruncate(fd, data.size()) && !fsync(fd) && matchesDocument(fd, data);
    };
    if (store(bytes)) {
        return true;
    }
    store(original);
    return false;
}
}
