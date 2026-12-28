// SPDX-License-Identifier: GPL-3.0-only
#include "gles_image_provider.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>

#include <EGL/egl.h>
#ifdef MUSE_LINUX_UI
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>
#else
#include <android/bitmap.h>
#include <android/imagedecoder.h>
#endif

#include "draw/iimageprovider.h"
#include "draw/painter.h"
#include "gles_painter.h"
#include "gles_raster.h"
#include "score_preview_paper.h"

namespace muse::android {
namespace {
using namespace draw;
constexpr int imageDimensionLimit = 4096;

bool validRasterSize(const Size& size, int limit = imageDimensionLimit)
{
    return size.width() > 0 && size.height() > 0 && size.width() <= limit && size.height() <= limit;
}

#ifdef MUSE_LINUX_UI
using ImageDecoder = const ByteArray*;

ImageDecoder openImage(const ByteArray& data)
{
    return data.empty() || data.size() > std::numeric_limits<int>::max() ? nullptr : &data;
}

Size imageSize(ImageDecoder image)
{
    int width = 0, height = 0, channels = 0;
    return image && stbi_info_from_memory(image->constData(), image->size(), &width, &height, &channels) ? Size(width, height) : Size();
}

RasterPage decodeImage(ImageDecoder image, const Size& size)
{
    int width = 0, height = 0, channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> rgba(
        stbi_load_from_memory(image->constData(), image->size(), &width, &height, &channels, STBI_rgb_alpha), stbi_image_free);
    if (!rgba || Size(width, height) != size) {
        return {};
    }
    return { size, std::vector<uint8_t>(rgba.get(), rgba.get() + static_cast<size_t>(width) * height * 4) };
}
#else
using ImageDecoder = std::unique_ptr<AImageDecoder, decltype(&AImageDecoder_delete)>;

ImageDecoder openImage(const ByteArray& data)
{
    AImageDecoder* decoder = nullptr;
    if (!data.empty() && AImageDecoder_createFromBuffer(data.constData(), data.size(), &decoder) == ANDROID_IMAGE_DECODER_SUCCESS) {
        return ImageDecoder(decoder, AImageDecoder_delete);
    }
    return ImageDecoder(nullptr, AImageDecoder_delete);
}

Size imageSize(const ImageDecoder& decoder)
{
    if (!decoder) {
        return {};
    }
    const auto* header = AImageDecoder_getHeaderInfo(decoder.get());
    return Size(AImageDecoderHeaderInfo_getWidth(header), AImageDecoderHeaderInfo_getHeight(header));
}

RasterPage decodeImage(const ImageDecoder& decoder, const Size& size, bool straightAlpha = true)
{
    const size_t stride = static_cast<size_t>(size.width()) * 4;
    if (AImageDecoder_setAndroidBitmapFormat(decoder.get(), ANDROID_BITMAP_FORMAT_RGBA_8888) != ANDROID_IMAGE_DECODER_SUCCESS
        || (straightAlpha && AImageDecoder_setUnpremultipliedRequired(decoder.get(), true) != ANDROID_IMAGE_DECODER_SUCCESS)
        || AImageDecoder_getMinimumStride(decoder.get()) > stride) {
        return {};
    }
    RasterPage raster { size, std::vector<uint8_t>(stride * size.height()) };
    if (AImageDecoder_decodeImage(decoder.get(), raster.rgba.data(), stride, raster.rgba.size()) != ANDROID_IMAGE_DECODER_SUCCESS) {
        return {};
    }
    return raster;
}
#endif

class ImageSurface
{
public:
    ImageSurface() = default;
    ImageSurface(const ImageSurface&) = delete;
    ImageSurface& operator=(const ImageSurface&) = delete;

