// SPDX-License-Identifier: GPL-3.0-only
#include "../app/soundfont_synth.h"
#include <algorithm>
#include <cassert>

using namespace muse::android;

// No SoundFont or audio device required. Exercise both banks, partial blocks, and the click return.
int main()
{
    SoundFontSynth synth;
    for (size_t channels : {1, 8, 128, 129, 256, 2}) {
        ScorePlayback score;
        score.channels.resize(channels);
        score.trackNames.resize(channels);
        for (size_t i = 0; i < channels; ++i) {
            score.channels[i].track = i;
        }
        score.durationSeconds = 1.;
        const SoundPlan plan;
        assert(synth.start(score, plan, {}));
        std::vector<MixerTrackSettings> mix(channels + mixerBusCount);
        mix.back().volume = .5f;
        mix[channels].balance = -1.f;
        synth.mix(score, mix);
        std::array<int16_t, 734> input {}, output {};
        input[0] = input[1] = 4096;
        assert(synth.render(score, plan, output, input));
        // The desktop balance law doubles the left gain at -1. Master gain halves it again.
        assert(output[0] == 4096 && output[1] == 0);
        assert(std::all_of(output.begin() + 2, output.end(), [](int16_t v) { return !v; }));
        mix[channels].muted = true;
        synth.mix(score, mix);
        synth.seek(score, plan, 12000);
        assert(synth.render(score, plan, output, input));
        assert(std::all_of(output.begin(), output.end(), [](int16_t v) { return !v; }));
    }
}
