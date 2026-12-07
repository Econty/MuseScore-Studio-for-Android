/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
 * Music Composition & Notation
 *
 * Copyright (C) 2024 MuseScore Limited and others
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
#include "fontsengine.h"

#ifndef MUSE_MODULE_DRAW_USE_QTTEXTDRAW
#include <msdfgen.h>
#include <ext/import-font.h>
#endif

#include "global/io/fileinfo.h"

#include "ifontface.h"
#include "fontfaceft.h"
//#include "fontfacext.h"
#include "fontfacedu.h"

#include "log.h"

using namespace muse;
using namespace muse::draw;

static const double DEFAULT_PIXEL_SIZE = 100.0;
static const double SYMBOLS_PIXEL_SIZE = 200.0;
static const double LOADED_PIXEL_SIZE = 200.0;

static inline RectF fromFBBox(const FBBox& bb, double scale)
{
    return RectF(from_f26d6(bb.left()) * scale, from_f26d6(bb.top()) * scale,
                 from_f26d6(bb.width()) * scale, from_f26d6(bb.height()) * scale);
}

const IFontFace* FontsEngine::faceForGlyph(const RequireFace& required, char32_t character) const
{
    if ((!required.subtitutionFaces.empty() || m_systemFontResolver) && !required.face->glyphIndex(character)) {
        if (const auto* system = systemFaceForGlyph(required, character)) {
            return system;
        }
        for (auto fallback = required.subtitutionFaces.rbegin(); fallback != required.subtitutionFaces.rend(); ++fallback) {
            if ((*fallback)->glyphIndex(character) != 0) {
                return *fallback;
            }
        }
    }
    return required.face;
}

const IFontFace* FontsEngine::systemFaceForGlyph(const RequireFace& required, char32_t character) const
{
    if (!m_systemFontResolver || required.requireKey.type != Font::Type::Text || required.isSymbolMode()) {
        return nullptr;
    }
    const auto& fontKey = required.requireKey.dataKey;
    const uint32_t cacheKey = uint32_t(character) << 2 | (fontKey.bold() ? 2u : 0u) | (fontKey.italic() ? 1u : 0u);
    if (const auto cached = m_systemGlyphs.find(cacheKey); cached != m_systemGlyphs.end()) {
        return cached->second;
    }

    const IFontFace* result = nullptr;
    const SystemFont source = m_systemFontResolver(character, fontKey.bold(), fontKey.italic());
    if (!source.path.empty()) {
        auto [entry, inserted] = m_systemFaces.try_emplace({ source.path, source.faceIndex });
        if (inserted) {
            auto face = std::make_shared<FontFaceFT>();
            const FaceKey key(fontKey, Font::Type::Text, LOADED_PIXEL_SIZE);
            if (face->loadFile(key, source.path, source.faceIndex)) {
                entry->second = std::move(face);
            }
        }
        if (entry->second && entry->second->glyphIndex(character)) {
            result = entry->second.get();
        }
    }
    m_systemGlyphs.emplace(cacheKey, result);
    return result;
}

bool FontsEngine::RequireFace::isSymbolMode() const
{
    return face ? face->isSymbolMode() : false;
}

double FontsEngine::RequireFace::pixelScale() const
{
    if (!face) {
        return 0.0;
    }
    double scale = static_cast<double>(requireKey.pixelSize) / static_cast<double>(face->key().pixelSize);
    return scale;
}

FontsEngine::~FontsEngine()
{
    for (RequireFace* f : m_requiredFaces) {
        delete f;
    }

    for (IFontFace* f : m_loadedFaces) {
        delete f;
    }
}

void FontsEngine::init()
{
    //m_renderCache.init();
}

double FontsEngine::lineSpacing(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->leading() + rf->face->ascent() + rf->face->descent()) * rf->pixelScale();
}

double FontsEngine::xHeight(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->xHeight()) * rf->pixelScale();
}

double FontsEngine::height(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->ascent() + rf->face->descent()) * rf->pixelScale();
}

double FontsEngine::capHeight(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->capHeight()) * rf->pixelScale();
}

double FontsEngine::ascent(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->ascent()) * rf->pixelScale();
}

double FontsEngine::descent(const Font& f) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    return from_f26d6(rf->face->descent()) * rf->pixelScale();
}

bool FontsEngine::inFont(const Font& f, char32_t ucs4) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return false;
    }

    return rf->face->glyphIndex(ucs4) != 0 || systemFaceForGlyph(*rf, ucs4);
}