    bool open(const Size& size)
    {
        m_previousDisplay = eglGetCurrentDisplay();
        m_previousContext = eglGetCurrentContext();
        m_previousDraw = eglGetCurrentSurface(EGL_DRAW);
        m_previousRead = eglGetCurrentSurface(EGL_READ);
        m_previousApi = eglQueryAPI();

        m_display = m_previousDisplay == EGL_NO_DISPLAY ? eglGetDisplay(EGL_DEFAULT_DISPLAY) : m_previousDisplay;
        if (m_display == EGL_NO_DISPLAY) {
            return false;
        }
        if (!eglQueryString(m_display, EGL_VERSION)) {
            if (!eglInitialize(m_display, nullptr, nullptr)) {
                return false;
            }
            m_ownsDisplay = true;
        }

        const EGLint attributes[] {
            EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_STENCIL_SIZE, 8, EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint count = 0;
        if (!eglBindAPI(EGL_OPENGL_ES_API) || !eglChooseConfig(m_display, attributes, &config, 1, &count) || count == 0) {
            return false;
        }
        const EGLint surfaceAttributes[] { EGL_WIDTH, size.width(), EGL_HEIGHT, size.height(), EGL_NONE };
        const EGLint contextAttributes[] { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        m_surface = eglCreatePbufferSurface(m_display, config, surfaceAttributes);
        m_context = eglCreateContext(m_display, config, EGL_NO_CONTEXT, contextAttributes);
        return m_surface != EGL_NO_SURFACE && m_context != EGL_NO_CONTEXT && eglMakeCurrent(m_display, m_surface, m_surface, m_context);
    }

    ~ImageSurface()
    {
        if (m_context != EGL_NO_CONTEXT) {
            if (eglGetCurrentContext() == m_context) {
                eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            }
            eglDestroyContext(m_display, m_context);
        }
        if (m_surface != EGL_NO_SURFACE) {
            eglDestroySurface(m_display, m_surface);
        }
        eglBindAPI(m_previousApi);
        if (m_previousContext != EGL_NO_CONTEXT) {
            eglMakeCurrent(m_previousDisplay, m_previousDraw, m_previousRead, m_previousContext);
        }
        if (m_ownsDisplay) {
            eglTerminate(m_display);
        }
    }

private:
    EGLDisplay m_previousDisplay = EGL_NO_DISPLAY;
    EGLContext m_previousContext = EGL_NO_CONTEXT;
    EGLSurface m_previousDraw = EGL_NO_SURFACE;
    EGLSurface m_previousRead = EGL_NO_SURFACE;
    EGLenum m_previousApi = EGL_OPENGL_ES_API;
    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLContext m_context = EGL_NO_CONTEXT;
    EGLSurface m_surface = EGL_NO_SURFACE;
    bool m_ownsDisplay = false;
};

class ImagePainter final : public GlesPainter
{
public:
    ImagePainter(std::shared_ptr<Pixmap> image, std::unique_ptr<ImageSurface> surface)
        : m_image(std::move(image)), m_surface(std::move(surface))
    {
    }

    ~ImagePainter() override
    {
        if (m_surface) {
            releaseGlResources();
        }
    }

    void beginTarget(const std::string& name) override
    {
        if (!m_surface) {
            return;
        }
        startFrame(m_image->width(), m_image->height(), Color(0, 0, 0, 0));
        drawPixmap(PointF(), *m_image);
        GlesPainter::beginTarget(name);
    }

    bool endTarget(bool endDraw) override
    {
        if (!isActive()) {
            return m_saved;
        }
        GlesPainter::endTarget(endDraw);
        const auto size = m_image->size();
        RasterPage image { size, std::vector<uint8_t>(static_cast<size_t>(size.width()) * size.height() * 4) };
        std::vector<uint8_t> scratch;
        const bool rendered = readFramebufferTile(image, Rect(0, 0, size.width(), size.height()), scratch);
        releaseGlResources();
        m_surface.reset();
        if (rendered) {
            unpremultiplyRaster(image);
            const auto png = encodePngAtResolution(image, m_image->dotsPerMeter());
            if (!png.empty()) {
                *m_image = Pixmap(png, size, m_image->dotsPerMeter());
                m_saved = true;
            }
        }
        return m_saved;
    }

private:
    std::shared_ptr<Pixmap> m_image;
    std::unique_ptr<ImageSurface> m_surface;
    bool m_saved = false;
};

class ImageProvider final : public IImageProvider
{
public:
    std::shared_ptr<Pixmap> createPixmap(const ByteArray& data) const override
    {
        const auto size = imageSize(openImage(data));
        return size.width() > 0 && size.height() > 0 ? std::make_shared<Pixmap>(data, size) : std::make_shared<Pixmap>();
    }

    std::shared_ptr<Pixmap> createPixmap(int width, int height, int dpm, const Color& color) const override
    {
        const Size size(width, height);
        if (!validRasterSize(size)) {
            return std::make_shared<Pixmap>();
        }
        const unsigned resolution = std::max(0, dpm);
        RasterPage image { size, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4) };
        const std::array<uint8_t, 4> pixel { static_cast<uint8_t>(color.red()), static_cast<uint8_t>(color.green()),
                                           static_cast<uint8_t>(color.blue()), static_cast<uint8_t>(color.alpha()) };
        for (size_t i = 0; i < image.rgba.size(); i += pixel.size()) {
            std::copy(pixel.begin(), pixel.end(), image.rgba.begin() + i);
        }
        return std::make_shared<Pixmap>(encodePngAtResolution(image, resolution), size, resolution);
    }

    Pixmap scaled(const Pixmap& image, const Size& size) const override
    {
        return Pixmap(image.data(), size, image.dotsPerMeter());
    }

    IPaintProviderPtr painterForImage(std::shared_ptr<Pixmap> image) override
    {
        if (!image || !validRasterSize(image->size())) {
            return {};
        }
        auto surface = std::make_unique<ImageSurface>();
        if (!surface->open(image->size())) {
            return {};
        }
        auto painter = std::make_shared<ImagePainter>(std::move(image), std::move(surface));
        return painter->ready() ? painter : nullptr;
    }

    void saveAsPng(std::shared_ptr<Pixmap> image, io::IODevice* device) override
    {
        if (!image || image->isNull() || !device) {
            return;
        }
        const auto data = image->data();
        const auto decoder = openImage(data);
        const auto size = imageSize(decoder);
        if (!size.width() || !size.height()) {
            return;
        }
        if (size != image->size()) {
            auto resized = std::make_shared<Pixmap>(*image);
            if (auto provider = painterForImage(resized)) {
                Painter painter(provider, "Resize PNG");
                if (painter.endDraw()) {
                    device->write(resized->data());
                }
            }
            return;
        }
        if (data.size() >= 8 && std::memcmp(data.constData(), "\x89PNG\r\n\x1a\n", 8) == 0) {
            device->write(data);
        } else if (validRasterSize(size)) {
            device->write(encodePngAtResolution(decodeImage(decoder, size), image->dotsPerMeter()));
        }
    }
};
}

RasterPage decodeRasterImage(const ByteArray& data, int dimensionLimit)
{
    const auto decoder = openImage(data);
    const auto size = imageSize(decoder);
    return validRasterSize(size, dimensionLimit) ? decodeImage(decoder, size) : RasterPage {};
}

bool hasPrintableScorePreview(const ByteArray& png, int dimensionLimit)
{
    const auto image = decodeRasterImage(png, dimensionLimit);
    return hasPrintablePreviewPaper(image.size.width(), image.size.height(), image.rgba);
}

ByteArray encodeScorePreview(const ByteArray& png, int dimensionLimit)
{
    const auto decoder = openImage(png);
    const auto source = imageSize(decoder);
    if (!validRasterSize(source) || dimensionLimit < 1) {
        return {};
    }
    const int longestSide = std::max(source.width(), source.height());
    if (longestSide <= dimensionLimit) {
        return png;
    }
    const double scale = double(dimensionLimit) / longestSide;
    const Size size(std::max(1, int(std::lround(source.width() * scale))),
                    std::max(1, int(std::lround(source.height() * scale))));
#ifdef MUSE_LINUX_UI
    const auto image = decodeImage(decoder, source);
    if (image.rgba.empty()) {
        return {};
    }
    RasterPage preview { size, std::vector<uint8_t>(static_cast<size_t>(size.width()) * size.height() * 4) };
    for (int y = 0; y < size.height(); ++y) {
        const int sourceY = y * source.height() / size.height();
        for (int x = 0; x < size.width(); ++x) {
            const int sourceX = x * source.width() / size.width();
            const auto from = (static_cast<size_t>(sourceY) * source.width() + sourceX) * 4;
            const auto to = (static_cast<size_t>(y) * size.width() + x) * 4;
            std::copy_n(image.rgba.data() + from, 4, preview.rgba.data() + to);
        }
    }
#else
    if (AImageDecoder_setTargetSize(decoder.get(), size.width(), size.height()) != ANDROID_IMAGE_DECODER_SUCCESS) {
        return {};
    }
    RasterPage preview = decodeImage(decoder, size, false);
    unpremultiplyRaster(preview);
#endif
    return encodePngAtResolution(preview, 0);
}

Size rasterImageSize(const ByteArray& data)
{
    return imageSize(openImage(data));
}

void registerImageProvider()
{
    static const bool registered = [] {
        modularity::globalIoc()->registerExport<IImageProvider>("android", new ImageProvider());
        return true;
    }();
    (void)registered;
}
}
