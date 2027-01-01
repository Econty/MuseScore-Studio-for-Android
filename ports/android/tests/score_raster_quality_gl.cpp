// SPDX-License-Identifier: GPL-3.0-only
// Offscreen Linux EGL regression for the production vector-AA helpers.
#include "score_raster_target.h"
#include "score_raster_quality.h"
#include <EGL/eglext.h>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using muse::android::scoreRaster::Target;
struct Pt {
    double xx=0,yy=0;
    double x()const{return xx;} double y()const{return yy;}
    Pt operator+(Pt v)const{return {xx+v.xx,yy+v.yy};}
    Pt operator-(Pt v)const{return {xx-v.xx,yy-v.yy};}
    Pt operator*(double d)const{return {xx*d,yy*d};}
};
struct Vertex{float x,y,u,v;std::array<unsigned char,4> tint;float mode;};
constexpr int W=640,H=360;
GLuint program=0,buffer=0;
int width=W,height=H;
GLuint shader(GLenum type,const std::string& s){
    auto id=glCreateShader(type);const char* p=s.c_str();glShaderSource(id,1,&p,nullptr);glCompileShader(id);
    GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[4096];glGetShaderInfoLog(id,sizeof(log),nullptr,log);std::cerr<<log<<'\n';}
    assert(ok);return id;
}
std::string file(const char* p){std::ifstream f(p);return {std::istreambuf_iterator<char>(f),{}};}
Vertex vertex(Pt p,float mode=0,float u=0,float v=0){return {float(2*p.x()/width-1),float(1-2*p.y()/height),u,v,{0,0,0,255},float(mode)};}
void draw(GLenum mode,const std::vector<Vertex>& vertices){
    glUseProgram(program);glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
    glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,u)));
    glVertexAttribPointer(2,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,tint)));
    glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,mode)));
    for(int i=0;i<4;++i)glEnableVertexAttribArray(i);
    glDrawArrays(mode,0,vertices.size());
}
void line(Pt a,Pt b,double thick,bool aa,bool round=false){
    auto d=b-a;double len=std::hypot(d.x(),d.y());Pt n{-d.y()/len,d.x()/len};
    auto side=n*(thick*.5);
    if(!aa){
        if(!round&&std::abs(d.y())<1e-9){
            // Exact previous staff-line subpixel coverage path.
            const double low=a.y()-thick*.5,high=a.y()+thick*.5;
            for(double y=std::floor(low);y<high;++y){
                const auto overlap=std::min(high,y+1)-std::max(low,y);
                const auto alpha=static_cast<unsigned char>(std::lround(255*overlap*std::max(1.,.32/thick)));
                auto v=std::vector<Vertex>{vertex({a.x(),y}),vertex({a.x(),y+1}),vertex({b.x(),y}),vertex({b.x(),y+1})};
                for(auto& k:v)k.tint[3]=alpha;draw(GL_TRIANGLE_STRIP,v);
            }
        }else{
            draw(GL_TRIANGLE_STRIP,{vertex(a+side),vertex(a-side),vertex(b+side),vertex(b-side)});
            if(round)for(Pt center:{a,b}){
                std::vector<Vertex> fan{vertex(center)};
                for(int i=0;i<=16;++i){double q=i*6.283185307179586/16;fan.push_back(vertex(center+Pt{std::cos(q),std::sin(q)}*(thick*.5)));}
                draw(GL_TRIANGLE_FAN,fan);
            }
        }
        return;
    }
    // Same signed-distance strip as GlesPainter; shader extracted from it.
    thick=std::max(.32,thick);side=n*(thick*.5);
    const double footprint=muse::android::scoreRaster::pixelFootprint(n.x(),n.y());
    const auto fringe=n*(footprint*.5);const float inside=thick/footprint+.5;
    draw(GL_TRIANGLE_STRIP,{vertex(a+side+fringe,4,-.5f,inside),vertex(a-side-fringe,4,inside,-.5f),vertex(b+side+fringe,4,-.5f,inside),vertex(b-side-fringe,4,inside,-.5f)});
    if(round) {
        const double radius=thick*.5,extent=radius+.75;const auto t=d*(1./len);
        for(auto [center,sign]:std::array<std::pair<Pt,double>,2>{{{a,-1.},{b,1.}}}){
            auto v=n*extent,u=t*(sign*extent);
            draw(GL_TRIANGLE_STRIP,{vertex(center+v,5+radius,0,extent),vertex(center-v,5+radius,0,-extent),
                vertex(center+v+u,5+radius,extent,extent),vertex(center-v+u,5+radius,extent,-extent)});
        }
    }
}
void curve(Pt a,Pt b,Pt c,Pt d,std::vector<Pt>& out,bool adaptive){
    out.push_back(a);
    if(adaptive) {
        muse::android::scoreRaster::flattenCubic(a,b,c,d,[](Pt p){return p;},[&](Pt p){out.push_back(p);});
    }else{
        auto delta=d-a;const int segments=int(std::clamp(std::sqrt(std::hypot(delta.x(),delta.y()))*2.,12.,64.));
        for(int i=1;i<=segments;++i){double t=double(i)/segments,s=1-t;out.push_back(a*(s*s*s)+b*(3*s*s*t)+c*(3*s*t*t)+d*(t*t*t));}
    }
}
void render(int factor,bool aa){
    // Original geometry fixture: horizontal staff lines, filled tapered
    // cubic slurs, diagonal crescendo/diminuendo shapes, and thin oblique lines.
    const auto p=[&](double x,double y){return Pt{x*factor,y*factor};};
    glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(1,1,1,1);glStencilMask(255);glClear(GL_COLOR_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
    for(int i=0;i<5;++i)line(p(45,65.27+i*9.25),p(595,65.27+i*9.25),.65*factor,aa);
    // Create two cubic contours, with the same endpoint and a variable-width interior.
    // Stencil fill follows the painter's odd-even algorithm.
    std::vector<Pt> shape;
    curve(p(90,58),p(205,-9),p(368,16),p(480,55),shape,aa);
    curve(p(480,55),p(365,21),p(205,-2),p(90,58),shape,aa);
    std::vector<Vertex> fan;
    for(Pt v:shape)fan.push_back(vertex(v));
    glEnable(GL_STENCIL_TEST);glStencilMask(0x7f);glClear(GL_STENCIL_BUFFER_BIT);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);glStencilFunc(GL_ALWAYS,0,0);glStencilOp(GL_KEEP,GL_KEEP,GL_INVERT);
    draw(GL_TRIANGLE_FAN,fan);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glStencilMask(0);glStencilFunc(GL_NOTEQUAL,0,0x7f);glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);
    draw(GL_TRIANGLE_STRIP,{vertex(p(85,0)),vertex(p(487,0)),vertex(p(85,65)),vertex(p(487,65))});glDisable(GL_STENCIL_TEST);
    line(p(75,160),p(278,143.4),.85*factor,aa);line(p(75,160),p(278,176.6),.85*factor,aa);
    line(p(365,143.4),p(566,160),.85*factor,aa);line(p(365,176.6),p(566,160),.85*factor,aa);
    line(p(45,223),p(595,200.6),.75*factor,aa);
    // Real Box::draw style: pen width 0.10 spatium, round caps, 5:5 dash.
    // At small zoom this is under one physical pixel.
    const auto dash=[&](Pt a,Pt b){
        auto d=b-a;const double len=std::hypot(d.x(),d.y());const auto t=d*(1./len);
        for(double offset=0;offset<len;offset+=4.)line(p((a+t*offset).x(),(a+t*offset).y()),p((a+t*std::min(len,offset+2.)).x(),(a+t*std::min(len,offset+2.)).y()),.40*factor,aa,true);
    };
    dash({65.15,251.15},{574.15,251.15});dash({574.15,251.15},{574.15,337.15});
    dash({574.15,337.15},{65.15,337.15});dash({65.15,337.15},{65.15,251.15});
}
void capture(const char* filename,std::vector<unsigned char>& data){
    data.resize(W*H*4);glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,data.data());assert(glGetError()==GL_NO_ERROR);
    std::ofstream f(filename,std::ios::binary);f<<"P6\n"<<W<<" "<<H<<"\n255\n";
    for(int y=H-1;y>=0;--y)for(int x=0;x<W;++x)f.write(reinterpret_cast<char*>(&data[(y*W+x)*4]),3);
}
int main(int argc,char** argv){
    assert(argc==5);const bool forceSSAA=std::string(argv[1])=="ssaa";
    EGLDisplay display=eglGetDisplay(EGL_DEFAULT_DISPLAY);assert(display!=EGL_NO_DISPLAY&&eglInitialize(display,nullptr,nullptr));
    assert(eglBindAPI(EGL_OPENGL_ES_API));
    EGLint cfgAttrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_STENCIL_SIZE,8,EGL_NONE};
    EGLConfig config;EGLint n=0;assert(eglChooseConfig(display,cfgAttrs,&config,1,&n)&&n);
    EGLint surfaceAttrs[]={EGL_WIDTH,W,EGL_HEIGHT,H,EGL_NONE},contextAttrs[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLContext context=eglCreateContext(display,config,EGL_NO_CONTEXT,contextAttrs);assert(context!=EGL_NO_CONTEXT);
    EGLSurface surface=eglCreatePbufferSurface(display,config,surfaceAttrs);assert(surface!=EGL_NO_SURFACE);
    assert(eglMakeCurrent(display,surface,surface,context));
    const auto* version=glGetString(GL_VERSION);std::cout<<version<<" / "<<glGetString(GL_RENDERER)<<'\n';
    auto vs=shader(GL_VERTEX_SHADER,file(argv[2])),fs=shader(GL_FRAGMENT_SHADER,file(argv[3]));program=glCreateProgram();
    glAttachShader(program,vs);glAttachShader(program,fs);glBindAttribLocation(program,0,"position");glBindAttribLocation(program,1,"texcoord");glBindAttribLocation(program,2,"color");glBindAttribLocation(program,3,"mode");glLinkProgram(program);
    GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);assert(linked);glDeleteShader(vs);glDeleteShader(fs);glGenBuffers(1,&buffer);
    glUseProgram(program);glUniform1i(glGetUniformLocation(program,"image"),0);
    GLuint resolvedFrame=0,resolvedTexture=0,resolvedStencil=0;glGenFramebuffers(1,&resolvedFrame);glGenTextures(1,&resolvedTexture);glBindTexture(GL_TEXTURE_2D,resolvedTexture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glBindFramebuffer(GL_FRAMEBUFFER,resolvedFrame);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,resolvedTexture,0);
    glGenRenderbuffers(1,&resolvedStencil);glBindRenderbuffer(GL_RENDERBUFFER,resolvedStencil);glRenderbufferStorage(GL_RENDERBUFFER,GL_STENCIL_INDEX8,W,H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,resolvedStencil);assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
    render(1,false);std::vector<unsigned char> old,newer;
    const std::string output=argv[4];capture((output+"-before.ppm").c_str(),old);
    {
        Target target;auto t0=std::chrono::steady_clock::now();
        int samples=forceSSAA?0:target.beginMsaa(W,H);
        if(samples){width=W;height=H;render(1,true);assert(target.resolveMsaa(resolvedFrame));}
        else{
            assert(target.beginSupersampled(W*2,H*2));width=W*2;height=H*2;render(2,true);
            glBindFramebuffer(GL_FRAMEBUFFER,resolvedFrame);width=W;height=H;glViewport(0,0,W,H);
            glDisable(GL_BLEND);glDisable(GL_STENCIL_TEST);glDisable(GL_SCISSOR_TEST);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,target.resolvedSource());
            // Same raw premultiplied texture copy as ScorePageCache.
            auto a=vertex({0,0},2,0,1),b=vertex({W,0},2,1,1),c=vertex({0,H},2,0,0),d=vertex({W,H},2,1,0);
            for(auto* v:{&a,&b,&c,&d})v->tint={255,255,255,255};
            draw(GL_TRIANGLE_STRIP,{a,b,c,d});
        }
        glFinish();std::cout<<"sample path: "<<(samples?std::to_string(samples)+"x MSAA":"2x2 SSAA")<<"; elapsed "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count()<<" ms\n";
        capture((output+"-after.ppm").c_str(),newer);
    }
    auto partial=[&](const std::vector<unsigned char>& pixels,int y0,int y1){
        int n=0;for(int y=y0;y<y1;++y)for(int x=0;x<W;++x){const auto v=pixels[((H-1-y)*W+x)*4];n+=v>0&&v<255;}return n;
    };
    for(auto [y0,y1]:std::array<std::array<int,2>,4>{{{0,64},{135,185},{190,230},{245,345}}}){
        int a=partial(old,y0,y1),b=partial(newer,y0,y1);std::cout<<"partial coverage rows "<<y0<<'-'<<y1<<": "<<a<<" -> "<<b<<'\n';assert(b>a+10);
    }
    assert(muse::android::scoreRaster::lineCoverage(.1,.1)>.19&&muse::android::scoreRaster::lineCoverage(.1,.1)<.21);
    // Closed cubic: endpoint-distance based subdivision used to choose its minimum.
    std::vector<Pt> points;curve({0,0},{1000,-1000},{-1000,-1000},{0,0},points,true);
    assert(points.size()>64&&points.size()<=4097);
    // Error bound: evaluate dense true cubic and measure closest polyline.
    double maxError=0;for(int i=0;i<=4000;++i){
        double t=i/4000.,s=1-t;Pt p=Pt{1000,-1000}*(3*s*s*t)+Pt{-1000,-1000}*(3*s*t*t);
        double best=1e9;for(size_t j=1;j<points.size();++j){auto d=points[j]-points[j-1],v=p-points[j-1];auto den=d.x()*d.x()+d.y()*d.y();auto u=den>0?std::clamp((v.x()*d.x()+v.y()*d.y())/den,0.,1.):0.;auto e=v-d*u;best=std::min(best,std::hypot(e.x(),e.y()));}
        maxError=std::max(maxError,best);
    }
    std::cout<<"closed curve maximum deviation: "<<maxError<<" px, "<<points.size()<<" vertices\n";assert(maxError<=.21);
    std::cout<<"PASS actual GPU framebuffer, edges, cubic error bound\n";
    glDeleteTextures(1,&resolvedTexture);glDeleteFramebuffers(1,&resolvedFrame);glDeleteRenderbuffers(1,&resolvedStencil);glDeleteBuffers(1,&buffer);glDeleteProgram(program);
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroySurface(display,surface);eglDestroyContext(display,context);eglTerminate(display);
}
