// SPDX-License-Identifier: GPL-3.0-only
#include "gles_painter.h"
#include "cutout_flow.h"
#include "gles_image_provider.h"
#include "ui_shape.h"
#include "score_raster_quality.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include <android/log.h>

#include "global/modularity/ioc.h"

namespace muse::android {
using namespace draw;
namespace {
constexpr GLuint clipBit = 0x80;
constexpr GLuint fillBits = 0x7f;

GLuint compileShader(GLenum type, const char* text)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success) {
        return shader;
    }
    std::array<char, 1024> log {};
    glGetShaderInfoLog(shader, log.size(), nullptr, log.data());
    __android_log_print(ANDROID_LOG_ERROR, "MuseScoreAndroid", "OpenGL GLSL: %s", log.data());
    glDeleteShader(shader);
    return 0;
}

GLuint makeProgram()
{
    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, R"(
        attribute vec2 position;
        attribute vec2 texcoord;
        attribute vec4 color;
        attribute float mode;
        varying mediump vec2 uv;
        varying lowp vec4 tint;
        varying mediump float sampleMode;
        void main() {
            uv = texcoord;
            tint = color;
            sampleMode = mode;
            gl_Position = vec4(position, 0.0, 1.0);
        }
    )");
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, R"(
        precision mediump float;
        varying mediump vec2 uv;
        varying lowp vec4 tint;
        varying mediump float sampleMode;
        uniform sampler2D image;
        uniform vec2 blurStep;
        void main() {
            vec4 value = tint;
            if (sampleMode >= 5.0) {
                float radius = sampleMode - 5.0;
                value.a *= clamp(radius + 0.5 - length(uv), 0.0, 1.0)
                    * min(1.0, 2.0 * radius);
            } else if (sampleMode > 3.5) {
                // Signed distances to the two parallel edges, in projected pixel units.
                value.a *= max(0.0, clamp(uv.x + 0.5, 0.0, 1.0) + clamp(uv.y + 0.5, 0.0, 1.0) - 1.0);
            } else if (sampleMode > 0.5 && sampleMode < 1.5) {
                value.a *= texture2D(image, uv).a;
            } else if (sampleMode >= 2.5) {
                vec4 center = texture2D(image, uv) * 4.0;
                vec4 sides = texture2D(image, uv + vec2(blurStep.x, 0.0))
                    + texture2D(image, uv - vec2(blurStep.x, 0.0))
                    + texture2D(image, uv + vec2(0.0, blurStep.y))
                    + texture2D(image, uv - vec2(0.0, blurStep.y));
                vec4 corners = texture2D(image, uv + blurStep) + texture2D(image, uv - blurStep)
                    + texture2D(image, uv + vec2(blurStep.x, -blurStep.y))
                    + texture2D(image, uv + vec2(-blurStep.x, blurStep.y));
                vec4 filtered = (center + 2.0 * sides + corners) / 16.0;
                value *= vec4(filtered.rgb / max(filtered.a, 0.001), filtered.a);
            } else if (sampleMode >= 1.5) {
                value *= texture2D(image, uv);
            }
            gl_FragColor = value;
        }
    )");
    GLuint program = 0;
    if (vertexShader && fragmentShader) {
        program = glCreateProgram();
        glAttachShader(program, vertexShader);
        glAttachShader(program, fragmentShader);
        glBindAttribLocation(program, 0, "position");
        glBindAttribLocation(program, 1, "texcoord");
        glBindAttribLocation(program, 2, "color");
        glBindAttribLocation(program, 3, "mode");
        glLinkProgram(program);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            glDeleteProgram(program);
            program = 0;
        }
    }
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    return program;
}
}

GlesPainter::GlesPainter(bool withFonts)
    : m_program(makeProgram())
{
    if (withFonts) {
        loadFonts();
    }
    if (m_program) {
        glUseProgram(m_program);
        glUniform1i(glGetUniformLocation(m_program, "image"), 0);
        m_blurStep = glGetUniformLocation(m_program, "blurStep");
        glGenBuffers(1, &m_vertexBuffer);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_textureLimit);
        m_batch.reserve(8192);
    }
}

void GlesPainter::loadFonts()
{
    clearUiTextCache();
    m_fonts = modularity::globalIoc()->resolve<IFontsEngine>("android");
}

GlesPainter::~GlesPainter()
{
    releaseGlResources();
}

void GlesPainter::releaseGlResources()
{
    for (const auto& [key, entry] : m_textures) {
        glDeleteTextures(1, &entry.id);
    }
    for (const AtlasPage& atlas : m_atlases) {
        glDeleteTextures(1, &atlas.id);
    }
    m_textures.clear();
    for (auto& level : m_glyphTextures) {
        level.clear();
    }
    m_atlases.clear();
    if (m_vertexBuffer) {
        glDeleteBuffers(1, &m_vertexBuffer);
        m_vertexBuffer = 0;
    }
    if (m_program) {
        glDeleteProgram(m_program);
        m_program = 0;
    }
}

void GlesPainter::startFrame(int width, int height, const Color& background, bool clearFrame)
{
    flush();
    m_width = width;
    m_height = height;
    m_state = {};
    m_saved.clear();
    m_uiCutouts.clear();m_uiCutoutFeather=0.;
    // Reclaim labels which have not been seen recently. This also keeps
    // changing transport positions/measure numbers from monopolizing space.
    ++m_textFrame;
    if ((m_textFrame & 31u) == 0u) {
        std::erase_if(m_uiTextLayouts, [&](const auto& item) { return m_textFrame - item.second.used > 32u; });
    }
    // Free cached textures at frame boundaries so zooming and large scores have a bounded cache.
    if (m_textures.size() > 512) {
        for (const auto& [key, entry] : m_textures) {
            glDeleteTextures(1, &entry.id);
        }
        m_textures.clear();
    }
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const auto clear = m_literalColors ? background : resolveUiColor(background,m_uiPalette);
    glClearColor(clear.red() / 255.f, clear.green() / 255.f, clear.blue() / 255.f, clear.alpha() / 255.f);
    glStencilMask(0xff);
    glClearStencil(0);
    glClear((clearFrame ? GL_COLOR_BUFFER_BIT : 0) | GL_STENCIL_BUFFER_BIT);
    glUseProgram(m_program);
    glActiveTexture(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, mode)));
}

