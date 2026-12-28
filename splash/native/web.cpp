// SPDX-License-Identifier: GPL-3.0-only
// Browser adapter for exactly the v2026.12.64 native splash scene and GLES2 renderer.
#include "splash_renderer.h"
#include "splash_strings.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <memory>
using namespace muse::android::splash;
namespace {
std::unique_ptr<Scene> scene;
Renderer renderer;
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context=0;
std::vector<int16_t> pcm;
}
extern "C" {
EMSCRIPTEN_KEEPALIVE int splash_init(int width,int height,int light,unsigned seed) {
    if (context) return 0;
    EmscriptenWebGLContextAttributes a;
    emscripten_webgl_init_context_attributes(&a);
    a.alpha=true;a.antialias=false;a.depth=false;a.stencil=false;a.premultipliedAlpha=true;
    a.majorVersion=1;a.minorVersion=0;a.preserveDrawingBuffer=false;
    context=emscripten_webgl_create_context("#intro-canvas",&a);
    if(context<=0){context=0;return 0;}
    emscripten_webgl_make_context_current(context);
    scene=std::make_unique<Scene>();
    scene->resize(width,height);
    scene->appearance=light?Appearance::Light:Appearance::Dark;
    scene->reset(false,seed?seed:1);
    return 1;
}
EMSCRIPTEN_KEEPALIVE void splash_resize(int w,int h){if(scene)scene->resize(w,h);}
EMSCRIPTEN_KEEPALIVE void splash_theme(int light){if(scene)scene->appearance=light?Appearance::Light:Appearance::Dark;}
EMSCRIPTEN_KEEPALIVE int splash_draw(float dt,int w,int h){
    if(!scene)return -1;
    scene->update(dt);
    glViewport(0,0,w,h);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
    if(!renderer.draw(*scene,w,h))return -1;
    return scene->finished()?1:0;
}
EMSCRIPTEN_KEEPALIVE void splash_fly(){if(scene)scene->beginFlight();}
EMSCRIPTEN_KEEPALIVE float splash_brand_alpha(){return scene?scene->brandAlpha():0;}
EMSCRIPTEN_KEEPALIVE int splash_departure(){if(!scene||scene->departures.empty())return -1;int rank=scene->departures.back();scene->departures.pop_back();return rank;}
EMSCRIPTEN_KEEPALIVE int splash_pointer(float x,float y,int kind){
    if(!scene||scene->flying)return 0;
    Vec p=scene->layout.design(x,y);
    if(kind==0)scene->pointer(p,true);
    if(kind==1)scene->move(p);
    if(kind==2)scene->release(false);
    return scene->hitRibbon(p)?1:0;
}
EMSCRIPTEN_KEEPALIVE void splash_close(){
    if(context){emscripten_webgl_make_context_current(context);
        renderer.release();emscripten_webgl_destroy_context(context);context=0;}
    scene.reset();pcm.clear();pcm.shrink_to_fit();
}
EMSCRIPTEN_KEEPALIVE int splash_pcm_size(int note,unsigned seed){pcm=stringPcm(note,seed);return int(pcm.size());}
EMSCRIPTEN_KEEPALIVE const int16_t* splash_pcm_data(){return pcm.data();}
}
