// SPDX-License-Identifier: GPL-3.0-only
#include "aac_export.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unistd.h>
#if defined(__ANDROID__)
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>
#elif defined(__linux__)
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <thread>
#include <chrono>
extern char** environ;
#endif

namespace muse::android {
namespace {
bool writeAll(int fd, const uint8_t* data, size_t count)
{
    while (count) {
        const auto written = ::write(fd, data, count);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        data += written; count -= written;
    }
    return true;
}
#if defined(__ANDROID__)
constexpr int aacRateIndex(int rate)
{
    return rate == 48000 ? 3 : rate == 44100 ? 4 : rate == 32000 ? 5 : -1;
}
bool writeAdtsFrame(int fd, const uint8_t* bytes, size_t count, int rate)
{
    if (!count || count > 8191 - 7 || aacRateIndex(rate) < 0) return false;
    const unsigned size = unsigned(count + 7);
    // MPEG-4 AAC LC, no CRC, stereo. The output codec config is not an audio frame.
    std::array<uint8_t, 7> header{0xff, 0xf1, uint8_t(0x40 | (aacRateIndex(rate) << 2)),
                                  uint8_t(0x80 | (size >> 11)), uint8_t(size >> 3),
                                  uint8_t((size << 5) | 0x1f), 0xfc};
    return writeAll(fd, header.data(), header.size()) && writeAll(fd, bytes, count);
}
#elif defined(__linux__)
const char* ffmpegPath()
{
    for (const char* path : {"/usr/bin/ffmpeg", "/usr/local/bin/ffmpeg"}) if (::access(path, X_OK) == 0) return path;
    return nullptr;
}
#endif
}
bool aacExportAvailable()
{
#if defined(__ANDROID__)
    static const bool available = [] {
        auto* codec=AMediaCodec_createEncoderByType("audio/mp4a-latm");
        if (!codec) return false;
        AMediaCodec_delete(codec);
        return true;
    }();
    return available;
#elif defined(__linux__)
    return ffmpegPath() != nullptr;
#else
    return false;
#endif
}
bool encodeAac(int fd, int rate, int kbps, const std::atomic_bool& cancelled, const AacPcmProducer& produce)
{
    if (fd < 0 || cancelled || (rate != 32000 && rate != 44100 && rate != 48000) || kbps < 32 || kbps > 320) return false;
#if defined(__ANDROID__)
    std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)> codec(AMediaCodec_createEncoderByType("audio/mp4a-latm"), AMediaCodec_delete);
    std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> format(AMediaFormat_new(), AMediaFormat_delete);
    if (!codec || !format) return false;
    AMediaFormat_setString(format.get(), AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_SAMPLE_RATE, rate);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_BIT_RATE, kbps * 1000);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_AAC_PROFILE, 2);
    AMediaFormat_setInt32(format.get(), AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, 16384);
    if (AMediaCodec_configure(codec.get(), format.get(), nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) != AMEDIA_OK ||
        AMediaCodec_start(codec.get()) != AMEDIA_OK) return false;
    bool ended = false; size_t packets = 0; uint64_t frames = 0;
    auto drain = [&](int timeout) {
        AMediaCodecBufferInfo info{};
        const auto index = AMediaCodec_dequeueOutputBuffer(codec.get(), &info, timeout);
        if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER || index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED ||
            index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) return true;
        if (index < 0) return false;
        size_t capacity = 0;
        const auto* bytes = AMediaCodec_getOutputBuffer(codec.get(), index, &capacity);
        bool ok = true;
        if (info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
            ok = bytes && info.offset >= 0 && size_t(info.offset) <= capacity &&
                 size_t(info.size) <= capacity - size_t(info.offset) &&
                 writeAdtsFrame(fd, bytes + info.offset, info.size, rate);
            if (ok) ++packets;
        }
        ended = (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
        return AMediaCodec_releaseOutputBuffer(codec.get(), index, false) == AMEDIA_OK && ok;
    };
    auto input = [&](std::span<const int32_t> samples, bool eos) {
        do {
            if (cancelled || ended) return false;
            ssize_t index = -1;
            for (int attempt = 0; attempt < 500 && !cancelled; ++attempt) {
                index = AMediaCodec_dequeueInputBuffer(codec.get(), 10000);
                if (index >= 0) break;
                if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER || !drain(0)) return false;
            }
            if (index < 0) return false;
            size_t capacity = 0;
            auto* bytes = AMediaCodec_getInputBuffer(codec.get(), index, &capacity);
            const size_t count = std::min(samples.size(), (capacity / 4) * 2);
            if ((!count && !eos) || (!bytes && count)) return false;
            for (size_t i = 0; i < count; ++i) {
                const auto value = uint16_t(int16_t(samples[i]));
                bytes[i * 2] = uint8_t(value); bytes[i * 2 + 1] = uint8_t(value >> 8);
            }
            if (AMediaCodec_queueInputBuffer(codec.get(), index, 0, count * 2, frames * 1000000 / rate,
                    eos ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0) != AMEDIA_OK) return false;
            frames += count / 2;
            samples = samples.subspan(count);
            if (!drain(0)) return false;
        } while (!samples.empty());
        return true;
    };
    bool ok = produce([&](std::span<const int32_t> block) { return !block.empty() && block.size() % 2 == 0 && input(block, false); });
    if (ok) ok = input({}, true);
    for (int attempt = 0; ok && !ended && !cancelled && attempt < 500; ++attempt) ok = drain(10000);
    AMediaCodec_stop(codec.get());
    return ok && ended && packets > 0 && !cancelled;
