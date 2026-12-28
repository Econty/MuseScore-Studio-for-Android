// SPDX-License-Identifier: GPL-3.0-only
#include "openal_playback.h"

#include "soundfont_synth.h"
#include "playback_clicks.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>

#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <android/log.h>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

namespace muse::android {
namespace {
constexpr size_t blockSize = 1024;
constexpr size_t bufferCount = 6;

class AudioDevice
{
public:
    explicit AudioDevice(int id) : m_id(id)
    {
        const ALCint* attributes = nullptr;
#ifdef __ANDROID__
        const ALCint loopFormat[] { ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_SHORT_SOFT,
                                    ALC_FREQUENCY, SoundFontSynth::sampleRate, 0 };
        if (id) {
            // OpenSL ES follows the default media route. Keep OpenAL's source queue
            // and use its loopback output when a specific Android sink is requested.
            auto open = reinterpret_cast<LPALCLOOPBACKOPENDEVICESOFT>(alcGetProcAddress(nullptr, "alcLoopbackOpenDeviceSOFT"));
            m_render = reinterpret_cast<LPALCRENDERSAMPLESSOFT>(alcGetProcAddress(nullptr, "alcRenderSamplesSOFT"));
            AAudioStreamBuilder* builder = nullptr;
            if (!open || !m_render || AAudio_createStreamBuilder(&builder) != AAUDIO_OK) {
                return;
            }
            AAudioStreamBuilder_setDeviceId(builder, id);
            AAudioStreamBuilder_setChannelCount(builder, 2);
            AAudioStreamBuilder_setSampleRate(builder, SoundFontSynth::sampleRate);
            AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
            AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_MEDIA);
            const auto result = AAudioStreamBuilder_openStream(builder, &m_sink);
            AAudioStreamBuilder_delete(builder);
            if (result != AAUDIO_OK || AAudioStream_requestStart(m_sink) != AAUDIO_OK) {
                return;
            }
            attributes = loopFormat;
            m_device = open(nullptr);
        } else
#endif
        {
            m_device = alcOpenDevice(nullptr);
        }
        if (m_device) {
            m_context = alcCreateContext(m_device, attributes);
            m_setThreadContext = reinterpret_cast<PFNALCSETTHREADCONTEXTPROC>(alcGetProcAddress(m_device, "alcSetThreadContext"));
        }
    }
    int id() const { return m_id; }
    bool pump()
    {
#ifdef __ANDROID__
        if (m_sink) {
            constexpr int count = 256;
            std::array<int16_t, count * 2> block;
            m_render(m_device, block.data(), count);
            int done = 0;
            while (done < count) {
                int sent = AAudioStream_write(m_sink, block.data() + done * 2, count - done, 250000000);
                if (sent <= 0) {
                    return false;
                }
                done += sent;
            }
        }
#endif
        return true;
    }

    ~AudioDevice()
    {
#ifdef __ANDROID__
        if (m_sink) {
            AAudioStream_close(m_sink);
        }
#endif
        if (m_context) {
            if (m_active) {
                makeCurrent(nullptr);
            }
            alcDestroyContext(m_context);
        }
        if (m_device) {
            alcCloseDevice(m_device);
        }
    }
    bool activate()
    {
        m_active = m_active || (m_context && makeCurrent(m_context));
        return m_active;
    }

private:
    bool makeCurrent(ALCcontext* context) const
    {
        return m_setThreadContext ? m_setThreadContext(context) : alcMakeContextCurrent(context);
    }