PointF GlesPainter::screenPoint(const PointF& point) const
{
    const PointF transformed = m_state.transform.map(point);
    const auto& window = m_state.window;
    const auto& viewport = m_state.viewport;
    if (!window.isValid() || !viewport.isValid()) {
        return transformed;
    }
    return PointF(viewport.x() + (transformed.x() - window.x()) * viewport.width() / window.width(),
                  viewport.y() + (transformed.y() - window.y()) * viewport.height() / window.height());
}

RectF GlesPainter::screenRect(const RectF& rect) const
{
    const std::array corners { screenPoint(rect.topLeft()), screenPoint(rect.topRight()),
                               screenPoint(rect.bottomLeft()), screenPoint(rect.bottomRight()) };
    const auto [left, right] = std::minmax_element(corners.begin(), corners.end(), [](const auto& a, const auto& b) { return a.x() < b.x(); });
    const auto [top, bottom] = std::minmax_element(corners.begin(), corners.end(), [](const auto& a, const auto& b) { return a.y() < b.y(); });
    return RectF(left->x(), top->y(), right->x() - left->x(), bottom->y() - top->y());
}

void GlesPainter::setUiCutouts(const std::vector<RectF>& bounds,double paddingPixels,double featherPixels)
{
    m_uiCutouts.clear();
    const RectF screen(0.,0.,m_width,m_height);
    for(const auto& cut:bounds) {
        const auto forbidden=cut.padded(std::max(0.,paddingPixels)).intersected(screen);
        if(forbidden.isValid())m_uiCutouts.push_back(forbidden);
    }
    m_uiCutoutFeather=std::max(0.,featherPixels);
}

bool GlesPainter::uiCutoutTransformValid() const
{
    const auto& transform=m_state.transform;
    return !m_uiCutouts.empty()&&transform.m11()>0.&&transform.m22()>0.
        &&std::abs(transform.m12())<1.e-8&&std::abs(transform.m21())<1.e-8;
}

PointF GlesPainter::uiLocalPoint(const PointF& physical) const
{
    PointF p=physical;
    const auto& window=m_state.window;const auto& viewport=m_state.viewport;
    if(window.isValid()&&viewport.isValid()) {
        p=PointF(window.x()+(p.x()-viewport.x())*window.width()/viewport.width(),
                 window.y()+(p.y()-viewport.y())*window.height()/viewport.height());
    }
    return m_state.transform.inverted().map(p);
}

RectF GlesPainter::uiLocalRect(const RectF& physical) const
{
    if(!physical.isValid())return {};
    const auto a=uiLocalPoint(physical.topLeft()),b=uiLocalPoint(physical.bottomRight());
    return RectF(a.x(),a.y(),b.x()-a.x(),b.y()-a.y());
}

std::vector<RectF> GlesPainter::uiCutoutObstacles(const RectF& row,bool feather) const
{
    std::vector<RectF> result;
    for(const auto& cut:m_uiCutouts) {
        auto actual=m_state.clipping&&m_state.clipDefined?cut.intersected(m_state.clip):cut;
        if(!actual.isValid())continue;
        if(cutoutOverlap(row,actual)){result.push_back(actual);continue;}
        // Anticipatory local reflow for edge notches: taper the side
        // intrusion as rows approach the notch. No feather can reduce the
        // hard forbidden region; direct overlap always takes precedence.
        if(!feather||m_uiCutoutFeather<=0.)continue;
        const double distance=std::max({0.,actual.top()-row.bottom(),row.top()-actual.bottom()});
        if(distance>=m_uiCutoutFeather)continue;
        const double t=1.-distance/m_uiCutoutFeather;
        const double width=actual.width()*t*t*(3.-2.*t);
        RectF approaching;
        if(cut.left()<=.5)approaching=RectF(actual.left(),row.top(),width,row.height());
        else if(cut.right()>=m_width-.5)approaching=RectF(actual.right()-width,row.top(),width,row.height());
        else if(cut.top()<=.5||cut.bottom()>=m_height-.5)approaching=RectF(actual.center().x()-width*.5,row.top(),width,row.height());
        else continue;
        if(approaching.isValid())result.push_back(approaching);
    }
    return result;
}

std::vector<RectF> GlesPainter::uiRowIntervals(const RectF& row) const
{
    if(!uiCutoutTransformValid())return {row};
    const auto physical=screenRect(row);
    const auto obstacles=uiCutoutObstacles(physical,true);
    if(obstacles.empty())return {row};
    auto spans=cutoutRowIntervals(physical,obstacles);
    for(auto& span:spans)span=uiLocalRect(span);
    return spans;
}

RectF GlesPainter::fitUiRow(const RectF& bounds,double minWidth) const
{
    if(!uiCutoutTransformValid()||!bounds.isValid())return bounds;
    const auto spans=uiRowIntervals(bounds);
    if(spans.size()==1&&spans.front()==bounds)return bounds;
    RectF best;
    for(const auto& span:spans)if(span.width()>=minWidth&&span.width()>best.width())best=span;
    if(best.isValid())return best;
    // Feather is optional; when it alone prevents fit, prefer hard geometry.
    const auto physical=screenRect(bounds);
    const double scale=physical.width()/bounds.width();
    return uiLocalRect(fitCutoutRow(physical,uiCutoutObstacles(physical,false),minWidth*scale));
}

