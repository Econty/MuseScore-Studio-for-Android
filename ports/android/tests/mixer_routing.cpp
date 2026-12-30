// SPDX-License-Identifier: GPL-3.0-only
#include "../app/soundfont_synth.h"
#include "../app/audio_export.h"
#include <cstdio>
#include <unistd.h>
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

    // Run the same silent render through every encoder, without a device or a bank.
    ScorePlayback silent;
    silent.channels.resize(1);
    silent.trackNames.resize(1);
    silent.durationSeconds = .02;
    const std::atomic_bool cancelled = false;
    const AudioQuality quality { 44100, 24, 256, 160 };
    for (auto format : { AudioExportFormat::Wave, AudioExportFormat::Flac, AudioExportFormat::Mp3, AudioExportFormat::Ogg }) {
        auto* file = std::tmpfile();
        assert(file);
        const int fd = fileno(file);
        assert(writeAudio(fd, format, silent, {}, {}, {}, cancelled, [](unsigned) {}, quality));
        const auto size = lseek(fd, 0, SEEK_END);
        assert(size > 44);
        std::array<unsigned char, 44> header {};
        assert(pread(fd, header.data(), header.size(), 0) == 44);
        if (format == AudioExportFormat::Wave) {
            assert(header[24] == 0x44 && header[25] == 0xac && header[34] == 24 && header[32] == 6);
            assert((size - 44) % 6 == 0);
        } else if (format == AudioExportFormat::Flac) {
            assert(header[0] == 'f' && header[1] == 'L');
            assert(((header[18] << 12) | (header[19] << 4) | (header[20] >> 4)) == quality.rate);
            assert((((header[20] & 1) << 4) | (header[21] >> 4)) + 1 == quality.bits);
        } else if (format == AudioExportFormat::Ogg) {
            assert(header[0] == 'O' && header[1] == 'g');
        }
        std::fclose(file);
    }
    // Original desktop WAV "32-bit float" option must be IEEE float, not integer PCM.
    auto* wav = std::tmpfile();
    assert(wav);
    AudioQuality floatQuality = quality;
    floatQuality.bits = 32;
    assert(writeAudio(fileno(wav), AudioExportFormat::Wave, silent, {}, {}, {}, cancelled, [](unsigned) {}, floatQuality));
    std::array<unsigned char, 44> header{};
    assert(pread(fileno(wav), header.data(), header.size(), 0) == 44);
    assert(header[20] == 3 && header[21] == 0 && header[34] == 32 && header[32] == 8);
    assert((lseek(fileno(wav), 0, SEEK_END) - 44) % 8 == 0);
    std::fclose(wav);

}
