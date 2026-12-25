// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <vector>
#include "global/types/bytearray.h"

namespace muse::android {
struct MidiImport {
    int grid = 16;
    bool lyrics = true;
    std::vector<bool> enabled;
    std::vector<std::string> names;
    bool scan(const ByteArray& data);
    ByteArray convert(const ByteArray& data) const;
};
}
