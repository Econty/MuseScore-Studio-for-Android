// SPDX-License-Identifier: GPL-3.0-only
#include "mixer_engine.h"

#include <algorithm>
#include "audio/engine/internal/dsp/audiomathutils.h"
#include "audio/engine/internal/fx/reverb/reverbprocessor.h"

namespace muse::android {
namespace {
using Reverb = audio::fx::ReverbProcessor;
using Buffer = std::array<float, 2 * MixerEngine::block>;
struct Strip {
    MixerTrackSettings params;
    std::array<std::unique_ptr<Reverb>, mixerSlots> fx;
    Buffer data {};
    bool silent = false;

    void configure(const MixerTrackSettings& value, bool soloMuted)
    {
        params = value;
        silent = params.muted || soloMuted;
        for (size_t i = 0; i < fx.size(); ++i) {
            if (params.fx[i] != MixerFx::Reverb) {
                fx[i].reset();
            } else if (!fx[i]) {
                audio::AudioFxParams settings;
                settings.active = true;
                fx[i] = std::make_unique<Reverb>(settings);
                fx[i]->init({ 48000, MixerEngine::block, 2 });
            }
        }
    }

    void process(size_t samples, size_t index, MixerMeters* meters)
    {
        for (const auto& effect : fx) {
            if (effect) {
                effect->process(data.data(), MixerEngine::block);
            }
        }
        for (int side = 0; side < 2; ++side) {
            const float gain = silent ? 0.f : params.volume * audio::dsp::balanceGain(params.balance, side);
            float level = 0.f;
            for (size_t i = side; i < samples; i += 2) {
                data[i] *= gain;
                level = std::max(level, std::abs(data[i]));
            }
            if (meters && index < meters->peak.size()) {
                auto& meter = meters->peak[index][side];
                const float decay = std::exp(-float(samples) / (2 * 48000 * .21f));
                meter.store(std::max(level, meter.load(std::memory_order_relaxed) * decay), std::memory_order_relaxed);
            }
        }
    }
};
}

struct MixerEngine::State {
    std::vector<Strip> strips;
    size_t parts = 0;
    bool tail = false;
};

MixerEngine::MixerEngine() : m(std::make_unique<State>()) {}
MixerEngine::~MixerEngine() = default;
void MixerEngine::reset() { m->strips.clear(); }
bool MixerEngine::hasTail() const { return m->tail; }

void MixerEngine::configure(size_t parts, std::span<const MixerTrackSettings> settings)
{
    m->parts = parts;
    m->strips.resize(parts + mixerBusCount);
    const bool solo = std::any_of(settings.begin(), settings.begin() + std::min(parts, settings.size()),
                                  [](const auto& s) { return s.solo; });
    const bool soloReturn = settings.size() >= parts + mixerBusCount
                            && (settings[parts + 1].solo || settings[parts + 2].solo);
    m->tail = false;
    for (size_t i = 0; i < m->strips.size(); ++i) {
        const auto value = i < settings.size() ? settings[i] : i < parts ? MixerTrackSettings {} : mixerBusDefaults(i - parts);
        const bool aux = i == parts + 1 || i == parts + 2;
        m->strips[i].configure(value, !value.solo && (aux ? soloReturn : i < parts && solo));
        m->tail |= std::find(value.fx.begin(), value.fx.end(), MixerFx::Reverb) != value.fx.end();
    }
}

void MixerEngine::begin()
{
    for (auto& strip : m->strips) {
        strip.data.fill(0.f);
    }
}

void MixerEngine::add(size_t part, const float* left, const float* right, size_t frames)
{
    if (part >= m->parts || frames > block) {
        return;
    }
    auto& samples = m->strips[part].data;
    for (size_t i = 0; i < frames; ++i) {
        samples[i * 2] += left[i];
        samples[i * 2 + 1] += right[i];
    }
}

void MixerEngine::finish(std::span<int16_t> stereo, std::span<const int16_t> clicks, MixerMeters* meters, std::span<float> precision)
{
    const size_t size = stereo.size();
    const size_t n = m->parts;
    auto& master = m->strips[n + size_t(MixerBus::Master)];
    auto& metronome = m->strips[n + size_t(MixerBus::Metronome)];
    for (size_t i = 0; i < std::min(size, clicks.size()); ++i) {
        metronome.data[i] = clicks[i] / 32768.f;
    }
    // Channel inserts, post-fader sends, returns and master, in the same order as desktop.
    const bool soloReturn = m->strips[n + 1].params.solo || m->strips[n + 2].params.solo;
    for (size_t ch = 0; ch < m->strips.size() - 1; ++ch) {
        auto& strip = m->strips[ch];
        strip.process(size, ch, meters);
        if (ch >= n || !soloReturn) {
            for (size_t i = 0; i < size; ++i) {
                master.data[i] += strip.data[i];
            }
        }
        if (ch >= n) {
            continue;
        }
        for (size_t bus = 0; bus < 2; ++bus) {
            if (strip.params.sendActive[bus]) {
                auto& aux = m->strips[n + size_t(MixerBus::Reverb) + bus];
                if (std::none_of(aux.fx.begin(), aux.fx.end(), [](const auto& effect) { return bool(effect); })) {
                    continue;
                }
                for (size_t i = 0; i < size; ++i) {
                    aux.data[i] += strip.data[i] * strip.params.sends[bus];
                }
            }
        }
    }
    master.process(size, n + size_t(MixerBus::Master), meters);
    if (precision.size() >= size) {
        std::copy_n(master.data.begin(), size, precision.begin());
    }
    for (size_t i = 0; i < size; ++i) {
        stereo[i] = static_cast<int16_t>(std::clamp(master.data[i] * 32768.f, -32768.f, 32767.f));
    }
}
}
