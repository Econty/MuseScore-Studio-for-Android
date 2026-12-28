// SPDX-License-Identifier: GPL-3.0-only
#include "../app/openal_playback.h"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

using namespace muse::android;
using namespace std::chrono_literals;

// The Linux test uses OpenAL's null backend and a synthetic controller-only
// score. It needs neither audio hardware nor a copyrighted soundfont.
extern "C" int __android_log_print(int, const char*, const char*, ...) { return 0; }

static bool waitForPosition(OpenAlPlayback& audio, double first, double last)
{
    const auto end = std::chrono::steady_clock::now() + 8s;
    while (std::chrono::steady_clock::now() < end && !audio.failed()) {
        const auto position = audio.positionSeconds();
        if (position && *position >= first && *position < last) {
            return true;
        }
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

int main()
{
    setenv("ALSOFT_DRIVERS", "null", 1);
    auto playback = std::make_shared<ScorePlayback>();
    playback->durationSeconds = 12.;
    playback->trackNames = {"test"};
    playback->channels.resize(1);
    playback->events = {
        { 0., 0, PlaybackEvent::Type::Control, 7, 100 },
        { 12., 0, PlaybackEvent::Type::Control, 120, 0 }
    };
    OpenAlPlayback audio(std::filesystem::temp_directory_path());
    assert(!audio.seek(playback, 1.));
    audio.play(playback, {});
    assert(waitForPosition(audio, .06, 2.) && audio.playing());

    assert(audio.seek(playback, 6.) && audio.playing());
    assert(waitForPosition(audio, 6.06, 8.) && audio.playing());
    assert(audio.seek(playback, .5) && audio.playing());
    assert(waitForPosition(audio, .56, 2.) && audio.playing());
    const auto other = std::make_shared<ScorePlayback>(*playback);
    assert(!audio.seek(other, 5.) && audio.playing());

    audio.setPaused(true);
    assert(audio.seek(playback, 3.) && audio.paused());
    assert(audio.positionSeconds() == 3.);
    std::this_thread::sleep_for(120ms);
    assert(audio.positionSeconds() == 3. && audio.paused());
    audio.setPaused(false);
    assert(waitForPosition(audio, 3.06, 5.) && audio.playing());

    audio.play(playback, {}, {}, 2., false, PlaybackLoop { 2., 7. });
    assert(waitForPosition(audio, 2.06, 3.) && audio.playing());
    assert(!audio.seek(playback, 1.) && !audio.seek(playback, 8.));
    assert(audio.seek(playback, 6.8) && audio.playing());
    assert(waitForPosition(audio, 2.01, 3.) && audio.playing()); // selected loop wraps
    // Reader tempo change: replace the performance with retimed events while
    // preserving the musical location, playing state, loop and then pause.
    auto slower = std::make_shared<ScorePlayback>(*playback);
    slower->durationSeconds *= 2.;
    for (auto& event : slower->events) event.seconds *= 2.;
    assert(audio.seek(playback, 3.));
    const double oldPosition = audio.positionSeconds().value();
    audio.play(slower, {}, {}, oldPosition * 2., false, PlaybackLoop { 4., 14. });
    assert(waitForPosition(audio, 6.06, 8.) && audio.playing());
    assert(!audio.seek(playback, 4.) && !audio.seek(slower, 3.));
    audio.setPaused(true);
    assert(audio.seek(slower, 8.) && audio.paused());
    audio.play(playback, {}, {}, audio.positionSeconds().value() * .5, true, PlaybackLoop { 2., 7. });
    assert(audio.paused() && audio.positionSeconds() == 4.);
    std::this_thread::sleep_for(120ms);
    assert(audio.paused() && audio.positionSeconds() == 4.);
    audio.setPaused(false);
    assert(waitForPosition(audio, 4.06, 6.) && audio.playing());
    audio.stop();
    assert(!audio.active() && !audio.positionSeconds() && !audio.seek(playback, 1.));
    audio.shutdown();
    std::cout << "OpenAL live seek, pause/resume, stale score rejection and loop preservation and tempo retiming passed\n";
}
