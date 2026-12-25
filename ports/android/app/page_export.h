// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <functional>
#include <set>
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
PdfPage renderPdfPage(const ScoreSession& score, size_t page);

class PdfWriter
{
public:
    explicit PdfWriter(int fd);
    bool addPage(const SizeF& paper, const PdfPage& page, const RasterPage* raster = nullptr);
    bool finish();

private:
    bool append(std::string_view bytes);
    bool object(size_t number, std::string_view body);
    size_t stream(std::string_view data, std::string_view options);

    int m_fd;
    size_t m_written = 0;
    bool m_valid = true;
    std::vector<size_t> m_offsets { 0, 0, 0 };
    std::vector<size_t> m_pages;
};
}
