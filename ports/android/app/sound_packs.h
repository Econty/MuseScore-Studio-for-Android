// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "score_playback.h"

namespace muse::android {
struct SoundPack {
    const char* filename;
    const char* label;
    uint64_t bytes;
    const char* sha256;
};

struct SoundPreset {
    int bank;
    int program;
    size_t pack;
};
}

#include "sound_pack_catalog.h"

namespace muse::android {
inline constexpr size_t soundPackCount = std::size(soundPacks);
inline constexpr size_t playbackMidiChannels = 256;

struct SoundChange {
    size_t event;
    const SoundPreset* preset;
};

struct SoundPlan {
    std::filesystem::path customBank;
    std::vector<SoundChange> changes;
    std::array<bool, soundPackCount> packs {};
};

const SoundPreset* soundPreset(int bank, int program);
SoundPlan planSounds(const ScorePlayback& playback);
std::filesystem::path soundPackPath(const std::filesystem::path& cache, size_t pack);
bool soundPackInstalled(const std::filesystem::path& cache, size_t pack);
std::vector<size_t> missingSoundPacks(const std::filesystem::path& cache, const SoundPlan& plan);
}
