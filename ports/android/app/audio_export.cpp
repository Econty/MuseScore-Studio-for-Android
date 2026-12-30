// SPDX-License-Identifier: GPL-3.0-only
#include "audio_export.h"
#include "aac_export.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cmath>
#include <limits>
#include <memory>

#include <FLAC/stream_encoder.h>
#include <lame.h>
#include <opusenc.h>
#include <unistd.h>

#include "soundfont_synth.h"

namespace muse::android {
namespace {
constexpr uint32_t channels = 2;

constexpr uint32_t dataLimit = std::numeric_limits<uint32_t>::max() - 36;
constexpr size_t framesPerBlock = 4096;

std::array<uint8_t, 44> waveHeader(uint32_t dataBytes, AudioQuality quality)
{
    std::array<uint8_t, 44> header {
        'R', 'I', 'F', 'F', 0, 0, 0, 0,
        'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
        16, 0, 0, 0, 1, 0, channels, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 'd', 'a', 't', 'a',
        0, 0, 0, 0,
    };
    const auto put = [&](size_t offset, uint32_t value) {
        for (unsigned byte = 0; byte < sizeof(value); ++byte) {
            header[offset + byte] = static_cast<uint8_t>(value >> (byte * 8));
        }
    };
    put(4, dataBytes + 36);
    header[32] = channels * quality.bits / 8;
    header[34] = quality.bits;
    if (quality.bits == 32) header[20] = 3; // WAVE_FORMAT_IEEE_FLOAT
    put(24, quality.rate);
    put(28, quality.rate * header[32]);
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
                const std::atomic_bool& cancelled, const std::function<void(unsigned)>& onProgress, AudioQuality quality)
{
    if (format != AudioExportFormat::Wave && quality.bits == 32) quality.bits = 24;
    if ((quality.rate != 48000 && quality.rate != 44100 && quality.rate != 32000)
        || (quality.bits != 16 && quality.bits != 24 && !(format == AudioExportFormat::Wave && quality.bits == 32))) {
        return false;
    }
    if (format == AudioExportFormat::Aac) quality.bits = 16;
    const auto frameBytes = channels * quality.bits / 8;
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
            if (!writeBlock(std::span<int16_t>(block))) {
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

    // Keep the floating-point master until the final PCM quantization. The polyphase
    // filter retains its history and fractional phase across synthesis blocks.
    const auto pcm = [&](const auto& emit) {
        constexpr int taps = 48;
        constexpr double pi = 3.141592653589793;
        const double ratio = double(quality.rate) / SoundFontSynth::sampleRate;
        std::array<std::array<float, taps>, 147> kernel {};
        if (quality.rate != 48000) {
            for (size_t phase = 0; phase < kernel.size(); ++phase) {
                double sum = 0.;
                for (int k = 0; k < taps; ++k) {
                    const double x = k - taps / 2 + 1 - double(phase) / kernel.size();
                    const double w = .5 + .5 * std::cos(pi * x / (taps / 2));
                    const double v = pi * x * ratio * .94;
                    const double c = w * (v == 0. ? 1. : std::sin(v) / v);
                    kernel[phase][k] = float(c);
                    sum += c;
                }
                for (auto& c : kernel[phase]) {
                    c /= sum;
                }
            }
        }
        std::array<int16_t, framesPerBlock * channels> discarded {};
        std::array<float, (framesPerBlock + taps) * channels> input {};
        std::array<int32_t, framesPerBlock * channels> samples {};
        int64_t phase = 0;
        uint64_t frames = 0;
        unsigned progress = 0;
        const double limit = std::ldexp(1.0, quality.bits - 1);
        while (!cancelled && synth.render(playback, plan, discarded, {}, nullptr, std::span(input).subspan(taps * channels))) {
            size_t count = 0;
            const int64_t end = int64_t(framesPerBlock) * quality.rate;
            for (; phase < end; phase += SoundFontSynth::sampleRate) {
                const size_t frame = phase / quality.rate;
                const auto& weights = kernel[(phase % quality.rate) * kernel.size() / quality.rate];
                for (unsigned side = 0; side < channels; ++side) {
                    double value = input[(frame + taps) * channels + side];
                    if (quality.rate != 48000) {
                        value = 0.;
                        for (int k = 0; k < taps; ++k) {
                            value += weights[k] * input[(frame + k) * channels + side];
                        }
                    }
                    samples[count++] = int32_t(std::round(std::clamp(value * limit, -limit, limit - 1.)));
                }
            }
            phase -= end;
            std::copy_n(input.begin() + framesPerBlock * channels, taps * channels, input.begin());
            if (!emit(std::span(samples).first(count))) {
                return false;
            }
            frames += framesPerBlock;
            const auto percent = unsigned(std::min(99., 100. * frames / std::max(1., scoreFrames)));
            if (percent != progress) {
                onProgress(progress = percent);
            }
        }
        return !cancelled && frames != 0;
    };

    if (format == AudioExportFormat::Aac) return encodeAac(fd, quality.rate, quality.mp3, cancelled, [&](const AacPcmSink& sink) { return pcm(sink); });

    if (format == AudioExportFormat::Wave) {
        static_assert(std::endian::native == std::endian::little);
        const auto header = waveHeader(0, quality);
        uint32_t dataBytes = 0;
        if (!writeAll(fd, std::as_bytes(std::span(header))) || !pcm([&](std::span<const int32_t> block) {
            std::array<std::byte, framesPerBlock * channels * 4> bytes;
            size_t used = 0;
            for (int32_t sample : block) {
                const uint32_t encoded = quality.bits == 32 ? std::bit_cast<uint32_t>(float(double(sample) / 2147483648.0)) : uint32_t(sample);
                for (int shift = 0; shift < quality.bits; shift += 8) {
                    bytes[used++] = std::byte((encoded >> shift) & 255);
                }
            }
            if (used > dataLimit - dataBytes || !writeAll(fd, std::span(bytes).first(used))) {
                return false;
            }
            dataBytes += used;
            return true;
        })) {
            return false;
        }
        const auto finalHeader = waveHeader(dataBytes, quality);
        return ::lseek(fd, 0, SEEK_SET) == 0 && writeAll(fd, std::as_bytes(std::span(finalHeader))) && !cancelled;
    }

    if (format == AudioExportFormat::Mp3) {
        const std::unique_ptr<lame_global_flags, decltype(&lame_close)> encoder(lame_init(), lame_close);
        if (!encoder || lame_set_in_samplerate(encoder.get(), SoundFontSynth::sampleRate) < 0
            || lame_set_out_samplerate(encoder.get(), quality.rate) < 0
            || lame_set_num_channels(encoder.get(), channels) < 0 || lame_set_brate(encoder.get(), quality.mp3) < 0) {
            return false;
        }
        // Keep the first frame available for the seek table and encoder delay.
        lame_set_write_id3tag_automatic(encoder.get(), 0);
        if (lame_set_bWriteVbrTag(encoder.get(), 1) < 0 || lame_init_params(encoder.get()) < 0) {
            return false;
        }
        std::array<unsigned char, framesPerBlock * 5 / 4 + 7200> bytes {};
        const auto writeEncoded = [&](int count) {
            return count >= 0 && writeAll(fd, std::as_bytes(std::span(bytes).first(static_cast<size_t>(count))));
        };
        if (!render([&](std::span<int16_t> block) {
            return writeEncoded(lame_encode_buffer_interleaved(encoder.get(), block.data(), framesPerBlock, bytes.data(), bytes.size()));
        }) || !writeEncoded(lame_encode_flush(encoder.get(), bytes.data(), bytes.size()))) {
            return false;
        }
        const size_t tag = lame_get_lametag_frame(encoder.get(), bytes.data(), bytes.size());
        return !cancelled && tag != 0 && tag <= bytes.size() && ::lseek(fd, 0, SEEK_SET) == 0
               && writeAll(fd, std::as_bytes(std::span(bytes).first(tag)));
    }

    if (format == AudioExportFormat::Ogg) {
        const std::unique_ptr<OggOpusComments, decltype(&ope_comments_destroy)> comments(ope_comments_create(), ope_comments_destroy);
        if (!comments) {
            return false;
        }
        const OpusEncCallbacks callbacks {
            [](void* target, const unsigned char* bytes, opus_int32 length) {
                return writeAll(*static_cast<const int*>(target), std::as_bytes(std::span(bytes, static_cast<size_t>(length)))) ? 0 : 1;
            },
            [](void*) { return 0; },
        };
        const std::unique_ptr<OggOpusEnc, decltype(&ope_encoder_destroy)> encoder(
            ope_encoder_create_callbacks(&callbacks, &fd, comments.get(), SoundFontSynth::sampleRate, channels, 0, nullptr),
            ope_encoder_destroy);
        return encoder && ope_encoder_ctl(encoder.get(), OPUS_SET_BITRATE(quality.opus * 1000)) == OPE_OK
               && render([&](std::span<const int16_t> block) {
            return ope_encoder_write(encoder.get(), block.data(), framesPerBlock) == OPE_OK;
        }) && ope_encoder_drain(encoder.get()) == OPE_OK && !cancelled;
    }

    const std::unique_ptr<FLAC__StreamEncoder, decltype(&FLAC__stream_encoder_delete)> encoder(
        FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
    if (!encoder || !FLAC__stream_encoder_set_channels(encoder.get(), channels)
        || !FLAC__stream_encoder_set_bits_per_sample(encoder.get(), quality.bits)
        || !FLAC__stream_encoder_set_sample_rate(encoder.get(), quality.rate)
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
    return pcm([&](std::span<const int32_t> block) {
        return FLAC__stream_encoder_process_interleaved(encoder.get(), block.data(), block.size() / channels);
    }) && FLAC__stream_encoder_finish(encoder.get()) && !cancelled;
}
}
