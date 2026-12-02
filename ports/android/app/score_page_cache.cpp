// SPDX-License-Identifier: GPL-3.0-only
#include "score_page_cache.h"

#include <algorithm>
#include <cmath>

#include "draw/painter.h"

#include "gles_painter.h"
#include "score_session.h"

namespace muse::android {
namespace {
constexpr int textureLimit = 2048;

RectF paddedCoverage(const RectF& visible, const RectF& page, double maxSpan)
{
    const double width = std::min({ maxSpan, page.width(), visible.width() * 1.65 });
    const double height = std::min({ maxSpan, page.height(), visible.height() * 1.65 });
    const double left = std::clamp(visible.center().x() - width / 2., page.left(), page.right() - width);
    const double top = std::clamp(visible.center().y() - height / 2., page.top(), page.bottom() - height);
    return RectF(left, top, width, height);
}
}

bool ScorePageCache::prepare(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score,
                             size_t page, const RectF& visible, double scale, bool zooming)
{
    if (m_unavailable || !visible.isValid() || scale <= 0.) {
        return false;
    }
    if (m_texture && m_page == page && m_revision == score.paintRevision() && m_bounds.padded(.0001).contains(visible)) {
        const double ratio = scale / m_scale;
        if (zooming ? ratio >= .75 && ratio <= 1.25 : std::abs(ratio - 1.) < .001) {
            return true;
        }
    }
    if (!m_pixelLimit) {
        GLint driverLimit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &driverLimit);
        m_pixelLimit = std::min(textureLimit, driverLimit);
    }
    const auto size = score.pageSize(page);
    const RectF pageBounds(0, 0, size.width(), size.height());
    const double maxSpan = m_pixelLimit / scale;
    if (std::max(visible.width(), visible.height()) > maxSpan) {
        return false;
    }
    const RectF cover = paddedCoverage(visible, pageBounds, maxSpan);
    const int width = std::min(m_pixelLimit, static_cast<int>(std::ceil(cover.width() * scale)));
    const int height = std::min(m_pixelLimit, static_cast<int>(std::ceil(cover.height() * scale)));
    if (!allocate(width, height)) {
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    provider->startFrame(width, height, draw::Color::WHITE);
    draw::Painter painter(provider, "score page cache");
    painter.translate(-cover.left() * scale, -cover.top() * scale);
    painter.scale(scale, scale);
    const RectF raster(cover.left(), cover.top(), width / scale, height / scale);
    score.paintPage(painter, page, raster.intersected(pageBounds));
    painter.endDraw();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    m_page = page;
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
