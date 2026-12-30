// SPDX-License-Identifier: GPL-3.0-only
#include "mixer_engine.h"
#include "native_fx.h"

#include <algorithm>
#ifdef MUSE_VST3_HOST
#include "vst3_host.h"
#endif
#include "audio/engine/internal/dsp/audiomathutils.h"
#include "audio/engine/internal/fx/reverb/reverbprocessor.h"

namespace muse::android {
namespace {
using Reverb = audio::fx::ReverbProcessor;
using Buffer = std::array<float, 2 * MixerEngine::block>;
struct Strip {
    MixerTrackSettings params;
    std::array<std::unique_ptr<Reverb>, mixerSlots> fx;
    std::array<std::unique_ptr<NativeFxProcessor>,mixerSlots> native;
#ifdef MUSE_VST3_HOST
    std::array<std::unique_ptr<Vst3Module::Effect>,mixerSlots> plugins;
#endif
    Buffer data {};
    bool silent = false;

    void configure(const MixerTrackSettings& value, bool soloMuted)
    {
        static_assert(Reverb::NumParams == allReverbParameters.size());
        const auto previous = params.reverb;
        const auto previousFx=params.fx;
#ifdef MUSE_VST3_HOST
        const auto previousPlugin=params.vst3;
#endif
        params = value;
        silent = params.muted || soloMuted;
        for (size_t i = 0; i < fx.size(); ++i) {
#ifdef MUSE_VST3_HOST
            const auto& plugin=params.vst3[i];
            const bool replace=previousPlugin[i].resolved!=plugin.resolved||previousPlugin[i].classId!=plugin.classId;
            if(params.fx[i]!=MixerFx::Vst3||replace) plugins[i].reset();
            if(params.fx[i]==MixerFx::Vst3&&plugin.resolved) {
                const bool fresh=!plugins[i];
                if(fresh&&(replace||previousFx[i]!=MixerFx::Vst3||!previousPlugin[i].resolved))
                    plugins[i]=plugin.resolved->effect({plugin.classId,plugin.name},48000,MixerEngine::block);
                if(plugins[i]&&(fresh||previousPlugin[i].values!=plugin.values))
                    for(const auto& [id,value]:plugin.values)plugins[i]->set(id,value);
            }
#endif
            if (const auto kind=nativeFxKind(params.fx[i])) {
                // Keep state across bypass toggles; prepare only for a new
                // effect type, never inside process(). Parameter edits retain
                // filter/delay histories and ramp internally.
                if(native[i]&&native[i]->kind()!=*kind)native[i].reset();
                if(!native[i]&&activeEffect(params.fx[i])) {
                    native[i]=std::make_unique<NativeFxProcessor>();
                    native[i]->prepare(*kind,48000);
                }
                if(native[i]) {
                    native[i]->setParameters(params.nativeFx[i]);
                    // A bypass switch cuts previous wet tails, so re-enabling
                    // cannot replay frozen echoes from an earlier passage.
                    if(!activeEffect(params.fx[i])&&activeEffect(previousFx[i]))native[i]->reset();
                }
            } else native[i].reset();
            if (params.fx[i] != MixerFx::Reverb) {
                fx[i].reset();
            } else {
                const bool fresh = !fx[i];
                if (fresh) {
                audio::AudioFxParams settings;
                settings.active = true;
                fx[i] = std::make_unique<Reverb>(settings);
                fx[i]->init({ 48000, MixerEngine::block, 2 });
                }
                for (size_t j=0;j<params.reverb[i].size();++j) {
                    if (fresh ? params.reverb[i][j]!=reverbDefaults[j] : params.reverb[i][j]!=previous[i][j])
                        fx[i]->setParameter(int(j),validReverbValue(j,params.reverb[i][j]));
                }
            }
        }
    }

    bool hasFx() const {
        if(std::any_of(fx.begin(),fx.end(),[](const auto& e){return bool(e);})) return true;
        for(size_t i=0;i<native.size();++i)if(native[i]&&activeEffect(params.fx[i]))return true;
#ifdef MUSE_VST3_HOST
        return std::any_of(plugins.begin(),plugins.end(),[](const auto& e){return bool(e);});
#else
        return false;
#endif
    }
    double tailSeconds() const {
        // Preserve the established two-second tail for the existing Reverb
        // and VST3 effects; native delays advertise their bounded own tail.
        double result = std::any_of(fx.begin(),fx.end(),[](const auto& e){return bool(e);})?2.:0.;
#ifdef MUSE_VST3_HOST
        if(std::any_of(plugins.begin(),plugins.end(),[](const auto& e){return bool(e);}))result=2.;
#endif
        for(size_t i=0;i<native.size();++i)
            if(native[i]&&activeEffect(params.fx[i]))result+=native[i]->tailSeconds();
        return std::min(result,40.);
    }
    void process(size_t samples, size_t index, MixerMeters* meters)
    {
        for(size_t i=0;i<fx.size();++i) {
            if(fx[i])fx[i]->process(data.data(),MixerEngine::block);
#ifdef MUSE_VST3_HOST
            else if(plugins[i])plugins[i]->process(std::span<float>(data.data(),samples));
#endif
            else if(native[i]&&activeEffect(params.fx[i]))native[i]->process(data.data(),samples/2);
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
    double tail = 0.;
};

MixerEngine::MixerEngine() : m(std::make_unique<State>()) {}
MixerEngine::~MixerEngine() = default;
void MixerEngine::reset() { m->strips.clear();m->tail=0.; }
bool MixerEngine::hasTail() const { return m->tail>0.; }
double MixerEngine::tailSeconds() const { return m->tail; }

void MixerEngine::configure(size_t parts, std::span<const MixerTrackSettings> settings)
{
    m->parts = parts;
    m->strips.resize(parts + mixerBusCount);
    const bool solo = std::any_of(settings.begin(), settings.begin() + std::min(parts, settings.size()),
                                  [](const auto& s) { return s.solo; });
    const bool soloReturn = settings.size() >= parts + mixerBusCount
                            && (settings[parts + 1].solo || settings[parts + 2].solo);
    m->tail = 0.;
    double longestPart=0.,longestAux=0.,masterTail=0.;
    for (size_t i = 0; i < m->strips.size(); ++i) {
        const auto value = i < settings.size() ? settings[i] : i < parts ? MixerTrackSettings {} : mixerBusDefaults(i - parts);
        const bool aux = i == parts + 1 || i == parts + 2;
        m->strips[i].configure(value, !value.solo && (aux ? soloReturn : i < parts && solo));
        const auto seconds=m->strips[i].tailSeconds();
        if(i==parts+size_t(MixerBus::Master))masterTail=seconds;
        else if(aux)longestAux=std::max(longestAux,seconds);
        else longestPart=std::max(longestPart,seconds);
    }
    m->tail=std::min(40.,longestPart+longestAux+masterTail);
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
                if (!aux.hasFx()) {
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
