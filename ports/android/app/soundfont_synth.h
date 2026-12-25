// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <set>
#include <span>
#include <utility>

#include <fluidsynth.h>

#include "sound_packs.h"
#include "mixer_engine.h"

namespace muse::android {
class SoundFontSynth
{
public:
    static constexpr int sampleRate = 48000;
    static uint64_t sampleFrame(double seconds);

    ~SoundFontSynth();
    bool start(const ScorePlayback& playback, const SoundPlan& plan, const std::filesystem::path& cache, double startSeconds = 0.);
    void seek(const ScorePlayback& playback, const SoundPlan& plan, uint64_t frame);
    void mix(const ScorePlayback& playback, std::span<const MixerTrackSettings> tracks);
    bool render(const ScorePlayback& playback, const SoundPlan& plan, std::span<int16_t> stereo,
                std::span<const int16_t> clicks = {}, MixerMeters* meters = nullptr, std::span<float> precision = {});

private:
    static constexpr int midiChannels = playbackMidiChannels;
    bool initialize(size_t groups);
    bool startBank(const ScorePlayback&, const SoundPlan&, const std::filesystem::path&, double startSeconds);
    bool renderBank(const ScorePlayback&, const SoundPlan&, MixerEngine&, size_t frames);
    bool owns(size_t channel) const { return channel >= m_first && channel < m_first + m_groups; }
    void resetChannels(const ScorePlayback& playback);
    void processEvent(const ScorePlayback& playback, const SoundPlan& plan, bool soundNotes);
    void positionAt(const ScorePlayback& playback, const SoundPlan& plan, uint64_t frame);

    std::unique_ptr<fluid_settings_t, decltype(&delete_fluid_settings)> m_settings { nullptr, delete_fluid_settings };
    std::unique_ptr<fluid_synth_t, decltype(&delete_fluid_synth)> m_synth { nullptr, delete_fluid_synth };
    std::set<const SoundPreset*> m_pinnedPresets;
    std::array<int, soundPackCount> m_soundFonts {};
    std::filesystem::path m_bankFile;
    std::filesystem::file_time_type m_bankModified {};
    int m_bankId = FLUID_FAILED;
    size_t m_nextSoundChange = 0;
    // FluidSynth maps MIDI channels modulo its audio groups (128 maximum per instance).
    static constexpr size_t bankSize = 128;
    size_t m_first = 0;
    size_t m_groups = 0;
    std::vector<std::array<float, MixerEngine::block>> m_channels;
    std::unique_ptr<SoundFontSynth> m_upperBank;
    MixerEngine m_mixer;
    float m_preparedTuning = 0.f;
    size_t m_next = 0;
    uint64_t m_frame = 0;
    size_t m_tailFrames = 0;
    bool m_releasing = false;
};
}
