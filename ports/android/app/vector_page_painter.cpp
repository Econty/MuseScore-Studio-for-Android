// SPDX-License-Identifier: GPL-3.0-only
#include "page_export.h"

#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

#include "draw/internal/ifontsengine.h"
#include "draw/painter.h"
#include "global/modularity/ioc.h"
#include "score_session.h"

namespace muse::android {
namespace {
using namespace draw;

std::ostringstream vectorText()
{
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result << std::fixed << std::setprecision(4);
    return result;
}

void point(std::ostream& out, const PointF& pos)
{
    out << pos.x() << ' ' << pos.y() << ' ';
}

void pathCommands(std::ostream& out, const PainterPath& path, bool svg)
{
    for (size_t i = 0; i < path.elementCount(); ++i) {
        const auto entry = path.elementAt(i);
        if (entry.isCurveTo()) {
            if (svg) { out << 'C'; }
            point(out, entry);
            point(out, path.elementAt(++i));
            point(out, path.elementAt(++i));
            if (!svg) { out << "c "; }
        } else {
            const bool move = entry.isMoveTo();
            if (svg) { out << (move ? 'M' : 'L'); }
            point(out, entry);
            if (!svg) { out << (move ? "m " : "l "); }
        }
    }
}

void color(std::ostream& out, const Color& value, bool svg, bool grayscale = false)
{
    const auto gray = grayscaleValue(value.red(), value.green(), value.blue());
    const unsigned r = grayscale ? gray : value.red(), g = grayscale ? gray : value.green(), b = grayscale ? gray : value.blue();
    if (svg) out << "rgb(" << r << ',' << g << ',' << b << ')';
    else out << r / 255. << ' ' << g / 255. << ' ' << b / 255.;
}

const char* svgCap(PenCapStyle cap)
{
    switch (cap) {
    case PenCapStyle::RoundCap: return "round";
    case PenCapStyle::SquareCap: return "square";
    default: return "butt";
    }
}

const char* svgJoin(PenJoinStyle join)
{
    switch (join) {
    case PenJoinStyle::RoundJoin: return "round";
    case PenJoinStyle::BevelJoin: return "bevel";
    default: return "miter";
    }
}

int pdfCap(PenCapStyle cap)
{
    switch (cap) {
    case PenCapStyle::RoundCap: return 1;
    case PenCapStyle::SquareCap: return 2;
    default: return 0;
    }
}

int pdfJoin(PenJoinStyle join)
{
    switch (join) {
    case PenJoinStyle::RoundJoin: return 1;
    case PenJoinStyle::BevelJoin: return 2;
    default: return 0;
    }
}

std::string_view imageMime(const ByteArray& image)
{
    const std::string_view bytes(image.constChar(), image.size());
    if (bytes.starts_with("\x89PNG\r\n\x1a\n")) { return "image/png"; }
    if (bytes.starts_with("\xff\xd8\xff")) { return "image/jpeg"; }
    if (bytes.starts_with("GIF8")) { return "image/gif"; }
    if (bytes.size() >= 12 && bytes.starts_with("RIFF") && bytes.substr(8, 4) == "WEBP") { return "image/webp"; }
    return {};
}

void base64(std::ostream& out, const ByteArray& bytes)
{
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const bool second = i + 1 < bytes.size(), third = i + 2 < bytes.size();
        const unsigned a = bytes[i], b = second ? bytes[i + 1] : 0, c = third ? bytes[i + 2] : 0;
        out << alphabet[a >> 2] << alphabet[((a & 3) << 4) | (b >> 4)]
            << (second ? alphabet[((b & 15) << 2) | (c >> 6)] : '=') << (third ? alphabet[c & 63] : '=');
    }
}

class VectorPagePainter final : public IPaintProvider
{
public:
    explicit VectorPagePainter(bool svg, bool grayscale = false)
        : m_svg(svg), m_grayscale(grayscale), m_fonts(modularity::globalIoc()->resolve<IFontsEngine>("android")), m_body(vectorText()), m_defs(vectorText())
    {
    }

    bool isActive() const override { return m_active; }
    void beginTarget(const std::string&) override { m_active = true; }
    void beforeEndTargetHook(Painter*) override {}
    bool endTarget(bool) override { m_active = false; return true; }
    void beginObject(const std::string&) override {}
    void endObject() override {}