double FontsEngine::horizontalAdvance(const Font& f, const char32_t& ch) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    const auto* face = faceForGlyph(*rf, ch);
    return from_f26d6(face->glyphAdvance(face->glyphIndex(ch))) * rf->pixelScale();
}

double FontsEngine::horizontalAdvance(const Font& f, const std::u32string& text) const
{
    if (text.empty()) {
        return 0.0;
    }

    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return 0.0;
    }

    f26dot6_t advance = 0;
    for (const TextBlock& block : splitTextByFontFaces(rf, { text.data(), static_cast<int>(text.size()) })) {
        for (const GlyphPos& glyph : block.face->glyphs(block.text, block.lenght)) {
            advance += glyph.x_advance;
        }
    }

    return from_f26d6(advance) * rf->pixelScale();
}

RectF FontsEngine::boundingRect(const Font& f, const char32_t& ch) const
{
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return RectF();
    }

    const auto* face = faceForGlyph(*rf, ch);
    return fromFBBox(face->glyphBbox(face->glyphIndex(ch)), rf->pixelScale());
}

RectF FontsEngine::boundingRect(const Font& f, const std::u32string& text) const
{
    if (text.empty()) {
        return RectF();
    }

    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return RectF();
    }

    FBBox rect;      // f26dot6_t units
    FBBox lineRect;  // f26dot6_t units
    bool isFirstLine = true;
    bool isFirstInLine = true;

    std::vector<TextBlock> lines = splitTextByLines(text);
    for (const TextBlock& l : lines) {
        lineRect = FBBox();
        isFirstInLine = true;

        std::vector<TextBlock> fontFaceBlocks = splitTextByFontFaces(rf, l);
        for (const TextBlock& ffBlock : fontFaceBlocks) {
            const IFontFace* fontFace = ffBlock.face;

            std::vector<GlyphPos> glyphs = fontFace->glyphs(ffBlock.text, ffBlock.lenght);

            for (const GlyphPos& g : glyphs) {
                FBBox bbox = fontFace->glyphBbox(g.idx);
                if (isFirstInLine) {
                    lineRect = bbox;
                    isFirstInLine = false;
                } else {
                    lineRect.setWidth(lineRect.width() + bbox.width());
                    lineRect.setHeight(std::max(lineRect.height(), bbox.height()));
                    lineRect.setTop(std::min(lineRect.top(), bbox.top()));
                    lineRect.setLeft(std::min(lineRect.left(), bbox.left()));
                }
            }
        }

        if (isFirstLine) {
            rect = lineRect;
            isFirstLine = false;
        } else {
            rect.setWidth(std::max(rect.width(), lineRect.width()));
            rect.setHeight(rect.height() + lineRect.height());
        }
    }

    return fromFBBox(rect, rf->pixelScale());
}

RectF FontsEngine::tightBoundingRect(const Font& f, const std::u32string& text) const
{
    if (text.empty()) {
        return RectF();
    }

    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return RectF();
    }

    FBBox rect;      // f26dot6_t units
    FBBox lineRect;  // f26dot6_t units
    bool isFirstLine = true;
    bool isFirstInLine = true;

    std::vector<TextBlock> lines = splitTextByLines(text);
    for (const TextBlock& l : lines) {
        lineRect = FBBox();
        isFirstInLine = true;
        f26dot6_t advance = 0;

        std::vector<TextBlock> fontFaceBlocks = splitTextByFontFaces(rf, l);

        f26dot6_t trailingSpace = 0;
        for (const TextBlock& ffBlock : fontFaceBlocks) {
            const IFontFace* fontFace = ffBlock.face;

            std::vector<GlyphPos> glyphs = fontFace->glyphs(ffBlock.text, ffBlock.lenght);

            for (const GlyphPos& g : glyphs) {
                FBBox bbox = fontFace->glyphBbox(g.idx);
                if (isFirstInLine) {
                    lineRect = bbox;
                    isFirstInLine = false;
                } else {
                    /// width is calculated as x_advance instead
                    lineRect.setTop(std::min(lineRect.top(), bbox.top()));
                    lineRect.setLeft(std::min(lineRect.left(), bbox.left()));
                    lineRect.setBottom(std::max(lineRect.bottom(), bbox.bottom()));
                }
                advance += g.x_advance;
            }
            if (!glyphs.empty()) {
                const GlyphPos& last = glyphs.back();
                trailingSpace = last.x_advance - fontFace->glyphBbox(last.idx).width();
            }
        }

        lineRect.setWidth(advance - trailingSpace);

        if (isFirstLine) {
            rect = lineRect;
            isFirstLine = false;
        } else {
            rect.setWidth(std::max(rect.width(), lineRect.width()));
            rect.setHeight(rect.height() + lineRect.height());
        }
    }

    return fromFBBox(rect, rf->pixelScale());
}

