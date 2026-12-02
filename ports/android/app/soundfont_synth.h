// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <span>
#include <utility>

#include <fluidsynth.h>

#include "score_playback.h"

struct AAssetManager;

namespace muse::android {
class SoundFontSynth
{
public:
    static constexpr int sampleRate = 48000;

    ~SoundFontSynth();
    bool load(const char* filename, AAssetManager* assets = nullptr);
    bool start(const ScorePlayback& playback);
    void mix(const ScorePlayback& playback, std::span<const MixerTrackSettings> tracks);
    bool render(const ScorePlayback& playback, std::span<int16_t> stereo);

private:
    static constexpr int midiChannels = 256;
    void resetChannels(const ScorePlayback& playback);

    std::unique_ptr<fluid_settings_t, decltype(&delete_fluid_settings)> m_settings { nullptr, delete_fluid_settings };
    std::unique_ptr<fluid_synth_t, decltype(&delete_fluid_synth)> m_synth { nullptr, delete_fluid_synth };
    std::set<std::pair<int, int>> m_pinnedPresets;
    AAssetManager* m_assets = nullptr;
    int m_soundFontId = FLUID_FAILED;
    std::array<int, midiChannels> m_midiVolume {};
    std::array<float, midiChannels> m_mixerGain {};
    size_t m_next = 0;
    uint64_t m_frame = 0;
    size_t m_tailFrames = 0;
    bool m_releasing = false;
};
}
