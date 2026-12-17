#include "sky_panorama.hpp"
#include "sky_bindings.hpp"
#include "sky_animation.hpp"
#include "runtime_budget.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../core/module_registry.hpp"
#include "../../../resource.h"
#include <Windows.h>
#include <jvmti.h>
#include <gl/GL.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <array>
#include <atomic>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

extern JavaVM* jvm;

namespace
{
    using Microsoft::WRL::ComPtr;
    constexpr GLenum texture0=0x84C0,current_program=0x8B8D,vertex_array_binding=0x85B5;
    constexpr GLenum active_texture=0x84E0,unpack_buffer=0x88EC,unpack_binding=0x88EF;
    constexpr GLenum blend_src_rgb=0x80C9,blend_dst_rgb=0x80C8,blend_src_alpha=0x80CB,blend_dst_alpha=0x80CA;
    constexpr GLenum equation_rgb=0x8009,equation_alpha=0x883D,func_add=0x8006;
    struct gl_api
    {
#define SKY_FUNCTION(name,result,...) using name##_fn=result(APIENTRY*)(__VA_ARGS__); name##_fn name=nullptr;
        SKY_FUNCTION(ActiveTexture,void,GLenum)
        SKY_FUNCTION(CreateShader,GLuint,GLenum)
        SKY_FUNCTION(ShaderSource,void,GLuint,GLsizei,const char* const*,const GLint*)
        SKY_FUNCTION(CompileShader,void,GLuint)
        SKY_FUNCTION(GetShaderiv,void,GLuint,GLenum,GLint*)
        SKY_FUNCTION(DeleteShader,void,GLuint)
        SKY_FUNCTION(CreateProgram,GLuint,void)
        SKY_FUNCTION(AttachShader,void,GLuint,GLuint)
        SKY_FUNCTION(LinkProgram,void,GLuint)
        SKY_FUNCTION(GetProgramiv,void,GLuint,GLenum,GLint*)
        SKY_FUNCTION(DeleteProgram,void,GLuint)
        SKY_FUNCTION(UseProgram,void,GLuint)
        SKY_FUNCTION(GenVertexArrays,void,GLsizei,GLuint*)
        SKY_FUNCTION(BindVertexArray,void,GLuint)
        SKY_FUNCTION(DeleteVertexArrays,void,GLsizei,const GLuint*)
        SKY_FUNCTION(GetUniformLocation,GLint,GLuint,const char*)
        SKY_FUNCTION(Uniform1i,void,GLint,GLint)
        SKY_FUNCTION(Uniform1f,void,GLint,GLfloat)
        SKY_FUNCTION(Uniform3f,void,GLint,GLfloat,GLfloat,GLfloat)
        SKY_FUNCTION(UniformMatrix4fv,void,GLint,GLsizei,GLboolean,const GLfloat*)
        SKY_FUNCTION(GenerateMipmap,void,GLenum)
        SKY_FUNCTION(BindBuffer,void,GLenum,GLuint)
        SKY_FUNCTION(BlendFuncSeparate,void,GLenum,GLenum,GLenum,GLenum)
        SKY_FUNCTION(BlendEquationSeparate,void,GLenum,GLenum)
        SKY_FUNCTION(BindSampler,void,GLuint,GLuint)
        SKY_FUNCTION(GenFramebuffers,void,GLsizei,GLuint*)
        SKY_FUNCTION(DeleteFramebuffers,void,GLsizei,const GLuint*)
        SKY_FUNCTION(BindFramebuffer,void,GLenum,GLuint)
        SKY_FUNCTION(FramebufferTexture2D,void,GLenum,GLenum,GLenum,GLuint,GLint)
#undef SKY_FUNCTION
        bool load()
        {
            const auto proc=[](const char* name) {
                auto address=wglGetProcAddress(name);
                const auto value=reinterpret_cast<std::intptr_t>(address);
                return value>3 || value<-1 ? address : nullptr;
            };
#define SKY_LOAD(name) name=reinterpret_cast<name##_fn>(proc("gl" #name)); if (!name) return false;
            SKY_LOAD(ActiveTexture) SKY_LOAD(CreateShader) SKY_LOAD(ShaderSource) SKY_LOAD(CompileShader)
            SKY_LOAD(GetShaderiv) SKY_LOAD(DeleteShader) SKY_LOAD(CreateProgram) SKY_LOAD(AttachShader)
            SKY_LOAD(LinkProgram) SKY_LOAD(GetProgramiv) SKY_LOAD(DeleteProgram) SKY_LOAD(UseProgram)
            SKY_LOAD(GenVertexArrays) SKY_LOAD(BindVertexArray) SKY_LOAD(DeleteVertexArrays)
            SKY_LOAD(GetUniformLocation) SKY_LOAD(Uniform1i) SKY_LOAD(Uniform1f) SKY_LOAD(Uniform3f) SKY_LOAD(UniformMatrix4fv)
            SKY_LOAD(GenerateMipmap) SKY_LOAD(BindBuffer) SKY_LOAD(BlendFuncSeparate) SKY_LOAD(BlendEquationSeparate)
            SKY_LOAD(GenFramebuffers) SKY_LOAD(DeleteFramebuffers) SKY_LOAD(BindFramebuffer) SKY_LOAD(FramebufferTexture2D)
#undef SKY_LOAD
            BindSampler=reinterpret_cast<BindSampler_fn>(proc("glBindSampler"));
            return true;
        }
    };
    struct gl_restore
    {
        gl_api& gl;
        GLint program=0,vao=0,active=0,texture=0,sampler=0,next_texture=0,next_sampler=0,depth_func=0,polygon[2]{};
        GLint src_rgb=0,dst_rgb=0,src_a=0,dst_a=0,eq_rgb=0,eq_a=0;
        GLint draw_fbo=0,read_fbo=0;
        GLboolean depth_write{},colors[4]{};
        GLdouble range[2]{};
        const std::array<GLenum,6> capabilities{GL_BLEND,GL_DEPTH_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_STENCIL_TEST,0x8C89};
        std::array<GLboolean,6> enabled{};
        explicit gl_restore(gl_api& api) : gl(api)
        {
            glGetIntegerv(0x8CA6,&draw_fbo); glGetIntegerv(0x8CAA,&read_fbo);
            glGetIntegerv(current_program,&program); glGetIntegerv(vertex_array_binding,&vao);
            glGetIntegerv(active_texture,&active); gl.ActiveTexture(texture0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
            if (gl.BindSampler) glGetIntegerv(0x8919,&sampler);
            gl.ActiveTexture(texture0+1);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&next_texture);
            if (gl.BindSampler) glGetIntegerv(0x8919,&next_sampler);
            gl.ActiveTexture(texture0);
            glGetIntegerv(GL_DEPTH_FUNC,&depth_func); glGetBooleanv(GL_DEPTH_WRITEMASK,&depth_write);
            glGetBooleanv(GL_COLOR_WRITEMASK,colors); glGetDoublev(GL_DEPTH_RANGE,range);
            glGetIntegerv(GL_POLYGON_MODE,polygon);
            glGetIntegerv(blend_src_rgb,&src_rgb); glGetIntegerv(blend_dst_rgb,&dst_rgb);
            glGetIntegerv(blend_src_alpha,&src_a); glGetIntegerv(blend_dst_alpha,&dst_a);
            glGetIntegerv(equation_rgb,&eq_rgb); glGetIntegerv(equation_alpha,&eq_a);
            for (std::size_t i=0;i<capabilities.size();++i) enabled[i]=glIsEnabled(capabilities[i]);
        }
        ~gl_restore()
        {
            gl.UseProgram(program); gl.BindVertexArray(vao);
            gl.ActiveTexture(texture0+1); glBindTexture(GL_TEXTURE_2D,next_texture);
            if (gl.BindSampler) gl.BindSampler(1,next_sampler);
            gl.ActiveTexture(texture0); glBindTexture(GL_TEXTURE_2D,texture);
            if (gl.BindSampler) gl.BindSampler(0,sampler);
            gl.ActiveTexture(active); glDepthFunc(depth_func); glDepthMask(depth_write);
            glColorMask(colors[0],colors[1],colors[2],colors[3]); glDepthRange(range[0],range[1]);
            glPolygonMode(GL_FRONT_AND_BACK,polygon[0]);
            gl.BlendFuncSeparate(src_rgb,dst_rgb,src_a,dst_a); gl.BlendEquationSeparate(eq_rgb,eq_a);
            for (std::size_t i=0;i<capabilities.size();++i)
                if (enabled[i]) glEnable(capabilities[i]); else glDisable(capabilities[i]);
            if (gl.BindFramebuffer)
            {
                gl.BindFramebuffer(0x8CA9,draw_fbo);
                gl.BindFramebuffer(0x8CA8,read_fbo);
            }
        }
    };
    std::span<const unsigned char> resource(int id)
    {
        HMODULE module=nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&resource),&module);
        const auto entry=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
        if (!entry) return {};
        const auto data=LoadResource(module,entry);
        return {static_cast<const unsigned char*>(LockResource(data)),SizeofResource(module,entry)};
    }
    struct decoded_panorama { UINT width=0,height=0; std::vector<BYTE> pixels; };
    constexpr int panorama_resources[]{IDR_SKY_NIGHT,IDR_SKY_MILKY_WAY,IDR_SKY_SUNRISE,
        IDR_SKY_CANDY_DUSK,IDR_SKY_NEBULA,IDR_SKY_AURORA};
    decoded_panorama decode_texture(int id)
    {
        const auto bytes=resource(id);
        if (bytes.empty()) return {};
        const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        struct com_restore { HRESULT result; ~com_restore() { if (SUCCEEDED(result)) CoUninitialize(); } } undo_com{com};
        ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
            FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()),static_cast<DWORD>(bytes.size()))) ||
            FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
            FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return {};
        UINT width=0,height=0;
        if (FAILED(frame->GetSize(&width,&height)) || !width || !height || width>8192 || height>4096) return {};
        std::vector<BYTE> pixels(static_cast<std::size_t>(width)*height*4);
        if (FAILED(converter->CopyPixels(nullptr,width*4,static_cast<UINT>(pixels.size()),pixels.data()))) return {};
        return {width,height,std::move(pixels)};
    }
    GLuint upload_texture(gl_api& gl,const decoded_panorama& decoded)
    {
        const auto width=decoded.width,height=decoded.height;
        const auto& pixels=decoded.pixels;
        if (pixels.empty()) return 0;
        GLint maximum=0; glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
        if (width>static_cast<UINT>(maximum) || height>static_cast<UINT>(maximum)) return 0;
        struct unpack_restore
        {
            gl_api& gl; GLint buffer=0,alignment=0,rows=0,skip_rows=0,skip_pixels=0;
            explicit unpack_restore(gl_api& g) : gl(g)
            {
                glGetIntegerv(unpack_binding,&buffer); glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
                glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rows); glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skip_rows);
                glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip_pixels);
                gl.BindBuffer(unpack_buffer,0); glPixelStorei(GL_UNPACK_ALIGNMENT,1);
                glPixelStorei(GL_UNPACK_ROW_LENGTH,0); glPixelStorei(GL_UNPACK_SKIP_ROWS,0); glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
            }
            ~unpack_restore()
            {
                gl.BindBuffer(unpack_buffer,buffer); glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
                glPixelStorei(GL_UNPACK_ROW_LENGTH,rows); glPixelStorei(GL_UNPACK_SKIP_ROWS,skip_rows);
                glPixelStorei(GL_UNPACK_SKIP_PIXELS,skip_pixels);
            }
        } undo_unpack(gl);
        GLuint texture=0; glGenTextures(1,&texture); glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        GLint uploaded=0; glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&uploaded);
        if (uploaded!=static_cast<GLint>(width)) { glDeleteTextures(1,&texture); return 0; }
        gl.GenerateMipmap(GL_TEXTURE_2D);
        return texture;
    }
    constexpr const char* vertex_source=R"(#version 150
