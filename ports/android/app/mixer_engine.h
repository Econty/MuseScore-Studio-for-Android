// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <memory>
#include <span>
#include "score_playback.h"

namespace muse::android {
// Published by the playback thread. The UI needs neither a synth lock nor access to audio buffers.
struct MixerMeters {
    std::array<std::array<std::atomic<float>, 2>, 256 + mixerBusCount> peak {};
};

class MixerEngine
{
public:
    static constexpr size_t block = 256;
    MixerEngine();
    ~MixerEngine();
    void configure(size_t parts, std::span<const MixerTrackSettings> settings);
    void reset();
    void begin();
    void add(size_t part, const float* left, const float* right, size_t frames);
    void finish(std::span<int16_t> stereo, std::span<const int16_t> clicks, MixerMeters* meters, std::span<float> precision = {});
    bool hasTail() const;
    double tailSeconds() const;

private:
    struct State;
    std::unique_ptr<State> m;
};
}
