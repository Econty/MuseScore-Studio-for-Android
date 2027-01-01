// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <GLES2/gl2.h>

#include <array>
#include <map>
#include <tuple>
#include <span>
#include <unordered_map>

#include "draw/internal/ifontsengine.h"
#include "draw/ipaintprovider.h"
#include "interface_preferences.h"

namespace muse::android {
class GlesPainter : public draw::IPaintProvider
{
public:
    explicit GlesPainter(bool loadFonts = true);
    void loadFonts();
    void clearUiTextCache() { m_uiTextLayouts.clear(); }
    bool fontsLoaded() const { return bool(m_fonts); }
    ~GlesPainter() override;
    void setInterfaceTheme(InterfaceTheme theme, int accent = defaultAccent)
    {
        if(m_theme!=theme||m_accent!=accent) m_uiPalette=makeUiPalette(theme,accent);
        m_theme = theme;
        m_accent = accent;
        m_literalColors = false;
    }
    void setLiteralColors(bool literal) { m_literalColors=literal; }
    bool literalColors() const { return m_literalColors; }
    InterfaceTheme interfaceTheme() const { return m_theme; }
    int interfaceAccent() const { return m_accent; }
    void setOpacity(double opacity) { m_state.opacity = opacity; }
    bool ready() const { return m_program != 0; }
    void startFrame(int width, int height, const draw::Color& background, bool clear = true);
    // Physical camera geometry valid for the actual UI frame only.
    void setUiCutouts(const std::vector<RectF>& physicalBounds,double paddingPixels=0.,double featherPixels=0.);
    RectF fitUiRow(const RectF& bounds,double minWidth) const;
    RectF fitUiControl(const RectF& bounds,double minWidth,double minHeight) const;
    std::vector<RectF> hardUiObstacles(const RectF& row) const;
    bool uiCutoutMotionEnabled() const { return uiCutoutsActive()&&m_uiCutoutFeather>0.; }
    std::vector<RectF> fitUiControls(const std::vector<RectF>& preferred,const RectF& row,double minWidth) const;
    std::vector<RectF> uiRowIntervals(const RectF& row) const;
    bool uiCutoutsActive() const { return !m_uiCutouts.empty(); }
    void drawPageTexture(const RectF& bounds, GLuint texture, const RectF& uv);
    void drawTintedPixmap(const RectF& bounds,const draw::Pixmap& pixmap,const draw::Color& color,const RectF& uv);
    // Real textured rounded contour, using the existing pixel cache.
    void drawRoundedPixmap(const RectF& bounds,const draw::Pixmap& pixmap,double radius);
    void flush();
    // Semantic signal colours are not UI chrome; preserve them under a theme.
    void fillSemanticRect(const RectF& bounds, const draw::Color& color);
    void drawPanelTexture(const RectF& bounds, GLuint texture, double blur, double cornerRadius = 0.);
    void setRoundedClipRect(const RectF& rect, double cornerRadius);

    bool isActive() const override { return m_active; }
    void beginTarget(const std::string&) override { m_active = true; }
    void beforeEndTargetHook(draw::Painter*) override {}
    bool endTarget(bool) override;
    void beginObject(const std::string&) override {}
    void endObject() override {}

    void setAntialiasing(bool) override {}
    void setCompositionMode(draw::CompositionMode) override {}
    void setWindow(const RectF& window) override { m_state.window = window; }
    void setViewport(const RectF& viewport) override { m_state.viewport = viewport; }

    void setFont(const draw::Font& font) override { m_state.font = font; }
    const draw::Font& font() const override { return m_state.font; }
    void setPen(const draw::Pen& pen) override { m_state.pen = pen; }
    void setNoPen() override { m_state.pen.setStyle(draw::PenStyle::NoPen); }
    const draw::Pen& pen() const override { return m_state.pen; }
    void setBrush(const draw::Brush& brush) override { m_state.brush = brush; }
    const draw::Brush& brush() const override { return m_state.brush; }

    void save() override { m_saved.push_back(m_state); }
    void restore() override;
    double deviceLogicalDpi() const override { return draw::DPI; }
    void setTransform(const draw::Transform& transform) override { m_state.transform = transform; }
    const draw::Transform& transform() const override { return m_state.transform; }

    void drawPath(const draw::PainterPath& path) override;
    void drawPolygon(const PointF* points, size_t count, draw::PolygonMode mode) override;
    void drawText(const PointF& point, const String& text) override;
    void drawText(const RectF& rect, int flags, const String& text) override;
    void drawTextWorkaround(const draw::Font& font, const PointF& position, const String& text) override;
    void drawSymbol(const PointF& point, char32_t code) override;
    void drawPixmap(const PointF& point, const draw::Pixmap& pixmap) override;
    void drawTiledPixmap(const RectF& rect, const draw::Pixmap& pixmap, const PointF& offset) override;

