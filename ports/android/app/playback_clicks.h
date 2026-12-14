// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <span>

#include "score_playback.h"

namespace muse::android {
// Frame positions are on the synth clock, before OpenAL device latency.
class PlaybackClicks
{
public:
    PlaybackClicks(const ScorePlayback& score, int rate, double start, bool countIn)
        : m_beats(score.beats), m_rate(rate)
    {
        if (!countIn || m_beats.empty()) {
            return;
        }
        const auto after = std::upper_bound(m_beats.begin(), m_beats.end(), start + .000001,
                                            [](double t, const PlaybackBeat& b) { return t < b.seconds; });
        const auto& beat = after == m_beats.begin() ? m_beats.front() : *std::prev(after);
        if (beat.length > 0. && beat.length <= 10. && beat.beatsPerMeasure > 0 && beat.beatsPerMeasure <= 128) {
            m_interval = std::max<uint64_t>(1, std::llround(beat.length * rate));
            m_lead = m_interval * beat.beatsPerMeasure;
        }
    }

    uint64_t leadFrames() const { return m_lead; }

    size_t count(std::span<int16_t> stereo)
    {
        const auto frames = std::min<uint64_t>(stereo.size() / 2, m_lead - m_done);
        for (size_t i = 0; i < frames; ++i, ++m_done) {
            const auto click = sample(m_done % m_interval, m_done < m_interval);
            stereo[i * 2] = stereo[i * 2 + 1] = click;
        }
        return frames;
    }

    void mix(std::span<int16_t> stereo, uint64_t frame) const
    {
        const auto end = frame + stereo.size() / 2;
        const auto from = std::lower_bound(m_beats.begin(), m_beats.end(), double(frame) / m_rate - .03,
                                           [](const PlaybackBeat& b, double t) { return b.seconds < t; });
        for (auto it = from; it != m_beats.end(); ++it) {
            const uint64_t onset = std::ceil(it->seconds * m_rate);
            if (onset >= end) {
                break;
            }
            const auto stop = std::min(end, onset + m_rate / 40);
            for (auto pos = std::max(frame, onset); pos < stop; ++pos) {
                const int pulse = sample(pos - onset, it->index == 0);
                for (size_t channel = 0; channel < 2; ++channel) {
                    auto& value = stereo[(pos - frame) * 2 + channel];
                    value = static_cast<int16_t>(std::clamp(value + pulse, -32768, 32767));
                }
            }
        }
    }

private:
    int16_t sample(uint64_t frame, bool accent) const
    {
        if (frame >= uint64_t(m_rate / 40)) {
            return 0;
        }
        const double t = double(frame) / m_rate;
        return static_cast<int16_t>((accent ? 11000 : 7500) * std::exp(-240 * t)
                                    * std::sin(6.283185307179586 * (accent ? 1760 : 1175) * t));
    }

    std::span<const PlaybackBeat> m_beats;
    int m_rate;
    uint64_t m_lead = 0;
    uint64_t m_interval = 1;
    uint64_t m_done = 0;
};
}