RectF GlesPainter::fitUiControl(const RectF& bounds,double minWidth,double minHeight) const
{
    if(!uiCutoutTransformValid()||!bounds.isValid())return bounds;
    const auto physical=screenRect(bounds);
    const auto obstacles=uiCutoutObstacles(physical,false);
    if(obstacles.empty())return bounds;
    const double sx=physical.width()/bounds.width(),sy=physical.height()/bounds.height();
    if(bounds.height()>=minHeight) {
        const auto fitted=fitCutoutRow(physical,obstacles,minWidth*sx);
        if(fitted.isValid())return uiLocalRect(fitted);
    }
    // Vertical allocation is only a fallback inside the same cell,
    // never into neighboring controls.
    if(bounds.width()>=minWidth) {
        const RectF transposed(physical.top(),physical.left(),physical.height(),physical.width());
        std::vector<RectF> exchanged;
        for(const auto& cut:obstacles)exchanged.emplace_back(cut.top(),cut.left(),cut.height(),cut.width());
        const auto fit=fitCutoutRow(transposed,exchanged,minHeight*sy);
        if(fit.isValid())return uiLocalRect(RectF(fit.top(),fit.left(),fit.height(),fit.width()));
    }
    return {};
}

std::vector<RectF> GlesPainter::hardUiObstacles(const RectF& row) const
{
    if(!uiCutoutTransformValid()||!row.isValid())return {};
    auto obstacles=uiCutoutObstacles(screenRect(row),false);
    for(auto& obstacle:obstacles)obstacle=uiLocalRect(obstacle);
    return obstacles;
}

std::vector<RectF> GlesPainter::fitUiControls(const std::vector<RectF>& preferred,const RectF& row,double minWidth) const
{
    if(!uiCutoutTransformValid()||!row.isValid())return preferred;
    const auto physical=screenRect(row);
    const auto obstacles=uiCutoutObstacles(physical,false);
    if(obstacles.empty())return preferred;
    const double sx=physical.width()/row.width();
    std::vector<CutoutRowControl> controls;
    for(const auto& item:preferred)controls.push_back({screenRect(item),std::min(minWidth,item.width())*sx});
    auto plan=flowCutoutRow(physical,controls,obstacles,sx*2.);
    if(std::any_of(plan.overflow.begin(),plan.overflow.end(),[&](size_t i){return controls[i].preferred.isValid();})){
        auto packed=packCutoutRow(physical,controls,obstacles,sx);
        if(!packed.empty())plan.slots=std::move(packed);
    }
    for(auto& slot:plan.slots)slot=uiLocalRect(slot);
    return plan.slots;
}

GlesPainter::Vertex GlesPainter::screenVertex(const PointF& point, float u, float v) const
{
    return { static_cast<float>(2. * point.x() / m_width - 1.), static_cast<float>(1. - 2. * point.y() / m_height), u, v };
}

GlesPainter::Vertex GlesPainter::vertex(const PointF& point, float u, float v) const
{
    return screenVertex(screenPoint(point), u, v);
}

void GlesPainter::draw(GLenum topology, std::span<const Vertex> vertices, const Color& color, GLuint textureId, float mode, bool preserveColor)
{
    if (vertices.size() < 3) {
        return;
    }
    if (m_batch.size() >= 8192 || (textureId && m_batchTexture && textureId != m_batchTexture)) {
        flush();
    }
    if (textureId) {
        m_batchTexture = textureId;
    }
    const auto ink = !m_literalColors && !preserveColor && (mode <= 1 || mode >= 4)
        ? resolveUiColor(color,m_uiPalette) : color;
    const std::array<GLubyte, 4> tint { static_cast<GLubyte>(ink.red()), static_cast<GLubyte>(ink.green()),
                                     static_cast<GLubyte>(ink.blue()), static_cast<GLubyte>(ink.alpha() * m_state.opacity) };
    auto append = [&](Vertex value) {
        value.color = tint;
        value.mode = static_cast<GLfloat>(mode);
        m_batch.push_back(value);
    };
    for (size_t end = 2; end < vertices.size(); ++end) {
        if (topology == GL_TRIANGLE_FAN) {
            append(vertices[0]);
            append(vertices[end - 1]);
        } else {
            // Alternate the first two vertices to retain the strip's front-facing winding in the stencil pass.
            const size_t flip = (end - 2) & 1;
            append(vertices[end - 2 + flip]);
            append(vertices[end - 1 - flip]);
        }
        append(vertices[end]);
    }
}

void GlesPainter::flush()
{
    if (m_batch.empty()) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, m_batchTexture);
    glBufferData(GL_ARRAY_BUFFER, m_batch.size() * sizeof(Vertex), m_batch.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_batch.size()));
    m_batch.clear();
    m_batchTexture = 0;
}

bool GlesPainter::endTarget(bool)
{
    flush();
    m_active = false;
    return true;
}

void GlesPainter::drawPageTexture(const RectF& bounds, GLuint texture, const RectF& uv)
{
    blit(bounds, Color::WHITE, texture, 2, uv);
}

void GlesPainter::drawTintedPixmap(const RectF& bounds,const Pixmap& pixmap,const Color& color,const RectF& uv)
{
    if(!bounds.isValid() || pixmap.isNull())return;
    const auto textureId=pixmapTexture(pixmap);
    if(textureId)blit(bounds,color,textureId,1,uv);
}