    int m_id;
#ifdef __ANDROID__
    LPALCRENDERSAMPLESSOFT m_render = nullptr;
    AAudioStream* m_sink = nullptr;
#endif
    ALCdevice* m_device = nullptr;
    ALCcontext* m_context = nullptr;
    PFNALCSETTHREADCONTEXTPROC m_setThreadContext = nullptr;
    bool m_active = false;
};

struct StreamResult {
    bool success = true;
    unsigned underruns = 0;
};

using Mix = std::shared_ptr<const std::vector<MixerTrackSettings>>;

StreamResult stream(AudioDevice& device, SoundFontSynth& synth, const ScorePlayback& playback, const SoundPlan& sounds,
                    double start, const std::optional<PlaybackLoop>& loop, bool countIn, const std::atomic<bool>& metronome, MixerMeters& meters,
                    const std::function<Mix()>& currentMix,
                    const std::function<bool()>& current,
                    const std::function<bool()>& paused, const std::function<void(bool)>& waitForBuffers,
                    const std::function<void(double)>& onPosition)
{
    if (!current() || !device.activate()) {
        return { false, 0 };
    }
    std::array<int16_t, blockSize * 2> pcm;
    std::array<int16_t, blockSize * 2> clickData;
    for (auto& strip : meters.peak) {
        strip[0] = strip[1] = 0.f;
    }
    std::array<ALuint, bufferCount> buffers {};
    ALuint source = 0;
    alGenSources(1, &source);
    alGenBuffers(static_cast<ALsizei>(buffers.size()), buffers.data());
    const auto getSourceLatency = alIsExtensionPresent("AL_SOFT_source_latency")
                                  ? reinterpret_cast<LPALGETSOURCEDVSOFT>(alGetProcAddress("alGetSourcedvSOFT")) : nullptr;
    const auto updateInterval = std::chrono::milliseconds(30);
    auto nextUpdate = std::chrono::steady_clock::now();
    uint64_t removedFrames = 0;
    double lastPosition = 0.;
    const auto loopStart = loop ? SoundFontSynth::sampleFrame(loop->startSeconds) : 0;
    const auto loopEnd = loop ? SoundFontSynth::sampleFrame(loop->endSeconds) : 0;
    const auto startFrame = SoundFontSynth::sampleFrame(start);
    uint64_t renderFrame = startFrame;
    PlaybackClicks clicks(playback, SoundFontSynth::sampleRate, start, countIn);

    Mix mix;
    const auto applyMix = [&] {
        synth.mix(playback, mix ? std::span<const MixerTrackSettings>(*mix) : std::span<const MixerTrackSettings>());
    };
    auto queue = [&](ALuint buffer) {
        if (Mix latest = currentMix(); latest != mix) {
            mix = std::move(latest);
            applyMix();
        }
        size_t filled = clicks.count(pcm);
        while (filled < blockSize) {
            if (loop && renderFrame >= loopEnd) {
                synth.seek(playback, sounds, loopStart);
                applyMix();
                renderFrame = loopStart;
            }
            const auto frames = loop ? std::min<uint64_t>(blockSize - filled, loopEnd - renderFrame) : blockSize - filled;
            auto stereo = std::span(pcm).subspan(filled * 2, frames * 2);
            std::span<int16_t> pulse;
            if (metronome.load()) {
                pulse = std::span(clickData).first(stereo.size());
                std::fill(pulse.begin(), pulse.end(), 0);
                clicks.mix(pulse, renderFrame);
            }
            if (!synth.render(playback, sounds, stereo, pulse, &meters)) {
                return;
            }
            filled += frames;
            renderFrame += frames;
        }
        alBufferData(buffer, AL_FORMAT_STEREO16, pcm.data(), sizeof(pcm), SoundFontSynth::sampleRate);
        alSourceQueueBuffers(source, 1, &buffer);
    };
    for (ALuint buffer : buffers) {
        if (!current()) {
            break;
        }
        queue(buffer);
    }
    unsigned underruns = 0;
    ALenum error = alGetError();
    while (current() && error == AL_NO_ERROR) {
        if (paused()) {
            ALint state = AL_INITIAL;
            alGetSourcei(source, AL_SOURCE_STATE, &state);
            if (state == AL_PLAYING) {
                alSourcePause(source);
            }
            error = alGetError();
            if (error == AL_NO_ERROR) {
                waitForBuffers(true);
            }
            continue;
        }
        ALint queued = 0, processed = 0;
        alGetSourcei(source, AL_BUFFERS_QUEUED, &queued);
        alGetSourcei(source, AL_BUFFERS_PROCESSED, &processed);
        const ALint outstanding = queued - processed;
        auto refill = [&] {
            ALuint buffer = 0;
            alSourceUnqueueBuffers(source, 1, &buffer);
            removedFrames += blockSize;
            queue(buffer);
        };
        while (processed-- > 0 && current()) {
            refill();
        }
        ALint pending = 0;
        alGetSourcei(source, AL_BUFFERS_QUEUED, &pending);
        if (!pending || !current()) {
            break;
        }
        ALint state = AL_STOPPED;
        alGetSourcei(source, AL_SOURCE_STATE, &state);
        if (state != AL_PLAYING) {
            if (state == AL_STOPPED) {
                ++underruns;
                // The device may have drained the old tail during synthesis.
                // Restarting with it still queued replays already heard notes.
                for (ALint i = 0; i < outstanding && current(); ++i) {
                    refill();
                }
                alGetSourcei(source, AL_BUFFERS_QUEUED, &pending);
                if (!pending || !current()) {
                    break;
                }
            }
            alSourcePlay(source);
        }
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextUpdate) {
            double offset = 0.;
            double latency = 0.;
            if (getSourceLatency) {
                ALdouble values[2] {};
                getSourceLatency(source, AL_SEC_OFFSET_LATENCY_SOFT, values);
                offset = values[0];
                latency = values[1];
            } else {
                ALfloat seconds = 0.f;
                alGetSourcef(source, AL_SEC_OFFSET, &seconds);
                offset = seconds;
            }
            // OpenAL's offset is relative to the first buffer still in the queue.
            const double seconds = static_cast<double>(removedFrames) / SoundFontSynth::sampleRate + offset - latency;
            lastPosition = std::max(lastPosition, seconds - double(clicks.leadFrames()) / SoundFontSynth::sampleRate);
            if (loop) {
                const double frame = startFrame + lastPosition * SoundFontSynth::sampleRate;
                const double scoreFrame = frame < loopEnd ? frame : loopStart + std::fmod(frame - loopEnd, loopEnd - loopStart);
                onPosition(scoreFrame / SoundFontSynth::sampleRate);
            } else {
                onPosition(start + lastPosition);
            }
            nextUpdate = now + updateInterval;
        }
        error = alGetError();
        if (!device.id()) {
            waitForBuffers(false);
        } else if (!device.pump()) {
            error = AL_INVALID_OPERATION;
            break;
        }
    }
    alSourceStop(source);
    alDeleteSources(1, &source);
    alDeleteBuffers(static_cast<ALsizei>(buffers.size()), buffers.data());
    return { error == AL_NO_ERROR, underruns };
}
}