    void setAntialiasing(bool) override {}
    void setCompositionMode(CompositionMode mode) override { m_state.composition = mode; }
    void setWindow(const RectF& rect) override { m_state.window = rect; }
    void setViewport(const RectF& rect) override { m_state.viewport = rect; }
    void setFont(const Font& value) override { m_state.font = value; }
    const Font& font() const override { return m_state.font; }
    void setPen(const Pen& value) override { m_state.pen = value; }
    void setNoPen() override { m_state.pen.setStyle(PenStyle::NoPen); }
    const Pen& pen() const override { return m_state.pen; }
    void setBrush(const Brush& value) override { m_state.brush = value; }
    const Brush& brush() const override { return m_state.brush; }
    void save() override { m_saved.push_back(m_state); }
    void restore() override
    {
        if (!m_saved.empty()) {
            m_state = std::move(m_saved.back());
            m_saved.pop_back();
        }
    }
    double deviceLogicalDpi() const override { return DPI; }
    void setTransform(const Transform& value) override { m_state.transform = value; }
    const Transform& transform() const override { return m_state.transform; }
    bool hasClipping() const override { return m_state.clipping; }

    void setClipRect(const RectF& rect) override
    {
        const auto mapped = matrix().map(rect);
        m_state.clip = m_state.clipping && m_state.clipDefined ? m_state.clip.intersected(mapped) : mapped;
        m_state.clipDefined = true;
        m_state.clipping = true;
        updateClip();
    }

    void setMask(const RectF& background, const std::vector<RectF>& rectangles) override
    {
        const auto map = matrix();
        setClipRect(background);
        m_state.mask.clear();
        m_state.mask.push_back(m_state.clip);
        for (const auto& rect : rectangles) {
            m_state.mask.push_back(map.map(rect));
        }
        updateClip();
    }

    void setClipping(bool enable) override
    {
        m_state.clipping = enable;
        if (!enable) {
            m_state.clipDefined = false;
            m_state.mask.clear();
        }
    }

    void drawPath(const PainterPath& path) override
    {
        emitPath(path, matrix(), pen(), brush());
    }

    void drawPolygon(const PointF* points, size_t count, PolygonMode mode) override
    {
        if (!count) {
            return;
        }
        PainterPath path;
        path.moveTo(points[0]);
        for (size_t i = 1; i < count; ++i) {
            path.lineTo(points[i]);
        }
        if (mode != PolygonMode::Polyline) {
            path.closeSubpath();
            if (mode != PolygonMode::OddEven) {
                path.setFillRule(PainterPath::FillRule::WindingFill);
            }
        }
        emitPath(path, matrix(), pen(), mode == PolygonMode::Polyline ? Brush(BrushStyle::NoBrush) : brush());
    }

    void drawText(const PointF& position, const String& text) override
    {
        writeText(font(), position, text.toStdU32String());
    }

    void drawText(const RectF& rect, int flags, const String& text) override
    {
        const auto unicode = text.toStdU32String();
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
        if (flags & TextDontClip) {
            writeText(font(), baseline, unicode);
            return;
        }
        save();
        setClipRect(rect);
        writeText(font(), baseline, unicode);
        restore();
    }

    void drawTextWorkaround(const Font& f, const PointF& pos, const String& text) override
    {
        writeText(f, pos, text.toStdU32String());
    }

    void drawSymbol(const PointF& pos, char32_t code) override { writeText(font(), pos, std::u32string(1, code)); }

    void drawPixmap(const PointF& pos, const Pixmap& image) override
    {
        if (image.isNull()) {
            return;
        }
        if (!m_svg) {
            m_raster = true;
            return;
        }
        beginSvgGroup();
        writeImage(m_body, pos, image);
        m_body << "</g>\n";
        endSvgClip();
    }

    void drawTiledPixmap(const RectF& rect, const Pixmap& image, const PointF& offset) override
    {
        if (!rect.isValid() || image.isNull() || image.width() <= 0 || image.height() <= 0) {
            return;
        }
        if (!m_svg) {
            m_raster = true;
            return;
        }
        const auto id = ++m_id;
        m_defs << "<pattern id=\"tile" << id << "\" patternUnits=\"userSpaceOnUse\" x=\"" << rect.x() - offset.x()
               << "\" y=\"" << rect.y() - offset.y() << "\" width=\"" << image.width() << "\" height=\"" << image.height() << "\">";
        writeImage(m_defs, {}, image);
        m_defs << "</pattern>\n";
        beginSvgGroup();
        m_body << "<rect x=\"" << rect.x() << "\" y=\"" << rect.y() << "\" width=\"" << rect.width()
               << "\" height=\"" << rect.height() << "\" fill=\"url(#tile" << id << ")\"/></g>\n";
        endSvgClip();
    }