void GlesPainter::drawPanelTexture(const RectF& bounds, GLuint texture, double blur, double cornerRadius)
{
    if (!bounds.isValid() || !texture) return;
    const int mode = blur > 0. ? 3 : 2;
    if (blur > 0.) {
        flush();
        glUniform2f(m_blurStep, blur / bounds.width(), blur / bounds.height());
    }
    // A captured RGB/RGBX framebuffer includes the backdrop in its outside
    // corners. Never composite the enclosing quad for a floating window.
    // Use the same convex contour as live chrome, with texture coordinates
    // interpolated over the original image, including during the blur.
    const auto contour = windowTheme::roundedContour(bounds, cornerRadius);
    std::vector<Vertex> vertices;
    vertices.reserve(contour.size);
    for (size_t i = 0; i < contour.size; ++i) {
        const auto point = contour.points[i];
        vertices.push_back(vertex(point, float((point.x() - bounds.left()) / bounds.width()),
                                  float(1. - (point.y() - bounds.top()) / bounds.height())));
    }
    draw(GL_TRIANGLE_FAN, vertices, Color::WHITE, texture, mode);
    if (blur > 0.) flush();
}

void GlesPainter::blit(const RectF& rect, const Color& color, GLuint textureId, int mode, const RectF& uv)
{
    const std::array vertices { vertex(rect.topLeft(), uv.left(), uv.top()), vertex(rect.topRight(), uv.right(), uv.top()),
                                vertex(rect.bottomLeft(), uv.left(), uv.bottom()), vertex(rect.bottomRight(), uv.right(), uv.bottom()) };
    draw(GL_TRIANGLE_STRIP, vertices, color, textureId, mode);
}

void GlesPainter::fillSemanticRect(const RectF& rect, const Color& color)
{
    if (!rect.isValid()) return;
    const std::array vertices { vertex(rect.topLeft()), vertex(rect.topRight()),
                                vertex(rect.bottomLeft()), vertex(rect.bottomRight()) };
    draw(GL_TRIANGLE_STRIP,vertices,color,0,0,true);
}

void GlesPainter::screenQuad(const RectF& rect, const Color& color)
{
    const std::array vertices { screenVertex(rect.topLeft()), screenVertex(rect.topRight()),
                                screenVertex(rect.bottomLeft()), screenVertex(rect.bottomRight()) };
    draw(GL_TRIANGLE_STRIP, vertices, color);
}

void GlesPainter::fill(const std::vector<Polygon>& contours, const RectF& bounds, bool winding)
{
    if (!bounds.isValid() || brush().style() == BrushStyle::NoBrush) {
        return;
    }
    const RectF pixels = screenRect(bounds);
    const RectF affected = m_state.clipping && m_state.clipDefined ? pixels.intersected(m_state.clip) : pixels;
    if (!affected.isValid()) {
        return;
    }

    auto drawContour = [&](const Polygon& polygon) {
        std::vector<Vertex> vertices;
        vertices.reserve(polygon.size());
        for (const PointF& point : polygon) {
            vertices.push_back(vertex(point));
        }
        draw(GL_TRIANGLE_FAN, vertices, brush().color());
    };
    // A convex contour needs no stencil pass. Test each edge for short contours so a
    // self-intersecting polygon cannot accidentally pass as a convex fan.
    if (contours.size() == 1 && contours.front().size() >= 3 && contours.front().size() <= 12) {
        const auto& polygon = contours.front();
        bool positive = false, negative = false;
        for (size_t edge = 0; edge < polygon.size() && !(positive && negative); ++edge) {
            const PointF start = polygon[edge];
            const PointF delta = polygon[(edge + 1) % polygon.size()] - start;
            for (const PointF& point : polygon) {
                const PointF direction = point - start;
                const double cross = delta.x() * direction.y() - delta.y() * direction.x();
                positive |= cross > 0.;
                negative |= cross < 0.;
            }
        }
        if (positive != negative) {
            drawContour(polygon);
            return;
        }
    }
    flush();
    setScissor(affected);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(fillBits);
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    if (m_state.clipping && (!m_state.mask.empty() || !m_state.roundedClip.empty())) {
        glStencilFunc(GL_EQUAL, clipBit, clipBit);
    } else {
        glStencilFunc(GL_ALWAYS, 0, 0);
    }
    if (winding) {
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
    } else {
        glStencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
    }
    for (const auto& polygon : contours) {
        if (polygon.size() < 3) {
            continue;
        }
        drawContour(polygon);
    }

    flush();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glStencilMask(0);
    glStencilFunc(GL_NOTEQUAL, 0, fillBits);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    blit(bounds, brush().color(), 0, 0);
    flush();
    applyScissor();
    enableStencilClip();
}

void GlesPainter::circle(const PointF& center, double radius, const Color& color)
{
    const auto origin=screenPoint(center);
    const auto px=screenPoint(center+PointF(radius,0.))-origin;
    const auto py=screenPoint(center+PointF(0.,radius))-origin;
    const double screenRadius=std::hypot(px.x(),px.y())+std::hypot(py.x(),py.y());
    const size_t segments=static_cast<size_t>(std::clamp(std::ceil(std::numbers::pi*std::sqrt(std::max(0.,screenRadius)/.4)),12.,128.));
    std::array<Vertex,130> vertices;
    vertices[0]=vertex(center);
    for(size_t i=0;i<=segments;++i){
        const double angle=2.*std::numbers::pi*i/segments;
        vertices[i+1]=vertex(center+PointF(std::cos(angle)*radius,std::sin(angle)*radius));
    }
    draw(GL_TRIANGLE_FAN, std::span<const Vertex>(vertices.data(), segments+2), color);
}

