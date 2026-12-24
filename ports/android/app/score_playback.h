// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace muse::android {
struct NoteEvent {
    double seconds;
    size_t channel;
    int pitch;
    int velocity;
};

struct PlaybackEvent {
    enum class Type { Note, Control, Program, PitchBend };

    double seconds;
    size_t channel;
    Type type;
    int dataA;
    int dataB = 0;
    float tuningCents = 0.f;
};

struct PlaybackChannel {
    int bank = 0;
    int program = 0;
    int volume = 100;
    int pan = 64;
    int reverb = 0;
    int chorus = 0;
    size_t track = 0;
};

struct PlaybackBeat {
    double seconds;
    double length;
    int index;
    int beatsPerMeasure;
};

struct ScorePlayback {
    std::vector<PlaybackBeat> beats;
    std::vector<std::string> trackNames;
    std::vector<PlaybackChannel> channels;
    std::vector<PlaybackEvent> events;
    std::vector<uint64_t> trackIds;
    double durationSeconds = 0.;
};

struct PlaybackLoop {
    double startSeconds;
    double endSeconds;

    bool isValid() const { return startSeconds >= 0. && std::isfinite(endSeconds) && endSeconds - startSeconds >= .05; }
};

// Mixer strips follow the part tracks. Keep reserved channels out of the score's part map.
enum class MixerBus : size_t { Metronome, Reverb, Aux, Master, Count };
inline constexpr size_t mixerBusCount = size_t(MixerBus::Count);
inline constexpr size_t mixerSlots = 4;
inline constexpr uint64_t mixerBusId(size_t bus) { return UINT64_MAX - bus; }

enum class MixerFx : uint8_t { Empty, Reverb, Bypassed };
struct MixerTrackSettings {
    float volume = 1.f;
    bool muted = false;
    bool solo = false;
    float balance = 0.f;
    std::array<float, 2> sends { .3f, 0.f };
    std::array<bool, 2> sendActive { true, false };
    std::array<MixerFx, mixerSlots> fx {};
    bool operator==(const MixerTrackSettings&) const = default;
};

inline MixerTrackSettings mixerBusDefaults(size_t bus)
{
    MixerTrackSettings result;
    result.sendActive = {};
    if (bus == size_t(MixerBus::Reverb)) {
        result.fx[0] = MixerFx::Reverb;
    }
    return result;
}
}