    ByteArray svg(const SizeF& paper, bool transparent) const
    {
        auto document = vectorText();
        document << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                 << "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" version=\"1.1\""
                 << " width=\"" << paper.width() / DPI << "in\" height=\"" << paper.height() / DPI << "in\" viewBox=\"0 0 "
                 << paper.width() << ' ' << paper.height() << "\" overflow=\"hidden\">\n<defs>" << m_defs.str() << "</defs>\n";
        if (!transparent) {
            document << "<rect width=\"100%\" height=\"100%\" fill=\"white\"/>\n";
        }
        document << m_body.str() << "</svg>\n";
        const auto bytes = document.str();
        return ByteArray(bytes.data(), bytes.size());
    }

    PdfPage pdf() { return { m_body.str(), std::move(m_opacities), m_raster }; }

private:
    struct State {
        Font font;
        Pen pen;
        Brush brush = BrushStyle::NoBrush;
        Transform transform;
        RectF window;
        RectF viewport;
        RectF clip;
        std::vector<RectF> mask;
        size_t svgClip = 0;
        bool clipping = false;
        bool clipDefined = false;
        CompositionMode composition = CompositionMode::SourceOver;
    };

    Transform matrix() const
    {
        const auto& window = m_state.window;
        const auto& viewport = m_state.viewport;
        if (!window.isValid() || !viewport.isValid()) {
            return m_state.transform;
        }
        const double sx = viewport.width() / window.width(), sy = viewport.height() / window.height();
        const auto& t = m_state.transform;
        return Transform(t.m11() * sx, t.m12() * sy, t.m21() * sx, t.m22() * sy,
                         viewport.x() + (t.dx() - window.x()) * sx, viewport.y() + (t.dy() - window.y()) * sy);
    }

    static void writeMatrix(std::ostream& out, const Transform& t)
    {
        out << t.m11() << ' ' << t.m12() << ' ' << t.m21() << ' ' << t.m22() << ' ' << t.dx() << ' ' << t.dy();
    }

    void updateClip()
    {
        if (!m_svg) {
            return;
        }
        m_state.svgClip = ++m_id;
        m_defs << "<clipPath id=\"clip" << m_id << "\">";
        if (m_state.clip.isValid()) {
            const auto& clip = m_state.clip;
            m_defs << "<rect x=\"" << clip.x() << "\" y=\"" << clip.y()
                   << "\" width=\"" << clip.width() << "\" height=\"" << clip.height() << "\"/>";
        }
        m_defs << "</clipPath>\n";
        if (!m_state.mask.empty()) {
            m_defs << "<clipPath id=\"mask" << m_id << "\"><path clip-rule=\"evenodd\" d=\"";
            for (const auto& rect : m_state.mask) {
                PainterPath outline;
                outline.addRect(rect);
                pathCommands(m_defs, outline, true);
            }
            m_defs << "\"/></clipPath>\n";
        }
    }

    bool useClip() const { return m_state.clipping && m_state.clipDefined; }
    bool useMask() const { return m_state.clipping && !m_state.mask.empty(); }

    void beginSvgClip()
    {
        if (useClip()) { m_body << "<g clip-path=\"url(#clip" << m_state.svgClip << ")\">"; }
        if (useMask()) { m_body << "<g clip-path=\"url(#mask" << m_state.svgClip << ")\">"; }
    }

    void endSvgClip()
    {
        if (useMask()) { m_body << "</g>"; }
        if (useClip()) { m_body << "</g>"; }
    }

    void beginSvgGroup()
    {
        beginSvgClip();
        m_body << "<g transform=\"matrix(";
        writeMatrix(m_body, matrix());
        m_body << ")\">";
    }

    void writeImage(std::ostream& out, const PointF& pos, const Pixmap& image)
    {
        const auto data = image.data();
        const auto mime = imageMime(data);
        if (mime.empty()) {
            return;
        }
        out << "<image x=\"" << pos.x() << "\" y=\"" << pos.y() << "\" width=\"" << image.width()
            << "\" height=\"" << image.height() << "\" preserveAspectRatio=\"none\" xlink:href=\"data:" << mime << ";base64,";
        base64(out, data);
        out << "\"/>";
    }

    void writeText(const Font& f, const PointF& position, const std::u32string& value)
    {
        const auto glyphs = m_fonts->renderOutlines(f, value);
        const auto current = matrix();
        for (const auto& glyph : glyphs) {
            auto mapping = current;
            const auto origin = position + glyph.position;
            mapping.translate(origin.x(), origin.y());
            mapping.scale(glyph.scale, glyph.scale);
            emitPath(glyph.path, mapping, Pen(PenStyle::NoPen), Brush(pen().color()));
        }
    }