void GlesPainter::strokeSegment(const PointF& from, const PointF& to, double halfWidth, bool cap)
{
    const double length = std::hypot(to.x() - from.x(), to.y() - from.y());
    if (length <= 0.) {
        return;
    }
    const PointF tangential = (to - from) * (halfWidth / length);
    const PointF normal(-tangential.y(), tangential.x());
    PointF start = from;
    PointF end = to;
    if (cap && pen().capStyle() == PenCapStyle::SquareCap) {
        start -= tangential;
        end += tangential;
    }
    // One coverage rule for staff lines, stems, diagonals and hairpins.
    // Keep ordinary multi-segment joins in the vector path; the page raster
    // target antialiases the whole shape, including its interior and ends.
    if (cap) {
        auto a = screenPoint(start + normal), b = screenPoint(start - normal);
        auto c = screenPoint(end + normal), d = screenPoint(end - normal);
        const auto tangent = c - a;
        const double lengthPixels = std::hypot(tangent.x(),tangent.y());
        if (lengthPixels > 1e-8) {
            auto n = PointF(-tangent.y()/lengthPixels,tangent.x()/lengthPixels);
            auto edge = a-b;
            double widthPixels = edge.x()*n.x()+edge.y()*n.y();
            if (widthPixels < 0.) { n=n*(-1.); widthPixels=-widthPixels; }
            if (widthPixels > 1e-8) {
                const bool round=pen().capStyle()==PenCapStyle::RoundCap;
                // For non-uniform transforms a round cap is elliptical.
                // Keep the original vector geometry for that exceptional case.
                const auto along=screenPoint(from+tangential)-screenPoint(from);
                const bool uniform=!round || (std::abs(std::hypot(along.x(),along.y())-widthPixels*.5)<.01
                        && std::abs(edge.x()*tangent.x()+edge.y()*tangent.y())<.01*lengthPixels);
                if(uniform) {
                    // A faint hairline at distant zoom, without snapping.
                    const double expand=std::max(0.,.32-widthPixels)*.5;
                    a+=n*expand; c+=n*expand; b-=n*expand; d-=n*expand;
                    widthPixels+=2.*expand;
                    const double footprint=scoreRaster::pixelFootprint(n.x(),n.y());
                    const auto fringe=n*(footprint*.5);
                    const float inside=float(widthPixels/footprint+.5);
                    const std::array strip{
                        screenVertex(a+fringe,-.5f,inside), screenVertex(b-fringe,inside,-.5f),
                        screenVertex(c+fringe,-.5f,inside), screenVertex(d-fringe,inside,-.5f)};
                    draw(GL_TRIANGLE_STRIP,strip,pen().color(),0,4);
                    if(round) {
                        // Antialias the two half-discs, disjoint from the
                        // central strip, including thin dotted/frame lines.
                        const auto t=tangent*(1./lengthPixels);
                        const double radius=widthPixels*.5, extent=radius+.75;
                        const auto halfDisc=[&](const PointF& center,double sign){
                            const auto v=n*extent, u=t*(sign*extent);
                            const std::array half{
                                screenVertex(center+v,0.f,float(extent)),screenVertex(center-v,0.f,float(-extent)),
                                screenVertex(center+v+u,float(extent),float(extent)),screenVertex(center-v+u,float(extent),float(-extent))};
                            draw(GL_TRIANGLE_STRIP,half,pen().color(),0,float(5.+radius));
                        };
                        halfDisc((a+b)*.5,-1.);
                        halfDisc((c+d)*.5,1.);
                    }
                    return;
                }

            }
        }
    }
    const std::array vertices { vertex(start + normal), vertex(start - normal), vertex(end + normal), vertex(end - normal) };
    draw(GL_TRIANGLE_STRIP, vertices, pen().color());
    if (cap && pen().capStyle() == PenCapStyle::RoundCap) {
        circle(start, halfWidth, pen().color());
        circle(end, halfWidth, pen().color());
    }
}

void GlesPainter::stroke(const Polygon& polygon)
{
    if (pen().style() == PenStyle::NoPen || polygon.size() < 2) {
        return;
    }
    const double scale = std::max(.00001, std::hypot(transform().m11(), transform().m12()));
    const double width = pen().widthF() > 0. ? pen().widthF() : 1. / scale;
    auto pattern = pen().dashPattern();
    std::erase_if(pattern, [](double length) { return !std::isfinite(length) || length <= 0.; });
    size_t dash = 0;
    double remaining = pattern.empty() ? 0. : std::max(.5, pattern.front() * width);
    for (size_t i = 1; i < polygon.size(); ++i) {
        const PointF& start = polygon[i - 1];
        const PointF& end = polygon[i];
        if (pattern.empty()) {
            strokeSegment(start, end, width / 2., polygon.size() == 2);
            if (pen().joinStyle() == PenJoinStyle::RoundJoin && i + 1 < polygon.size()) {
                circle(end, width / 2., pen().color());
            }
            continue;
        }
        const auto delta = end - start;
        const double length = std::hypot(delta.x(), delta.y());
        for (double offset = 0.; offset < length;) {
            const double advance = std::min(remaining, length - offset);
            if (dash % 2 == 0) {
                strokeSegment(start + delta * (offset / length), start + delta * ((offset + advance) / length), width / 2., true);
            }
            offset += advance;
            remaining -= advance;
            if (remaining <= 1e-6) {
                dash = (dash + 1) % pattern.size();
                remaining = std::max(.5, pattern[dash] * width);
            }
        }
    }
}

void GlesPainter::drawPath(const PainterPath& path)
{
    std::vector<Polygon> contours;
    for (size_t i = 0; i < path.elementCount(); ++i) {
        const auto element = path.elementAt(i);
        if (element.isMoveTo() || contours.empty()) {
            contours.push_back({ PointF(element.x, element.y) });
        } else if (element.isLineTo()) {
            contours.back().emplace_back(element.x, element.y);
        } else if (element.isCurveTo() && i + 2 < path.elementCount()) {
            auto& points = contours.back();
            const PointF start = points.back();
            const PointF first = element;
            const PointF second = path.elementAt(++i);
            const PointF end = path.elementAt(++i);
            scoreRaster::flattenCubic(start, first, second, end,
                [&](const PointF& point){ return screenPoint(point); },
                [&](const PointF& point){ points.push_back(point); });
        }
    }
    fill(contours, path.boundingRect(), path.fillRule() == PainterPath::FillRule::WindingFill);
    for (const auto& contour : contours) {
        stroke(contour);
    }
}