#ifndef MUSE_MODULE_DRAW_USE_QTTEXTDRAW
static void generateSdf(GlyphImage& out, glyph_idx_t glyphIdx, const IFontFace* face)
{
    struct Bounds
    {
        double l, b, r, t;
    };
    Bounds bounds = { 1e240, 1e240, -1e240, -1e240 };

    msdfgen::Shape shape = face->glyphShape(glyphIdx);
    if (shape.contours.empty()) {
        //! NOTE Maybe not printable, like ' '
        return;
    }

    shape.bounds(bounds.l, bounds.b, bounds.r, bounds.t);

    uint32_t pxRange = std::min(SDF_WIDTH, SDF_HEIGHT) >> 3;

    std::pair<double, double> sdfScale;
    msdfgen::Vector2 translate;
    double scale = 0.0;
    msdfgen::Vector2 frame(SDF_WIDTH, SDF_HEIGHT);
    frame -= 2 * pxRange;
    assert(frame.x >= 0 && frame.y >= 0 && bounds.l < bounds.r && bounds.b < bounds.t);
    msdfgen::Vector2 dims(bounds.r - bounds.l, bounds.t - bounds.b);
    if (dims.x * frame.y < dims.y * frame.x) { // fit restricted by height
        translate = { -bounds.l, -bounds.b };
        scale = frame.y / dims.y;
        sdfScale = { (frame.x - dims.x * scale) / (dims.x * scale), 0.0f };
    } else { // fit restricted by width
        translate = { -bounds.l, -bounds.b };
        scale = frame.x / dims.x;
        sdfScale = { 0.0, (frame.y - dims.y * scale) / (dims.y * scale) };
    }

    double boundsWidth = bounds.r - bounds.l;
    double boundsHeight = bounds.t - bounds.b;
    double widthWhitespace = boundsWidth * sdfScale.first;
    double heightWhitespace = boundsHeight * sdfScale.second;
    double pxRangeScaled = pxRange / scale;

    double left = bounds.l - pxRangeScaled;
    double top = -bounds.t - heightWhitespace - pxRangeScaled;
    double width = boundsWidth + widthWhitespace + pxRangeScaled * 2;
    double height = boundsHeight + heightWhitespace + pxRangeScaled * 2;

    double range = pxRange / scale;
    translate += range;

    shape.mergeContours();

    auto sdf = msdfgen::Bitmap<uint8_t>(SDF_WIDTH, SDF_HEIGHT);
    msdfgen::generateSDF(sdf, shape, bounds.l, range, scale, translate);

    out.sdf.bitmap = mu::ByteArray(sdf.takeMemoryAway(), SDF_WIDTH * SDF_HEIGHT);
    out.sdf.width = SDF_WIDTH;
    out.sdf.height = SDF_HEIGHT;
    out.sdf.hash = std::hash<std::string_view> {}({ reinterpret_cast<const char*>(out.sdf.bitmap.data()), out.sdf.bitmap.size() });

    out.rect.setTop(top);
    out.rect.setLeft(left);
    out.rect.setWidth(width);
    out.rect.setHeight(height);
}

#endif

