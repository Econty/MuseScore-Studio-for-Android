// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "draw/types/geometry.h"
#include "global/types/bytearray.h"

namespace muse::draw { class Painter; }

namespace muse::android {
class ScoreSession;

struct RasterPage {
    Size size;
    std::vector<uint8_t> rgba;
};

struct PdfPage {
    std::string commands;
    std::set<unsigned> opacities;
    bool needsRaster = false;
};

ByteArray encodePng(const RasterPage& image, unsigned dpi);
ByteArray encodePngAtResolution(const RasterPage& image, unsigned dotsPerMeter);
ByteArray renderSvgDrawing(const SizeF& size, bool transparent, const std::function<void(draw::Painter&)>& draw);
ByteArray renderSvgPage(const ScoreSession& score, size_t page, bool transparent);
PdfPage renderPdfPage(const ScoreSession& score, size_t page, bool transparent = false, bool grayscale = false);
inline uint8_t grayscaleValue(unsigned r, unsigned g, unsigned b)
{
    return static_cast<uint8_t>((299 * r + 587 * g + 114 * b + 500) / 1000);
}
inline void grayscaleRaster(RasterPage& raster)
{
    for (size_t pixel = 0; pixel + 3 < raster.rgba.size(); pixel += 4) {
        const auto gray = grayscaleValue(raster.rgba[pixel], raster.rgba[pixel + 1], raster.rgba[pixel + 2]);
        raster.rgba[pixel] = raster.rgba[pixel + 1] = raster.rgba[pixel + 2] = gray;
    }
}

class PdfWriter
{
public:
    explicit PdfWriter(int fd);
    bool addPage(const SizeF& paper, const PdfPage& page, const RasterPage* raster = nullptr);
    bool finish();
    // Reuse the exact rendered page objects in a new PDF containing ONLY
    // requested pages, preserving vectors and excluding unselected content.
    bool writeSelectedPages(int destination,std::span<const size_t> pages) const;
    size_t pageCount() const {return m_pages.size();}

private:
    bool append(std::string_view bytes);
    bool object(size_t number, std::string_view body);
    size_t stream(std::string_view data, std::string_view options);

    int m_fd;
    size_t m_written = 0;
    bool m_valid = true;
    bool m_finished=false;
    std::vector<size_t> m_offsets { 0, 0, 0 };
    std::vector<size_t> m_pages;
};
}