void GlesPainter::drawPolygon(const PointF* points, size_t count, PolygonMode mode)
{
    if (count < 2) {
        return;
    }
    if (mode == PolygonMode::Polyline) {
        stroke(Polygon(points, points + count));
        return;
    }
    if (mode == PolygonMode::Convex) {
        if (brush().style() != BrushStyle::NoBrush) {
            // Shared rounded controls (up to 36 points) and ordinary convex
            // fills stay on the stack; retain the general path for larger shapes.
            std::array<Vertex, 64> local;
            if (count <= local.size()) {
                for (size_t i = 0; i < count; ++i) local[i] = vertex(points[i]);
                draw(GL_TRIANGLE_FAN, std::span<const Vertex>(local.data(), count), brush().color());
            } else {
                std::vector<Vertex> vertices;
                vertices.reserve(count);
                for (size_t i = 0; i < count; ++i) vertices.push_back(vertex(points[i]));
                draw(GL_TRIANGLE_FAN, vertices, brush().color());
            }
        }
        // NoPen fills dominate UI chrome. Don't allocate and copy an outline
        // only for stroke() to discard it immediately.
        if (pen().style() != PenStyle::NoPen) {
            Polygon outline(points, points + count);
            outline.push_back(points[0]);
            stroke(outline);
        }
        return;
    }
    PainterPath path;
    path.setFillRule(mode == PolygonMode::Winding ? PainterPath::FillRule::WindingFill : PainterPath::FillRule::OddEvenFill);
    path.moveTo(points[0]);
    for (size_t i = 1; i < count; ++i) {
        path.lineTo(points[i]);
    }
    path.closeSubpath();
    drawPath(path);
}

GLuint GlesPainter::texture(const ByteArray& key, const uint8_t* pixels, int width, int height, GLenum format)
{
    const auto found = m_textures.find(key.constData());
    if (found != m_textures.end()) {
        return found->second.id;
    }
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, pixels);
    m_textures.emplace(key.constData(), Texture { id, key });
    return id;
}

GlesPainter::GlyphTexture GlesPainter::glyphTexture(const GlyphBitmap& glyph, int level)
{
    const auto* key = glyph.alpha.constData();
    if (const auto found = m_glyphTextures[level].find(key); found != m_glyphTextures[level].end()) {
        return found->second;
    }
    constexpr size_t maxPages = 4;
    const int size = std::min(1024, m_textureLimit);
    // Filter individual masks before packing. Whole-atlas mipmaps would
    // bleed adjacent glyphs into small noteheads, text and icons.
    const int step = 1 << level;
    const int w = int(glyph.width), h = int(glyph.height);
    const int width = (w + step - 1) / step;
    const int height = (h + step - 1) / step;
    if (width + 2 < size && height + 2 < size) {
        auto fits = [&](AtlasPage& atlas) {
            if (atlas.x + width + 1 >= size) {
                atlas.x = 1;
                atlas.y += atlas.rowHeight;
                atlas.rowHeight = 0;
            }
            return atlas.y + height + 1 < size;
        };
        if ((m_atlases.empty() || !fits(m_atlases.back())) && m_atlases.size() < maxPages) {
            AtlasPage page;
            glGenTextures(1, &page.id);
            glBindTexture(GL_TEXTURE_2D, page.id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            const std::vector<uint8_t> blank(static_cast<size_t>(size) * size);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, size, size, 0, GL_ALPHA, GL_UNSIGNED_BYTE, blank.data());
            m_atlases.push_back(page);
        }
        if (!m_atlases.empty() && fits(m_atlases.back())) {
            auto& atlas = m_atlases.back();
            glBindTexture(GL_TEXTURE_2D, atlas.id);
            std::vector<uint8_t> filtered;
            if (level) {
                filtered.resize(size_t(width) * height);
                for (int y = 0; y < height; ++y) {
                    const int top = y * h / height, bottom = (y + 1) * h / height;
                    for (int x = 0; x < width; ++x) {
                        const int left = x * w / width, right = (x + 1) * w / width;
                        unsigned sum = 0;
                        for (int j = top; j < bottom; ++j) {
                            for (int i = left; i < right; ++i) {
                                sum += key[j * w + i];
                            }
                        }
                        const unsigned count = (right - left) * (bottom - top);
                        filtered[y * width + x] = uint8_t((sum + count / 2) / count);
                    }
                }
            }
            glTexSubImage2D(GL_TEXTURE_2D, 0, atlas.x, atlas.y, width, height, GL_ALPHA, GL_UNSIGNED_BYTE,
                            level ? filtered.data() : key);
            const double pixel = 1. / size;
            const RectF uv(atlas.x * pixel, atlas.y * pixel, width * pixel, height * pixel);
            atlas.x += width + 2;
            atlas.rowHeight = std::max(atlas.rowHeight, height + 2);
            return m_glyphTextures[level].emplace(key, GlyphTexture { atlas.id, uv, glyph.alpha }).first->second;
        }
    }
    return { texture(glyph.alpha, key, w, h, GL_ALPHA), RectF(0, 0, 1, 1), {} };
}

void GlesPainter::text(const Font& font, const PointF& position, const std::u32string& value)
{
    if (!m_fonts) {
        return;
    }
    const auto glyphs = m_fonts->renderBitmaps(font, value);
    paintGlyphs(glyphs, position);
}