out vec2 screen;
void main() {
    vec2 p=vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    screen=p*2.0-1.0;
    gl_Position=vec4(screen,1.0,1.0);
})";
    constexpr const char* fragment_source=R"(#version 150
uniform sampler2D Panorama, PanoramaNext;
uniform mat4 InverseViewProjection;
uniform float Rotation, Exposure, Opacity, SkyCrop, Stylized, FogVisibility, HazeHeight;
uniform vec3 FogColor;
uniform float Atmosphere, AtmosphereDensity, MistHeight, MotionTime;
uniform float PanoramaBlend, NextCrop, NextStylized;
in vec2 screen;
out vec4 color;
vec3 sampleSky(sampler2D sky, vec3 direction, float crop, float stylized) {
    // atan has an undefined value at the pole and a periodic jump at the wrap.
    float poleGuard=abs(direction.x)+abs(direction.z)<0.000001 ? 0.000001 : 0.0;
    float u=fract(atan(direction.z,direction.x+poleGuard)*0.159154943+0.5+Rotation);
    float v=acos(clamp(direction.y,0.0,1.0))*0.318309886*crop;
    vec2 uv=vec2(u,v);
    // Explicit, wrapped gradients prevent the 0/1 jump selecting an extremely
    // blurry mip level. Compute them before any non-uniform seam branches.
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    dx.x-=floor(dx.x+0.5); dy.x-=floor(dy.x+0.5);
    vec3 image=textureGrad(sky,uv,dx,dy).rgb;
    if (stylized>0.5) {
        // Cross-fade the wrap seam and converge at the zenith; generated artwork
        // is not guaranteed to have perfectly periodic edges or a uniform pole.
        float edge=min(u,1.0-u);
        if (edge<0.025) {
            vec3 opposite=textureGrad(sky,vec2(1.0-u,v),vec2(-dx.x,dx.y),vec2(-dy.x,dy.y)).rgb;
            image=mix(opposite,image,0.5+0.5*smoothstep(0.0,0.025,edge));
        }
        vec3 pole=textureLod(sky,vec2(0.5,0.008),5.0).rgb;
        image=mix(image,pole,smoothstep(0.985,0.9995,direction.y));
    }
    return image;
}
void main() {
    vec3 direction=normalize((InverseViewProjection*vec4(screen,1.0,1.0)).xyz);
    vec3 image=sampleSky(Panorama,direction,SkyCrop,Stylized);
    // Uniform branch: no additional texture samples outside a transition.
    if (PanoramaBlend>0.0)
        image=mix(image,sampleSky(PanoramaNext,direction,NextCrop,NextStylized),PanoramaBlend);
    // Below the horizon use fog instead of stretching a repeated texture row.
    // Exposure affects the artwork, not the game's fog color at the terrain edge.
    vec3 exposed=clamp(image*exp2(Exposure),0.0,1.0);
    // Direction-space waves stay continuous at the panorama seam and poles.
    // Zero at the horizon: the terrain edge always meets Minecraft's fog color.
    if (Atmosphere>0.5 && AtmosphereDensity>0.001) {
        vec3 p=direction;
        float wave=0.5+0.5*sin(p.x*9.0+p.z*7.0+sin(p.z*5.0-MotionTime*0.11)+MotionTime*0.17);
        float fine=0.5+0.5*sin(p.x*19.0-p.z*13.0+MotionTime*0.09);
        float mist=(1.0-smoothstep(0.0,MistHeight,p.y))*smoothstep(0.0,0.05,p.y);
        vec3 mistColor=mix(FogColor,vec3(0.65,0.72,0.86),0.12);
        exposed=mix(exposed,mistColor,mist*AtmosphereDensity*(0.4+0.35*wave+0.25*fine));
        float skyMask=smoothstep(0.03,0.18,p.y)*(1.0-smoothstep(0.82,0.98,p.y));
        if (Atmosphere>2.5 && Atmosphere<3.5) {
            float offset=(p.y-(0.30+0.09*sin(p.x*5.0+p.z*3.0+MotionTime*0.13)))*18.0;
            float ribbon=exp(-offset*offset);
            float curtain=0.55+0.45*sin(p.x*36.0+p.z*27.0+MotionTime*0.25);
            vec3 aurora=mix(vec3(0.12,0.85,0.61),vec3(0.55,0.30,0.95),wave);
            exposed+=aurora*ribbon*curtain*skyMask*AtmosphereDensity*0.42;
        } else if (Atmosphere>3.5) {
            float cloud=wave*fine*skyMask;
            vec3 nebula=mix(vec3(0.35,0.18,0.65),vec3(0.72,0.30,0.52),wave);
            exposed=mix(exposed,nebula,cloud*AtmosphereDensity*0.32);
        }
    }
    // Short mist layers must not disappear underneath the base horizon blend.
    float haze=mix(HazeHeight,min(HazeHeight,MistHeight*0.6),
        Atmosphere>0.5 ? clamp(AtmosphereDensity,0.0,1.0) : 0.0);
    float detail=smoothstep(0.0,max(haze,0.001),direction.y)*FogVisibility;
    color=vec4(clamp(mix(FogColor,exposed,detail),0.0,1.0),Opacity);
})";
    constexpr const char* ambience_fragment_source=R"(#version 150
