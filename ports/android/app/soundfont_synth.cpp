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

bool SoundFontSynth::initialize(size_t groups)
{
    if (m_synth && m_groups == groups) {
        return true;
    }
    m_synth.reset();
    m_pinnedPresets.clear();
    m_groups = groups;
    m_channels.resize(2 * groups);
    m_settings.reset(new_fluid_settings());
    if (!m_settings) {
        return false;
    }
    fluid_settings_setnum(m_settings.get(), "synth.sample-rate", sampleRate);
    fluid_settings_setint(m_settings.get(), "synth.midi-channels", midiChannels);
    fluid_settings_setint(m_settings.get(), "synth.polyphony", synthPolyphony);
    fluid_settings_setint(m_settings.get(), "synth.audio-channels", int(groups));
    fluid_settings_setint(m_settings.get(), "synth.audio-groups", int(groups));
    // Keep MIDI chorus on the originating channel. Reverb uses the Muse FX returns.
    fluid_settings_setint(m_settings.get(), "synth.effects-groups", int(groups));
    fluid_settings_setint(m_settings.get(), "synth.reverb.active", 0);
    fluid_settings_setint(m_settings.get(), "synth.dynamic-sample-loading", 1);
    fluid_settings_setstr(m_settings.get(), "synth.midi-bank-select", "mma");
    m_synth.reset(new_fluid_synth(m_settings.get()));
    if (!m_synth) {
        return false;
    }
    static audio::codec::VorbisDecoder decoder;
    audio::fluid::FluidVorbisDecoder::decoder = &decoder;

    m_bankId = FLUID_FAILED;
    m_soundFonts.fill(FLUID_FAILED);
    return true;
}

void SoundFontSynth::resetChannels(const ScorePlayback& playback)
{
    auto* synth = m_synth.get();
    fluid_synth_system_reset(synth);
    m_preparedTuning = 0.f;
    const size_t channels = std::min(playback.channels.size(), static_cast<size_t>(midiChannels));
    for (size_t i = m_first; i < std::min(channels, m_first + m_groups); ++i) {
        const auto& patch = playback.channels[i];
        const int channel = static_cast<int>(i);
        fluid_synth_set_channel_type(synth, channel, patch.bank == 128 ? CHANNEL_TYPE_DRUM : CHANNEL_TYPE_MELODIC);
        fluid_synth_unset_program(synth, channel);
        fluid_synth_cc(synth, channel, 7, std::clamp(patch.volume, 0, 127));
        fluid_synth_cc(synth, channel, 10, patch.pan);
        fluid_synth_cc(synth, channel, 91, patch.reverb);
        fluid_synth_cc(synth, channel, 93, patch.chorus);
    }
}

bool SoundFontSynth::start(const ScorePlayback& playback, const SoundPlan& plan, const std::filesystem::path& cache, double startSeconds)
{
    if (!startBank(playback, plan, cache, startSeconds)) {
        return false;
    }
    if (playback.channels.size() > bankSize) {
        if (!m_upperBank) {
            m_upperBank = std::make_unique<SoundFontSynth>();
            m_upperBank->m_first = bankSize;
        }
        if (!m_upperBank->startBank(playback, plan, cache, startSeconds)) {
            return false;
        }
    } else {
        m_upperBank.reset();
    }
    m_mixer.reset();
    mix(playback, {});
    return true;
}

bool SoundFontSynth::startBank(const ScorePlayback& playback, const SoundPlan& plan,
                               const std::filesystem::path& cache, double startSeconds)
{
    std::lock_guard lock(soundFontCache);
    std::filesystem::file_time_type modified {};
    if (!plan.customBank.empty()) {
        std::error_code ec;
        modified = std::filesystem::last_write_time(plan.customBank, ec);
        if (ec) {
            return false;
        }
    }
    // Installing another SoundFont replaces the file at the same private path.
    if (m_bankFile != plan.customBank || modified != m_bankModified) {
        m_bankModified = modified;
        m_synth.reset();
        m_bankFile = plan.customBank;
    }
    if (!initialize(std::clamp(playback.channels.size() - m_first, size_t(1), bankSize))) {
        return false;
    }
    auto* synth = m_synth.get();
    resetChannels(playback);

    if (!plan.customBank.empty()) {
        if (m_bankId == FLUID_FAILED) {
            m_bankId = fluid_synth_sfload(synth, m_bankFile.c_str(), false);
        }
        if (m_bankId == FLUID_FAILED) {
            return false;
        }
        positionAt(playback, plan, sampleFrame(startSeconds));
        return true;
    }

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
    if (m_upperBank) {
        m_upperBank->seek(playback, plan, frame);
    }
}

void SoundFontSynth::mix(const ScorePlayback& playback, std::span<const MixerTrackSettings> tracks)
{
    size_t count = playback.trackNames.size();
    for (const auto& channel : playback.channels) {
        count = std::max(count, channel.track + 1);
    }
    m_mixer.configure(count, tracks);
}