void GlesPainter::paintGlyphs(std::span<const GlyphBitmap> glyphs, const PointF& position)
{
    for (const GlyphBitmap& glyph : glyphs) {
        const RectF bounds = glyph.rect.translated(position);
        const auto pixels = screenRect(bounds);
        if (m_state.clipping && m_state.clipDefined && !m_state.clip.intersects(pixels)) {
            continue;
        }
        int level = 0;
        while (level + 1 < int(m_glyphTextures.size())
               && glyph.width >= pixels.width() * (2 << level)
               && glyph.height >= pixels.height() * (2 << level)) {
            ++level;
        }
        const auto texture = glyphTexture(glyph, level);
        blit(bounds, pen().color(), texture.id, 1, texture.uv);
    }
}

void GlesPainter::drawText(const PointF& point, const String& value)
{
    text(font(), point, value.toStdU32String());
}

void GlesPainter::drawText(const RectF& rect, int flags, const String& value)
{
    if (!m_fonts) {
        return;
    }
    const auto unicode = value.toStdU32String();
    UiTextLayout temporary;
    UiTextLayout* layout = &temporary;
    const auto prepare = [&](UiTextLayout& item) {
        item.advance = m_fonts->horizontalAdvance(font(), unicode);
        item.ascent = m_fonts->ascent(font());
        item.descent = m_fonts->descent(font());
        item.glyphs = m_fonts->renderBitmaps(font(), unicode);
    };
    if (font().family() == Font::FontFamily(u"Studio UI") && unicode.size() <= 128 && !unicode.empty()) {
        const Font& f = font();
        UiLayoutKey key { f.pointSizeF(), f.pixelSize(), int(f.type()), int(f.weight()), int(f.hinting()),
                          f.bold(), f.italic(), f.underline(), f.strike(), f.noFontMerging(),
                          Font::g_disableFontMerging, unicode };
        const auto found = m_uiTextLayouts.find(key);
        if (found != m_uiTextLayouts.end()) {
            layout = &found->second;
        } else if (m_uiTextLayouts.size() < 1024) {
            layout = &m_uiTextLayouts.try_emplace(std::move(key)).first->second;
            prepare(*layout);
        } else {
            prepare(temporary);
        }
    } else {
        prepare(temporary);
    }
    layout->used = m_textFrame;
    const double advance = layout->advance, ascent = layout->ascent;
    PointF baseline(rect.left(), rect.top() + ascent);
    if (flags & AlignHCenter) {
        baseline.setX(rect.center().x() - advance / 2.);
    } else if (flags & AlignRight) {
        baseline.setX(rect.right() - advance);
    }
    if (flags & AlignVCenter) {
        baseline.setY(rect.center().y() + (ascent - layout->descent) / 2.);
    } else if (flags & AlignBottom) {
        baseline.setY(rect.bottom() - layout->descent);
    }
    const auto& glyphs = layout->glyphs;
    const bool clip = !(flags & TextDontClip) && std::any_of(glyphs.begin(), glyphs.end(), [&](const GlyphBitmap& glyph) {
        return !rect.contains(glyph.rect.translated(baseline));
    });
    if (clip) {
        save();
        setClipRect(rect);
    }
    paintGlyphs(glyphs, baseline);
    if (clip) {
        restore();
    }
}

void GlesPainter::drawTextWorkaround(const Font& font, const PointF& position, const String& value)
{
    text(font, position, value.toStdU32String());
}

void GlesPainter::drawSymbol(const PointF& point, char32_t code)
{
    if (!m_fonts) {
        return;
    }
    text(font(), point, std::u32string(1, code));
}

GLuint GlesPainter::pixmapTexture(const Pixmap& pixmap)
{
    const auto bytes = pixmap.data();
    const auto cached = m_textures.find(bytes.constData());
    if (cached != m_textures.end()) {
        return cached->second.id;
    }
    const int limit = std::min(m_textureLimit, 4096);
    const auto raster = decodeRasterImage(bytes, limit);
    if (raster.rgba.empty()) {
        return 0;
    }
    return texture(bytes, raster.rgba.data(), raster.size.width(), raster.size.height(), GL_RGBA);
}

void GlesPainter::drawPixmap(const PointF& point, const Pixmap& pixmap)
{
    if (const GLuint id = pixmapTexture(pixmap)) {
        blit(RectF(point.x(), point.y(), pixmap.width(), pixmap.height()), Color::WHITE, id, 2);
    }
}

void GlesPainter::drawRoundedPixmap(const RectF& bounds,const Pixmap& pixmap,double radius)
{
    if(!bounds.isValid())return;
    if(const GLuint texture=pixmapTexture(pixmap)){
        const auto shape=windowTheme::roundedContour(bounds,radius);
        std::vector<Vertex> vertices;
        vertices.reserve(shape.size);
        for(size_t i=0;i<shape.size;++i){
            const auto point=shape.points[i];
            vertices.push_back(vertex(point,float((point.x()-bounds.left())/bounds.width()),
                                            float((point.y()-bounds.top())/bounds.height())));
        }
        draw(GL_TRIANGLE_FAN,vertices,Color::WHITE,texture,2);
    }
}

void GlesPainter::drawTiledPixmap(const RectF& rect, const Pixmap& pixmap, const PointF& offset)
{
    if (pixmap.width() <= 0 || pixmap.height() <= 0 || !rect.isValid()) {
        return;
    }
    const GLuint id = pixmapTexture(pixmap);
    if (!id) {
        return;
    }
    const double width = pixmap.width();
    const double height = pixmap.height();
    const double tileX = rect.x() - std::fmod(std::fmod(offset.x(), width) + width, width);
    const double tileY = rect.y() - std::fmod(std::fmod(offset.y(), height) + height, height);
    for (double y = tileY; y < rect.bottom(); y += height) {
        for (double x = tileX; x < rect.right(); x += width) {
            RectF visible = rect.intersected(RectF(x, y, width, height));
            const RectF uv((visible.x() - x) / width, (visible.y() - y) / height, visible.width() / width, visible.height() / height);
            blit(visible, Color::WHITE, id, 2, uv);
        }
    }
}

