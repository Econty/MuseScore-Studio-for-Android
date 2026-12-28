// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <GLES2/gl2.h>
#include "splash_scene.h"

namespace muse::android::splash {
class Renderer {
public:
    bool draw(Scene& scene,int width,int height);
    void release();
private:
    bool initialize();
    GLuint m_background=0,m_ribbons=0,m_buffer=0;
};
}
