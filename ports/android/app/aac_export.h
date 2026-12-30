// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <functional>
#include <span>
#include <cstdint>

namespace muse::android {
using AacPcmSink = std::function<bool(std::span<const int32_t>)>;
using AacPcmProducer = std::function<bool(const AacPcmSink&)>;
bool aacExportAvailable();
bool encodeAac(int fd, int rate, int kbps, const std::atomic_bool& cancelled, const AacPcmProducer& produce);
}