void GlesPainter::setClipRect(const RectF& rect)
{
    const RectF clip = screenRect(rect);
    const RectF intersection = m_state.clipping && m_state.clipDefined ? clip.intersected(m_state.clip) : clip;
    if (!m_state.clipping || !m_state.clipDefined || intersection != m_state.clip) {
        m_state.clip = intersection;
        m_state.clipping = true;
        m_state.clipDefined = true;
        // Nested text/row clips only shrink the scissor. The rounded stencil
        // remains valid and need not be regenerated for every label.
        if (m_state.mask.empty()) {
            // Neither plain clips nor rounded masks changed: a scissor update
            // alone is sufficient. No stencil reset or state churn.
            flush();
            applyScissor();
        } else {
            synchronizeClip();
        }
    }
}

void GlesPainter::setRoundedClipRect(const RectF& rect, double cornerRadius)
{
    if (!rect.isValid() || cornerRadius <= 0.) {
        setClipRect(rect);
        return;
    }
    const auto clip = screenRect(rect);
    m_state.clip = m_state.clipping && m_state.clipDefined ? clip.intersected(m_state.clip) : clip;
    const auto contour = windowTheme::roundedContour(rect, cornerRadius);
    std::vector<PointF> polygon;
    polygon.reserve(contour.size);
    for (size_t i = 0; i < contour.size; ++i) polygon.push_back(screenPoint(contour.points[i]));
    if (!m_state.roundedClip.empty())
        polygon = windowTheme::intersectContours(std::move(polygon), m_state.roundedClip);
    m_state.roundedClip = std::move(polygon);
    if (m_state.roundedClip.empty()) m_state.clip = {};
    m_state.clipping = m_state.clipDefined = true;
    synchronizeClip();
}

void GlesPainter::setMask(const RectF& background, const std::vector<RectF>& rectangles)
{
    m_state.mask.clear();
    const RectF clip = screenRect(background);
    m_state.clip = m_state.clipping && m_state.clipDefined ? clip.intersected(m_state.clip) : clip;
    m_state.clipDefined = true;
    for (const RectF& rect : rectangles) {
        m_state.mask.push_back(screenRect(rect));
    }
    m_state.clipping = true;
    synchronizeClip();
}

void GlesPainter::setClipping(bool enabled)
{
    if (m_state.clipping == enabled) {
        return;
    }
    m_state.clipping = enabled;
    if (!enabled) {
        m_state.clip = {};
        m_state.clipDefined = false;
        m_state.mask.clear();
        m_state.roundedClip.clear();
    }
    synchronizeClip();
}

void GlesPainter::restore()
{
    if (m_saved.empty()) {
        return;
    }
    const auto& previous = m_saved.back();
    const bool onlyScissorChanged = m_state.mask.empty() && previous.mask.empty()
                                   && m_state.roundedClip == previous.roundedClip
                                   && (m_state.roundedClip.empty() || m_state.clipping == previous.clipping);
    const bool clippingChanged = m_state.clipping != previous.clipping || m_state.clipDefined != previous.clipDefined
                                 || m_state.clip != previous.clip || m_state.mask != previous.mask
                                 || m_state.roundedClip != previous.roundedClip;
    m_state = std::move(m_saved.back());
    m_saved.pop_back();
    if (clippingChanged) {
        if (onlyScissorChanged) {
            flush();
            applyScissor();
        } else {
            synchronizeClip();
        }
    }
}

void GlesPainter::enableStencilClip()
{
    glStencilMask(0);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    if (m_state.clipping && (!m_state.mask.empty() || !m_state.roundedClip.empty())) {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_EQUAL, clipBit, clipBit);
    } else {
        glDisable(GL_STENCIL_TEST);
    }
}

void GlesPainter::setScissor(const RectF& rect) const
{
    const int x = static_cast<int>(std::clamp(std::floor(rect.left()), 0., static_cast<double>(m_width)));
    const int y = static_cast<int>(std::clamp(std::floor(rect.top()), 0., static_cast<double>(m_height)));
    const int right = static_cast<int>(std::clamp(std::ceil(rect.right()), static_cast<double>(x), static_cast<double>(m_width)));
    const int bottom = static_cast<int>(std::clamp(std::ceil(rect.bottom()), static_cast<double>(y), static_cast<double>(m_height)));
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, m_height - bottom, rect.isValid() ? right - x : 0, rect.isValid() ? bottom - y : 0);
}

void GlesPainter::applyScissor() const
{
    if (m_state.clipping && m_state.clipDefined) {
        setScissor(m_state.clip);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

void GlesPainter::synchronizeClip()
{
    flush();
    applyScissor();
    if (m_state.clipping && (!m_state.mask.empty() || !m_state.roundedClip.empty())) {
        glStencilMask(clipBit);
        glClearStencil(m_state.roundedClip.empty() ? clipBit : 0);
        glClear(GL_STENCIL_BUFFER_BIT);
        glEnable(GL_STENCIL_TEST);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        if (!m_state.roundedClip.empty()) {
            glStencilFunc(GL_ALWAYS, clipBit, 0xff);
            std::vector<Vertex> vertices;
            vertices.reserve(m_state.roundedClip.size());
            for (const auto& point : m_state.roundedClip) vertices.push_back(screenVertex(point));
            draw(GL_TRIANGLE_FAN, vertices, Color::WHITE);
            flush();
        }
        glStencilFunc(GL_ALWAYS, 0, 0xff);
        for (const RectF& mask : m_state.mask) screenQuad(mask, Color::WHITE);
        flush();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    enableStencilClip();
}
}