uniform mat4 InverseViewProjection;
uniform float Time, FogVisibility;
uniform vec3 FogColor;
uniform float AuroraEnabled, AuroraIntensity, AuroraHeight, AuroraSteps;
uniform vec3 AuroraColorA, AuroraColorB;
uniform float StarsEnabled, StarBrightness, ShootingStarsEnabled;
uniform float HorizonGlow, SkyContrast;
in vec2 screen;
out vec4 color;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}
vec3 hash33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}
float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * vnoise(p);
        p = rot * p * 2.02 + vec2(13.7, 29.3);
        a *= 0.5;
    }
    return v;
}
vec3 sampleStarLayer(vec3 dir, float scale, float threshold, float timeVal) {
    vec3 p = dir * scale;
    vec3 cell = floor(p);
    vec3 local = fract(p) - 0.5;
    vec3 rnd = hash33(cell);
    float present = step(threshold, rnd.x);
    vec3 offset = (rnd - 0.5) * 0.42;
    float d = length(local - offset);
    float radius = mix(0.060, 0.125, rnd.y * rnd.y);
    float core = smoothstep(radius, radius * 0.12, d);
    float halo = exp(-(d * d) / max(radius * radius * 1.4, 0.0004)) * 0.26 * smoothstep(0.28, 0.08, d);
    float twinkle = 0.68 + 0.32 * sin(timeVal * (1.7 + rnd.z * 3.1) + rnd.y * 62.8318);
    vec3 starColor = mix(vec3(0.78, 0.89, 1.0), vec3(1.0, 0.94, 0.84), rnd.z);
    starColor = mix(starColor, mix(AuroraColorA, vec3(1.0), 0.65), 0.15);
    return starColor * (core + halo) * twinkle * present * (0.50 + 0.50 * rnd.y);
}
// Evaluates one continuous sinuous 360-degree folding silk aurora ribbon with tall vertical light pillars
vec4 evalSilkCurtain(vec2 hdir, float elev, float baseElev, float bandHeight, float t, float seed, float detailBoost) {
    // Multi-frequency organic S-fold meander around the 360-degree sky dome
    vec2 nPos = hdir * 1.85 + vec2(seed * 3.1 + t * 0.045, -seed * 2.3 - t * 0.035);
    float warp = fbm(nPos) - 0.5;
    float foldWave = sin(hdir.x * 2.4 + hdir.y * 1.9 + warp * 2.2 + t * 0.18 + seed) * 0.085
                   + cos(hdir.x * 4.2 - hdir.y * 3.5 + warp * 1.6 - t * 0.14 + seed * 1.7) * 0.045
                   + sin(hdir.x * 7.5 + hdir.y * 6.2 - warp * 2.8 + t * 0.24 + seed * 2.9) * 0.022
                   + warp * 0.11;
    float bottom = baseElev + foldWave;
    // Curtain height gently breathes along the arc so the top edge waves naturally
    float localHeight = bandHeight * (0.78 + 0.44 * vnoise(hdir * 2.6 + vec2(t * 0.05 + seed, -t * 0.04)));
    float rel = (elev - bottom) / max(localHeight, 0.08);
    if (rel < -0.18 || rel > 1.45) return vec4(0.0);

    // 1. Continuous, unbroken sinuous lower ribbon edge with soft bottom glow and tall vertical drape
    float lowerEdge = exp(-pow((rel - 0.04) * 7.8, 2.0));
    float softBase = exp(-pow((rel - 0.10) * 3.4, 2.0)) * 0.48;
    float bodyEnvelope = smoothstep(-0.06, 0.07, rel) * exp(-max(rel, 0.0) * 1.65);

    // 2. Vertical geomagnetic ray pillars shooting upward from the continuous ribbon base
    vec2 rayCoord = hdir * (10.5 + detailBoost * 3.5) + vec2(warp * 2.8 + t * 0.18 + seed * 4.3, -t * 0.12 + seed * 1.9);
    float pillarNoise = vnoise(rayCoord);
    float finePillars = 0.5 + 0.5 * sin(hdir.x * 34.0 - hdir.y * 28.0 + warp * 9.0 + t * 0.82 + seed * 3.3);
    float microShimmer = 0.68 + 0.32 * vnoise(hdir * 28.0 + vec2(t * 0.30, -t * 0.24 + seed));
    float verticalRays = (0.22 + 0.78 * pillarNoise) * (0.38 + 0.62 * finePillars) * microShimmer;

    // 3. Smooth macro-arc flow (ribbons gracefully taper at their ends rather than forming a flat ring)
    float arcFlow = smoothstep(0.14, 0.72, fbm(hdir * 1.35 + vec2(t * 0.03 + seed * 1.4, -t * 0.025 - seed)));
    float ribbonCore = (lowerEdge * 0.56 + softBase * 0.75) * (0.58 + 0.42 * pillarNoise);
    float curtainPillars = bodyEnvelope * verticalRays * 1.55;
    float density = (ribbonCore + curtainPillars) * (0.30 + 0.88 * arcFlow);

    // 4. Altitude color gradient: luminous lower edge -> primary mid body -> secondary upper violet crown
    float hGrad = clamp(rel * 0.92, 0.0, 1.0);
    vec3 bodyColor = mix(AuroraColorA, AuroraColorB, smoothstep(0.10, 0.72, hGrad));
    vec3 hotEdgeColor = mix(AuroraColorA * 1.25, vec3(0.88, 1.0, 0.95), 0.26);
    vec3 col = mix(bodyColor, hotEdgeColor, clamp(lowerEdge * 0.65, 0.0, 1.0));
    return vec4(col * density, density * smoothstep(-0.02, 0.08, rel));
}
vec4 evalAurora(vec3 dir, float t, float heightBias, float stepsCount) {
    float skyFade = smoothstep(0.015, 0.13, dir.y) * (1.0 - smoothstep(0.88, 0.996, dir.y));
    if (skyFade <= 0.001) return vec4(0.0);
    float elev = asin(clamp(dir.y, 0.0, 1.0));
    float hLen = max(length(dir.xz), 0.0001);
    vec2 hdir = dir.xz / hLen;
    float detail = clamp((stepsCount - 12.0) / 8.0, 0.0, 1.0);
    float hOff = (heightBias - 0.34) * 0.52;

    vec4 total = vec4(0.0);
    // Ribbon 1: Main sweeping polar curtain
    total += evalSilkCurtain(hdir, elev, 0.22 + hOff, 0.44, t, 0.0, detail) * 1.12;
    // Ribbon 2: Higher overlapping counter-flowing curtain
    total += evalSilkCurtain(vec2(-hdir.y, hdir.x), elev, 0.39 + hOff * 0.85, 0.48, t * 0.84, 2.8, detail) * 0.88;
    // Ribbon 3 (Rich / Epic): Distant lower fold
    if (stepsCount > 13.0) {
        total += evalSilkCurtain(hdir * 0.78 + vec2(hdir.y, -hdir.x) * 0.62, elev, 0.14 + hOff * 0.6, 0.32, t * 1.08, 5.6, detail) * 0.64;
    }
    // Ribbon 4 (Epic): High zenith corona veil
    if (stepsCount > 17.0) {
        total += evalSilkCurtain(-hdir, elev, 0.56 + hOff * 0.65, 0.50, t * 0.72, 8.4, detail) * 0.52;
    }

    // Soft atmospheric glow around the curtains
    float glowNoise = fbm(hdir * 1.7 + vec2(t * 0.025, -t * 0.02));
    float glowBand = exp(-pow((elev - (0.34 + hOff)) * 2.3, 2.0));
    total.rgb += mix(AuroraColorA, AuroraColorB, glowNoise) * glowNoise * glowBand * 0.14;

    total *= skyFade;
    total.rgb = total.rgb / (vec3(1.0) + total.rgb * 0.34);
    total.a = clamp(total.a / (1.0 + total.a * 0.45), 0.0, 1.0);
    return total;
}
vec3 evalOneMeteor(vec3 dir, float t, float period, float offset, float slotId) {
    float raw = t / period + offset;
    float cycle = floor(raw);
    float phase = fract(raw) * period;
    float duration = 1.15;
    if (phase > duration) return vec3(0.0);
    float u = phase / duration;
    float env = sin(u * 3.14159265);
    vec3 seed = hash33(vec3(cycle + slotId * 19.3, slotId * 7.1 + 3.7, cycle * 0.37));
    float az = seed.x * 6.2831853;
    float el = mix(0.28, 0.80, seed.y);
    float cEl = sqrt(max(1.0 - el * el, 0.0001));
    vec3 startDir = normalize(vec3(cos(az) * cEl, el, sin(az) * cEl));
    vec3 upRef = abs(startDir.y) < 0.92 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 t1 = normalize(cross(upRef, startDir));
    vec3 t2 = normalize(cross(startDir, t1));
    float heading = (seed.z - 0.5) * 3.14159265;
    vec3 tangent = normalize(cos(heading) * t1 - abs(sin(heading)) * 0.65 * t2);
    float arcAngle = mix(0.0, 0.45, u);
    vec3 head = normalize(startDir * cos(arcAngle) + tangent * sin(arcAngle));
    vec3 headTan = normalize(-startDir * sin(arcAngle) + tangent * cos(arcAngle));
    vec3 delta = dir - head;
    float along = dot(delta, headTan);
    vec3 perpVec = delta - headTan * along;
    float perp2 = dot(perpVec, perpVec);
    float tailLen = 0.14;
    float tailMask = smoothstep(-tailLen, 0.0, along) * step(along, 0.008);
    float streak = exp(-perp2 * 180000.0) * tailMask * (0.25 + 0.75 * smoothstep(-tailLen, 0.0, along));
    float headFlare = exp(-dot(delta, delta) * 55000.0) * 1.45;
    vec3 meteorTint = mix(AuroraColorA * 0.65 + vec3(0.45), vec3(1.0, 0.99, 0.96), smoothstep(-0.04, 0.0, along));
    return meteorTint * (streak + headFlare) * env * 1.25;
}
void main() {
    vec3 dir = normalize((InverseViewProjection * vec4(screen, 1.0, 1.0)).xyz);
    float horizonFade = smoothstep(-0.01, 0.08, dir.y);
    float visibility = clamp(FogVisibility, 0.0, 1.0);
    float mask = horizonFade * visibility;
    if (mask <= 0.0005) {
        color = vec4(0.0);
        return;
    }
    float contrastAlpha = clamp(SkyContrast, 0.0, 0.85) * smoothstep(0.0, 0.24, dir.y) * visibility;
    vec3 twilight = mix(vec3(0.015, 0.025, 0.062), vec3(0.032, 0.024, 0.078), smoothstep(0.15, 0.85, dir.y));
    vec3 light = vec3(0.0);
    vec3 aurora = vec3(0.0);
    float auroraDensity = 0.0;
    if (AuroraEnabled > 0.5 && AuroraIntensity > 0.001) {
        vec4 au = evalAurora(dir, Time, AuroraHeight, AuroraSteps);
        aurora = au.rgb * AuroraIntensity;
        auroraDensity = au.a * clamp(AuroraIntensity, 0.0, 1.35);
        light += aurora;
    }
    if (StarsEnabled > 0.5 && StarBrightness > 0.001) {
        float starMask = smoothstep(0.04, 0.24, dir.y);
        vec3 s1 = sampleStarLayer(dir, 56.0, 0.945, Time);
        vec3 s2 = sampleStarLayer(dir, 102.0, 0.935, Time * 1.25) * 0.62;
        float auroraOcc = clamp(1.0 - dot(aurora, vec3(0.28)), 0.35, 1.0);
        light += (s1 + s2) * StarBrightness * starMask * auroraOcc;
    }
    if (ShootingStarsEnabled > 0.5 && dir.y > 0.06) {
        vec3 meteors = evalOneMeteor(dir, Time, 5.4, 0.12, 0.0)
                     + evalOneMeteor(dir, Time, 8.3, 0.48, 1.0)
                     + evalOneMeteor(dir, Time, 11.9, 0.79, 2.0);
        light += meteors * smoothstep(0.06, 0.22, dir.y);
    }
    if (HorizonGlow > 0.5) {
        float band = exp(-max(dir.y, 0.0) * 7.2) * smoothstep(-0.005, 0.055, dir.y);
        float sway = 0.5 + 0.5 * sin(dir.x * 2.2 + dir.z * 1.8 + Time * 0.16);
        vec3 hColor = mix(AuroraColorA, AuroraColorB, sway);
        light += hColor * band * (0.16 + 0.10 * clamp(AuroraIntensity, 0.0, 1.5));
    }
    // Premultiplied hybrid output (GL_ONE, GL_ONE_MINUS_SRC_ALPHA):
    // Gently attenuates bright daytime sky right behind dense ribbons so colors stay rich without any grey border!
    float ribbonAlpha = clamp(auroraDensity * 0.58, 0.0, 0.74) * mask;
    float totalAlpha = clamp(contrastAlpha + ribbonAlpha * (1.0 - contrastAlpha), 0.0, 0.92);
    vec3 premulRgb = twilight * contrastAlpha * (1.0 - ribbonAlpha * 0.65) + light * mask;
    color = vec4(clamp(premulRgb, 0.0, 1.0), totalAlpha);
})";
}

