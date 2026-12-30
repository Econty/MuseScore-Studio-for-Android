// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <functional>
#include <optional>
#include <span>
#include <vector>
#include "page_export.h"

namespace muse::android {
// Original MuseScore VideoWriter resolution/fps and bar playback timing.
struct VideoOptions {
    int width = 1920;
    int height = 1080;
    int fps = 24;
    int audioRate = 48000;
    int audioKbps = 192;
    double leadingSec = 3.;
    double trailingSec = 3.;
    bool reflow = false;
    bool followPageWidth = false;
    bool valid() const;
    int bitrate() const;
    size_t frameBytes() const { return size_t(width) * height * 3 / 2; }
};

struct VideoPagePlacement {
    SizeF scoreSize;
    RectF pixels;
    uint64_t diskOffset = 0;
    int rasterHeight = 0;
    bool widthCamera = false;
};
struct VideoPosition {
    size_t page = 0;
    RectF cursor;
    bool visible = false;
    double cameraTop = 0.;
};

// Disk-backed I420 score pages. Wide/tall pages are written in bounded row
// strips; encoding reads only the visible viewport, never a full tall page.
class VideoFrames {
public:
    VideoFrames(int pageFd, VideoOptions options) : m_fd(pageFd), m_options(options) {}
    bool append(const RasterPage& page, const SizeF& scoreSize);
    // Reserve a full-width page; then supply successive even-height RGBA strips
    // of the returned raster size. Intro/outro continue to use append().
    std::optional<VideoPagePlacement> beginWidthPage(const SizeF& scoreSize);
    bool writeWidthStrip(const RasterPage& strip, int firstRow);
    bool planCamera(std::span<VideoPosition> positions) const;
    bool read(size_t page, std::span<uint8_t> dst) const;
    bool frame(const VideoPosition& position, std::span<uint8_t> dst);
    size_t pageCount() const { return m_pages.size(); }
    const VideoOptions& options() const { return m_options; }
private:
    int m_fd;
    VideoOptions m_options;
    std::vector<VideoPagePlacement> m_pages;
    uint64_t m_nextOffset = 0;
    int m_pendingRows = 0;
    size_t m_cachedPage = size_t(-1);
    int m_cachedTop = -1;
    std::vector<uint8_t> m_cached;
    bool readViewport(size_t page,int top,std::span<uint8_t> dst) const;
};

bool videoExportAvailable();
bool videoResolutionAvailable(const VideoOptions& options);
bool encodeScoreVideo(int outputFd, int adtsAudioFd, VideoFrames& pages,
                      std::span<const VideoPosition> positions,
                      const std::atomic_bool& cancelled, const std::function<void(unsigned)>& progress);
}