void SoundFontSynth::processEvent(const ScorePlayback& playback, const SoundPlan& plan, bool soundNotes)
{
    const auto& event = playback.events[m_next];
    auto* synth = m_synth.get();
    if (m_nextSoundChange < plan.changes.size() && plan.changes[m_nextSoundChange].event == m_next) {
        const auto* preset = plan.changes[m_nextSoundChange++].preset;
        if (!owns(event.channel)) {
            ++m_next;
            return;
        }
        const int channel = static_cast<int>(event.channel);
        if (preset) {
            if (m_bankId == FLUID_FAILED) {
                fluid_synth_program_select(synth, channel, m_soundFonts[preset->pack], preset->bank, preset->program);
            } else if (fluid_synth_program_select(synth, channel, m_bankId, preset->bank, preset->program) != FLUID_OK
                       && fluid_synth_program_select(synth, channel, m_bankId, 0, preset->program) != FLUID_OK) {
                // Single-instrument banks often contain only one non-GM preset.
                auto* font = fluid_synth_get_sfont_by_id(synth, m_bankId);
                if (font) {
                    fluid_sfont_iteration_start(font);
                    if (auto* first = fluid_sfont_iteration_next(font)) {
                        fluid_synth_program_select(synth, channel, m_bankId, fluid_preset_get_banknum(first), fluid_preset_get_num(first));
                    }
                }
            }
        } else {
            fluid_synth_unset_program(synth, channel);
        }
    }
    if (owns(event.channel) && event.channel < playback.channels.size() && (soundNotes || event.type != PlaybackEvent::Type::Note)) {
        applyEvent(synth, event, m_preparedTuning);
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
            if (note.velocity && owns(channel)) {
                playNote(m_synth.get(), static_cast<int>(channel), static_cast<int>(pitch), note.velocity, note.tuningCents, m_preparedTuning);
            }
        }
    }
}

bool SoundFontSynth::render(const ScorePlayback& playback, const SoundPlan& plan, std::span<int16_t> stereo,
                            std::span<const int16_t> clicks, MixerMeters* meters, std::span<float> precision)
{
    // Native delay can exceed the old fixed two-second effect tail.
    // Keep the established voice-release limit without inserts, and bound
    // feedback/cascaded time effects by the mixer-advertised finite duration.
    const size_t tail = m_mixer.hasTail() ? size_t(std::ceil(m_mixer.tailSeconds()*sampleRate)) : minTailFrames;
    const size_t tailLimit = std::max(maxTailFrames,tail);
    if (m_releasing && (m_tailFrames >= tailLimit || (m_tailFrames >= tail
        && !fluid_synth_get_active_voice_count(m_synth.get())
        && (!m_upperBank || !fluid_synth_get_active_voice_count(m_upperBank->m_synth.get()))))) {
        return false;
    }
    while (!stereo.empty()) {
        const auto size = std::min(stereo.size(), MixerEngine::block * 2);
        m_mixer.begin();
        if (!renderBank(playback, plan, m_mixer, size / 2)
            || (m_upperBank && !m_upperBank->renderBank(playback, plan, m_mixer, size / 2))) {
            return false;
        }
        const size_t clickSize = std::min(size, clicks.size());
        m_mixer.finish(stereo.first(size), clicks.first(clickSize), meters, precision);
        precision = precision.subspan(std::min(size, precision.size()));
        stereo = stereo.subspan(size);
        clicks = clicks.subspan(clickSize);
    }
    return true;
}

bool SoundFontSynth::renderBank(const ScorePlayback& playback, const SoundPlan& plan, MixerEngine& mixer, size_t frames)
{
    auto* synth = m_synth.get();
    std::array<float*, bankSize * 2> outputs {};
    std::array<float*, bankSize * 4> returns {};
    for (auto& samples : m_channels) {
        samples.fill(0.f);
    }
    const auto& events = playback.events;
    size_t offset = 0;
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

        for (size_t i = 0; i < m_channels.size(); ++i) {
            outputs[i] = m_channels[i].data() + offset;
        }
        // FluidSynth adds into planar buffers. Each group has L/R reverb (disabled) then L/R chorus.
        for (size_t i = 0; i < m_groups; ++i) {
            returns[4 * i] = returns[4 * i + 2] = outputs[2 * i];
            returns[4 * i + 1] = returns[4 * i + 3] = outputs[2 * i + 1];
        }
        if (fluid_synth_process(synth, int(span), int(4 * m_groups), returns.data(),
                                int(m_channels.size()), outputs.data()) != FLUID_OK) {
            return false;
        }
        offset += span;
        m_frame += span;
    }
    for (size_t i = 0; i < m_groups && m_first + i < playback.channels.size(); ++i) {
        mixer.add(playback.channels[m_first + i].track, m_channels[i * 2].data(), m_channels[i * 2 + 1].data(), frames);
    }
    return true;
}
}
