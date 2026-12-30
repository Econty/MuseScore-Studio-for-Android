// SPDX-License-Identifier: GPL-3.0-only
#include "../app/mixer_engine.h"
#include <algorithm>
#include <cassert>

using namespace muse::android;

int main()
{
    MixerEngine mixer;
    MixerMeters meters;
    std::array<MixerTrackSettings, 2 + mixerBusCount> tracks {};
    std::array<int16_t, MixerEngine::block * 2> pcm {};
    std::array<float, MixerEngine::block> left {}, right {};
    left[0] = .25f;
    right[0] = .125f;
    auto process = [&] {
        mixer.configure(2, tracks);
        mixer.begin();
        mixer.add(0, left.data(), right.data(), left.size());
        mixer.finish(pcm, {}, &meters);
    };
    tracks[0].sendActive = {};
    process();
    assert(pcm[0] == 8192 && pcm[1] == 4096);
    assert(meters.peak[0][0] == .25f && meters.peak.back()[0] == 0.f);
    tracks[0].balance = -1.f;
    tracks[0].volume = .5f;
    tracks.back().volume = .5f;
    process();
    assert(pcm[0] == 4096 && pcm[1] == 0);
    tracks[1].solo = true;
    process();
    assert(pcm[0] == 0 && pcm[1] == 0);
    tracks[1].solo = false;
    tracks[0].sendActive[0] = true;
    tracks[0].sends[0] = 1.f;
    tracks[3].fx[0] = MixerFx::Reverb;
    process();
    left.fill(0);
    right.fill(0);
    bool tail = false;
    for (size_t i = 0; i < 100; ++i) {
        process();
        tail |= std::any_of(pcm.begin(), pcm.end(), [](int16_t v) { return v != 0; });
    }
    assert(tail && mixer.hasTail());
    tracks[3].fx[0] = MixerFx::Bypassed;
    process();
    assert(!mixer.hasTail() && std::all_of(pcm.begin(), pcm.end(), [](int16_t v) { return v == 0; }));
    left[0] = .25f;
    process();
    assert(pcm[0] == 4096 && pcm[1] == 0); // bypassed sends must not double the dry signal
    tracks.back().muted = true;
    left[0] = .25f;
    process();
    assert(pcm[0] == 0);

    // Real upstream processing: dry level at -60 dB mutes the direct signal.
    // 0 dB preserves it once the DSP gain smoothing has settled.
    mixer.reset();
    tracks={};
    tracks[0].sendActive={};
    tracks[0].fx[0]=MixerFx::Reverb;
    tracks[0].reverb[0][4]=-60;
    tracks[0].reverb[0][5]=-60;
    tracks[0].reverb[0][6]=-60;
    left.fill(.25f); right.fill(.125f);
    for (int i=0;i<8;++i) process();
    assert(pcm[0]==0 && pcm[1]==0);
    tracks[0].reverb[0][3]=0;
    for (int i=0;i<8;++i) process();
    assert(std::abs(pcm[0]-8192)<10 && std::abs(pcm[1]-4096)<10);
}
