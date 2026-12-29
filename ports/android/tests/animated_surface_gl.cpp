// SPDX-License-Identifier: GPL-3.0-only
// Native GLES pixel regression with a surfaceless EGL context. No score,
// Android runtime, text, image decoding, or account data required.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "../app/gles_painter.h"
#include "../app/ui_shape.h"
#include "../app/gles_image_provider.h"

using namespace muse;
using namespace muse::draw;
using namespace muse::android;
using namespace muse::android::windowTheme;

// The pixel test never renders text or loads images.
extern "C" int __android_log_print(int, const char*, const char* msg, ...) { std::fprintf(stderr, "%s\n", msg); return 0; }
namespace muse::android {
RasterPage decodeRasterImage(const ByteArray&, int) { std::abort(); }
}

static constexpr int size = 256;
static GLuint resolveFbo = 0, multisampleFbo = 0;
static constexpr GLenum readFramebuffer = 0x8CA8, drawFramebuffer = 0x8CA9;
using Blit = void (*)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
static Blit resolveBlit = nullptr;
static std::array<unsigned char, 4> pixel(int x, int y)
{
    std::array<unsigned char, 4> result{};
    if (resolveFbo) {
        // GLES prohibits reading a multisampled pbuffer directly; resolve
        // it without relying on the application's window-readback fallback.
        const auto scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(readFramebuffer,multisampleFbo);
        glBindFramebuffer(drawFramebuffer,resolveFbo);
        resolveBlit(0,0,size,size,0,0,size,size,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER,resolveFbo);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }
    glReadPixels(x, size - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, result.data());
    if (resolveFbo) glBindFramebuffer(GL_FRAMEBUFFER,multisampleFbo);
    assert(glGetError() == GL_NO_ERROR);
    return result;
}
static bool red(int x, int y) { const auto c = pixel(x,y); return c[0] > 200 && c[1] < 30 && c[2] < 30; }
static bool green(int x, int y) { const auto c = pixel(x,y); return c[1] > 200 && c[0] < 30 && c[2] < 30; }
static bool blue(int x, int y) { const auto c = pixel(x,y); return c[2] > 200 && c[0] < 30 && c[1] < 30; }
static void solid(GlesPainter& painter, const RectF& r, const Color& color)
{
    const PointF points[] { r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft() };
    painter.setBrush(color);
    painter.setNoPen();
    painter.drawPolygon(points, 4, PolygonMode::Convex);
    painter.flush();
}
int main()
{
    const auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr));
    assert(eglBindAPI(EGL_OPENGL_ES_API));
    EGLConfig cfg; EGLint n;
    const int samples = std::getenv("MUSE_TEST_MSAA") ? std::atoi(std::getenv("MUSE_TEST_MSAA")) : 0;
    const EGLint attrs[] { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_STENCIL_SIZE, 8, EGL_SAMPLE_BUFFERS, samples ? 1 : 0, EGL_SAMPLES, samples, EGL_NONE };
    assert(eglChooseConfig(display, attrs, &cfg, 1, &n) && n);
    const EGLint pbuf[] { EGL_WIDTH, size, EGL_HEIGHT, size, EGL_NONE };
    const EGLint ctx[] { EGL_CONTEXT_CLIENT_VERSION, samples ? 3 : 2, EGL_NONE };
    const auto surface = eglCreatePbufferSurface(display, cfg, pbuf);
    const auto context = eglCreateContext(display, cfg, EGL_NO_CONTEXT, ctx);
    assert(surface != EGL_NO_SURFACE && context != EGL_NO_CONTEXT);
    assert(eglMakeCurrent(display, surface, surface, context));
    GLuint resolvedColor = 0, sampleColor = 0, sampleStencil = 0;
    if (samples) {
        resolveBlit = reinterpret_cast<Blit>(eglGetProcAddress("glBlitFramebuffer"));
        assert(resolveBlit);
        glGenFramebuffers(1,&resolveFbo);
        glBindFramebuffer(GL_FRAMEBUFFER,resolveFbo);
        glGenTextures(1,&resolvedColor);
        glBindTexture(GL_TEXTURE_2D,resolvedColor);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,resolvedColor,0);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        using MultisampleStorage = void (*)(GLenum,GLsizei,GLenum,GLsizei,GLsizei);
        const auto storage = reinterpret_cast<MultisampleStorage>(eglGetProcAddress("glRenderbufferStorageMultisample"));
        assert(storage);
        glGenFramebuffers(1,&multisampleFbo);
        glBindFramebuffer(GL_FRAMEBUFFER,multisampleFbo);
        glGenRenderbuffers(1,&sampleColor);
        glBindRenderbuffer(GL_RENDERBUFFER,sampleColor);
        storage(GL_RENDERBUFFER,samples,0x8058,size,size);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,sampleColor);
        glGenRenderbuffers(1,&sampleStencil);
        glBindRenderbuffer(GL_RENDERBUFFER,sampleStencil);
        storage(GL_RENDERBUFFER,samples,GL_STENCIL_INDEX8,size,size);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,sampleStencil);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    }
    {
        GlesPainter painter(false); assert(painter.ready());
        const Color background(0,0,255), foreground(255,0,0), overlay(0,255,0);
        const RectF box(40,40,160,160);
        GLuint texture=0; glGenTextures(1, &texture); glBindTexture(GL_TEXTURE_2D, texture);
        const unsigned char rgba[]{255,0,0,255};
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        // Opaque RGB snapshot: the composited shape must exclude all four
        // corners, while the center and straight edges retain the image.
        for (double blur : {0., 6., 15.}) {
            painter.startFrame(size,size,background);
            painter.drawPanelTexture(box,texture,blur,windowRadius); painter.flush();
            assert(blue(40,40) && blue(199,40) && blue(40,199) && blue(199,199));
            assert(red(120,120) && red(120,41));
            assert(glGetError() == GL_NO_ERROR);
        }
        for (auto theme : { InterfaceTheme::Light, InterfaceTheme::Dark, InterfaceTheme::HighContrast }) {
            painter.setInterfaceTheme(theme);
            for (double scale : {.94,.61,.24}) {
                painter.startFrame(size,size,background);
                const auto baseline = pixel(0,0);
                const auto center = box.center();
                Transform transform;
                transform.translate(center.x() * (1. - scale), center.y() * (1. - scale));
                transform.scale(scale,scale);
                painter.setTransform(transform);
                painter.setOpacity(.65);
                painter.drawPanelTexture(box,texture,6.,windowRadius); painter.flush();
                const auto corner = transform.map(box.topLeft());
                // The first interior pixel of the scaled bounding rectangle
                // is still outside the rounded corner, even at .24 scale.
                assert(pixel(int(std::floor(corner.x())),int(std::floor(corner.y()))) == baseline);
                assert(pixel(120,120) != baseline);
                assert(glGetError() == GL_NO_ERROR);
            }
        }
        painter.setInterfaceTheme(InterfaceTheme::Light);
        painter.startFrame(size,size,background);
        painter.drawPanelTexture(box,texture,0.,0.); painter.flush();
        assert(red(40,40) && red(199,199)); // docked/inline square
        // Animated menus: four anchors (opening/closing samples), the
        // viewport-sized red content must not leak beyond the rounded reveal.
        for (bool child : {false,true}) for (bool left : {false,true}) for (bool above : {false,true}) {
            for (double fraction : {.2,.4,.7,1.}) {
                const auto visible = revealBounds(box,fraction,child,left,above);
                painter.startFrame(size,size,background);
                painter.save(); painter.setRoundedClipRect(visible,radius(visible,Shape::Menu));
                solid(painter,box,foreground);
                assert(blue(int(visible.left()),int(visible.top())));
                assert(red(int(visible.center().x()),int(visible.center().y())));
                painter.save(); painter.setClipRect(RectF(0,0,256, int(visible.center().y())));
                solid(painter,box,overlay); painter.restore();
                // Restoring a nested rectangle cannot lose the rounded
                // stencil or constrain the lower half to the row clip.
                solid(painter,RectF(0,visible.center().y(),256,256),overlay);
                assert(green(int(visible.center().x()),int(visible.bottom()-2)));
                assert(blue(int(visible.right()-1),int(visible.bottom()-1)));
                painter.restore();
                solid(painter,RectF(1,1,5,5),overlay);
                assert(green(2,2));
                assert(glGetError() == GL_NO_ERROR);
            }
        }
        painter.startFrame(size,size,background);
        painter.save(); painter.setRoundedClipRect(box,windowRadius);
        painter.save(); painter.setRoundedClipRect(RectF(80,80,150,150),menuRadius);
        painter.setMask(RectF(80,80,150,150), { RectF(110,110,20,20) });
        solid(painter,RectF(0,0,256,256),foreground);
        assert(blue(80,80) && blue(120,120) && red(150,150) && blue(210,150));
        painter.restore();
        solid(painter,box,overlay);
        assert(green(60,60) && green(120,120) && blue(40,40));
        painter.restore();
        assert(glGetError() == GL_NO_ERROR);
        glDeleteTextures(1,&texture);
    }
    if (resolveFbo) { glBindFramebuffer(GL_FRAMEBUFFER,0); glDeleteFramebuffers(1,&resolveFbo); glDeleteFramebuffers(1,&multisampleFbo); glDeleteTextures(1,&resolvedColor); glDeleteRenderbuffers(1,&sampleColor); glDeleteRenderbuffers(1,&sampleStencil); }
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroySurface(display,surface); eglDestroyContext(display,context); eglTerminate(display);
    std::puts("GLES pixel regression: rounded snapshot/blur, clipped animated menu, nested restore, square dock all PASS");
}
