// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "score_paper.h"

#include <GLES2/gl2.h>
#include <memory>
#include <functional>

#include "draw/types/geometry.h"

namespace muse::draw { class Painter; }
namespace muse::android {
class GlesPainter;
class ScoreSession;
struct RasterPage;

// A single OpenGL texture covers the visible score and a margin for scrolling.
// The owner releases it while the EGL context is current.
class ScorePageCache
{
public:
    ScorePageCache() = default;
    ~ScorePageCache() = default;
    ScorePageCache(const ScorePageCache&) = delete;
    ScorePageCache& operator=(const ScorePageCache&) = delete;

    bool prepare(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score,
                 size_t page, const RectF& visible, double pixelsPerUnit, bool zooming, size_t pixelBudget,
                 const ScorePaper& paper);
    size_t pixels() const { return static_cast<size_t>(m_width) * m_height; }
    void paint(GlesPainter& provider) const;
    void release();
    static RasterPage capturePrintedPage(const std::shared_ptr<GlesPainter>& provider, const ScoreSession& score,
                                         size_t page, unsigned dpi, bool transparent);

    static RasterPage captureDrawing(const std::shared_ptr<GlesPainter>& provider, const SizeF& bounds,
                                     unsigned dpi, bool transparent,
                                     const std::function<void(draw::Painter&, const RectF&)>& draw);

private:
    bool allocate(int width, int height);

    GLuint m_texture = 0;
    GLuint m_framebuffer = 0;
    GLuint m_stencil = 0;
    int m_width = 0;
    int m_height = 0;
    int m_pixelLimit = 0;
    size_t m_page = 0;
    ScorePaper m_paper;
    uint64_t m_revision = 0;
    RectF m_raster;
    RectF m_bounds;
    double m_scale = 0.;
    bool m_unavailable = false;
};
}