struct sky_panorama::renderer::runtime
{
    inline static runtime* current=nullptr;
    gl_api gl;
    HGLRC owner=nullptr;
    GLuint program=0,vao=0;
    GLuint ambience_program=0,ambience_vao=0;
    GLuint target_fbo=0;
    GLint attached_color=0,attached_depth=0;
    struct uniform_locations {
        GLint Panorama=-1;
        GLint PanoramaNext=-1;
        GLint PanoramaBlend=-1;
        GLint InverseViewProjection=-1;
        GLint Rotation=-1;
        GLint Exposure=-1;
        GLint Opacity=-1;
        GLint Atmosphere=-1;
        GLint AtmosphereDensity=-1;
        GLint MistHeight=-1;
        GLint MotionTime=-1;
        GLint SkyCrop=-1;
        GLint Stylized=-1;
        GLint NextCrop=-1;
        GLint NextStylized=-1;
        GLint FogVisibility=-1;
        GLint HazeHeight=-1;
        GLint FogColor=-1;
    } uniforms;
    struct ambience_uniform_locations {
        GLint InverseViewProjection=-1;
        GLint Time=-1;
        GLint FogVisibility=-1;
        GLint FogColor=-1;
        GLint AuroraEnabled=-1;
        GLint AuroraIntensity=-1;
        GLint AuroraHeight=-1;
        GLint AuroraSteps=-1;
        GLint AuroraColorA=-1;
        GLint AuroraColorB=-1;
        GLint StarsEnabled=-1;
        GLint StarBrightness=-1;
        GLint ShootingStarsEnabled=-1;
        GLint HorizonGlow=-1;
        GLint SkyContrast=-1;
    } ambience_uniforms;
    std::array<GLuint,6> textures{};
    visual_runtime::latest_job<decoded_panorama> preparation{
        [](int selected) { return decode_texture(panorama_resources[selected]); }};
    jclass bridge=nullptr;
    jmethodID stop=nullptr,shader_check=nullptr,healthy=nullptr,color_configure=nullptr;
    jvmtiEnv* tooling=nullptr;
    jclass fog_class=nullptr,transformer=nullptr,fog_bridge=nullptr;
    jmethodID transform=nullptr,fog_configure=nullptr,fog_stop=nullptr;
    inline static std::atomic<runtime*> transforming{nullptr};
    bool fog_changed=false;
    module_settings::sky config;
    bool enabled=false,reduced=false,failed=false;
    sky_panorama::ambience_sky_state ambience;
    double ambience_time=0.,ambience_last=-1.;
    float visual_aurora_intensity=0.f,visual_star_brightness=0.f,visual_sky_contrast=0.f;
    std::array<float,3> visual_aurora_a{0.10f,0.96f,0.62f};
    std::array<float,3> visual_aurora_b{0.58f,0.28f,0.98f};
    bool ambience_visual_initialized=false,ambience_failed=false;
    std::string ambience_failure;
    std::atomic<std::uint64_t> ambience_last_draw_ms{0};
    std::string failure;
    sky_animation::motion motion;
    sky_animation::panorama_transition transition;
    float visual_rotation=0,visual_exposure=0,visual_strength=0,visual_density=0,visual_height=.28f;
    int visual_atmosphere=0;
    bool visual_initialized=false;

    static jboolean JNICALL read_uniform(JNIEnv* env,jclass,jint buffer,jlong offset,jlong available,jfloatArray values)
    {
        if (!wglGetCurrentContext() || buffer<=0 || offset<0 || available<0 || !values) return JNI_FALSE;
        const auto count=env->GetArrayLength(values);
        if (count<1 || count>16 || available<static_cast<jlong>(count*sizeof(float))) return JNI_FALSE;
        using bind_fn=void(APIENTRY*)(GLenum,GLuint);
        using size_fn=void(APIENTRY*)(GLenum,GLenum,GLint*);
        using read_fn=void(APIENTRY*)(GLenum,std::intptr_t,std::intptr_t,void*);
        const auto bind=reinterpret_cast<bind_fn>(wglGetProcAddress("glBindBuffer"));
        const auto size=reinterpret_cast<size_fn>(wglGetProcAddress("glGetBufferParameteriv"));
        const auto read=reinterpret_cast<read_fn>(wglGetProcAddress("glGetBufferSubData"));
        const auto valid=[](auto function) { const auto address=reinterpret_cast<std::intptr_t>(function); return address>3 || address<-1; };
        if (!valid(bind) || !valid(size) || !valid(read)) return JNI_FALSE;
        constexpr GLenum copy_read=0x8F36,buffer_size=0x8764;
        GLint previous=0,capacity=0; glGetIntegerv(copy_read,&previous);
        bind(copy_read,static_cast<GLuint>(buffer));
        struct restore { bind_fn bind; GLint previous; ~restore() { bind(0x8F36,previous); } } guard{bind,previous};
        size(copy_read,buffer_size,&capacity);
        const jlong bytes=count*sizeof(float);
        if (offset>capacity || bytes>capacity-offset) return JNI_FALSE;
        std::array<float,16> data{};
        read(copy_read,static_cast<std::intptr_t>(offset),static_cast<std::intptr_t>(bytes),data.data());
        for (int index=0;index<count;++index) if (!std::isfinite(data[index])) return JNI_FALSE;
        env->SetFloatArrayRegion(values,0,count,data.data());
        return env->ExceptionCheck() ? JNI_FALSE : JNI_TRUE;
    }