std::vector<GlyphImage> FontsEngine::render(const Font& f, const std::u32string& text) const
{
    //! NOTE for rendering, all fonts, including symbols fonts, are processed as text
    RequireFace* rf = fontFace(f);
    IF_ASSERT_FAILED(rf && rf->face) {
        return std::vector<GlyphImage>();
    }

    static const std::set<glyph_idx_t> NOT_RENDER_GLYPHS = {
        3 // space
    };

    std::vector<GlyphImage> images;

    UNUSED(text);

#ifndef MUSE_MODULE_DRAW_USE_QTTEXTDRAW
    int pixelSize = rf->requireKey.pixelSize;
    double pixelScale = rf->pixelScale();
    double glyphTop = 0;

    std::vector<TextBlock> lines = splitTextByLines(text);
    for (const TextBlock& l : lines) {
        double glyphLeft = 0;

        std::vector<TextBlock> fontFaceBlocks = splitTextByFontFaces(rf, l);
        for (const TextBlock& ffBlock : fontFaceBlocks) {
            const IFontFace* fontFace = ffBlock.face;

            std::vector<GlyphPos> glyphs = fontFace->glyphs(ffBlock.text, ffBlock.lenght);

            for (const GlyphPos& g : glyphs) {
                if (NOT_RENDER_GLYPHS.find(g.idx) == NOT_RENDER_GLYPHS.end()) {
                    GlyphImage image;// = m_renderCache.load(fontFace->key(), g.idx);
                    if (image.isNull()) {
                        generateSdf(image, g.idx, fontFace);
                        //m_renderCache.store(fontFace->key(), g.idx, image);
                    }

                    image.rect = scaleRect(image.rect, pixelScale);
                    image.rect.translate(glyphLeft, glyphTop);

                    images.push_back(std::move(image));
                }

                glyphLeft += from_f26d6(g.x_advance) * pixelScale;
            }
        }

        glyphTop += (pixelSize * TEXT_LINE_SCALE);
    }
#endif

    return images;
}

#ifdef MUSE_MODULE_DRAW_USE_FT_BITMAP
template<typename Emit>
void FontsEngine::forEachPositionedGlyph(const Font& f, const std::u32string& text, Emit emit) const
{
    const RequireFace* required = fontFace(f);
    if (!required || !required->face) {
        return;
    }

    const double scale = required->pixelScale();
    double baseline = 0;
    for (const TextBlock& line : splitTextByLines(text)) {
        double advance = 0;
        for (const TextBlock& block : splitTextByFontFaces(required, line)) {
            const IFontFace* face = block.face;
            for (const GlyphPos& glyph : face->glyphs(block.text, block.lenght)) {
                emit(*face, glyph.idx, PointF(advance + from_f26d6(glyph.xOffset) * scale,
                                             baseline - from_f26d6(glyph.yOffset) * scale), scale);
                advance += from_f26d6(glyph.x_advance) * scale;
            }
        }
        baseline += lineSpacing(f);
    }
}

std::vector<GlyphBitmap> FontsEngine::renderBitmaps(const Font& f, const std::u32string& text) const
{
    std::vector<GlyphBitmap> images;
    forEachPositionedGlyph(f, text, [&](const IFontFace& face, glyph_idx_t index, const PointF& position, double scale) {
        auto bitmap = face.glyphBitmap(index);
        if (!bitmap.alpha.empty()) {
            bitmap.rect = bitmap.rect.scaled(SizeF(scale, scale));
            bitmap.rect.translate(position);
            images.push_back(std::move(bitmap));
        }
    });
    return images;
}

std::vector<IFontsEngine::PositionedOutline> FontsEngine::renderOutlines(const Font& f, const std::u32string& text) const
{
    std::vector<PositionedOutline> outlines;
    forEachPositionedGlyph(f, text, [&](const IFontFace& face, glyph_idx_t index, const PointF& position, double scale) {
        auto outline = face.glyphOutline(index);
        if (!outline.isEmpty()) {
            outlines.push_back({ std::move(outline), position, scale });
        }
    });
    return outlines;
}
#endif

void FontsEngine::setFontFaceFactory(const FontFaceFactory& f)
{
    m_fontFaceFactory = f;
}

void FontsEngine::setSystemFontResolver(SystemFontResolver resolver)
{
    m_systemFontResolver = std::move(resolver);
    m_systemGlyphs.clear();
    m_systemFaces.clear();
}

IFontFace* FontsEngine::createFontFace(const io::path_t& path) const
{
    if (m_fontFaceFactory) {
        return m_fontFaceFactory(path);
    }

    IFontFace* origin = new FontFaceFT();

    return new FontFaceDU(origin);
}

