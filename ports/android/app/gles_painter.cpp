// SPDX-License-Identifier: GPL-3.0-only
#include "gles_painter.h"
#include "gles_image_provider.h"
#include "ui_shape.h"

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
            if (sampleMode > 0.5 && sampleMode < 1.5) {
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
    const auto clear = interfaceColor(background, m_theme);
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

GlesPainter::Vertex GlesPainter::screenVertex(const PointF& point, float u, float v) const
{
    return { static_cast<float>(2. * point.x() / m_width - 1.), static_cast<float>(1. - 2. * point.y() / m_height), u, v };
}

GlesPainter::Vertex GlesPainter::vertex(const PointF& point, float u, float v) const
{
    return screenVertex(screenPoint(point), u, v);
}

void GlesPainter::draw(GLenum topology, std::span<const Vertex> vertices, const Color& color, GLuint textureId, int mode, bool preserveColor)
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
    auto ink = !preserveColor && mode <= 1 ? interfaceColor(color, m_theme) : color;
    // Recolor UI selection fills only. Score rendering resets the accent.
    if (!preserveColor && mode == 0 && m_accent != defaultAccent && m_theme != InterfaceTheme::HighContrast
        && (color == Color("#BCD9F3") || color == Color("#70AFEA") || color == Color("#99C6F1"))) {
        const Color accent(accentColors[m_accent]);
        const int base = m_theme == InterfaceTheme::Dark ? 18 : 255;
        ink = Color((accent.red() + base) / 2, (accent.green() + base) / 2, (accent.blue() + base) / 2, color.alpha());
    }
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
    constexpr size_t segments = 16;
    std::array<Vertex, segments + 2> vertices;
    vertices[0] = vertex(center);
    for (size_t i = 0; i <= segments; ++i) {
        const double angle = 2. * std::numbers::pi * i / segments;
        vertices[i + 1] = vertex(center + PointF(std::cos(angle) * radius, std::sin(angle) * radius));
    }
    draw(GL_TRIANGLE_FAN, vertices, color);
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
    // A subpixel staff line can miss every sample center in a single-sample
    // framebuffer. Integrate its width across pixel rows (columns for stems)
    // instead of rounding to a solid pixel. Keep the strips in the same batch.
    if (cap && pen().capStyle() != PenCapStyle::RoundCap && (from.y() == to.y() || from.x() == to.x())) {
        const auto a = screenPoint(start + normal);
        const auto b = screenPoint(start - normal);
        const auto c = screenPoint(end + normal);
        const bool horizontal = a.y() == c.y() && a.x() == b.x();
        const bool vertical = a.x() == c.x() && a.y() == b.y();
        const auto [low, high] = std::minmax({ horizontal ? a.y() : a.x(), horizontal ? b.y() : b.x() });
        if ((horizontal || vertical) && high > low && high - low <= 3.) {
            const auto at = [&](const PointF& p, double v) {
                return screenVertex(horizontal ? PointF(p.x(), v) : PointF(v, p.y()));
            };
            const double first = std::floor(low);
            for (int i = 0; i < 4 && first + i < high; ++i) {
                const double row = first + i;
                // Keep a faint hairline at overview zoom without snapping its position.
                const double overlap = std::min(high, row + 1.) - std::max(low, row);
                const double coverage = overlap * std::max(1., .32 / (high - low));
                auto ink = pen().color();
                ink.setAlpha(int(std::lround(ink.alpha() * coverage)));
                if (ink.alpha()) {
                    const std::array strip { at(a, row), at(a, row + 1.), at(c, row), at(c, row + 1.) };
                    draw(GL_TRIANGLE_STRIP, strip, ink);
                }
            }
            return;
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
            const double length = std::hypot(screenPoint(end).x() - screenPoint(start).x(), screenPoint(end).y() - screenPoint(start).y());
            const int segments = static_cast<int>(std::clamp(std::sqrt(length) * 2., 12., 64.));
            for (int step = 1; step <= segments; ++step) {
                const double t = static_cast<double>(step) / segments;
                const double s = 1. - t;
                points.push_back(start * (s * s * s) + first * (3. * s * s * t) + second * (3. * s * t * t) + end * (t * t * t));
            }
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
            std::vector<Vertex> vertices;
            vertices.reserve(count);
            for (size_t i = 0; i < count; ++i) {
                vertices.push_back(vertex(points[i]));
            }
            draw(GL_TRIANGLE_FAN, vertices, brush().color());
        }
        Polygon outline(points, points + count);
        outline.push_back(points[0]);
        stroke(outline);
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
    const double advance = m_fonts->horizontalAdvance(font(), unicode);
    const double ascent = m_fonts->ascent(font());
    PointF baseline(rect.left(), rect.top() + ascent);
    if (flags & AlignHCenter) {
        baseline.setX(rect.center().x() - advance / 2.);
    } else if (flags & AlignRight) {
        baseline.setX(rect.right() - advance);
    }
    if (flags & AlignVCenter) {
        baseline.setY(rect.center().y() + (ascent - m_fonts->descent(font())) / 2.);
    } else if (flags & AlignBottom) {
        baseline.setY(rect.bottom() - m_fonts->descent(font()));
    }
    const auto glyphs = m_fonts->renderBitmaps(font(), unicode);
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
        if (!m_state.roundedClip.empty() && m_state.mask.empty()) {
            flush();
            applyScissor();
            enableStencilClip();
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
    const bool onlyScissorChanged = m_state.clipping && previous.clipping && m_state.clipDefined && previous.clipDefined
                                   && m_state.mask.empty() && previous.mask.empty() && !m_state.roundedClip.empty()
                                   && m_state.roundedClip == previous.roundedClip;
    const bool clippingChanged = m_state.clipping != previous.clipping || m_state.clipDefined != previous.clipDefined
                                 || m_state.clip != previous.clip || m_state.mask != previous.mask
                                 || m_state.roundedClip != previous.roundedClip;
    m_state = std::move(m_saved.back());
    m_saved.pop_back();
    if (clippingChanged) {
        if (onlyScissorChanged) {
            flush();
            applyScissor();
            enableStencilClip();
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
