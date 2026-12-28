// SPDX-License-Identifier: GPL-3.0-only
#include "splash_renderer.h"
#include <array>
#include <cstddef>

namespace muse::android::splash {
namespace {
GLuint program(const char* vert,const char* frag,const std::array<const char*,3>& names)
{
    auto compile=[](GLenum type,const char* source) {
        GLuint shader=glCreateShader(type);glShaderSource(shader,1,&source,nullptr);glCompileShader(shader);
        GLint ok=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);if(!ok){glDeleteShader(shader);return GLuint(0);}return shader;
    };
    auto v=compile(GL_VERTEX_SHADER,vert),f=compile(GL_FRAGMENT_SHADER,frag);
    GLuint p=0;
    if(v&&f){p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);for(int i=0;i<3;++i)if(names[i])glBindAttribLocation(p,i,names[i]);glLinkProgram(p);GLint linked=0;glGetProgramiv(p,GL_LINK_STATUS,&linked);if(!linked){glDeleteProgram(p);p=0;}}
    if(v)glDeleteShader(v);
    if(f)glDeleteShader(f);
    return p;
}
constexpr auto bgV=R"(
attribute vec2 vertex;
varying highp vec2 uv;
void main(){gl_Position=vec4(vertex,0.,1.);uv=vertex*vec2(.5,-.5)+.5;}
)";
constexpr auto bgF=R"(
precision mediump float;
varying highp vec2 uv;
uniform highp vec2 extent, center;
uniform highp vec2 rotation;
uniform float scale,opacity,phase,portrait,safety,lightTheme,highContrast;
uniform vec3 baseColor,accentColor;
uniform vec2 safeStart;
float glow(vec2 p,vec2 c,vec2 r){vec2 d=(p-c)/r;return max(0.,1.-length(d));}
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
void main(){
 highp vec2 p=uv*extent;
 if(safety>0.){
  float pos=mix(p.x,p.y,portrait);
  float mask=1.-smoothstep(safeStart.x,safeStart.y,pos);
  gl_FragColor=vec4(baseColor,safety*mask);return;
 }
 vec2 d=(p-center)/scale;
 vec2 q=vec2(rotation.x*d.x+rotation.y*d.y,rotation.x*d.y-rotation.y*d.x)+vec2(850.,270.);
 vec3 c=baseColor;
 float blue=glow(q,vec2(688.,342.),vec2(530.,321.));
 float violet=glow(q,vec2(939.,22.),vec2(545.,370.));
 float aqua=glow(q,vec2(603.,638.),vec2(455.,260.));
 if(lightTheme>.5){
  // Deliberately authored porcelain palette, not a negative of Dark.
  float calm=1.-highContrast*.78;
  c=mix(c,vec3(.75,.87,.97),blue*.42*calm);
  c=mix(c,vec3(.84,.79,.96),violet*.46*calm);
  c=mix(c,vec3(.76,.92,.95),aqua*.38*calm);
  c=mix(c,accentColor,blue*.09*calm);
 }else{
  c+=vec3(.035,.18,.34)*blue*.60;
  c+=vec3(.23,.105,.45)*violet*.56;
  c+=vec3(.008,.26,.36)*aqua*.59;
  c+=accentColor*blue*.028;
 }
 vec2 cells=p/48.+vec2(sin(phase)*.2,cos(phase)*.2);
 vec2 tile=floor(cells),f=fract(cells);
 float h=hash(tile);vec2 s=vec2(h,hash(tile+vec2(19.,5.)));
 float star=(1.-smoothstep(.006,.056,length(f-s)))*step(.57,h);
 c+=mix(vec3(.35,.65,.95)*.55,-vec3(.10,.12,.16)*.34,lightTheme)*star*(1.-highContrast*.7);
 gl_FragColor=vec4(c,opacity);
}
)";
constexpr auto ribbonV=R"(
precision highp float;
attribute vec4 shape;
attribute vec4 face;
attribute vec4 detail;
uniform vec2 extent;
uniform float density;
varying mediump vec4 tint;
varying mediump vec3 rim;
varying mediump vec2 section;
void main(){
 float side=sign(face.a),wide=length(shape.zw)*density;
 float code=abs(detail.w),joined=code>0.?1.-smoothstep(0.,128.,floor(code/8.)):0.;
 float pad=.62*(1.-joined),span=wide+pad;
 vec2 p=shape.xy;
 if(wide>.0001)p+=shape.zw*side*(span/wide);
 float full=mix(wide,5.*wide,joined);
 float slice=mod(code,8.)-1.;
 float across=mix(side,((2.*slice+1.)/5.-1.)+side*sign(detail.w)*.2,joined);
 tint=vec4(face.rgb,abs(face.a)*min(1.,full*2.));
 rim=detail.rgb;section=vec2(across,full+.62);
 gl_Position=vec4(p/extent*vec2(2.,-2.)+vec2(-1.,1.),0.,1.);
}
)";
constexpr auto ribbonF=R"(
precision mediump float;
varying vec4 tint;
varying vec3 rim;
varying vec2 section;
uniform float lightTheme,highContrast;
void main(){
 float x=section.x,s=section.y;
 float mask=clamp((1.-abs(x))*s,0.,1.);
 float w=1.-smoothstep(.5,2.45,(1.-x)*s);
 float edge=w+.30*(1.-smoothstep(.5,2.25,(x+1.)*s));
 float fresnel=.085+.17*(1.-smoothstep(0.,.7,abs(x-.58)));
 vec3 c=mix(tint.rgb*(.82+.19*x),rim,clamp(edge+fresnel,0.,1.));
 // Satin and ice colors lift the deep shades on light porcelain. Keep
 // dark hues and opaque rear bands distinguishable, not inverted.
 c=mix(c,mix(c,vec3(.91,.95,1.),.31-highContrast*.16),lightTheme);
 float a=tint.a*mask;gl_FragColor=vec4(c*a,a);
}
)";
}
bool Renderer::initialize()
{
    if(m_background&&m_ribbons&&m_buffer)return true;
    m_background=program(bgV,bgF,{"vertex",nullptr,nullptr});
    m_ribbons=program(ribbonV,ribbonF,{"shape","face","detail"});
    if(!m_background||!m_ribbons){release();return false;}
    glGenBuffers(1,&m_buffer);return m_buffer!=0;
}
bool Renderer::draw(Scene& scene,int width,int height)
{
    if(!initialize())return false;
    const auto& l=scene.layout;
    const auto palette=paletteFor(scene.appearance);
    const auto base=rgb(palette.background);
    glViewport(0,0,width,height);glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glBindBuffer(GL_ARRAY_BUFFER,m_buffer);
    glUseProgram(m_background);
    glUniform2f(glGetUniformLocation(m_background,"extent"),l.w,l.h);
    glUniform2f(glGetUniformLocation(m_background,"center"),l.center.x,l.center.y);
    glUniform2f(glGetUniformLocation(m_background,"rotation"),std::cos(l.rotation),std::sin(l.rotation));
    glUniform1f(glGetUniformLocation(m_background,"scale"),l.k);
    glUniform1f(glGetUniformLocation(m_background,"phase"),scene.phase);
    glUniform1f(glGetUniformLocation(m_background,"opacity"),scene.backgroundAlpha());
    glUniform1f(glGetUniformLocation(m_background,"safety"),0);
    glUniform3f(glGetUniformLocation(m_background,"baseColor"),base.r,base.g,base.b);
    glUniform3f(glGetUniformLocation(m_background,"accentColor"),scene.accent.r,scene.accent.g,scene.accent.b);
    glUniform1f(glGetUniformLocation(m_background,"lightTheme"),palette.light?1.f:0.f);
    glUniform1f(glGetUniformLocation(m_background,"highContrast"),palette.highContrast?1.f:0.f);
    constexpr std::array<float,8> quad{-1,-1,1,-1,-1,1,1,1};
    glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad.data(),GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);glDisableVertexAttribArray(1);glDisableVertexAttribArray(2);glDisableVertexAttribArray(3);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(float),nullptr);glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    const auto& v=scene.mesh();if(v.empty())return true;
    glUseProgram(m_ribbons);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glUniform2f(glGetUniformLocation(m_ribbons,"extent"),l.w,l.h);
    glUniform1f(glGetUniformLocation(m_ribbons,"density"),l.scale);
    glUniform1f(glGetUniformLocation(m_ribbons,"lightTheme"),palette.light?1.f:0.f);
    glUniform1f(glGetUniformLocation(m_ribbons,"highContrast"),palette.highContrast?1.f:0.f);
    glBufferData(GL_ARRAY_BUFFER,v.size()*sizeof(Vertex),v.data(),GL_STREAM_DRAW);
    for(int i=0;i<3;++i){glEnableVertexAttribArray(i);glVertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(size_t(i)*4*sizeof(float)));}
    glDrawArrays(GL_TRIANGLE_STRIP,0,GLsizei(v.size()));
    // Keep the original title/link area readable over the denser fan;
    // this gradient is gone before the sheets of the real editor appear.
    if(scene.brandAlpha()>0){
        const float aspect=l.w/l.h;
        const float strength=(l.portrait?.83f:.82f*smooth(2.04f,1.36f,aspect))*scene.brandAlpha();
        if(strength>.001f){
            glUseProgram(m_background);
            glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            glUniform1f(glGetUniformLocation(m_background,"safety"),strength);
            glUniform1f(glGetUniformLocation(m_background,"portrait"),l.portrait?1.f:0.f);
            const float start=l.portrait?l.meta.y+28*l.metaScale:l.brand.x+462*l.brandScale;
            glUniform2f(glGetUniformLocation(m_background,"safeStart"),start,start+(l.portrait?l.h*.105f:141*l.brandScale));
            glBufferData(GL_ARRAY_BUFFER,sizeof(quad),quad.data(),GL_STREAM_DRAW);
            glDisableVertexAttribArray(1);glDisableVertexAttribArray(2);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(float),nullptr);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        }
    }
    return true;
}
void Renderer::release()
{
    if(m_buffer)glDeleteBuffers(1,&m_buffer);
    if(m_background)glDeleteProgram(m_background);
    if(m_ribbons)glDeleteProgram(m_ribbons);
    m_background=m_ribbons=m_buffer=0;
}
}
