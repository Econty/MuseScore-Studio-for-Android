// SPDX-License-Identifier: GPL-3.0-only
#include "audio_export.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cmath>
#include <limits>
#include <memory>

#include <FLAC/stream_encoder.h>
#include <unistd.h>

#include "soundfont_synth.h"

namespace muse::android {
namespace {
constexpr uint32_t channels = 2;
constexpr uint32_t sampleBytes = sizeof(int16_t);
constexpr uint32_t frameBytes = channels * sampleBytes;
constexpr uint32_t dataLimit = std::numeric_limits<uint32_t>::max() - 36;
constexpr size_t framesPerBlock = 4096;

std::array<uint8_t, 44> waveHeader(uint32_t dataBytes)
{
    std::array<uint8_t, 44> header {
        'R', 'I', 'F', 'F', 0, 0, 0, 0,
        'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
        16, 0, 0, 0, 1, 0, channels, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
        frameBytes, 0, sampleBytes * 8, 0, 'd', 'a', 't', 'a',
        0, 0, 0, 0,
    };
    const auto put = [&](size_t offset, uint32_t value) {
        for (unsigned byte = 0; byte < sizeof(value); ++byte) {
            header[offset + byte] = static_cast<uint8_t>(value >> (byte * 8));
        }
    };
    put(4, dataBytes + 36);
    put(24, SoundFontSynth::sampleRate);
    put(28, SoundFontSynth::sampleRate * frameBytes);
    put(40, dataBytes);
    return header;
}

bool writeAll(int fd, std::span<const std::byte> bytes)
{
    while (!bytes.empty()) {
        const ssize_t count = ::write(fd, bytes.data(), bytes.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        bytes = bytes.subspan(static_cast<size_t>(count));
    }
    return true;
}
}

bool writeAudio(int fd, AudioExportFormat format, const ScorePlayback& playback, const SoundPlan& plan,
                const std::filesystem::path& cache, std::span<const MixerTrackSettings> tracks,
                const std::atomic_bool& cancelled, const std::function<void(unsigned)>& onProgress)
{
    const double scoreFrames = std::ceil(playback.durationSeconds * SoundFontSynth::sampleRate);
    if (cancelled || !std::isfinite(scoreFrames) || scoreFrames < 0
        || (format == AudioExportFormat::Wave && scoreFrames > dataLimit / frameBytes)) {
        return false;
    }

    SoundFontSynth synth;
    if (!synth.start(playback, plan, cache) || cancelled) {
        return false;
    }
    synth.mix(playback, tracks);

    const auto render = [&](const auto& writeBlock) {
        std::array<int16_t, framesPerBlock * channels> block {};
        uint64_t frames = 0;
        unsigned progress = 0;
        while (!cancelled && synth.render(playback, plan, block)) {
            if (!writeBlock(std::span<const int16_t>(block))) {
                return false;
            }
            frames += framesPerBlock;
            const auto percent = static_cast<unsigned>(std::min(99., 100. * frames / std::max(1., scoreFrames)));
            if (percent != progress) {
                progress = percent;
                onProgress(progress);
            }
        }
        return !cancelled && frames != 0;
    };

    if (format == AudioExportFormat::Wave) {
        static_assert(std::endian::native == std::endian::little);
        const auto header = waveHeader(0);
        uint32_t dataBytes = 0;
        if (!writeAll(fd, std::as_bytes(std::span(header))) || !render([&](std::span<const int16_t> block) {
            const auto pcm = std::as_bytes(block);
            if (pcm.size() > dataLimit - dataBytes || !writeAll(fd, pcm)) {
                return false;
            }
            dataBytes += pcm.size();
            return true;
        })) {
            return false;
        }
        const auto finalHeader = waveHeader(dataBytes);
        return ::lseek(fd, 0, SEEK_SET) == 0 && writeAll(fd, std::as_bytes(std::span(finalHeader))) && !cancelled;
    }

    const std::unique_ptr<FLAC__StreamEncoder, decltype(&FLAC__stream_encoder_delete)> encoder(
        FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
    if (!encoder || !FLAC__stream_encoder_set_channels(encoder.get(), channels)
        || !FLAC__stream_encoder_set_bits_per_sample(encoder.get(), sampleBytes * 8)
        || !FLAC__stream_encoder_set_sample_rate(encoder.get(), SoundFontSynth::sampleRate)
        || !FLAC__stream_encoder_set_compression_level(encoder.get(), 5)) {
        return false;
    }

    const auto write = [](const FLAC__StreamEncoder*, const FLAC__byte bytes[], size_t size, uint32_t, uint32_t, void* client) {
        const int target = *static_cast<const int*>(client);
        return writeAll(target, std::as_bytes(std::span(bytes, size))) ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
               : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    };
    const auto seek = [](const FLAC__StreamEncoder*, FLAC__uint64 pos, void* client) {
        const int target = *static_cast<const int*>(client);
        return ::lseek(target, static_cast<off_t>(pos), SEEK_SET) == static_cast<off_t>(pos)
               ? FLAC__STREAM_ENCODER_SEEK_STATUS_OK : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
    };
    const auto tell = [](const FLAC__StreamEncoder*, FLAC__uint64* pos, void* client) {
        const int target = *static_cast<const int*>(client);
        const auto offset = ::lseek(target, 0, SEEK_CUR);
        if (offset < 0) {
            return FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;
        }
        *pos = static_cast<FLAC__uint64>(offset);
        return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    };
    if (FLAC__stream_encoder_init_stream(encoder.get(), write, seek, tell, nullptr, &fd) != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
        return false;
    }
    std::array<FLAC__int32, framesPerBlock * channels> samples {};
    return render([&](std::span<const int16_t> block) {
        std::copy(block.begin(), block.end(), samples.begin());
        return FLAC__stream_encoder_process_interleaved(encoder.get(), samples.data(), framesPerBlock);
    }) && FLAC__stream_encoder_finish(encoder.get()) && !cancelled;
}
}
