// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "sound_packs.h"
#include "mixer_engine.h"

namespace muse::android {
class OpenAlPlayback
{
public:
    explicit OpenAlPlayback(std::filesystem::path cache) : m_cache(std::move(cache)) {}
    ~OpenAlPlayback();
    void play(std::shared_ptr<const ScorePlayback> playback, SoundPlan sounds, std::function<void()> notify = {},
              double startSeconds = 0., bool startPaused = false, std::optional<PlaybackLoop> loop = std::nullopt, bool countIn = false);
    // Seek the same active performance without reloading its sound plan,
    // reacquiring audio focus, reopening panels, or starting a new count-in.
    bool seek(const std::shared_ptr<const ScorePlayback>& playback, double seconds);
    void setMetronome(bool enabled) { m_metronome = enabled; }
    bool metronome() const { return m_metronome.load(); }
    void setMix(const std::vector<MixerTrackSettings>& tracks);
    void setOutputDevice(int id) { m_outputDevice = id; }
    void setPaused(bool paused);
    void stop();
    void shutdown();
    bool active() const { return m_active.load(); }
    bool playing() const { return active() && !m_paused.load(); }
    bool paused() const { return active() && m_paused.load(); }
    std::optional<double> positionSeconds() const;
    float peak(size_t track, size_t side) const
    {
        return playing() && track < m_meters.peak.size() && side < 2 ? m_meters.peak[track][side].load() : 0.f;
    }
    bool failed() const { return m_failed.load(); }
    unsigned underruns() const { return m_underruns.load(); }

private:
    struct Request {
        std::shared_ptr<const ScorePlayback> playback;
        std::shared_ptr<const SoundPlan> sounds;
        std::function<void()> notify;
        uint64_t generation;
        double startSeconds;
        std::optional<PlaybackLoop> loop;
        bool countIn;
    };
    void run();

    const std::filesystem::path m_cache;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::thread m_thread;
    std::shared_ptr<const Request> m_pending;
    std::shared_ptr<const Request> m_currentRequest;
    std::shared_ptr<const std::vector<MixerTrackSettings>> m_mix;
    bool m_shutdown = false;
    std::atomic<uint64_t> m_generation = 0;
    std::atomic<bool> m_active = false;
    std::atomic<bool> m_paused = false;
    std::atomic<double> m_positionSeconds = -1.;
    std::atomic<bool> m_metronome = false;
    std::atomic<bool> m_failed = false;
    std::atomic<int> m_outputDevice = 0;
    MixerMeters m_meters;
    std::atomic<unsigned> m_underruns = 0;
};
}