FontsEngine::RequireFace* FontsEngine::fontFace(const Font& f, bool isSymbolMode) const
{
    //! NOTE This font is required
    FaceKey requireKey = faceKeyForFont(f);

    //! NOTE If pixelSize is not set, then specify the default
    //! (this is the default pixelSize in Qt)
    if (!(requireKey.pixelSize > 0)) {
        requireKey.pixelSize = DEFAULT_PIXEL_SIZE;
    }

    //! NOTE For symbol mode, a fixed pixelSize is used
    if (isSymbolMode) {
        requireKey.pixelSize = SYMBOLS_PIXEL_SIZE;
    }

    //! NOTE At the moment, in some cases, the type may not be specified,
    //! so set as Text
    if (requireKey.type == Font::Type::Undefined || requireKey.type == Font::Type::Unknown) {
        requireKey.type = Font::Type::Text;
    }

    //! NOTE We are looking for the require font we need among the previously loaded ones
    for (RequireFace* face : m_requiredFaces) {
        if (face->requireKey == requireKey && face->isSymbolMode() == isSymbolMode) {
            return face;
        }
    }

    //! If we didn't find it, we create a new require font
    RequireFace* newFont = new RequireFace();
    newFont->requireKey = requireKey;

    //! Let's find out which real font will be used
    //! (for example, if there is no required one)
    FontDataKey actualDataKey = fontsDatabase()->actualFont(requireKey.dataKey, requireKey.type);

    //! NOTE We are looking for the font face we real need among the previously loaded ones
    //! IMPORTANT We use font faces with a fixed pixelSize, so we need to find the right face only from the data
    IFontFace* face = nullptr;
    for (IFontFace* ff : m_loadedFaces) {
        if (ff->key().dataKey == actualDataKey && ff->isSymbolMode() == isSymbolMode) {
            face = ff;
            break;
        }
    }

    //! NOTE If we haven't found a face, we'll create a new one
    if (!face) {
        io::path_t fontPath = fontsDatabase()->fontPath(requireKey.dataKey, requireKey.type);
        IF_ASSERT_FAILED(!fontPath.empty()) {
            return nullptr;
        }

        FaceKey loadedKey;
        loadedKey.dataKey = actualDataKey;
        loadedKey.type = requireKey.type;
        loadedKey.pixelSize = LOADED_PIXEL_SIZE;

        face = createFontFace(fontPath);

        face->load(loadedKey, fontPath, isSymbolMode);
        m_loadedFaces.push_back(face);
    }

    newFont->face = face;

    auto subtitutionFontDataKeys = fontsDatabase()->substitutionFonts(requireKey.type);
    for (const FontDataKey& dataKey : subtitutionFontDataKeys) {
        if (dataKey == actualDataKey) {
            continue;
        }
        IFontFace* subtitutionFace = nullptr;
        for (IFontFace* ff : m_loadedFaces) {
            if (ff->key().dataKey == dataKey && ff->isSymbolMode() == isSymbolMode) {
                subtitutionFace = ff;
                break;
            }
        }

        if (!subtitutionFace) {
            io::path_t fontPath = fontsDatabase()->fontPath(dataKey, requireKey.type);
            IF_ASSERT_FAILED(!fontPath.empty()) {
                return nullptr;
            }

            FaceKey loadedKey;
            loadedKey.dataKey = dataKey;
            loadedKey.type = requireKey.type;
            loadedKey.pixelSize = LOADED_PIXEL_SIZE;

            subtitutionFace = createFontFace(fontPath);

            subtitutionFace->load(loadedKey, fontPath, isSymbolMode);
            m_loadedFaces.push_back(subtitutionFace);
        }
        newFont->subtitutionFaces.push_back(subtitutionFace);
    }

    m_requiredFaces.push_back(newFont);

    return newFont;
}

std::vector<FontsEngine::TextBlock> FontsEngine::splitTextByLines(const std::u32string& text) const
{
    std::vector<TextBlock> lines;

    TextBlock l;
    for (size_t i = 0; i < text.size(); ++i) {
        if (!l.text) {
            l.text = &text[i];
        }

        if (text.at(i) == U'\n') {
            lines.push_back(l);
            l.text = nullptr;
            l.lenght = 0;
        }
        ++l.lenght;

        if (i == (text.size() - 1)) {
            lines.push_back(l);
            l.text = nullptr;
            l.lenght = 0;
        }
    }

    return lines;
}

std::vector<FontsEngine::TextBlock> FontsEngine::splitTextByFontFaces(const RequireFace* rf, const TextBlock& text) const
{
    std::vector<TextBlock> blocks;
    for (int index = 0; index < text.lenght; ++index) {
        const IFontFace* face = faceForGlyph(*rf, text.text[index]);
        if (blocks.empty() || blocks.back().face != face) {
            blocks.push_back({ text.text + index, 0, face });
        }
        ++blocks.back().lenght;
    }
    return blocks;
}
