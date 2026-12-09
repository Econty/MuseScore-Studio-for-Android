// SPDX-License-Identifier: GPL-3.0-only
#include "soundfont_synth.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include "engine/internal/codecs/vorbisdecoder.h"

namespace muse::android {
namespace {
constexpr size_t minTailFrames = SoundFontSynth::sampleRate / 3;
constexpr size_t maxTailFrames = SoundFontSynth::sampleRate * 2;
constexpr int synthPolyphony = 768;
// MuseScore's bundled FluidSynth uses a shared sample cache without GLib locks.
std::mutex soundFontCache;

void playNote(fluid_synth_t* synth, int channel, int pitch, int velocity, float tuningCents, float& preparedTuning)
{
    constexpr int tuningBank = 0;
    constexpr int tuningProgram = 0;
    bool tuned = false;
    if (tuningCents != 0.f && std::isfinite(tuningCents)) {
        if (preparedTuning != tuningCents) {
            std::array<double, 12> offsets;
            offsets.fill(tuningCents);
            if (fluid_synth_activate_octave_tuning(synth, tuningBank, tuningProgram, "Score note tuning", offsets.data(), false) == FLUID_OK) {
                preparedTuning = tuningCents;
            }
        }
        if (preparedTuning == tuningCents) {
            tuned = fluid_synth_activate_tuning(synth, channel, tuningBank, tuningProgram, false) == FLUID_OK;
        }
    }
    fluid_synth_noteon(synth, channel, pitch, velocity);
    if (tuned) {
        // Leave sounding voices at their original pitch, including the note just started.
        fluid_synth_deactivate_tuning(synth, channel, false);
    }
}

void applyEvent(fluid_synth_t* synth, const PlaybackEvent& event, float& preparedTuning)
{
    const int channel = static_cast<int>(event.channel);
    switch (event.type) {
    case PlaybackEvent::Type::Note:
        if (event.dataB) {
            playNote(synth, channel, event.dataA, event.dataB, event.tuningCents, preparedTuning);
        } else {
            fluid_synth_noteoff(synth, channel, event.dataA);
        }
        break;
    case PlaybackEvent::Type::Control:
        if (event.dataA != 0 && event.dataA != 32) {
            fluid_synth_cc(synth, channel, event.dataA, event.dataB);
        }
        break;
    case PlaybackEvent::Type::Program:
        // Program and bank changes are planned before streaming.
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

bool SoundFontSynth::initialize()
{
    if (m_synth) {
        return true;
    }
    m_settings.reset(new_fluid_settings());
    if (!m_settings) {
        return false;
    }
    fluid_settings_setnum(m_settings.get(), "synth.sample-rate", sampleRate);
    fluid_settings_setint(m_settings.get(), "synth.midi-channels", midiChannels);
    fluid_settings_setint(m_settings.get(), "synth.polyphony", synthPolyphony);
    fluid_settings_setint(m_settings.get(), "synth.dynamic-sample-loading", 1);
    fluid_settings_setstr(m_settings.get(), "synth.midi-bank-select", "mma");
    m_synth.reset(new_fluid_synth(m_settings.get()));
    if (!m_synth) {
        return false;
    }
    static audio::codec::VorbisDecoder decoder;
    audio::fluid::FluidVorbisDecoder::decoder = &decoder;

    m_soundFonts.fill(FLUID_FAILED);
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
        fluid_synth_unset_program(synth, channel);
        m_midiVolume[i] = std::clamp(patch.volume, 0, 127);
        fluid_synth_cc(synth, channel, 7, m_midiVolume[i]);
        fluid_synth_cc(synth, channel, 10, patch.pan);
        fluid_synth_cc(synth, channel, 91, patch.reverb);
        fluid_synth_cc(synth, channel, 93, patch.chorus);
    }
}

bool SoundFontSynth::start(const ScorePlayback& playback, const SoundPlan& plan, const std::filesystem::path& cache, double startSeconds)
{
    std::lock_guard lock(soundFontCache);
    if (!initialize()) {
        return false;
    }
    auto* synth = m_synth.get();
    resetChannels(playback);

    // Pin every preset addressed by a sounding note before filling OpenAL buffers.
    std::set<const SoundPreset*> presets;
    for (const auto& change : plan.changes) {
        if (change.preset) {
            presets.insert(change.preset);
        }
    }
    for (const auto* preset : m_pinnedPresets) {
        if (!presets.contains(preset)) {
            fluid_synth_unpin_preset(synth, m_soundFonts[preset->pack], preset->bank, preset->program);
        }
    }
    std::erase_if(m_pinnedPresets, [&](const auto* preset) { return !presets.contains(preset); });

    // Keep loaded bank metadata for this synth. Dynamic sample loading frees
    // unpinned samples without requiring FluidSynth's asynchronous bank unload.
    for (size_t pack = 0; pack < soundPackCount; ++pack) {
        auto& id = m_soundFonts[pack];
        if (plan.packs[pack] && id == FLUID_FAILED) {
            id = fluid_synth_sfload(synth, soundPackPath(cache, pack).c_str(), false);
            if (id == FLUID_FAILED) {
                return false;
            }
        }
    }
    for (const auto* preset : presets) {
        if (!m_pinnedPresets.contains(preset)) {
            if (fluid_synth_pin_preset(synth, m_soundFonts[preset->pack], preset->bank, preset->program) == FLUID_FAILED) {
                return false;
            }
            m_pinnedPresets.insert(preset);
        }
    }
    positionAt(playback, plan, sampleFrame(startSeconds));
    return true;
}

uint64_t SoundFontSynth::sampleFrame(double seconds)
{
    return seconds > 0. ? static_cast<uint64_t>(std::ceil(seconds * sampleRate)) : 0;
}

void SoundFontSynth::seek(const ScorePlayback& playback, const SoundPlan& plan, uint64_t frame)
{
    resetChannels(playback);
    positionAt(playback, plan, frame);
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

void SoundFontSynth::processEvent(const ScorePlayback& playback, const SoundPlan& plan, bool soundNotes)
{
    const auto& event = playback.events[m_next];
    auto* synth = m_synth.get();
    if (m_nextSoundChange < plan.changes.size() && plan.changes[m_nextSoundChange].event == m_next) {
        const auto* preset = plan.changes[m_nextSoundChange++].preset;
        const int channel = static_cast<int>(event.channel);
        if (preset) {
            fluid_synth_program_select(synth, channel, m_soundFonts[preset->pack], preset->bank, preset->program);
        } else {
            fluid_synth_unset_program(synth, channel);
        }
    }
    if (event.channel < std::min<size_t>(midiChannels, playback.channels.size())) {
        if (event.type == PlaybackEvent::Type::Control && event.dataA == 7) {
            m_midiVolume[event.channel] = event.dataB;
            fluid_synth_cc(synth, static_cast<int>(event.channel), 7,
                           std::lround(event.dataB * m_mixerGain[event.channel]));
        } else if (soundNotes || event.type != PlaybackEvent::Type::Note) {
            applyEvent(synth, event, m_preparedTuning);
        }
    }
    ++m_next;
}

void SoundFontSynth::positionAt(const ScorePlayback& playback, const SoundPlan& plan, uint64_t frame)
{
    m_nextSoundChange = 0;
    m_next = 0;
    m_frame = frame;
    m_tailFrames = 0;
    m_releasing = false;
    if (frame == 0) {
        return;
    }
    struct HeldNote {
        uint8_t velocity = 0;
        float tuningCents = 0.f;
    };
    std::vector<std::array<HeldNote, 128>> held(std::min<size_t>(midiChannels, playback.channels.size()));
    while (m_next < playback.events.size() && sampleFrame(playback.events[m_next].seconds) < frame) {
        const auto& event = playback.events[m_next];
        if (event.channel < held.size()) {
            if (event.type == PlaybackEvent::Type::Note && event.dataA >= 0 && event.dataA < 128) {
                held[event.channel][event.dataA] = { static_cast<uint8_t>(std::clamp(event.dataB, 0, 127)), event.tuningCents };
            } else if (event.type == PlaybackEvent::Type::Control && (event.dataA == 120 || event.dataA == 123)) {
                held[event.channel].fill({});
            }
        }
        processEvent(playback, plan, false);
    }
    for (size_t channel = 0; channel < held.size(); ++channel) {
        for (size_t pitch = 0; pitch < held[channel].size(); ++pitch) {
            const auto& note = held[channel][pitch];
            if (note.velocity) {
                playNote(m_synth.get(), static_cast<int>(channel), static_cast<int>(pitch), note.velocity, note.tuningCents, m_preparedTuning);
            }
        }
    }
}

bool SoundFontSynth::render(const ScorePlayback& playback, const SoundPlan& plan, std::span<int16_t> stereo)
{
    auto* synth = m_synth.get();
    if (m_releasing && (m_tailFrames >= maxTailFrames || (m_tailFrames >= minTailFrames && !fluid_synth_get_active_voice_count(synth)))) {
        return false;
    }

    const auto& events = playback.events;
    size_t offset = 0;
    const size_t frames = stereo.size() / 2;
    const double endFrame = std::ceil(playback.durationSeconds * sampleRate);
    while (offset < frames) {
        size_t span = frames - offset;
        if (m_next < events.size()) {
            const auto& event = events[m_next];
            const double nextFrame = std::ceil(event.seconds * sampleRate);
            if (nextFrame <= m_frame) {
                processEvent(playback, plan, true);
                continue;
            }
            if (nextFrame < m_frame + span) {
                span = static_cast<size_t>(nextFrame) - m_frame;
            }
        } else if (endFrame > m_frame) {
            if (endFrame < m_frame + span) {
                span = static_cast<size_t>(endFrame) - m_frame;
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
