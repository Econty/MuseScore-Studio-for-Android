// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "score_playback.h"

struct AAssetManager;

namespace muse::android {
class OpenAlPlayback
{
public:
    explicit OpenAlPlayback(AAssetManager* assets) : m_assets(assets) {}
    ~OpenAlPlayback();
    void play(std::shared_ptr<const ScorePlayback> playback, std::function<void()> completed = {}, std::function<void()> progressed = {});
    void setMix(const std::vector<MixerTrackSettings>& tracks);
    void stop();
    void shutdown();
    bool playing() const { return m_playing.load(); }
    std::optional<double> positionSeconds() const;
    bool failed() const { return m_failed.load(); }
    unsigned underruns() const { return m_underruns.load(); }

private:
    struct Request {
        std::shared_ptr<const ScorePlayback> playback;
        std::function<void()> completed;
        std::function<void()> progressed;
        uint64_t generation;
    };
    void run();

    AAssetManager* m_assets;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::thread m_thread;
    std::optional<Request> m_pending;
    std::shared_ptr<const std::vector<MixerTrackSettings>> m_mix;
    bool m_shutdown = false;
    std::atomic<uint64_t> m_generation = 0;
    std::atomic<bool> m_playing = false;
    std::atomic<double> m_positionSeconds = -1.;
    std::atomic<bool> m_failed = false;
    std::atomic<unsigned> m_underruns = 0;
};
}