    static void JNICALL fog_bytes(jvmtiEnv* tools,JNIEnv* env,jclass redefining,jobject,
        const char* name,jobject,jint length,const unsigned char* bytes,jint* output_length,unsigned char** output)
    {
        auto* self=transforming.load(std::memory_order_acquire);
        if (!self || !redefining || !name || std::strcmp(name,ONESTEP_MC_NAME("net/minecraft/class_758"))!=0 ||
            !env->IsSameObject(redefining,self->fog_class)) return;
        if (env->PushLocalFrame(8)!=JNI_OK) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
        auto original=env->NewByteArray(length);
        if (original) env->SetByteArrayRegion(original,0,length,reinterpret_cast<const jbyte*>(bytes));
        auto result=original && !env->ExceptionCheck()
            ? static_cast<jbyteArray>(env->CallStaticObjectMethod(self->transformer,self->transform,original,static_cast<jint>(mc::target.build_id))) : nullptr;
        if (result && !env->ExceptionCheck())
        {
            const auto count=env->GetArrayLength(result);
            unsigned char* copy=nullptr;
            if (count>0 && count<length*4+65536 && tools->Allocate(count,&copy)==JVMTI_ERROR_NONE)
            {
                env->GetByteArrayRegion(result,0,count,reinterpret_cast<jbyte*>(copy));
                if (!env->ExceptionCheck()) { *output_length=count; *output=copy; self->fog_changed=true; }
                else tools->Deallocate(copy);
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
    }

    void install_fog(JNIEnv* env,jobject loader,jobject game_loader)
    {
#if ONESTEP_MINECRAFT_VERSION >= 12111
        auto loader_class=env->GetObjectClass(game_loader);
        auto load=env->GetMethodID(loader_class,"loadClass","(Ljava/lang/String;)Ljava/lang/Class;");
        auto name=env->NewStringUTF("net.onestep.visual.SkyFogBridge");
        auto fog_type=static_cast<jclass>(env->CallObjectMethod(game_loader,load,name));
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (!fog_type)
        {
            const auto bridge_bytes=resource(IDR_SKY_FOG_BRIDGE);
            if (bridge_bytes.empty()) throw std::runtime_error("Missing fog bridge");
            fog_type=env->DefineClass("net/onestep/visual/SkyFogBridge",game_loader,
                reinterpret_cast<const jbyte*>(bridge_bytes.data()),static_cast<jsize>(bridge_bytes.size()));
        }
        if (!fog_type || env->ExceptionCheck()) throw std::runtime_error("Fog bridge class");
        fog_bridge=static_cast<jclass>(env->NewGlobalRef(fog_type));
        auto prepare=env->GetStaticMethodID(fog_bridge,"prepare","(Ljava/lang/ClassLoader;)V");
        fog_configure=env->GetStaticMethodID(fog_bridge,"configure","(IIFZZ)V");
        fog_stop=env->GetStaticMethodID(fog_bridge,"stop","()V");
        if (!prepare || !fog_configure || !fog_stop || env->ExceptionCheck()) throw std::runtime_error("Fog bridge interface");
        env->CallStaticVoidMethod(fog_bridge,prepare,game_loader);
        if (env->ExceptionCheck()) throw std::runtime_error("Fog bridge initialization");
        const auto bytes=resource(IDR_SKY_TRANSFORMER);
        if (bytes.empty()) throw std::runtime_error("Missing fog transformer");
        auto type=env->DefineClass("net/onestep/visual/SkyTransformer",loader,
            reinterpret_cast<const jbyte*>(bytes.data()),static_cast<jsize>(bytes.size()));
        if (!type || env->ExceptionCheck()) throw std::runtime_error("Fog transformer");
        transformer=static_cast<jclass>(env->NewGlobalRef(type));
        transform=env->GetStaticMethodID(transformer,"transform","([BI)[B");
        auto klass=jni::_custom_find_class ? jni::_custom_find_class(ONESTEP_MC_NAME("net/minecraft/class_758")) : nullptr;
        if (!klass || !transform || env->ExceptionCheck()) throw std::runtime_error("Fog class");
        fog_class=static_cast<jclass>(env->NewGlobalRef(klass));
        if (jvm->GetEnv(reinterpret_cast<void**>(&tooling),JVMTI_VERSION_1_2)!=JNI_OK || !tooling)
            throw std::runtime_error("Fog JVMTI");
        jvmtiCapabilities capabilities{}; capabilities.can_retransform_classes=1;
        if (tooling->AddCapabilities(&capabilities)!=JVMTI_ERROR_NONE) throw std::runtime_error("Fog capabilities");
        jvmtiEventCallbacks callbacks{}; callbacks.ClassFileLoadHook=&fog_bytes;
        if (tooling->SetEventCallbacks(&callbacks,sizeof(callbacks))!=JVMTI_ERROR_NONE) throw std::runtime_error("Fog callback");
        transforming.store(this,std::memory_order_release);
        if (tooling->SetEventNotificationMode(JVMTI_ENABLE,JVMTI_EVENT_CLASS_FILE_LOAD_HOOK,nullptr)!=JVMTI_ERROR_NONE ||
            tooling->RetransformClasses(1,&fog_class)!=JVMTI_ERROR_NONE || !fog_changed)
            throw std::runtime_error("Fog transformation");
#endif
    }

    static void JNICALL draw(JNIEnv* env,jclass,jfloatArray projection,jfloatArray position,jfloatArray fog)
    {
        struct clear_on_exit
        {
            JNIEnv* env;
            ~clear_on_exit() { if (env->ExceptionCheck()) env->ExceptionClear(); }
        } cleanup{env};
        if (!current || gui::should_unload || gui::loader_visible) return;
        const auto* sky_module=modules::find_module_by_id("sky");
        const auto* amb_module=modules::find_module_by_id("ambience");
        const bool draw_sky=current->enabled && sky_module && sky_module->enabled;
        const bool draw_ambience=current->ambience.enabled && amb_module && amb_module->enabled;
        if (!draw_sky && !draw_ambience) return;
        try
        {
            if (!projection || !position || !fog || env->GetArrayLength(projection)!=16 ||
                env->GetArrayLength(position)!=16 || env->GetArrayLength(fog)!=5) return;
            std::array<float,16> p{},v{};
            std::array<float,5> f{};
            env->GetFloatArrayRegion(projection,0,16,p.data()); env->GetFloatArrayRegion(position,0,16,v.data());
            env->GetFloatArrayRegion(fog,0,5,f.data());
            if (env->ExceptionCheck()) { env->ExceptionClear(); return; }
            for (float value:f) if (!std::isfinite(value)) return;
            current->render(p.data(),v.data(),f.data(),draw_sky,draw_ambience);
        }
        catch (...) { platform::jni_context::clear_exception(); current->failure="Panorama rendering stopped."; current->enabled=false; current->ambience.enabled=false; }
    }
    bool initialize()
    {
        const auto compile=[&](GLenum type,const char* text) {
            const GLuint shader=gl.CreateShader(type);
            if (!shader) return GLuint{0};
            gl.ShaderSource(shader,1,&text,nullptr); gl.CompileShader(shader);
            GLint ok=0; gl.GetShaderiv(shader,0x8B81,&ok);
            if (!ok) { gl.DeleteShader(shader); return GLuint{0}; }
            return shader;
        };
        const GLuint vertex=compile(0x8B31,vertex_source),fragment=compile(0x8B30,fragment_source);
        if (!vertex || !fragment)
        {
            if (vertex) gl.DeleteShader(vertex); if (fragment) gl.DeleteShader(fragment);
            return false;
        }
        program=gl.CreateProgram(); gl.AttachShader(program,vertex); gl.AttachShader(program,fragment);
        gl.LinkProgram(program); gl.DeleteShader(vertex); gl.DeleteShader(fragment);
        GLint ok=0; gl.GetProgramiv(program,0x8B82,&ok);
        if (!ok) { gl.DeleteProgram(program); program=0; return false; }
        uniforms.Panorama=gl.GetUniformLocation(program,"Panorama");
        uniforms.PanoramaNext=gl.GetUniformLocation(program,"PanoramaNext");
        uniforms.PanoramaBlend=gl.GetUniformLocation(program,"PanoramaBlend");
        uniforms.InverseViewProjection=gl.GetUniformLocation(program,"InverseViewProjection");
        uniforms.Rotation=gl.GetUniformLocation(program,"Rotation");
        uniforms.Exposure=gl.GetUniformLocation(program,"Exposure");
        uniforms.Opacity=gl.GetUniformLocation(program,"Opacity");
        uniforms.Atmosphere=gl.GetUniformLocation(program,"Atmosphere");
        uniforms.AtmosphereDensity=gl.GetUniformLocation(program,"AtmosphereDensity");
        uniforms.MistHeight=gl.GetUniformLocation(program,"MistHeight");
        uniforms.MotionTime=gl.GetUniformLocation(program,"MotionTime");
        uniforms.SkyCrop=gl.GetUniformLocation(program,"SkyCrop");
        uniforms.Stylized=gl.GetUniformLocation(program,"Stylized");
        uniforms.NextCrop=gl.GetUniformLocation(program,"NextCrop");
        uniforms.NextStylized=gl.GetUniformLocation(program,"NextStylized");
        uniforms.FogVisibility=gl.GetUniformLocation(program,"FogVisibility");
        uniforms.HazeHeight=gl.GetUniformLocation(program,"HazeHeight");
        uniforms.FogColor=gl.GetUniformLocation(program,"FogColor");
        gl.GenVertexArrays(1,&vao);
        return vao!=0;
    }
    bool initialize_ambience()
    {
        const auto compile=[&](GLenum type,const char* text) {
            const GLuint shader=gl.CreateShader(type);
            if (!shader) return GLuint{0};
            gl.ShaderSource(shader,1,&text,nullptr); gl.CompileShader(shader);
            GLint ok=0; gl.GetShaderiv(shader,0x8B81,&ok);
            if (!ok) { gl.DeleteShader(shader); return GLuint{0}; }
            return shader;
        };
        const GLuint vertex=compile(0x8B31,vertex_source),fragment=compile(0x8B30,ambience_fragment_source);
        if (!vertex || !fragment)
        {
            if (vertex) gl.DeleteShader(vertex); if (fragment) gl.DeleteShader(fragment);
            return false;
        }
        ambience_program=gl.CreateProgram();
        gl.AttachShader(ambience_program,vertex); gl.AttachShader(ambience_program,fragment);
        gl.LinkProgram(ambience_program); gl.DeleteShader(vertex); gl.DeleteShader(fragment);
        GLint ok=0; gl.GetProgramiv(ambience_program,0x8B82,&ok);
        if (!ok) { gl.DeleteProgram(ambience_program); ambience_program=0; return false; }
        ambience_uniforms.InverseViewProjection=gl.GetUniformLocation(ambience_program,"InverseViewProjection");
        ambience_uniforms.Time=gl.GetUniformLocation(ambience_program,"Time");
        ambience_uniforms.FogVisibility=gl.GetUniformLocation(ambience_program,"FogVisibility");
        ambience_uniforms.FogColor=gl.GetUniformLocation(ambience_program,"FogColor");
        ambience_uniforms.AuroraEnabled=gl.GetUniformLocation(ambience_program,"AuroraEnabled");
        ambience_uniforms.AuroraIntensity=gl.GetUniformLocation(ambience_program,"AuroraIntensity");
        ambience_uniforms.AuroraHeight=gl.GetUniformLocation(ambience_program,"AuroraHeight");
        ambience_uniforms.AuroraSteps=gl.GetUniformLocation(ambience_program,"AuroraSteps");
        ambience_uniforms.AuroraColorA=gl.GetUniformLocation(ambience_program,"AuroraColorA");
        ambience_uniforms.AuroraColorB=gl.GetUniformLocation(ambience_program,"AuroraColorB");
        ambience_uniforms.StarsEnabled=gl.GetUniformLocation(ambience_program,"StarsEnabled");
        ambience_uniforms.StarBrightness=gl.GetUniformLocation(ambience_program,"StarBrightness");
        ambience_uniforms.ShootingStarsEnabled=gl.GetUniformLocation(ambience_program,"ShootingStarsEnabled");
        ambience_uniforms.HorizonGlow=gl.GetUniformLocation(ambience_program,"HorizonGlow");
        ambience_uniforms.SkyContrast=gl.GetUniformLocation(ambience_program,"SkyContrast");
        gl.GenVertexArrays(1,&ambience_vao);
        return ambience_vao!=0;
    }
    void render(const float* projection,const float* position,const float* fog,bool draw_sky,bool draw_ambience)
    {
        if (!platform::jni_context::bind_current_thread()) return;
        jni::frame frame{48};
        services::game::client_context context;
        if (!services::game::capture_client_context(context,true,false)) return;
        sky_bindings::World world(context.world.object_instance,false);
        auto dimension=world.getDimension.call();
        if (platform::jni_context::clear_exception() || !dimension) return;
        const bool skylight=dimension.hasSkyLight.call()==JNI_TRUE;
        if (platform::jni_context::clear_exception() || !skylight) return;
        auto renderer=context.instance.gameRenderer.get();
        if (platform::jni_context::clear_exception() || !renderer) return;
        auto camera=renderer.getCamera.call();
        if (platform::jni_context::clear_exception() || !camera) return;
        sky_bindings::Camera view(camera.object_instance,false);
        auto submerged=view.getSubmersionType.call();
        if (platform::jni_context::clear_exception() || !submerged) return;
        auto air=sky_bindings::Submersion{}.NONE.get();
        if (platform::jni_context::clear_exception() || !air || !air.is_same_object(submerged)) return;
        if (platform::jni_context::clear_exception()) return;
        const HGLRC context_gl=wglGetCurrentContext();
        if (!context_gl || failed) return;
        if (!owner)
        {
            owner=context_gl;
            if (!gl.load()) { failed=true; failure="Required OpenGL functions for the panorama are unavailable."; return; }
        }
        if (owner!=context_gl) return; // Never use a VAO from another context.
        GLdouble clear_depth=0; glGetDoublev(GL_DEPTH_CLEAR_VALUE,&clear_depth);
        if (clear_depth<.99999) return;
        auto view_matrix=glm::make_mat4(position); view_matrix[3]=glm::vec4(0,0,0,1);
        const auto combined=glm::make_mat4(projection)*view_matrix;
        const auto determinant=glm::determinant(combined);
        if (!std::isfinite(determinant) || std::abs(determinant)<1e-8f) return;
        const auto inverse=glm::inverse(combined);
        for (int i=0;i<16;++i) if (!std::isfinite(glm::value_ptr(inverse)[i])) return;
        gl_restore restore(gl);
#if ONESTEP_MINECRAFT_VERSION >= 12108 && !ONESTEP_MINECRAFT_26_1
        // 1.21.8+ Blaze3D RenderPass unbinds MainTarget to FBO 0 on closePass()
        // before BEFORE_ENTITIES fires. Re-attach MainTarget's live color + depth
        // textures so Sky and Ambience draw into the world framebuffer with terrain depth.
        if (restore.draw_fbo==0)
        {
            sky_bindings::Client client_fb(context.instance.object_instance,false);
            auto fb=client_fb.getFramebuffer.is_valid() ? client_fb.getFramebuffer.call() : sky_bindings::Framebuffer{};
            if (platform::jni_context::clear_exception() || !fb) return;
            auto color_tex=fb.getColorAttachment.is_valid() ? fb.getColorAttachment.call() : maps::GpuTexture{};
            auto depth_tex=fb.getDepthAttachment.is_valid() ? fb.getDepthAttachment.call() : maps::GpuTexture{};
            if (platform::jni_context::clear_exception() || !color_tex || !depth_tex ||
                !color_tex.is_instance_of<maps::GlTexture>() || !depth_tex.is_instance_of<maps::GlTexture>())
                return;
            const GLint color_id=maps::GlTexture(color_tex.object_instance,false).getGlId.call();
            const GLint depth_id=maps::GlTexture(depth_tex.object_instance,false).getGlId.call();
            if (platform::jni_context::clear_exception() || color_id<=0 || depth_id<=0) return;
            if (!target_fbo) gl.GenFramebuffers(1,&target_fbo);
            if (!target_fbo) return;
            gl.BindFramebuffer(0x8D40,target_fbo);
            if (color_id!=attached_color || depth_id!=attached_depth)
            {
                gl.FramebufferTexture2D(0x8D40,0x8CE0,GL_TEXTURE_2D,static_cast<GLuint>(color_id),0);
                gl.FramebufferTexture2D(0x8D40,0x8D00,GL_TEXTURE_2D,static_cast<GLuint>(depth_id),0);
                attached_color=color_id;
                attached_depth=depth_id;
            }
        }
#endif
        const double now=static_cast<double>(GetTickCount64())/1000.;
        const float fog_end=std::clamp(fog[4],0.f,65536.f);
        const float visibility=std::clamp((fog_end-16.f)/48.f,0.f,1.f);
        const float smooth_visibility=visibility*visibility*(3.f-2.f*visibility);
        const float fog_r=std::clamp(fog[0],0.f,1.f),fog_g=std::clamp(fog[1],0.f,1.f),fog_b=std::clamp(fog[2],0.f,1.f);

        if (draw_sky)
        {
            if (!program && !initialize()) { failed=true; failure="Could not initialize the panorama shader."; return; }
            const int requested=std::clamp(config.panorama,0,5);
            if (!textures[requested]) {
                preparation.request(requested);
                if (auto ready=preparation.take(requested)) {
                    // At most one upload per callback, always on the owning GL context.
                    textures[requested]=upload_texture(gl,*ready);
                    if (!textures[requested]) { failed=true; failure="Could not load the panorama image."; return; }
                }
            } else preparation.cancel();
            if (visual_initialized || textures[requested])
            {
                const int ready_requested=textures[requested] ? requested : transition.to;
                const double dt=motion.advance(now,config.animate,config.drift,reduced,config.animation_speed);
                if (!visual_initialized) {
                    visual_rotation=config.rotation; visual_exposure=config.exposure;
                    visual_strength=0; visual_density=0; visual_height=config.haze_height;
                    transition.reset(requested);
                    visual_atmosphere=sky_animation::atmosphere(config.atmosphere,requested);
                    visual_initialized=true;
                }
                const float blend=reduced ? 1.f : visual_effects_logic::response(dt,7.);
                visual_rotation=visual_effects_logic::smooth_angle(visual_rotation,config.rotation,dt,reduced);
                visual_exposure+=(config.exposure-visual_exposure)*blend;
                transition.advance(ready_requested,dt,reduced);
                visual_strength+=(config.strength-visual_strength)*blend;
                const int selected=transition.progress>=1. ? transition.to : transition.from;
                const int next=transition.to;
                const int atmosphere=sky_animation::atmosphere(config.atmosphere,selected);
                visual_height+=(config.haze_height-visual_height)*blend;
                // Fade out the old atmosphere before introducing a different one.
                const float density=atmosphere==visual_atmosphere && atmosphere!=0 ? config.atmosphere_density : 0.f;
                visual_density+=(density-visual_density)*blend;
                if (visual_density<.002f || reduced) visual_atmosphere=atmosphere;
                if (reduced) visual_density=atmosphere==0 ? 0.f : config.atmosphere_density;
                if (textures[selected] && textures[next])
                {
                    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE); glDepthRange(0,1);
                    glEnable(GL_BLEND); gl.BlendEquationSeparate(func_add,func_add);
                    gl.BlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
                    glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(0x8C89);
                    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE); glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
                    gl.UseProgram(program); gl.BindVertexArray(vao); glBindTexture(GL_TEXTURE_2D,textures[selected]);
                    if (gl.BindSampler) gl.BindSampler(0,0);
                    gl.ActiveTexture(texture0+1); glBindTexture(GL_TEXTURE_2D,textures[next]);
                    if (gl.BindSampler) gl.BindSampler(1,0);
                    gl.ActiveTexture(texture0);
                    gl.Uniform1i(uniforms.Panorama,0);
                    gl.Uniform1i(uniforms.PanoramaNext,1);
                    gl.Uniform1f(uniforms.PanoramaBlend,selected==next ? 0.f : transition.blend());
                    gl.UniformMatrix4fv(uniforms.InverseViewProjection,1,GL_FALSE,glm::value_ptr(inverse));
                    gl.Uniform1f(uniforms.Rotation,visual_rotation/360.f+static_cast<float>(motion.rotation));
                    gl.Uniform1f(uniforms.Exposure,visual_exposure);
                    gl.Uniform1f(uniforms.Opacity,visual_strength);
                    gl.Uniform1f(uniforms.Atmosphere,static_cast<float>(visual_atmosphere));
                    gl.Uniform1f(uniforms.AtmosphereDensity,visual_density);
                    gl.Uniform1f(uniforms.MistHeight,visual_height);
                    gl.Uniform1f(uniforms.MotionTime,static_cast<float>(motion.time));
                    // The generated skies place their horizon below the equator. Extend the
                    // sample range a little rather than stretching clouds into the zenith.
                    constexpr float crops[]{.98f,.68f,.98f,1.12f,1.16f,1.24f};
                    gl.Uniform1f(uniforms.SkyCrop,crops[selected]);
                    gl.Uniform1f(uniforms.Stylized,selected>=3 ? 1.f : 0.f);
                    gl.Uniform1f(uniforms.NextCrop,crops[next]);
                    gl.Uniform1f(uniforms.NextStylized,next>=3 ? 1.f : 0.f);
                    gl.Uniform1f(uniforms.FogVisibility,smooth_visibility);
                    const float clear_fraction=std::clamp(fog[3]/std::max(fog_end,.001f),0.f,1.f);
                    gl.Uniform1f(uniforms.HazeHeight,.14f+.14f*(1.f-clear_fraction));
                    gl.Uniform3f(uniforms.FogColor,fog_r,fog_g,fog_b);
                    glDrawArrays(GL_TRIANGLES,0,3);
                }
            }
        }

        if (draw_ambience && !ambience_failed)
        {
            if (!ambience_program && !initialize_ambience())
            {
                ambience_failed=true;
                ambience_failure="Could not initialize the ambience sky shader.";
                return;
            }
            const double dt=ambience_last>=0. && now>=ambience_last && now-ambience_last<=.5 ? now-ambience_last : 0.;
            ambience_last=std::isfinite(now) ? now : -1.;
            const double speed=std::isfinite(ambience.aurora_speed) ? std::clamp(ambience.aurora_speed,.1f,3.f) : 1.;
            if (!ambience.reduce_motion)
                ambience_time=std::fmod(ambience_time+dt*speed,12566.370614359172);
            const float target_aurora=ambience.northern_lights ? std::clamp(ambience.aurora_intensity,0.f,1.5f) : 0.f;
            const float target_stars=ambience.stars ? std::clamp(ambience.star_brightness,0.f,1.5f) : 0.f;
            const float target_contrast=draw_sky ? std::clamp(ambience.sky_contrast*.35f,0.f,.5f) : std::clamp(ambience.sky_contrast,0.f,.85f);
            if (!ambience_visual_initialized)
            {
                visual_aurora_intensity=target_aurora;
                visual_star_brightness=target_stars;
                visual_sky_contrast=target_contrast;
                visual_aurora_a=ambience.aurora_primary;
                visual_aurora_b=ambience.aurora_secondary;
                ambience_visual_initialized=true;
            }
            const float blend=ambience.reduce_motion ? 1.f : visual_effects_logic::response(dt,6.);
            visual_aurora_intensity+=(target_aurora-visual_aurora_intensity)*blend;
            visual_star_brightness+=(target_stars-visual_star_brightness)*blend;
            visual_sky_contrast+=(target_contrast-visual_sky_contrast)*blend;
            for (int c=0;c<3;++c)
            {
                visual_aurora_a[c]+=(ambience.aurora_primary[c]-visual_aurora_a[c])*blend;
                visual_aurora_b[c]+=(ambience.aurora_secondary[c]-visual_aurora_b[c])*blend;
            }
            const float steps=ambience.aurora_quality==0 ? 12.f : (ambience.aurora_quality==2 ? 20.f : 16.f);
            const float ambience_vis=fog[4]<=0.001f ? 1.f : smooth_visibility;
            glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE); glDepthRange(0,1);
            glEnable(GL_BLEND); gl.BlendEquationSeparate(func_add,func_add);
            gl.BlendFuncSeparate(GL_ONE,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
            glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(0x8C89);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE); glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            gl.UseProgram(ambience_program); gl.BindVertexArray(ambience_vao);
            gl.UniformMatrix4fv(ambience_uniforms.InverseViewProjection,1,GL_FALSE,glm::value_ptr(inverse));
            gl.Uniform1f(ambience_uniforms.Time,static_cast<float>(ambience_time));
            gl.Uniform1f(ambience_uniforms.FogVisibility,ambience_vis);
            gl.Uniform3f(ambience_uniforms.FogColor,fog_r,fog_g,fog_b);
            gl.Uniform1f(ambience_uniforms.AuroraEnabled,ambience.northern_lights ? 1.f : 0.f);
            gl.Uniform1f(ambience_uniforms.AuroraIntensity,visual_aurora_intensity);
            gl.Uniform1f(ambience_uniforms.AuroraHeight,std::clamp(ambience.aurora_height,.15f,.65f));
            gl.Uniform1f(ambience_uniforms.AuroraSteps,steps);
            gl.Uniform3f(ambience_uniforms.AuroraColorA,visual_aurora_a[0],visual_aurora_a[1],visual_aurora_a[2]);
            gl.Uniform3f(ambience_uniforms.AuroraColorB,visual_aurora_b[0],visual_aurora_b[1],visual_aurora_b[2]);
            gl.Uniform1f(ambience_uniforms.StarsEnabled,ambience.stars ? 1.f : 0.f);
            gl.Uniform1f(ambience_uniforms.StarBrightness,visual_star_brightness);
            gl.Uniform1f(ambience_uniforms.ShootingStarsEnabled,(ambience.shooting_stars && !ambience.reduce_motion) ? 1.f : 0.f);
            gl.Uniform1f(ambience_uniforms.HorizonGlow,ambience.horizon_glow ? 1.f : 0.f);
            gl.Uniform1f(ambience_uniforms.SkyContrast,visual_sky_contrast);
            glDrawArrays(GL_TRIANGLES,0,3);
            ambience_last_draw_ms.store(GetTickCount64(),std::memory_order_release);
        }
        failure.clear();
    }
};

