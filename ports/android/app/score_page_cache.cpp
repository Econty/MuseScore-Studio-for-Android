// SPDX-License-Identifier: GPL-3.0-only
#include "score_page_cache.h"

#include <algorithm>
#include <cmath>

#include "draw/painter.h"

#include "gles_painter.h"
#include "gles_raster.h"
#include "page_export.h"
#include "score_session.h"
#include "score_raster_target.h"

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

// Both on-screen cache and raster exports use one antialiased vector
// rendering path. The callback receives pixel tile origin and sample factor;
// render the original engraving at that scale, never upscale old pixels.
template<class Paint>
bool paintAntialiased(const std::shared_ptr<GlesPainter>& provider, GLuint destination,
                      int width,int height,const draw::Color& background,const Paint& paint)
{
    scoreRaster::Target target;
    auto render=[&](int x,int y,int w,int h,int factor) {
        provider->startFrame(w*factor,h*factor,background);
        draw::Painter painter(provider,"antialiased score raster");
        painter.translate(-x*factor,-y*factor);
        painter.scale(factor,factor);
        paint(painter,RectF(x,y,w,h));
        painter.endDraw();
    };
    if(target.beginMsaa(width,height)) {
        render(0,0,width,height,1);
        if(target.resolveMsaa(destination))return true;
    }
    target.release();
    const int limit=scoreRaster::Target::supersampleTileLimit();
    if(limit>0) {
        bool ok=true;
        for(int y=0;y<height&&ok;y+=limit)for(int x=0;x<width&&ok;x+=limit) {
            const int w=std::min(limit,width-x),h=std::min(limit,height-y);
            if(!target.beginSupersampled(w*2,h*2)){ok=false;break;}
            render(x,y,w,h,2);
            glBindFramebuffer(GL_FRAMEBUFFER,destination);
            provider->startFrame(width,height,background,false);
            // A 2x render maps the four source samples exactly to the linear
            // texture sample at each destination pixel center. Copy raw
            // premultiplied RGBA (including transparent export edges).
            glDisable(GL_BLEND);
            provider->drawPageTexture(RectF(x,y,w,h),target.resolvedSource(),RectF(0,1,1,-1));
            provider->flush();
            glEnable(GL_BLEND);
            ok=glGetError()==GL_NO_ERROR;
        }
        if(ok)return true;
    }
    // Memory/driver failure: do not retain a partially resolved page. The
    // caller can draw live, or explicitly fall back for file export.
    glBindFramebuffer(GL_FRAMEBUFFER,destination);
    return false;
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

    const RectF raster(cover.left(), cover.top(), width / scale, height / scale);
    if(!paintAntialiased(provider,m_framebuffer,width,height,paper.color,
        [&](draw::Painter& painter,const RectF& tile) {
            painter.translate(-cover.left()*scale,-cover.top()*scale);
            painter.scale(scale,scale);
            const RectF visibleTile(cover.left()+tile.x()/scale,cover.top()+tile.y()/scale,tile.width()/scale,tile.height()/scale);
            score.paintPage(painter,page,visibleTile.padded(1./scale).intersected(pageBounds),paper);
        })) {
        // Invalidate any previously matching crop before falling back to live rendering.
        m_scale=0.;m_bounds={};
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);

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
    ScopedLiteralColors literal(provider.get());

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
            const auto background=transparent?draw::Color(0,0,0,0):draw::Color::WHITE;
            const auto content=[&](draw::Painter& painter,const RectF& tile){
                painter.translate(-x,-y);
                painter.scale(scale,scale);
                const RectF visible((x+tile.x())/scale,(y+tile.y())/scale,tile.width()/scale,tile.height()/scale);
                drawContent(painter,visible.padded(1./scale));
            };
            if(!paintAntialiased(provider,target.cache.m_framebuffer,tileWidth,tileHeight,background,content)){
                // Last-resort export on a device unable to allocate even
                // one antialiased tile; retain valid output rather than fail.
                glBindFramebuffer(GL_FRAMEBUFFER,target.cache.m_framebuffer);
                provider->startFrame(tileWidth,tileHeight,background);
                draw::Painter painter(provider,"single-sample print fallback");
                content(painter,RectF(0,0,tileWidth,tileHeight));
                painter.endDraw();
            }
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