OpenAlPlayback::~OpenAlPlayback()
{
    shutdown();
}

void OpenAlPlayback::setMix(const std::vector<MixerTrackSettings>& tracks)
{
    auto mix = std::make_shared<const std::vector<MixerTrackSettings>>(tracks);
    std::lock_guard lock(m_mutex);
    m_mix = std::move(mix);
}

std::optional<double> OpenAlPlayback::positionSeconds() const
{
    const double seconds = m_positionSeconds.load();
    return seconds < 0. ? std::nullopt : std::optional(seconds);
}

void OpenAlPlayback::play(std::shared_ptr<const ScorePlayback> playback, SoundPlan sounds, std::function<void()> notify,
                          double startSeconds, bool startPaused, std::optional<PlaybackLoop> loop, bool countIn)
{
    if (!playback || playback->events.empty()) {
        stop();
        return;
    }
    {
        std::lock_guard lock(m_mutex);
        if (m_shutdown) {
            return;
        }
        const double duration = std::max(playback->durationSeconds, playback->events.back().seconds);
        startSeconds = std::isfinite(startSeconds) ? std::clamp(startSeconds, 0., duration) : 0.;
        if (loop && (!loop->isValid() || loop->endSeconds > duration + .000001)) {
            loop.reset();
        }
        if (loop && (startSeconds < loop->startSeconds || startSeconds >= loop->endSeconds - .001)) {
            startSeconds = loop->startSeconds;
        }
        m_pending = m_currentRequest = std::make_shared<Request>(Request { std::move(playback),
                                                                           std::make_shared<const SoundPlan>(std::move(sounds)),
                                                                           std::move(notify), ++m_generation, startSeconds, loop, countIn });
        m_failed = false;
        m_underruns = 0;
        m_positionSeconds = startSeconds;
        m_paused = startPaused;
        m_active = true;
        if (!m_thread.joinable()) {
            m_thread = std::thread([this] { run(); });
        }
    }
    m_changed.notify_one();
}