sky_panorama::renderer::renderer() : state_(std::make_unique<runtime>()) {}
sky_panorama::renderer::~renderer() = default;
bool sky_panorama::renderer::connect()
{
    auto& s=*state_;
    if (s.bridge) return true;
    if (s.failed || !platform::jni_context::bind_current_thread()) return false;
    JNIEnv* env=jni::get_env();
    jni::frame frame{48};
    try
    {
        const auto checked=[&](auto value) {
            if (env->ExceptionCheck()) { env->ExceptionClear(); throw std::runtime_error("JNI"); }
            if (!value) throw std::runtime_error("JNI");
            return value;
        };
        jclass game=checked(jni::get_cached_jclass<maps::MinecraftClient>());
        auto class_type=checked(env->FindClass("java/lang/Class"));
        auto get_loader=checked(env->GetMethodID(class_type,"getClassLoader","()Ljava/lang/ClassLoader;"));
        auto parent=checked(env->CallObjectMethod(game,get_loader));
        auto loader_type=checked(env->FindClass("java/net/URLClassLoader"));
        auto constructor=checked(env->GetMethodID(loader_type,"<init>","([Ljava/net/URL;Ljava/lang/ClassLoader;)V"));
        auto url_type=checked(env->FindClass("java/net/URL"));
        auto urls=checked(env->NewObjectArray(0,url_type,nullptr));
        auto loader=checked(env->NewObject(loader_type,constructor,urls,parent));
        const auto bytes=resource(IDR_SKY_BRIDGE);
        if (bytes.empty()) throw std::runtime_error("Missing bridge");
        auto bridge=checked(env->DefineClass("net/onestep/visual/SkyBridge",loader,
            reinterpret_cast<const jbyte*>(bytes.data()),static_cast<jsize>(bytes.size())));
        JNINativeMethod methods[]{
            {const_cast<char*>("draw"),const_cast<char*>("([F[F[F)V"),reinterpret_cast<void*>(&runtime::draw)},
            {const_cast<char*>("readUniform"),const_cast<char*>("(IJJ[F)Z"),reinterpret_cast<void*>(&runtime::read_uniform)}
        };
        if (env->RegisterNatives(bridge,methods,2)!=JNI_OK) throw std::runtime_error("Native bridge");
        s.bridge=static_cast<jclass>(checked(env->NewGlobalRef(bridge)));
        s.stop=checked(env->GetStaticMethodID(bridge,"stop","()V"));
        s.shader_check=checked(env->GetStaticMethodID(bridge,"shaderBlocked","()Z"));
        s.healthy=checked(env->GetStaticMethodID(bridge,"healthy","()Z"));
        s.color_configure=checked(env->GetStaticMethodID(bridge,"configureColors","(IIFZZ)V"));
        auto install=checked(env->GetStaticMethodID(bridge,"install","(Ljava/lang/ClassLoader;I)V"));
        runtime::current=&s;
        env->CallStaticVoidMethod(bridge,install,parent,static_cast<jint>(mc::target.build_id));
        if (env->ExceptionCheck()) throw std::runtime_error("Fabric callback");
        try { s.install_fog(env,loader,parent); }
        catch (...) { platform::jni_context::clear_exception(); }
        s.failure.clear(); return true;
    }
    catch (...)
    {
        platform::jni_context::clear_exception(); shutdown();
        s.failed=true; s.failure="Could not connect the panorama bridge; Fabric API is required.";
        return false;
    }
}
void sky_panorama::renderer::configure(const module_settings::sky& config,bool enabled,bool reduced)
{
    state_->config=config; state_->enabled=enabled && !state_->failed; state_->reduced=reduced;
    if (!enabled) { state_->preparation.cancel(); state_->motion.pause(); state_->visual_initialized=false; }
}
void sky_panorama::renderer::configure_colors(int sky,int fog,float strength,bool match_fog,bool enabled)
{
    auto& s=*state_;
    if (!s.bridge || !s.color_configure || !jni::get_env()) return;
    if (enabled)
    {
        const bool alive=s.healthy && jni::get_env()->CallStaticBooleanMethod(s.bridge,s.healthy)==JNI_TRUE;
        bool failed=platform::jni_context::clear_exception();
        const bool blocked=!failed && s.shader_check && jni::get_env()->CallStaticBooleanMethod(s.bridge,s.shader_check)==JNI_TRUE;
        failed=platform::jni_context::clear_exception() || failed;
        enabled=alive && !blocked && !failed;
    }
    jni::get_env()->CallStaticVoidMethod(s.bridge,s.color_configure,static_cast<jint>(sky),static_cast<jint>(fog),
        static_cast<jfloat>(strength),match_fog ? JNI_TRUE : JNI_FALSE,enabled ? JNI_TRUE : JNI_FALSE);
    platform::jni_context::clear_exception();
    if (s.fog_bridge && s.fog_configure)
    {
        jni::get_env()->CallStaticVoidMethod(s.fog_bridge,s.fog_configure,static_cast<jint>(sky),static_cast<jint>(fog),
            static_cast<jfloat>(strength),match_fog ? JNI_TRUE : JNI_FALSE,enabled ? JNI_TRUE : JNI_FALSE);
        platform::jni_context::clear_exception();
    }
}
void sky_panorama::renderer::configure_ambience(const ambience_sky_state& state)
{
    auto& s=*state_;
    s.ambience=state;
    s.ambience.enabled=state.enabled && !s.failed && !s.ambience_failed;
    if (!s.ambience.enabled)
    {
        s.ambience_last=-1.;
        s.ambience_visual_initialized=false;
        s.ambience_last_draw_ms.store(0,std::memory_order_release);
    }
}
bool sky_panorama::renderer::ambience_gpu_active() const
{
    const auto last=state_->ambience_last_draw_ms.load(std::memory_order_acquire);
    if (!last) return false;
    const auto now=GetTickCount64();
    return now>=last && (now-last)<450;
}
const char* sky_panorama::renderer::ambience_error() const
{
    if (!state_->ambience_failure.empty()) return state_->ambience_failure.c_str();
    return error();
}
void sky_panorama::renderer::shutdown()
{
    auto& s=*state_; s.enabled=false; s.ambience.enabled=false;
    s.preparation.shutdown();
    if (platform::jni_context::bind_current_thread() && s.bridge)
    {
        auto* env=jni::get_env();
        if (s.stop) env->CallStaticVoidMethod(s.bridge,s.stop);
        if (s.fog_bridge && s.fog_stop) env->CallStaticVoidMethod(s.fog_bridge,s.fog_stop);
        platform::jni_context::clear_exception();
        if (s.tooling)
        {
            s.tooling->SetEventNotificationMode(JVMTI_DISABLE,JVMTI_EVENT_CLASS_FILE_LOAD_HOOK,nullptr);
            if (s.fog_changed && s.fog_class) s.tooling->RetransformClasses(1,&s.fog_class);
            s.tooling->DisposeEnvironment(); s.tooling=nullptr;
        }
        if (runtime::transforming.load(std::memory_order_acquire)==&s) runtime::transforming.store(nullptr,std::memory_order_release);
        if (s.fog_class) { env->DeleteGlobalRef(s.fog_class); s.fog_class=nullptr; }
        if (s.transformer) { env->DeleteGlobalRef(s.transformer); s.transformer=nullptr; }
        if (s.fog_bridge) { env->DeleteGlobalRef(s.fog_bridge); s.fog_bridge=nullptr; }
        s.fog_changed=false;
        env->UnregisterNatives(s.bridge); env->DeleteGlobalRef(s.bridge); s.bridge=nullptr;
    }
    if (runtime::current==&s) runtime::current=nullptr;
    if (s.owner && wglGetCurrentContext()==s.owner)
    {
        if (s.program) s.gl.DeleteProgram(s.program);
        if (s.vao) s.gl.DeleteVertexArrays(1,&s.vao);
        if (s.ambience_program) s.gl.DeleteProgram(s.ambience_program);
        if (s.ambience_vao) s.gl.DeleteVertexArrays(1,&s.ambience_vao);
        if (s.target_fbo) s.gl.DeleteFramebuffers(1,&s.target_fbo);
        glDeleteTextures(static_cast<GLsizei>(s.textures.size()),s.textures.data());
    }
    s.owner=nullptr; s.program=s.vao=0; s.ambience_program=s.ambience_vao=0;
    s.target_fbo=0; s.attached_color=s.attached_depth=0;
    s.textures={}; s.uniforms={}; s.ambience_uniforms={};
    s.motion={}; s.visual_initialized=false;
    s.ambience_time=0.; s.ambience_last=-1.; s.ambience_visual_initialized=false; s.ambience_failed=false;
    s.ambience_failure.clear();
    s.ambience_last_draw_ms.store(0,std::memory_order_release);
}
sky_panorama::renderer& sky_panorama::shared()
{
    static renderer instance;
    return instance;
}
const char* sky_panorama::renderer::error() const
{
    auto& s=*state_;
    if (s.bridge && s.shader_check && jni::get_env())
    {
        const bool blocked=jni::get_env()->CallStaticBooleanMethod(s.bridge,s.shader_check)==JNI_TRUE;
        if (!platform::jni_context::clear_exception() && blocked) return "Disable the Iris shader pack to use panoramas.";
        const bool alive=jni::get_env()->CallStaticBooleanMethod(s.bridge,s.healthy)==JNI_TRUE;
        if (!platform::jni_context::clear_exception() && !alive) return "The panorama bridge stopped; reload the client.";
    }
    return s.failure.c_str();
}
