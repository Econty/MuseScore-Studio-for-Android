// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace muse::android::scoreRaster {
// A transient antialiased target. Resolved page textures remain single-sample,
// at their original size, so the persistent page-cache budget is unchanged.
// Android and Linux currently request ES2; use ES3 resolve only if the actual
// context exposes it, and otherwise use a portable twice-resolution target.
class Target
{
public:
    Target() = default;
    ~Target() { release(); }
    Target(const Target&) = delete;
    Target& operator=(const Target&) = delete;

    int beginMsaa(int width, int height)
    {
        const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        if (!version || std::strncmp(version,"OpenGL ES 3",11)!=0) return 0;
        storage=reinterpret_cast<Storage>(eglGetProcAddress("glRenderbufferStorageMultisample"));
        blit=reinterpret_cast<Blit>(eglGetProcAddress("glBlitFramebuffer"));
        if (!storage || !blit) return 0;
        GLint maxSamples=0, maxSize=0;
        glGetIntegerv(maxSamplesEnum,&maxSamples);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&maxSize);
        if (width<=0 || height<=0 || width>maxSize || height>maxSize) return 0;
        // Color + stencil often occupy eight bytes per sample even if the
        // reported stencil is 8-bit. Limit temporary storage to 64 MiB.
        for (int samples : {4,2}) {
            if (samples>maxSamples || size_t(width)*height*samples*8 > temporaryBudget) continue;
            if (frame&&width==w&&height==h&&samples==sampleCount) {
                glBindFramebuffer(GL_FRAMEBUFFER,frame);
                return samples;
            }
            release();
            clearErrors();
            glGenFramebuffers(1,&frame);
            glGenRenderbuffers(1,&color);
            glGenRenderbuffers(1,&stencil);
            glBindFramebuffer(GL_FRAMEBUFFER,frame);
            glBindRenderbuffer(GL_RENDERBUFFER,color);
            storage(GL_RENDERBUFFER,samples,rgba8,width,height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,color);
            glBindRenderbuffer(GL_RENDERBUFFER,stencil);
            storage(GL_RENDERBUFFER,samples,GL_STENCIL_INDEX8,width,height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,stencil);
            glBindRenderbuffer(GL_RENDERBUFFER,0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&glGetError()==GL_NO_ERROR) {
                w=width;h=height;sampleCount=samples;
                return samples;
            }
            release();
        }
        clearErrors();
        return 0;
    }
    bool resolveMsaa(GLuint destination)
    {
        if (!sampleCount || !blit) return false;
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(readFramebuffer,frame);
        glBindFramebuffer(drawFramebuffer,destination);
        blit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        const bool ok=glGetError()==GL_NO_ERROR;
        glBindFramebuffer(GL_FRAMEBUFFER,destination);
        return ok;
    }

    // width/height here are rendered (twice the output) physical pixels.
    bool beginSupersampled(int width,int height)
    {
        if(width<=0||height<=0||size_t(width)*height*8>temporaryBudget) return false;
        if(frame&&texture&&w==width&&h==height&&!sampleCount){
            glBindFramebuffer(GL_FRAMEBUFFER,frame);return true;
        }
        release();clearErrors();
        glGenFramebuffers(1,&frame);
        glGenTextures(1,&texture);
        glGenRenderbuffers(1,&stencil);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER,frame);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        glBindRenderbuffer(GL_RENDERBUFFER,stencil);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_STENCIL_INDEX8,width,height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,stencil);
        glBindRenderbuffer(GL_RENDERBUFFER,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE||glGetError()!=GL_NO_ERROR){
            release();clearErrors();return false;
        }
        w=width;h=height;
        return true;
    }
    GLuint resolvedSource()const{return texture;}
    void release()
    {
        if(frame)glDeleteFramebuffers(1,&frame);
        if(color)glDeleteRenderbuffers(1,&color);
        if(stencil)glDeleteRenderbuffers(1,&stencil);
        if(texture)glDeleteTextures(1,&texture);
        frame=color=stencil=texture=0;w=h=sampleCount=0;
    }

    static int supersampleTileLimit()
    {
        GLint textureLimit=0,renderbufferLimit=0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&textureLimit);
        glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&renderbufferLimit);
        // Four million temporary pixels at 2x, <=32 MiB worst-case RGBA/stencil.
        return std::max(0,std::min({1024,textureLimit/2,renderbufferLimit/2}));
    }

private:
    static constexpr GLenum maxSamplesEnum=0x8D57,rgba8=0x8058;
    static constexpr GLenum readFramebuffer=0x8CA8,drawFramebuffer=0x8CA9;
    static constexpr size_t temporaryBudget=64u*1024u*1024u;
    using Storage=void(GL_APIENTRYP)(GLenum,GLsizei,GLenum,GLsizei,GLsizei);
    using Blit=void(GL_APIENTRYP)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
    static void clearErrors(){for(int i=0;i<8&&glGetError()!=GL_NO_ERROR;++i){}}
    Storage storage=nullptr;Blit blit=nullptr;
    GLuint frame=0,color=0,stencil=0,texture=0;
    int w=0,h=0,sampleCount=0;
};
}