    void emitPath(const PainterPath& path, const Transform& map, const Pen& line, const Brush& area)
    {
        const bool stroke = line.style() != PenStyle::NoPen && line.color().alpha() > 0;
        const bool fill = area.style() != BrushStyle::NoBrush && area.color().alpha() > 0;
        if (path.isEmpty() || (!stroke && !fill)) {
            return;
        }
        const bool evenOdd = path.fillRule() == PainterPath::FillRule::OddEvenFill;
        const double width = line.widthF() > 0 ? line.widthF() : 1.;
        if (m_svg) {
            beginSvgClip();
            m_body << "<path transform=\"matrix(";
            writeMatrix(m_body, map);
            m_body << ")\" d=\"";
            pathCommands(m_body, path, true);
            m_body << "\" fill=\"";
            if (fill) {
                color(m_body, area.color(), true);
                m_body << "\" fill-opacity=\"" << area.color().alpha() / 255. << "\" fill-rule=\"" << (evenOdd ? "evenodd" : "nonzero");
            } else {
                m_body << "none";
            }
            m_body << '"';
            if (stroke) {
                m_body << " stroke=\"";
                color(m_body, line.color(), true);
                m_body << "\" stroke-opacity=\"" << line.color().alpha() / 255. << "\" stroke-width=\"" << width
                       << "\" stroke-linecap=\"" << svgCap(line.capStyle()) << "\" stroke-linejoin=\"" << svgJoin(line.joinStyle()) << '"';
                const auto dash = line.dashPattern();
                if (!dash.empty()) {
                    m_body << " stroke-dasharray=\"";
                    for (const auto value : dash) { m_body << value * width << ' '; }
                    m_body << '"';
                }
            }
            if (m_state.composition == CompositionMode::HardLight) {
                m_body << " style=\"mix-blend-mode:hard-light\"";
            }
            m_body << "/>";
            endSvgClip();
            m_body << '\n';
            return;
        }

        m_body << "q ";
        const auto pdfRect = [&](const RectF& rect) {
            m_body << rect.x() << ' ' << rect.y() << ' ' << rect.width() << ' ' << rect.height() << " re ";
        };
        if (useClip()) {
            pdfRect(m_state.clip);
            m_body << "W n ";
        }
        if (useMask()) {
            for (const auto& rect : m_state.mask) { pdfRect(rect); }
            m_body << "W* n ";
        }
        writeMatrix(m_body, map);
        m_body << " cm ";
        if (stroke) {
            color(m_body, line.color(), false, m_grayscale);
            m_body << " RG " << width << " w " << pdfCap(line.capStyle()) << " J " << pdfJoin(line.joinStyle()) << " j ";
            const auto dash = line.dashPattern();
            if (!dash.empty()) {
                m_body << '[';
                for (const auto value : dash) { m_body << value * width << ' '; }
                m_body << "] 0 d ";
            }
        }
        if (fill) {
            color(m_body, area.color(), false, m_grayscale);
            m_body << " rg ";
        }
        const unsigned alpha = (static_cast<unsigned>(stroke ? line.color().alpha() : 255) << 8)
                               | static_cast<unsigned>(fill ? area.color().alpha() : 255);
        if (alpha != 65535) {
            m_opacities.insert(alpha);
            m_body << "/A" << alpha << " gs ";
        }
        pathCommands(m_body, path, false);
        if (fill && stroke) {
            m_body << (evenOdd ? "B* " : "B ");
        } else if (fill) {
            m_body << (evenOdd ? "f* " : "f ");
        } else {
            m_body << "S ";
        }
        m_body << "Q\n";
    }

    bool m_svg;
    bool m_grayscale = false;
    std::shared_ptr<IFontsEngine> m_fonts;
    State m_state;
    std::vector<State> m_saved;
    std::ostringstream m_body;
    std::ostringstream m_defs;
    std::set<unsigned> m_opacities;
    size_t m_id = 0;
    bool m_active = false;
    bool m_raster = false;
};
}

ByteArray renderSvgDrawing(const SizeF& size, bool transparent, const std::function<void(draw::Painter&)>& draw)
{
    if (!(size.width() > 0. && size.height() > 0.)) {
        return {};
    }
    auto provider = std::make_shared<VectorPagePainter>(true);
    Painter painter(provider, "SVG export");
    draw(painter);
    painter.endDraw();
    return provider->svg(size, transparent);
}

ByteArray renderSvgPage(const ScoreSession& score, size_t page, bool transparent)
{
    return renderSvgDrawing(score.pageSize(page), transparent, [&](Painter& painter) {
        score.paintPrintedPage(painter, page);
    });
}

PdfPage renderPdfPage(const ScoreSession& score, size_t page, bool transparent, bool grayscale)
{
    auto provider = std::make_shared<VectorPagePainter>(false, grayscale);
    Painter painter(provider, "PDF export");
    if (!transparent) painter.fillRect(RectF(PointF(), score.pageSize(page)), Color::WHITE);
    score.paintPrintedPage(painter, page);
    painter.endDraw();
    return provider->pdf();
}
}
