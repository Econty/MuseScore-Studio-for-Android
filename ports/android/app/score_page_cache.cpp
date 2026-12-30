// SPDX-License-Identifier: GPL-3.0-only
#include "score_page_cache.h"

#include <algorithm>
#include <cmath>

#include "draw/painter.h"

#include "gles_painter.h"
#include "gles_raster.h"
#include "page_export.h"
#include "score_session.h"

namespace muse::android {
namespace {
constexpr int textureLimit = 2048;

RectF paddedCoverage(const RectF& visible, const RectF& page, double maxSpan)
{
    const double width = std::min({ maxSpan, page.width(), visible.width() * 1.65 });
    const double height = std::min({ maxSpan, page.height(), visible.height() * 1.65 });
    const double left = std::clamp(visible.center().x() - width / 2., page.left(), std::max(page.left(), page.right() - width));
    const double top = std::clamp(visible.center().y() - height / 2., page.top(), std::max(page.top(), page.bottom() - height));
    return RectF(left, top, width, height);
}
}

bool ScorePageCache::prepare(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score,
                             size_t page, const RectF& visible, double scale, bool zooming, size_t pixelBudget, const ScorePaper& paper)
{
    if (m_unavailable || !visible.isValid() || scale <= 0.) {
        return false;
    }
    if (m_texture && m_page == page && m_paper == paper && m_revision == score.paintRevision() && m_bounds.padded(.0001).contains(visible)) {
        const double ratio = scale / m_scale;
        if (zooming ? ratio >= .75 && ratio <= 1.25 : std::abs(ratio - 1.) < .001) {
            return true;
        }
    }
    if (!m_pixelLimit) {
        GLint driverLimit = 0, stencilLimit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &driverLimit);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &stencilLimit);
        m_pixelLimit = std::min({ 4096, driverLimit, stencilLimit });
    }
    const auto size = score.pageSize(page);
    const RectF pageBounds(0, 0, size.width(), size.height());
    const double maxSpan = m_pixelLimit / scale;
    if (std::max(visible.width(), visible.height()) > maxSpan) {
        return false;
    }
    const auto pixelsFor = [&](double span) {
        return std::min(m_pixelLimit, static_cast<int>(std::ceil(span * scale)));
    };
    RectF cover = paddedCoverage(visible, pageBounds, maxSpan);
    if (size_t(pixelsFor(cover.width())) * pixelsFor(cover.height()) > pixelBudget) {
        cover = visible;
    }
    const int width = pixelsFor(cover.width());
    const int height = pixelsFor(cover.height());
    if (size_t(width) * height > pixelBudget) {
        return false;
    }
    if (!allocate(width, height)) {
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    provider->startFrame(width, height, paper.color);
    draw::Painter painter(provider, "score page cache");
    painter.translate(-cover.left() * scale, -cover.top() * scale);
    painter.scale(scale, scale);
    const RectF raster(cover.left(), cover.top(), width / scale, height / scale);
    score.paintPage(painter, page, raster.intersected(pageBounds), paper);
    painter.endDraw();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_page = page;
    m_paper = paper;
    m_revision = score.paintRevision();
    m_raster = raster;
    m_bounds = raster.intersected(pageBounds);
    m_scale = scale;
    return true;
}

void ScorePageCache::paint(GlesPainter& provider) const
{
    const double u = (m_bounds.left() - m_raster.left()) / m_raster.width();
    const double v = 1. - (m_bounds.top() - m_raster.top()) / m_raster.height();
    provider.drawPageTexture(m_bounds, m_texture, RectF(u, v, m_bounds.width() / m_raster.width(), -m_bounds.height() / m_raster.height()));
}

RasterPage ScorePageCache::capturePrintedPage(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score,
                                              size_t page, unsigned dpi, bool transparent)
{
    return captureDrawing(provider, score.pageSize(page), dpi, transparent,
        [&](draw::Painter& painter, const RectF& visible) { score.paintPrintedPage(painter, page, visible); });
}