#elif defined(__linux__)
    const char* executable = ffmpegPath();
    if (!executable) return false;
    // The desktop writer uses FFmpeg's AAC codec as well; invoke that existing system
    // backend without a shell or interpolating a user-controlled filename.
    const auto closeFile = [](FILE* file) { fclose(file); };
    std::unique_ptr<FILE, decltype(closeFile)> raw(std::tmpfile(), closeFile);
    if (!raw) return false;
    if (!produce([&](std::span<const int32_t> block) {
        std::array<uint8_t, 8192> bytes;
        size_t count = 0;
        for (auto sample : block) {
            const uint16_t value = uint16_t(int16_t(sample));
            bytes[count++] = uint8_t(value); bytes[count++] = uint8_t(value >> 8);
            if (count == bytes.size()) { if (!writeAll(fileno(raw.get()), bytes.data(), count)) return false; count = 0; }
        }
        return !cancelled && writeAll(fileno(raw.get()), bytes.data(), count);
    }) || cancelled || ::lseek(fileno(raw.get()), 0, SEEK_SET) < 0) return false;
    const auto sampleRate = std::to_string(rate), bitrate = std::to_string(kbps) + "k";
    const char* arguments[] = { executable, "-nostdin", "-hide_banner", "-loglevel", "error", "-f", "s16le", "-ar",
        sampleRate.c_str(), "-ac", "2", "-i", "pipe:0", "-c:a", "aac", "-b:a", bitrate.c_str(), "-f", "adts", "pipe:1", nullptr };
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) return false;
    bool ok = !posix_spawn_file_actions_adddup2(&actions, fileno(raw.get()), STDIN_FILENO) &&
              !posix_spawn_file_actions_adddup2(&actions, fd, STDOUT_FILENO);
    pid_t pid = 0;
    if (ok) ok = posix_spawn(&pid, executable, &actions, nullptr, const_cast<char* const*>(arguments), environ) == 0;
    posix_spawn_file_actions_destroy(&actions);
    if (!ok) return false;
    int status = 0;
    while (true) {
        auto result = waitpid(pid, &status, WNOHANG);
        if (result == pid) return !cancelled && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (result < 0 && errno != EINTR) return false;
        if (cancelled) { kill(pid, SIGKILL); while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {} return false; }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
#else
    (void)produce;
    return false;
#endif
}
}
