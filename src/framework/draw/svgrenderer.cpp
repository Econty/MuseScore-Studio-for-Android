/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "svgrenderer.h"

#ifndef DRAW_NO_QSVGRENDER
#include <QPainter>
#include <QSvgRenderer>

#include "internal/qpainterprovider.h"
#elif defined(MUSE_DRAW_USE_NANOSVG)
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <zlib.h>

#include "global/serialization/xmlstreamreader.h"

#define NANOSVG_ALL_COLOR_KEYWORDS
#define NANOSVG_IMPLEMENTATION
#include <nanosvg.h>
#endif

#include "log.h"

using namespace muse::draw;

#ifndef DRAW_NO_QSVGRENDER
struct SvgRenderer::Data {
    explicit Data(const ByteArray& bytes)
        : renderer(bytes.toQByteArray()) {}

    QSvgRenderer renderer;
};
#elif defined(MUSE_DRAW_USE_NANOSVG)
namespace {
using namespace muse;

constexpr size_t maxSvgBytes = 4 * 1024 * 1024;
constexpr size_t maxPathPoints = 300000;
constexpr double maxCoordinate = 1.e7;

ByteArray svgXml(const ByteArray& input)
{
    if (input.empty() || input.size() > maxSvgBytes) {
        return {};
    }
    if (input.size() < 2 || input.constData()[0] != 0x1f || input.constData()[1] != 0x8b) {
        return input;
    }
    struct Inflater {
        z_stream stream {};
        const bool ready = inflateInit2(&stream, 16 + MAX_WBITS) == Z_OK;
        ~Inflater()
        {
            if (ready) {
                inflateEnd(&stream);
            }
        }
    } inflater;
    if (!inflater.ready) {
        return {};
    }
    auto& stream = inflater.stream;
    stream.next_in = const_cast<Bytef*>(input.constData());
    stream.avail_in = static_cast<uInt>(input.size());
    ByteArray xml;
    std::array<uint8_t, 8192> chunk;
    int status = Z_OK;
    while (status == Z_OK) {
        stream.next_out = chunk.data();
        stream.avail_out = chunk.size();
        status = inflate(&stream, Z_NO_FLUSH);
        const auto produced = chunk.size() - stream.avail_out;
        if (xml.size() + produced > maxSvgBytes) {
            return {};
        }
        xml.push_back(chunk.data(), produced);
    }
    return status == Z_STREAM_END && !stream.avail_in ? xml : ByteArray {};
}

Color svgColor(unsigned packed, float opacity)
{
    return Color(packed & 0xff, (packed >> 8) & 0xff, (packed >> 16) & 0xff,
                 static_cast<int>(std::lround(((packed >> 24) & 0xff) * std::clamp(opacity, 0.f, 1.f))));
}

Pen svgPen(const NSVGshape& shape)
{
    const auto width = shape.strokeWidth;
    if (shape.stroke.type != NSVG_PAINT_COLOR || !(width > 0.f && width <= maxCoordinate)) {
        return Pen(PenStyle::NoPen);
    }
    Pen pen(svgColor(shape.stroke.color, shape.opacity), width);
    const auto cap = shape.strokeLineCap == NSVG_CAP_ROUND ? PenCapStyle::RoundCap
                     : shape.strokeLineCap == NSVG_CAP_SQUARE ? PenCapStyle::SquareCap : PenCapStyle::FlatCap;
    const auto join = shape.strokeLineJoin == NSVG_JOIN_ROUND ? PenJoinStyle::RoundJoin
                      : shape.strokeLineJoin == NSVG_JOIN_BEVEL ? PenJoinStyle::BevelJoin : PenJoinStyle::MiterJoin;
    pen.setCapStyle(cap);
    pen.setJoinStyle(join);
    std::vector<double> dashes;
    for (int i = 0; i < shape.strokeDashCount; ++i) {
        const double dash = shape.strokeDashArray[i] / width;
        if (!std::isfinite(dash) || dash < 0.) {
            return pen;
        }
        dashes.push_back(dash);
    }
    if (dashes.size() % 2) {
        const auto original = dashes;
        dashes.insert(dashes.end(), original.begin(), original.end());
    }
    pen.setDashPattern(dashes);
    return pen;
}

bool isStraightSegment(const float* segment)
{
    // NanoSVG encodes straight edges with control points at one third and two thirds.
    for (int axis = 0; axis < 2; ++axis) {
        const double start = segment[axis];
        const double end = segment[axis + 6];
        const double tolerance = 1.e-6 * std::max({ 1., std::abs(start), std::abs(end) });
        if (std::abs(segment[axis + 2] - std::lerp(start, end, 1. / 3.)) > tolerance
            || std::abs(segment[axis + 4] - std::lerp(start, end, 2. / 3.)) > tolerance) {
            return false;
        }
    }
    return true;
}
}

struct SvgRenderer::Data {
    struct Shape {
        PainterPath path;
        Pen stroke;
        Brush fill;
        bool strokeFirst;
    };
    SizeF size;
    std::vector<Shape> shapes;
};
#else
struct SvgRenderer::Data {};
#endif