    bool hasClipping() const override { return m_state.clipping; }
    void setClipRect(const RectF& rect) override;
    void setMask(const RectF& background, const std::vector<RectF>& rectangles) override;
    void setClipping(bool enabled) override;

protected:
    void releaseGlResources();

private:
    int m_accent = defaultAccent;
    bool m_literalColors=false;
    UiResolvedPalette m_uiPalette=makeUiPalette(InterfaceTheme::Light,defaultAccent);
    InterfaceTheme m_theme = InterfaceTheme::Light;
    struct Vertex {
        GLfloat x, y, u, v;
        std::array<GLubyte, 4> color {};
        GLfloat mode = 0.f;
    };
    struct State {
        draw::Font font;
        draw::Pen pen;
        draw::Brush brush = draw::BrushStyle::NoBrush;
        draw::Transform transform;
        RectF window;
        RectF viewport;
        RectF clip;
        std::vector<RectF> mask;
        std::vector<PointF> roundedClip;
        double opacity = 1.;
        bool clipping = false;
        bool clipDefined = false;
    };
    struct Texture {
        GLuint id;
        ByteArray bytes;
    };
    struct GlyphTexture {
        GLuint id;
        RectF uv;
        ByteArray bytes;
    };
    struct AtlasPage {
        GLuint id = 0;
        int x = 1;
        int y = 1;
        int rowHeight = 0;
    };
    using Polygon = std::vector<PointF>;

    PointF screenPoint(const PointF& point) const;
    RectF screenRect(const RectF& rect) const;
    Vertex screenVertex(const PointF& screen, float u = 0, float v = 0) const;
    Vertex vertex(const PointF& point, float u = 0, float v = 0) const;
    void draw(GLenum topology, std::span<const Vertex> vertices, const draw::Color& color, GLuint texture = 0, float mode = 0, bool preserveColor = false);
    void blit(const RectF& rect, const draw::Color& color, GLuint texture, int mode, const RectF& uv = RectF(0, 0, 1, 1));
    void screenQuad(const RectF& rect, const draw::Color& color);
    void fill(const std::vector<Polygon>& contours, const RectF& bounds, bool winding);
    void stroke(const Polygon& polygon);
    void strokeSegment(const PointF& from, const PointF& to, double width, bool cap);
    void circle(const PointF& center, double radius, const draw::Color& color);
    void text(const draw::Font& font, const PointF& position, const std::u32string& value);
    void paintGlyphs(std::span<const draw::GlyphBitmap> glyphs, const PointF& position);
    GlyphTexture glyphTexture(const draw::GlyphBitmap& glyph, int level);
    GLuint texture(const ByteArray& key, const uint8_t* pixels, int width, int height, GLenum format);
    GLuint pixmapTexture(const draw::Pixmap& pixmap);
    void synchronizeClip();
    void applyScissor() const;
    void setScissor(const RectF& rect) const;
    void enableStencilClip();

    // Only packaged Studio UI font labels are cached. Score fonts and long
    // arbitrary user text keep their existing direct rendering path.
    using UiLayoutKey = std::tuple<double, int, int, int, int, bool, bool, bool, bool, bool, bool, std::u32string>;
    struct UiTextLayout {
        std::vector<draw::GlyphBitmap> glyphs;
        double advance = 0., ascent = 0., descent = 0.;
        uint64_t used = 0;
    };
    std::map<UiLayoutKey, UiTextLayout> m_uiTextLayouts;
    uint64_t m_textFrame = 0;
    std::shared_ptr<draw::IFontsEngine> m_fonts;
    State m_state;
    std::vector<RectF> m_uiCutouts;
    double m_uiCutoutFeather=0.;
    bool uiCutoutTransformValid() const;
    PointF uiLocalPoint(const PointF& physical) const;
    RectF uiLocalRect(const RectF& physical) const;
    std::vector<RectF> uiCutoutObstacles(const RectF& row,bool feather) const;
    std::vector<State> m_saved;
    std::unordered_map<const uint8_t*, Texture> m_textures;
    std::array<std::unordered_map<const uint8_t*, GlyphTexture>, 6> m_glyphTextures;
    std::vector<AtlasPage> m_atlases;
    std::vector<Vertex> m_batch;
    GLuint m_batchTexture = 0;
    GLuint m_program = 0;
    GLint m_blurStep = -1;
    GLuint m_vertexBuffer = 0;
    GLint m_textureLimit = 0;
    int m_width = 1;
    int m_height = 1;
    bool m_active = false;
};
// Preserve actual score colors, brand imagery and user-chosen swatches.
// Nested literal draws restore their caller's existing color mode.
class ScopedLiteralColors
{
public:
    explicit ScopedLiteralColors(GlesPainter* provider):m_provider(provider),m_previous(provider&&provider->literalColors())
    {if(m_provider)m_provider->setLiteralColors(true);}
    ~ScopedLiteralColors(){if(m_provider)m_provider->setLiteralColors(m_previous);}
    ScopedLiteralColors(const ScopedLiteralColors&)=delete;
    ScopedLiteralColors& operator=(const ScopedLiteralColors&)=delete;
private:
    GlesPainter* m_provider;
    bool m_previous;
};

}