RasterPage ScorePageCache::captureDrawing(const std::shared_ptr<GlesPainter>& provider, const SizeF& bounds,
                                          unsigned dpi, bool transparent,
                                          const std::function<void(draw::Painter&, const RectF&)>& drawContent)
{
    const double scale = dpi / draw::DPI;
    const double pixelWidth = std::ceil(bounds.width() * scale), pixelHeight = std::ceil(bounds.height() * scale);
    constexpr size_t maxPixels = 32 * 1024 * 1024;
    if (!(pixelWidth > 0 && pixelHeight > 0 && pixelWidth * pixelHeight <= maxPixels)) {
        return {};
    }
    const int width = static_cast<int>(pixelWidth), height = static_cast<int>(pixelHeight);
    // A printed/exported page must retain its paper and engraving colors,
    // independent of the UI theme selected before an offscreen capture.
    // Otherwise the dark UI turns WHITE paper and black notation into
    // a negative image, including cached previews of imported MusicXML.
    struct RestoreTheme {
        GlesPainter& painter;
        InterfaceTheme theme;
        int accent;
        ~RestoreTheme() { painter.setInterfaceTheme(theme, accent); }
    } restoreTheme { *provider, provider->interfaceTheme(), provider->interfaceAccent() };
    provider->setInterfaceTheme(InterfaceTheme::Light, defaultAccent);

    GLint previousFramebuffer = 0, maxTexture = 0, maxStencil = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxStencil);
    const int limit = std::min({ textureLimit, maxTexture, maxStencil });
    if (limit <= 0) {
        return {};
    }
    struct Target {
        ScorePageCache cache;
        GLint previous;
        ~Target()
        {
            cache.release();
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        }
    } target { {}, previousFramebuffer };
    RasterPage raster { Size(width, height), std::vector<uint8_t>(static_cast<size_t>(width) * height * 4) };
    std::vector<uint8_t> tile(static_cast<size_t>(std::min(width, limit)) * std::min(height, limit) * 4);
    for (int y = 0; y < height; y += limit) {
        for (int x = 0; x < width; x += limit) {
            const int tileWidth = std::min(limit, width - x);
            const int tileHeight = std::min(limit, height - y);
            if (!target.cache.allocate(tileWidth, tileHeight)) {
                return {};
            }
            glBindFramebuffer(GL_FRAMEBUFFER, target.cache.m_framebuffer);
            (void)glGetError();
            provider->startFrame(tileWidth, tileHeight, transparent ? draw::Color(0, 0, 0, 0) : draw::Color::WHITE);
            draw::Painter painter(provider, "PNG print tile");
            painter.translate(-x, -y);
            painter.scale(scale, scale);
            const RectF visible(x / scale, y / scale, tileWidth / scale, tileHeight / scale);
            drawContent(painter, visible);
            painter.endDraw();
            if (!readFramebufferTile(raster, Rect(x, y, tileWidth, tileHeight), tile)) {
                return {};
            }
        }
    }
    if (transparent) {
        unpremultiplyRaster(raster);
    }
    return raster;
}

bool ScorePageCache::allocate(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (m_texture && m_width == width && m_height == height) {
        return true;
    }
    if (!m_texture) {
        glGenTextures(1, &m_texture);
        glGenFramebuffers(1, &m_framebuffer);
        glGenRenderbuffers(1, &m_stencil);
    }
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, m_stencil);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_stencil);
    const bool ready = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ready) {
        release();
        m_unavailable = true;
        return false;
    }
    m_width = width;
    m_height = height;
    return true;
}

void ScorePageCache::release()
{
    glDeleteFramebuffers(1, &m_framebuffer);
    glDeleteRenderbuffers(1, &m_stencil);
    glDeleteTextures(1, &m_texture);
    m_framebuffer = m_stencil = m_texture = 0;
    m_width = m_height = m_pixelLimit = 0;
    m_unavailable = false;
}
}
