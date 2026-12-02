// SPDX-License-Identifier: GPL-3.0-only
#include "soundfont_synth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>

#ifdef __ANDROID__
#include <android/asset_manager.h>
#endif

#include "engine/internal/codecs/vorbisdecoder.h"

namespace muse::android {
namespace {
constexpr size_t minTailFrames = SoundFontSynth::sampleRate / 3;
constexpr size_t maxTailFrames = SoundFontSynth::sampleRate * 2;
// MuseScore's bundled FluidSynth uses a shared sample cache without GLib locks.
std::mutex soundFontCache;

#ifdef __ANDROID__
// FluidSynth's open callback has no context parameter. Bind the APK reader
// only while synchronously loading the bank and pinning the score's presets.
thread_local AAssetManager* assetManager = nullptr;

struct AssetScope {
    explicit AssetScope(AAssetManager* assets) : previous(std::exchange(assetManager, assets)) {}
    ~AssetScope() { assetManager = previous; }
    AAssetManager* previous;
};

int readAsset(void* output, fluid_long_long_t count, void* handle)
{
    auto* asset = static_cast<AAsset*>(handle);
    if (count < 0 || count > AAsset_getRemainingLength64(asset)) {
        return FLUID_FAILED;
    }
    auto* bytes = static_cast<char*>(output);
    while (count > 0) {
        const int received = AAsset_read(asset, bytes, static_cast<size_t>(count));
        if (received <= 0) {
            return FLUID_FAILED;
        }
        bytes += received;
        count -= received;
    }
    return FLUID_OK;
}
#endif

void applyEvent(fluid_synth_t* synth, const PlaybackEvent& event)
{
    const int channel = static_cast<int>(event.channel);
    switch (event.type) {
    case PlaybackEvent::Type::Note:
        if (event.dataB) {
            fluid_synth_noteon(synth, channel, event.dataA, event.dataB);
        } else {
            fluid_synth_noteoff(synth, channel, event.dataA);
        }
        break;
    case PlaybackEvent::Type::Control:
        fluid_synth_cc(synth, channel, event.dataA, event.dataB);
        break;
    case PlaybackEvent::Type::Program:
        fluid_synth_program_change(synth, channel, event.dataA);
        break;
    case PlaybackEvent::Type::PitchBend:
        fluid_synth_pitch_bend(synth, channel, event.dataA);
        break;
    }
}
}

SoundFontSynth::~SoundFontSynth()
{
    std::lock_guard lock(soundFontCache);
    m_synth.reset();
}

bool SoundFontSynth::load(const char* filename, AAssetManager* assets)
{
    if (m_synth) {
        return true;
    }
    std::lock_guard lock(soundFontCache);
    m_settings.reset(new_fluid_settings());
    if (!m_settings) {
        return false;
    }
    fluid_settings_setnum(m_settings.get(), "synth.sample-rate", sampleRate);
    fluid_settings_setint(m_settings.get(), "synth.midi-channels", midiChannels);
    fluid_settings_setint(m_settings.get(), "synth.polyphony", 768);
    fluid_settings_setint(m_settings.get(), "synth.dynamic-sample-loading", 1);
    fluid_settings_setstr(m_settings.get(), "synth.midi-bank-select", "mma");
    m_synth.reset(new_fluid_synth(m_settings.get()));
    if (!m_synth) {
        return false;
    }
    static audio::codec::VorbisDecoder decoder;
    audio::fluid::FluidVorbisDecoder::decoder = &decoder;

#ifdef __ANDROID__
    const AssetScope scope(assets);
    if (assets) {
        auto* loader = new_fluid_defsfloader(m_settings.get());
        if (!loader) {
            m_synth.reset();
            return false;
        }
        fluid_sfloader_set_callbacks(loader,
            [](const char* name) -> void* {
                return assetManager ? AAssetManager_open(assetManager, name, AASSET_MODE_RANDOM) : nullptr;
            },
            readAsset,
            [](void* handle, fluid_long_long_t offset, int whence) {
                return AAsset_seek64(static_cast<AAsset*>(handle), offset, whence) < 0 ? FLUID_FAILED : FLUID_OK;
            },
            [](void* handle) -> fluid_long_long_t { return AAsset_seek64(static_cast<AAsset*>(handle), 0, SEEK_CUR); },
            [](void* handle) { AAsset_close(static_cast<AAsset*>(handle)); return FLUID_OK; });
        fluid_synth_add_sfloader(m_synth.get(), loader);
    }
#endif
    m_soundFontId = fluid_synth_sfload(m_synth.get(), filename, false);
    if (m_soundFontId == FLUID_FAILED) {
        m_synth.reset();
        return false;
    }
    m_assets = assets;
    return true;
}

void SoundFontSynth::resetChannels(const ScorePlayback& playback)
{
    auto* synth = m_synth.get();
    fluid_synth_system_reset(synth);
    m_midiVolume.fill(100);
    m_mixerGain.fill(1.f);
    const size_t channels = std::min(playback.channels.size(), static_cast<size_t>(midiChannels));
    for (size_t i = 0; i < channels; ++i) {
        const auto& patch = playback.channels[i];
        const int channel = static_cast<int>(i);
        fluid_synth_set_channel_type(synth, channel, patch.bank == 128 ? CHANNEL_TYPE_DRUM : CHANNEL_TYPE_MELODIC);
        fluid_synth_bank_select(synth, channel, std::max(0, patch.bank));
        fluid_synth_program_change(synth, channel, std::clamp(patch.program, 0, 127));
        m_midiVolume[i] = std::clamp(patch.volume, 0, 127);
        fluid_synth_cc(synth, channel, 7, m_midiVolume[i]);
        fluid_synth_cc(synth, channel, 10, patch.pan);
        fluid_synth_cc(synth, channel, 91, patch.reverb);
        fluid_synth_cc(synth, channel, 93, patch.chorus);
    }
}

bool SoundFontSynth::start(const ScorePlayback& playback)
{
    std::lock_guard lock(soundFontCache);
#ifdef __ANDROID__
    const AssetScope scope(m_assets);
#endif
    auto* synth = m_synth.get();
    resetChannels(playback);

    // Resolve fallback banks through FluidSynth itself and retain every preset
    // through instrument changes. Refilling an OpenAL buffer then does no file IO.
    std::set<std::pair<int, int>> presets;
    auto pin = [&](int channel) {
        auto* preset = fluid_synth_get_channel_preset(synth, channel);
        if (!preset) {
            return false;
        }
        const auto key = std::pair(fluid_preset_get_banknum(preset), fluid_preset_get_num(preset));
        if (!m_pinnedPresets.contains(key)) {
            if (fluid_synth_pin_preset(synth, m_soundFontId, key.first, key.second) == FLUID_FAILED) {
                return false;
            }
            m_pinnedPresets.insert(key);
        }
        presets.insert(key);
        return true;
    };
    const size_t channels = std::min(playback.channels.size(), static_cast<size_t>(midiChannels));
    for (size_t i = 0; i < channels; ++i) {
        if (!pin(static_cast<int>(i))) {
            return false;
        }
    }
    for (const auto& event : playback.events) {
        if (event.channel >= channels) {
            continue;
        }
        if (event.type == PlaybackEvent::Type::Program) {
            applyEvent(synth, event);
            if (!pin(static_cast<int>(event.channel))) {
                return false;
            }
        } else if (event.type == PlaybackEvent::Type::Control && (event.dataA == 0 || event.dataA == 32)) {
            applyEvent(synth, event);
        }
    }
    resetChannels(playback);
    for (const auto& preset : m_pinnedPresets) {
        if (!presets.contains(preset)) {
            fluid_synth_unpin_preset(synth, m_soundFontId, preset.first, preset.second);
        }
    }
    m_pinnedPresets = std::move(presets);
    m_next = 0;
    m_frame = 0;
    m_tailFrames = 0;
    m_releasing = false;
    return true;
}

void SoundFontSynth::mix(const ScorePlayback& playback, std::span<const MixerTrackSettings> tracks)
{
    const bool solo = std::any_of(tracks.begin(), tracks.end(), [](const MixerTrackSettings& track) { return track.solo; });
    const size_t channels = std::min(playback.channels.size(), static_cast<size_t>(midiChannels));
    for (size_t i = 0; i < channels; ++i) {
        const auto index = playback.channels[i].track;
        const auto track = index < tracks.size() ? tracks[index] : MixerTrackSettings {};
        m_mixerGain[i] = track.muted || (solo && !track.solo) ? 0.f : std::clamp(track.volume, 0.f, 1.f);
        fluid_synth_cc(m_synth.get(), static_cast<int>(i), 7, std::lround(m_midiVolume[i] * m_mixerGain[i]));
    }
}

bool SoundFontSynth::render(const ScorePlayback& playback, std::span<int16_t> stereo)
{
    auto* synth = m_synth.get();
    if (m_releasing && (m_tailFrames >= maxTailFrames || (m_tailFrames >= minTailFrames && !fluid_synth_get_active_voice_count(synth)))) {
        return false;
    }

    const auto& events = playback.events;
    size_t offset = 0;
    const size_t frames = stereo.size() / 2;
    while (offset < frames) {
        size_t span = frames - offset;
        if (m_next < events.size()) {
            const auto& event = events[m_next];
            const double nextFrame = std::ceil(event.seconds * sampleRate);
            if (nextFrame <= m_frame) {
                if (event.channel < midiChannels) {
                    if (event.type == PlaybackEvent::Type::Control && event.dataA == 7) {
                        m_midiVolume[event.channel] = event.dataB;
                        fluid_synth_cc(synth, static_cast<int>(event.channel), 7,
                                       std::lround(event.dataB * m_mixerGain[event.channel]));
                    } else {
                        applyEvent(synth, event);
                    }
                }
                ++m_next;
                continue;
            }
            if (nextFrame < m_frame + span) {
                span = static_cast<size_t>(nextFrame) - m_frame;
            }
        } else {
            if (!m_releasing) {
                fluid_synth_all_notes_off(synth, -1);
                m_releasing = true;
            }
            m_tailFrames += span;
        }

        auto* samples = stereo.data() + offset * 2;
        fluid_synth_write_s16(synth, static_cast<int>(span), samples, 0, 2, samples, 1, 2);
        offset += span;
        m_frame += span;
    }
    return true;
}
}