bool OpenAlPlayback::seek(const std::shared_ptr<const ScorePlayback>& playback, double seconds)
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_active || !m_currentRequest || m_currentRequest->playback != playback || !std::isfinite(seconds)) {
            return false;
        }
        const double duration = std::max(playback->durationSeconds, playback->events.back().seconds);
        seconds = std::clamp(seconds, 0., duration);
        // Do not break or silently retarget an active A–B loop.
        if (const auto& loop = m_currentRequest->loop; loop
            && (seconds < loop->startSeconds || seconds >= loop->endSeconds - .001)) {
            return false;
        }
        auto request = std::make_shared<Request>(*m_currentRequest);
        request->startSeconds = seconds;
        request->generation = ++m_generation;
        request->countIn = false;
        m_pending = m_currentRequest = std::move(request);
        m_positionSeconds = seconds;
        m_failed = false;
        m_underruns = 0;
        // Leave m_active/m_paused unchanged. The audio worker flushes the
        // obsolete generation and reuses its device and loaded synthesizer.
    }
    m_changed.notify_one();
    return true;
}

void OpenAlPlayback::setPaused(bool paused)
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_active || m_paused == paused) {
            return;
        }
        m_paused = paused;
    }
    m_changed.notify_one();
}

void OpenAlPlayback::stop()
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_active && !m_pending) {
            return;
        }
        ++m_generation;
        m_pending.reset();
        m_currentRequest.reset();
        m_positionSeconds = -1.;
        m_active = false;
        m_paused = false;
    }
    m_changed.notify_one();
}

void OpenAlPlayback::shutdown()
{
    {
        std::lock_guard lock(m_mutex);
        m_shutdown = true;
        ++m_generation;
        m_pending.reset();
        m_currentRequest.reset();
        m_positionSeconds = -1.;
        m_active = false;
        m_paused = false;
    }
    m_changed.notify_one();
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void OpenAlPlayback::run()
{
    SoundFontSynth synth;
    std::optional<AudioDevice> device;
    for (;;) {
        std::unique_lock lock(m_mutex);
        // Retain the thread-local context only for an immediate seek. Never
        // block the UI on an OpenAL device close while holding the mutex.
        if (!m_pending && device) {
            lock.unlock();
            device.reset();
            lock.lock();
        }
        m_changed.wait(lock, [this] { return m_shutdown || bool(m_pending); });
        if (m_shutdown) {
            return;
        }
        const auto request = std::move(m_pending);
        lock.unlock();

        auto current = [this, generation = request->generation] { return m_generation.load() == generation; };
        StreamResult result { false, 0 };
        if (current() && synth.start(*request->playback, *request->sounds, m_cache, request->startSeconds) && current()) {
            auto currentMix = [this] {
                std::lock_guard mixLock(m_mutex);
                return m_mix;
            };
            const int id = m_outputDevice.load();
            if (!device || device->id() != id) {
                device.emplace(id);
            }
            result = stream(*device, synth, *request->playback, *request->sounds, request->startSeconds, request->loop, request->countIn, m_metronome, m_meters,
                            currentMix, current, [this] { return m_paused.load(); },
                            [&](bool wasPaused) {
                std::unique_lock waitLock(m_mutex);
                auto wake = [&] { return !current() || m_paused.load() != wasPaused; };
                if (wasPaused) {
                    m_changed.wait(waitLock, wake);
                } else {
                    m_changed.wait_for(waitLock, std::chrono::milliseconds(8), wake);
                }
            }, [&](double seconds) {
                {
                    std::lock_guard positionLock(m_mutex);
                    if (!current()) {
                        return;
                    }
                    m_positionSeconds = seconds;
                }
                if (request->notify) {
                    request->notify();
                }
            });
        }

        if (!result.success && current()) {
            device.reset();
        }
        if (result.underruns) {
            __android_log_print(ANDROID_LOG_WARN, "MuseScoreAndroid", "OpenAL playback underruns: %u", result.underruns);
        }
        lock.lock();
        if (!current()) {
            continue;
        }
        m_currentRequest.reset();
        m_failed = !result.success;
        m_underruns = result.underruns;
        m_positionSeconds = -1.;
        m_active = false;
        m_paused = false;
        lock.unlock();
        if (!result.success) {
            __android_log_print(ANDROID_LOG_ERROR, "MuseScoreAndroid", "SoundFont or OpenAL playback failed");
        }
        if (request->notify) {
            request->notify();
        }
    }
}
}