SvgRenderer::SvgRenderer(const ByteArray& data)
{
#ifndef DRAW_NO_QSVGRENDER
    m_data = std::make_unique<Data>(data);
#elif defined(MUSE_DRAW_USE_NANOSVG)
    const auto xml = svgXml(data);
    if (xml.empty()) {
        return;
    }
    XmlStreamReader document(xml);
    if (document.isError() || !document.readNextStartElement() || document.name() != "svg") {
        return;
    }
    std::string source(xml.constChar(), xml.size());
    const std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(source.data(), "px", 96.f), nsvgDelete);
    if (!image || !(image->width > 0.f && image->width <= maxCoordinate
                    && image->height > 0.f && image->height <= maxCoordinate)) {
        return;
    }

    auto parsed = std::make_unique<Data>();
    parsed->size = SizeF(image->width, image->height);
    size_t pointCount = 0;
    for (const auto* shape = image->shapes; shape; shape = shape->next) {
        if (!(shape->flags & NSVG_FLAGS_VISIBLE) || !std::isfinite(shape->opacity) || shape->opacity <= 0.f) {
            continue;
        }
        const Brush fill = shape->fill.type == NSVG_PAINT_COLOR ? Brush(svgColor(shape->fill.color, shape->opacity))
                           : Brush(BrushStyle::NoBrush);
        const Pen stroke = svgPen(*shape);
        if (fill.style() == BrushStyle::NoBrush && stroke.style() == PenStyle::NoPen) {
            continue;
        }
        PainterPath path;
        path.setFillRule(shape->fillRule == NSVG_FILLRULE_EVENODD ? PainterPath::FillRule::OddEvenFill
                         : PainterPath::FillRule::WindingFill);
        for (const auto* contour = shape->paths; contour; contour = contour->next) {
            if (contour->npts < 4 || (contour->npts - 1) % 3 != 0) {
                continue;
            }
            pointCount += contour->npts;
            if (pointCount > maxPathPoints
                || !std::all_of(contour->pts, contour->pts + 2 * contour->npts, [](float value) {
                    return std::isfinite(value) && std::abs(value) <= maxCoordinate;
                })) {
                return;
            }
            const auto* points = contour->pts;
            path.moveTo(points[0], points[1]);
            for (int i = 1; i < contour->npts; i += 3) {
                const auto* segment = points + (i - 1) * 2;
                if (isStraightSegment(segment)) {
                    path.lineTo(segment[6], segment[7]);
                } else {
                    path.cubicTo(segment[2], segment[3], segment[4], segment[5], segment[6], segment[7]);
                }
            }
            if (contour->closed) {
                path.closeSubpath();
            }
        }
        const bool strokeFirst = (shape->paintOrder & 3) == NSVG_PAINT_STROKE
                                 || ((shape->paintOrder & 3) == NSVG_PAINT_MARKERS
                                     && ((shape->paintOrder >> 2) & 3) == NSVG_PAINT_STROKE);
        if (!path.isEmpty()) {
            parsed->shapes.push_back({ std::move(path), stroke, fill, strokeFirst });
        }
    }
    m_data = std::move(parsed);
#else
    NOT_SUPPORTED;
    UNUSED(data);
#endif
}

SvgRenderer::~SvgRenderer() = default;

muse::SizeF SvgRenderer::defaultSize() const
{
#ifndef DRAW_NO_QSVGRENDER
    return SizeF::fromQSizeF(m_data->renderer.defaultSize());
#elif defined(MUSE_DRAW_USE_NANOSVG)
    return m_data ? m_data->size : SizeF();
#else
    NOT_SUPPORTED;
    return SizeF();
#endif
}

void SvgRenderer::render(Painter* painter, const RectF& rect)
{
#ifndef DRAW_NO_QSVGRENDER
    IPaintProviderPtr paintProvider = painter->provider();
    std::shared_ptr<QPainterProvider> qPaintProvider = std::dynamic_pointer_cast<QPainterProvider>(paintProvider);
    if (qPaintProvider) {
        m_data->renderer.render(qPaintProvider->qpainter(), rect.toQRectF());
    }
#elif defined(MUSE_DRAW_USE_NANOSVG)
    if (!m_data || !painter || !rect.isValid()) {
        return;
    }
    painter->save();
    painter->setClipRect(rect);
    painter->translate(rect.topLeft());
    painter->scale(rect.width() / m_data->size.width(), rect.height() / m_data->size.height());
    for (const auto& shape : m_data->shapes) {
        if (shape.strokeFirst && shape.stroke.style() != PenStyle::NoPen && shape.fill.style() != BrushStyle::NoBrush) {
            painter->setBrush(BrushStyle::NoBrush);
            painter->setPen(shape.stroke);
            painter->drawPath(shape.path);
            painter->setNoPen();
        } else {
            painter->setPen(shape.stroke);
        }
        painter->setBrush(shape.fill);
        painter->drawPath(shape.path);
    }
    painter->restore();
#else
    NOT_SUPPORTED;
    UNUSED(painter);
    UNUSED(rect);
#endif
}
