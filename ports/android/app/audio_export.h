// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <functional>
#include <span>

#include "sound_packs.h"

namespace muse::android {
enum class AudioExportFormat { Wave, Flac, Mp3, Ogg };

bool writeAudio(int fd, AudioExportFormat format, const ScorePlayback& playback, const SoundPlan& plan,
               const std::filesystem::path& cache, std::span<const MixerTrackSettings> tracks,
               const std::atomic_bool& cancelled, const std::function<void(unsigned)>& onProgress);
}
