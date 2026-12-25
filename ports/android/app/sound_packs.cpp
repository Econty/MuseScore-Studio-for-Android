// SPDX-License-Identifier: GPL-3.0-only
#include "sound_packs.h"

#include <algorithm>

namespace muse::android {
namespace {
const SoundPreset* findPreset(int bank, int program)
{
    const auto key = std::pair(bank, program);
    const auto row = std::lower_bound(std::begin(soundPresets), std::end(soundPresets), key,
                                      [](const SoundPreset& preset, const auto& patch) {
        return std::pair(preset.bank, preset.program) < patch;
    });
    return row != std::end(soundPresets) && row->bank == bank && row->program == program ? row : nullptr;
}

// Match the bundled FluidSynth's MMA bank selection and preset substitutions.
const SoundPreset* resolvePreset(int bank, int program, bool drums)
{
    if (program == 128) {
        return nullptr;
    }
    if (drums) {
        const auto* preset = findPreset(128, program);
        return preset ? preset : findPreset(128, 0);
    }
    if (const auto* preset = findPreset(bank, program)) {
        return preset;
    }
    if (const auto* preset = findPreset(0, program)) {
        return preset;
    }
    return findPreset(0, 0);
}
}

const SoundPreset* soundPreset(int bank, int program)
{
    return resolvePreset(bank, program, bank == 128);
}

SoundPlan planSounds(const ScorePlayback& playback)
{
    struct Channel {
        int bank = 0;
        bool drums = false;
        const SoundPreset* preset = nullptr;
        const SoundPreset* lastPlayed = nullptr;
    };
    std::array<Channel, playbackMidiChannels> channels {};
    const size_t count = std::min(channels.size(), playback.channels.size());
    for (size_t i = 0; i < count; ++i) {
        const auto& patch = playback.channels[i];
        auto& channel = channels[i];
        channel.bank = std::clamp(patch.bank, 0, 16383);
        channel.drums = patch.bank == 128;
        channel.preset = resolvePreset(channel.bank, std::clamp(patch.program, 0, 127), channel.drums);
    }

    SoundPlan plan;
    for (size_t i = 0; i < playback.events.size(); ++i) {
        const auto& event = playback.events[i];
        if (event.channel >= count) {
            continue;
        }
        auto& channel = channels[event.channel];
        switch (event.type) {
        case PlaybackEvent::Type::Control:
            if (event.dataA == 0 && !channel.drums) {
                channel.bank = (channel.bank & 127) | ((event.dataB & 127) << 7);
            } else if (event.dataA == 32) {
                channel.bank = (channel.bank & ~127) | (event.dataB & 127);
            }
            break;
        case PlaybackEvent::Type::Program:
            if (event.dataA >= 0 && event.dataA <= 128) {
                channel.preset = resolvePreset(channel.bank, event.dataA, channel.drums);
            }
            break;
        case PlaybackEvent::Type::Note:
            if (event.dataB && channel.lastPlayed != channel.preset) {
                plan.changes.push_back({ i, channel.preset });
                channel.lastPlayed = channel.preset;
                if (channel.preset) {
                    plan.packs[channel.preset->pack] = true;
                }
            }
            break;
        case PlaybackEvent::Type::PitchBend:
            break;
        }
    }
    return plan;
}

std::filesystem::path soundPackPath(const std::filesystem::path& cache, size_t pack)
{
    return cache / soundPacks[pack].filename;
}

bool soundPackInstalled(const std::filesystem::path& cache, size_t pack)
{
    std::error_code error;
    return std::filesystem::file_size(soundPackPath(cache, pack), error) == soundPacks[pack].bytes && !error;
}

std::vector<size_t> missingSoundPacks(const std::filesystem::path& cache, const SoundPlan& plan)
{
    std::vector<size_t> missing;
    if (!plan.customBank.empty()) {
        return missing;
    }
    for (size_t pack = 0; pack < soundPackCount; ++pack) {
        if (plan.packs[pack] && !soundPackInstalled(cache, pack)) {
            missing.push_back(pack);
        }
    }
    return missing;
}
}
