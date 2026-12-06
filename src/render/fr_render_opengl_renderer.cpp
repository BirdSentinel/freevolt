#include "render/fr_render_opengl_renderer.h"
#include "render/fr_render_cpu_profile.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <GL/gl.h>
#include <SDL3/SDL_opengl_glext.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <stdexcept>
#include <limits>
#include <map>
#include <tuple>

namespace fr {
namespace {
// Only OpenGL <= 2.0 entry points are mandatory. Windows exports 1.1 directly.
#define GL_PROCS(X)                                                                                          \
    X(PFNGLCREATESHADERPROC, CreateShader)                                                                   \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                                                                   \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                                                                 \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                                                                     \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)                                                           \
    X(PFNGLDELETESHADERPROC, DeleteShader)                                                                   \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                                                                 \
    X(PFNGLATTACHSHADERPROC, AttachShader)                                                                   \
    X(PFNGLBINDATTRIBLOCATIONPROC, BindAttribLocation)                                                       \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                                                                     \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                                                                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)                                                         \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram) X(PFNGLUSEPROGRAMPROC, UseProgram)                              \
        X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) X(PFNGLUNIFORM1IPROC, Uniform1i)                  \
            X(PFNGLUNIFORM2FPROC, Uniform2f) X(PFNGLUNIFORM4FPROC, Uniform4f)                                \
                X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray)                                 \
                    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) X(PFNGLGENBUFFERSPROC, GenBuffers)  \
                        X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) X(PFNGLBINDBUFFERPROC, BindBuffer)          \
                            X(PFNGLBUFFERDATAPROC, BufferData) X(PFNGLBUFFERSUBDATAPROC, BufferSubData)      \
                                X(PFNGLUNIFORM4FVPROC, Uniform4fv)                                           \
                                        X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, DisableVertexAttribArray)
void* proc(const char* name) {
    auto p = wglGetProcAddress(name);
    return !p || p == (PROC)1 || p == (PROC)2 || p == (PROC)3 || p == (PROC)-1 ? nullptr : (void*)p;
}
float clamp(float x, float lo = 0, float hi = 1) {
    return std::max(lo, std::min(hi, x));
}
struct V3 {
    float x, y, z;
    V3 operator+(V3 b) const {
        return {x + b.x, y + b.y, z + b.z};
    }
    V3 operator-(V3 b) const {
        return {x - b.x, y - b.y, z - b.z};
    }
    V3 operator*(float a) const {
        return {x * a, y * a, z * a};
    }
};
V3 xyz(const float* a) {
    return {a[0], a[1], a[2]};
}
float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
V3 normalized(V3 a) {
    float d = std::sqrt(dot(a, a));
    return d > 0 ? a * (1 / d) : V3{};
}
void unpack(uint32_t c, float* v) {
    for (int i = 0; i < 4; ++i)
        v[i] = float((c >> (i * 8)) & 255) / 255.f;
}
struct ModelVertex {
    VulkanVertex vertex;
    std::array<float, 8> attributes;
};
struct Vertex {
    float clip[4], color[4], uv[2], fog[4], atlas[4];
};
V3 lighting(const VulkanModelParams& m, V3 pos, V3 normal) {
    int result[3]{};
    bool shadowed = false;
    if (!m.lights)
        return {};
    for (const auto& l : *m.lights) {
        int type = int(l[3]);
        V3 delta = xyz(l.data()) - pos;
        if (type == 4) {
            V3 p = delta * -1;
            if (!shadowed && std::abs(dot(p, xyz(l.data() + 12))) <= l[8] &&
                std::abs(dot(p, xyz(l.data() + 16))) <= l[9] &&
                std::abs(dot(p, xyz(l.data() + 20))) <= l[10]) {
                for (auto& c : result)
                    c += int(l[15]);
                shadowed = true;
            }
            continue;
        }
        float square = dot(delta, delta);
        if (square >= l[11] || l[11] <= 0)
            continue;
        float amount = 1 - square / l[11], distance = std::sqrt(std::max(square, 1.e-20f));
        if (type == 1 || type == 3) {
            float angle = dot(delta, normal);
            if (angle <= 0)
                continue;
            amount *= angle / distance;
        }
        if (type == 2 || type == 3) {
            float cone = (-dot(xyz(l.data() + 4), delta) / distance - 1) * l[7] + 1;
            if (cone <= 0)
                continue;
            amount *= cone;
        }
        int multiplier = int(std::nearbyint(amount * 256));
        for (int c = 0; c < 3; ++c)
            result[c] += (int(l[8 + c]) * multiplier) >> 8;
    }
    return {float(result[0]), float(result[1]), float(result[2])};
}
Vertex transform(const VulkanVertex& in, const VulkanBatch& b, float width, float height) {
    Vertex out{};
    unpack(in.rgba, out.color);
    unpack(in.fog, out.fog);
    out.uv[0] = in.u;
    out.uv[1] = in.v;
    std::copy_n(in.atlas, 4, out.atlas);
    float w = 1, depth = .5f, sx = in.x, sy = in.y;
    const float* m = b.model ? b.model->values : nullptr;
    if (m && m[27] == 5.f) {
        sx = 320 + (in.x + .5f - 320) * m[2];
        sy = 240 + (in.y + .5f - 240) * m[3];
        w = in.rhw == 0 ? 1 : 1 / in.rhw;
        depth = (int(m[7]) & 2) ? 1 - in.z : .5f;
        std::swap(out.color[0], out.color[2]);
        out.uv[0] = b.texture ? in.u * m[0] : 0;
        out.uv[1] = b.texture ? in.v * m[1] : 0;
        float fog = out.fog[3];
        std::copy_n(m + 4, 3, out.fog);
        out.fog[3] = (int(m[7]) & 1) ? 1 - fog : 0;
        std::fill_n(out.atlas, 4, 0.f);
    } else if (in.rhw == 0 || (in.rhw < 0 && m)) {
        if (!b.camera)
            throw std::runtime_error("OpenGL world draw without camera");
        V3 pos{in.x, in.y, in.z};
        const auto* cam = b.camera->values;
        bool environment = cam[18] != 0;
        if (in.rhw < 0 && m) {
            environment = environment || m[27] != 0;
            std::array<float, 8> attributes{};
            if (m[27] == 4) {
                attributes[0] = in.u;
                attributes[1] = in.v;
                attributes[2] = in.atlas[0];
            } else {
                size_t index = size_t(-in.rhw - 1);
                if (!b.model->vertices || index >= b.model->vertices->size())
                    throw std::runtime_error("OpenGL transform attribute " + std::to_string(index) + "/" + std::to_string(b.model->vertices ? b.model->vertices->size() : 0) + " geometry " + std::to_string(b.geometry) + " mode " + std::to_string(m[27]) + " pos " + std::to_string(m[3]) + "," + std::to_string(m[7]) + "," + std::to_string(m[11]));
                attributes = (*b.model->vertices)[index];
            }
            V3 normal = xyz(attributes.data()), light = xyz(attributes.data() + 4);
            if (m[44] == 3)
                light = {};
            if (b.model->lights && !b.model->lights->empty())
                light = lighting(*b.model, pos, normal);
            if (m[44] == 3)
                pos = xyz(attributes.data() + 4);
            else if (m[44] != 0) {
                V3 delta = pos - xyz(m + 40);
                float distance = std::sqrt(dot(delta, delta));
                if (distance > 0) {
                    float amount = 0;
                    if (m[44] == 1 && distance < m[43])
                        amount = -std::min((m[43] - distance) * m[45], distance * m[46]);
                    if (m[44] == 2)
                        amount = std::max(0.f, (m[45] - std::abs(m[43] - distance)) * m[46]);
                    pos = pos + delta * (amount / distance);
                }
            }
            V3 local = pos * m[34];
            pos = {dot(xyz(m), local) + m[3], dot(xyz(m + 4), local) + m[7], dot(xyz(m + 8), local) + m[11]};
            float lights[] = {light.x, light.y, light.z};
            for (int c = 0; c < 3; ++c)
                out.color[c] = clamp(std::round(out.color[c] * 255) + lights[c] + m[33], 0, 255) / 255;
            if (m[39] != 0 && (m[27] == 0 || in.atlas[3] >= 0))
                out.color[3] =
                    std::floor(
                        std::round(out.color[3] * 255) *
                        std::max(0.f, 255 - std::trunc(std::abs((attributes[3] + m[36] - m[37]) * m[38]))) /
                        255) /
                    255;
            if (m[27] != 0) {
                if (m[27] >= 2) {
                    V3 z = normalized(V3{in.x, in.y, in.z} - xyz(m + 20));
                    V3 x = cross(xyz(m + 24), z), y = cross(z, x);
                    out.uv[0] = dot(normal, x) * m[23] + m[15];
                    out.uv[1] = dot(normal, y) * m[23] + m[19];
                } else {
                    out.uv[0] = dot(normal, xyz(m + 12)) + m[15];
                    out.uv[1] = dot(normal, xyz(m + 16)) + m[19];
                }
                if (m[27] < 3) {
                    for (int c = 0; c < 3; ++c) {
                        float lit = clamp(m[28 + c] + lights[c], 0, 255);
                        if (m[31] != 100)
                            lit = std::trunc((lit + 1) * m[31] / 100);
                        out.color[c] = std::floor(lit * out.color[3]) / 255;
                    }
                    out.color[3] = 1;
                }
            }
        }
        V3 eye{dot(xyz(cam), pos) + cam[3], dot(xyz(cam + 4), pos) + cam[7],
               dot(xyz(cam + 8), pos) + cam[11]};
        float z = (1 - cam[14]) * eye.z + cam[15];
        if (environment)
            z += std::abs(z) * .000004f;
        out.clip[0] = (eye.x + cam[12] * eye.z) / width * 2 - eye.z;
        out.clip[1] = -((eye.y + cam[13] * eye.z) / height * 2 - eye.z);
        out.clip[2] = 2 * z - eye.z;
        out.clip[3] = eye.z;
        out.fog[3] =
            (1 - clamp(std::min(255.f, (cam[17] - eye.z) * cam[16]) - out.fog[3] * 255, 0, 255) / 255) *
            cam[19];
        return out;
    } else {
        w = 1 / in.rhw;
        depth = 1 - in.z;
    }
    out.clip[0] = (sx / width * 2 - 1) * w;
    out.clip[1] = (1 - sy / height * 2) * w;
    out.clip[2] = (2 * depth - 1) * w;
    out.clip[3] = w;
    return out;
}
const char* vertexSource = R"GL(#version 110
#define GPU_MODELS 1
attribute vec4 position;
attribute vec4 color;
attribute vec2 uv;
attribute vec4 fog;
attribute vec4 atlas;
varying vec4 vColor;
varying vec2 vUV;
varying vec4 vFog;
varying vec4 vAtlas;
attribute vec4 normal;
attribute vec4 light;
uniform vec4 projectionMode; // screen size, 0=clip / 1=world / 2=model, light count
uniform vec4 camera[5];
uniform vec4 canvas[2]; // UV/aspect scale, fog RGB and flags
#if GPU_MODELS
uniform vec4 model[12];
uniform vec4 lights[96]; // sixteen lights, within the GL2 minimum uniform limit
vec3 illumination(vec3 p,vec3 n){
 vec3 result=vec3(0.0);bool shadowed=false;
 for(int i=0;i<16;++i){
  if(float(i)>=projectionMode.w)break;
  vec4 l=lights[i*6];vec4 direction=lights[i*6+1];vec4 colour=lights[i*6+2];
  vec3 delta=l.xyz-p;
  if(l.w==4.0){
   if(!shadowed && abs(dot(-delta,lights[i*6+3].xyz))<=colour.x &&
      abs(dot(-delta,lights[i*6+4].xyz))<=colour.y && abs(dot(-delta,lights[i*6+5].xyz))<=colour.z){
      result+=vec3(lights[i*6+3].w);shadowed=true;
   }
  }else{
   float square=dot(delta,delta);
   if(square<colour.w && colour.w>0.0){
    float amount=1.0-square/colour.w;float distance=sqrt(max(square,1.0e-20));
    if(l.w==1.0 || l.w==3.0)amount*=max(0.0,dot(delta,n))/distance;
    if(l.w==2.0 || l.w==3.0)amount*=max(0.0,(-dot(direction.xyz,delta)/distance-1.0)*direction.w+1.0);
    float scaled=amount*256.0;float multiplier=floor(scaled+0.5);
    if(fract(scaled)==0.5)multiplier=floor(multiplier*0.5)*2.0;
    result+=floor(colour.rgb*multiplier/256.0);
   }
  }
 }
 return result;
}
#endif
void main(){
 vColor=color;vUV=uv;vFog=fog;vAtlas=atlas;
 if(projectionMode.z==0.0){gl_Position=position;return;}
 if(projectionMode.z==3.0){
   vec2 screen=vec2(320.0,240.0)+(position.xy+vec2(0.5)-vec2(320.0,240.0))*canvas[0].zw;
   float w=position.w==0.0?1.0:1.0/position.w;
   float depth=canvas[1].w>=2.0?1.0-position.z:0.5;
   gl_Position=vec4((screen.x/projectionMode.x*2.0-1.0)*w,
                   (1.0-screen.y/projectionMode.y*2.0)*w,(2.0*depth-1.0)*w,w);
   vColor=color.bgra;vUV=uv*canvas[0].xy;vAtlas=vec4(0.0);
   vFog=vec4(canvas[1].rgb,mod(canvas[1].w,2.0)>0.5?1.0-fog.a:0.0);return;
 }
 if(position.w<=0.0){
   vec4 p=vec4(position.xyz,1.0);bool environment=camera[4].z!=0.0;
#if GPU_MODELS
   if(projectionMode.z==2.0 && position.w<0.0){
    vec3 lit=light.rgb;
    if(model[11].x==3.0)lit=vec3(0.0);
    if(projectionMode.w>0.0)lit=illumination(p.xyz,normal.xyz);
    if(model[11].x==3.0)p.xyz=light.xyz;
    else if(model[11].x!=0.0){
     vec3 delta=p.xyz-model[10].xyz;float distance=length(delta);
     if(distance>0.0){
      float amount=0.0;
      if(model[11].x==1.0 && distance<model[10].w)amount=-min((model[10].w-distance)*model[11].y,distance*model[11].z);
      if(model[11].x==2.0)amount=max(0.0,(model[11].y-abs(model[10].w-distance))*model[11].z);
      p.xyz+=delta*(amount/distance);
     }
    }
    vec4 local=vec4(p.xyz*model[8].z,1.0);
    p=vec4(dot(model[0],local),dot(model[1],local),dot(model[2],local),1.0);
    vColor.rgb=clamp(floor(color.rgb*255.0+0.5)+lit+model[8].y,0.0,255.0)/255.0;
    if(model[9].w!=0.0 && (model[6].w==0.0 || atlas.w>=0.0))
     vColor.a=floor(floor(color.a*255.0+0.5)*max(0.0,255.0-floor(abs((normal.w+model[9].x-model[9].y)*model[9].z)))/255.0)/255.0;
    if(model[6].w!=0.0){
     environment=true;
     if(model[6].w>=2.0){
      vec3 delta=position.xyz-model[5].xyz;
      vec3 z=delta*inversesqrt(max(dot(delta,delta),1.0e-20));
      vec3 x=cross(model[6].xyz,z),y=cross(z,x);
      vUV=vec2(dot(normal.xyz,x),dot(normal.xyz,y))*model[5].w+vec2(model[3].w,model[4].w);
     }else vUV=vec2(dot(normal.xyz,model[3].xyz)+model[3].w,dot(normal.xyz,model[4].xyz)+model[4].w);
     if(model[6].w<3.0){
      vec3 reflected=clamp(model[7].rgb+lit,0.0,255.0);
      if(model[7].w!=100.0)reflected=floor((reflected+1.0)*model[7].w/100.0);
      vColor.rgb=floor(reflected*vColor.a)/255.0;vColor.a=1.0;
     }
    }
   }
#endif
   vec3 eye=vec3(dot(camera[0],p),dot(camera[1],p),dot(camera[2],p));
   float z=(1.0-camera[3].z)*eye.z+camera[3].w;
   if(environment)z+=abs(z)*0.000004;
   vec2 xy=(eye.xy+camera[3].xy*eye.z)/projectionMode.xy*2.0-eye.zz;
   gl_Position=vec4(xy.x,-xy.y,2.0*z-eye.z,eye.z);
   vFog.a=(1.0-clamp(min(255.0,(camera[4].y-eye.z)*camera[4].x)-fog.a*255.0,0.0,255.0)/255.0)*camera[4].w;
 }else{
   float w=1.0/position.w;
   gl_Position=vec4((position.x/projectionMode.x*2.0-1.0)*w,
                   (1.0-position.y/projectionMode.y*2.0)*w,(1.0-2.0*position.z)*w,w);
 }
}
)GL";
const char* fragmentSource = R"GL(#version 110
uniform sampler2D image;
uniform vec2 alpha;
uniform vec2 texelSize;
uniform vec4 clipRect;
uniform vec2 clipCorner;
varying vec4 vColor;
varying vec2 vUV;
varying vec4 vFog;
varying vec4 vAtlas;
void main(){
 vec2 uv=vUV;
 if(vAtlas.z>vAtlas.x && vAtlas.w>vAtlas.y)
   uv=clamp(uv,vAtlas.xy+texelSize*0.5,vAtlas.zw-texelSize*0.5);
 vec4 t=texture2D(image,uv);
 if(clipCorner.x>0.0 && clipCorner.y>0.0){
   vec2 edge=min(gl_FragCoord.xy-clipRect.xy,clipRect.zw-gl_FragCoord.xy);
   if(edge.x/clipCorner.x+edge.y/clipCorner.y<1.0)discard;
 }
 vec4 diffuse=clamp(vColor,0.0,1.0);
 vec4 c=t*diffuse;c.a=t.a*(alpha.y!=0.0?diffuse.a:1.0);
 if(floor(c.a*255.0+0.5)<floor(alpha.x*255.0+0.5))discard;
 c.rgb=mix(c.rgb,vFog.rgb,clamp(vFog.a,0.0,1.0));gl_FragColor=c;
}
)GL";
} // namespace
struct OpenGLRenderer::Impl {
    HWND window = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    bool ownWindow = false, presented = false, gpuModels = true;
    uint32_t width = 0, height = 0, background = 0;
    float logicalWidth = 640, logicalHeight = 480, anisotropy = 1, anisotropyLimit = 1;
    bool trilinear = false;
    int vsync = -1;
    std::string name;
    GLuint program = 0;
    GLint projection = -1, camera = -1, model = -1, lights = -1, canvas = -1;
    GLint alpha = -1, texel = -1, rect = -1, corner = -1, maxTextureSize = 1024;
#define DECL(type, name) type name = nullptr;
    GL_PROCS(DECL)
#undef DECL
    // Optional VAOs reduce driver validation on newer GL drivers. GL2 keeps
    // the identical attribute-pointer path when this extension is absent.
    PFNGLGENVERTEXARRAYSPROC GenVertexArrays = nullptr;
    PFNGLBINDVERTEXARRAYPROC BindVertexArray = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays = nullptr;
    std::map<std::pair<GLuint, int>, GLuint> vertexArrays;
    void destroyBuffer(GLuint buffer) {
        for (auto it = vertexArrays.begin(); it != vertexArrays.end();) {
            if (it->first.first == buffer) {
                DeleteVertexArrays(1, &it->second);
                it = vertexArrays.erase(it);
            } else
                ++it;
        }
        DeleteBuffers(1, &buffer);
    }
    PFNGLGENSAMPLERSPROC GenSamplers = nullptr;
    PFNGLDELETESAMPLERSPROC DeleteSamplers = nullptr;
    PFNGLBINDSAMPLERPROC BindSampler = nullptr;
    PFNGLSAMPLERPARAMETERIPROC SamplerParameteri = nullptr;
    PFNGLSAMPLERPARAMETERFPROC SamplerParameterf = nullptr;
    std::map<std::tuple<GLint, GLint, float>, GLuint> samplers;
    GLuint sampler(GLint filter, GLint wrap, float anisotropy) {
        auto& id = samplers[{filter, wrap, anisotropy}];
        if (!id) {
            GenSamplers(1, &id);
            SamplerParameteri(id, GL_TEXTURE_MIN_FILTER, filter);
            SamplerParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            SamplerParameteri(id, GL_TEXTURE_WRAP_S, wrap);
            SamplerParameteri(id, GL_TEXTURE_WRAP_T, wrap);
            if (anisotropyLimit > 1) SamplerParameterf(id, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
        }
        return id;
    }
    using SwapInterval = BOOL(WINAPI*)(int);
    SwapInterval swapInterval = nullptr;
    struct Texture {
        GLuint id = 0;
        uint32_t width = 0, height = 0, storageWidth = 0, storageHeight = 0;
        bool dynamic = false, smooth = false;
        GLint minFilter = GL_LINEAR, wrap = GL_CLAMP_TO_EDGE;
        float anisotropy = 1;
        std::vector<uint8_t> pixels;
    };
    std::vector<Texture> textures;
    struct Geometry {
        std::vector<VulkanVertex> vertices;
        std::vector<uint32_t> complex, atlas;
        GLuint buffer = 0;
        uint32_t base = 0, capacity = 0, revision = 0;
        void describe(const std::vector<VulkanVertex>& data) {
            const auto& vertices = data;
            complex.resize(vertices.size() + 1);
            atlas.resize(vertices.size() + 1);
            complex[0] = atlas[0] = 0;
            for (size_t i = 0; i < vertices.size(); ++i) {
                const auto& v = vertices[i];
                complex[i + 1] = complex[i] + (v.rhw < 0);
                atlas[i + 1] = atlas[i] + (v.atlas[2] > v.atlas[0] && v.atlas[3] > v.atlas[1]);
            }
        }
    };
    std::vector<Geometry> geometry{1};
    struct BakedMesh {
        Geometry storage;
        uint32_t revision = 0;
        float offset = 0;
        std::shared_ptr<const std::vector<std::array<float, 8>>> owner;
        std::shared_ptr<const std::vector<std::array<float, 24>>> lights;
    };
    std::map<std::pair<uint32_t, const void*>, BakedMesh> baked;
    static bool staticWorld(const VulkanModelParams& model) {
        const auto* m = model.values;
        if (!model.retainVertices || m[27] != 0 || m[34] != 1 || m[39] != 0 || m[44] != 0)
            return false;
        for (int i = 0; i < 12; ++i)
            if (m[i] != ((i == 0 || i == 5 || i == 10) ? 1.f : 0.f))
                return false;
        return true;
    }
    Geometry& bakedBuffer(uint32_t id, const VulkanModelParams& model) {
        const auto& source = geometry.at(id);
        auto& cached = baked[std::make_pair(id, static_cast<const void*>(model.vertices.get()))];
        if (cached.revision != source.revision || cached.lights != model.lights ||
            cached.offset != model.values[33]) {
            auto& mesh = cached.storage;
            mesh.vertices = source.vertices;
            for (auto& v : mesh.vertices) {
                if (v.rhw >= 0)
                    continue;
                size_t index = size_t(-v.rhw - 1);
                if (!model.vertices || index >= model.vertices->size())
                    throw std::runtime_error("OpenGL baked attribute " + std::to_string(index) + "/" + std::to_string(model.vertices ? model.vertices->size() : 0) + " geometry " + std::to_string(id));
                const auto& a = (*model.vertices)[index];
                V3 light = xyz(a.data() + 4);
                if (model.lights && !model.lights->empty())
                    light = lighting(model, {v.x, v.y, v.z}, xyz(a.data()));
                float lit[] = {light.x, light.y, light.z};
                uint32_t colour = v.rgba & 0xff000000u;
                for (int c = 0; c < 3; ++c)
                    colour |=
                        uint32_t(clamp(float((v.rgba >> (c * 8)) & 255) + lit[c] + model.values[33], 0, 255))
                        << (c * 8);
                v.rgba = colour;
                v.rhw = 0;
            }
            allocate(mesh, uint32_t(mesh.vertices.size()));
            BindBuffer(GL_ARRAY_BUFFER, mesh.buffer);
            if (!mesh.vertices.empty())
                BufferSubData(GL_ARRAY_BUFFER, size_t(mesh.base) * sizeof(VulkanVertex),
                              mesh.vertices.size() * sizeof(VulkanVertex), mesh.vertices.data());
            cached.revision = source.revision;
            cached.lights = model.lights;
            cached.owner = model.vertices;
            cached.offset = model.values[33];
        }
        return cached.storage;
    }
    struct ModelMesh {
        GLuint buffer = 0;
        uint32_t revision = 0;
        uint64_t frame = 0;
        std::shared_ptr<const std::vector<std::array<float, 8>>> owner;
    };
    std::map<std::pair<uint32_t, const void*>, ModelMesh> models;
    std::vector<ModelVertex> modelScratch, modelStreamVertices;
    GLuint modelStream = 0;
    uint64_t frame = 0;
    GLuint modelBuffer(uint32_t id, const VulkanModelParams& model) {
        auto& mesh = geometry.at(id);
        const auto key = std::make_pair(
            id, model.values[27] == 4 ? nullptr : static_cast<const void*>(model.vertices.get()));
        auto& cached = models[key];
        if (!cached.buffer)
            GenBuffers(1, &cached.buffer);
        const bool rebuild = cached.revision != mesh.revision ||
                             (!(model.retainVertices || model.values[27] == 4) && cached.frame != frame);
        if (rebuild) {
            modelScratch.resize(mesh.vertices.size());
            for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                const auto& v = mesh.vertices[i];
                auto& out = modelScratch[i];
                out.vertex = v;
                out.attributes = {};
                if (v.rhw >= 0)
                    continue;
                if (model.values[27] == 4) {
                    out.attributes[0] = v.u;
                    out.attributes[1] = v.v;
                    out.attributes[2] = v.atlas[0];
                } else {
                    size_t index = size_t(-v.rhw - 1);
                    if (!model.vertices || index >= model.vertices->size())
                        throw std::runtime_error("OpenGL cached attribute " + std::to_string(index) + "/" + std::to_string(model.vertices ? model.vertices->size() : 0) + " geometry " + std::to_string(id));
                    out.attributes = (*model.vertices)[index];
                }
            }
            BindBuffer(GL_ARRAY_BUFFER, cached.buffer);
            BufferData(GL_ARRAY_BUFFER, modelScratch.size() * sizeof(ModelVertex), modelScratch.data(),
                       model.retainVertices ? GL_STATIC_DRAW : GL_STREAM_DRAW);
            cached.revision = mesh.revision;
            cached.owner = model.vertices;
        }
        cached.frame = frame;
        return cached.buffer;
    }
    struct Page {
        GLuint buffer = 0;
        uint32_t used = 0, capacity = 0;
    };
    struct Range {
        GLuint buffer;
        uint32_t base, capacity;
    };
    std::vector<Page> pages;
    std::vector<Range> freeRanges;
    void allocate(Geometry& mesh, uint32_t count) {
        if (mesh.buffer && mesh.capacity >= count)
            return;
        if (mesh.buffer)
            freeRanges.push_back({mesh.buffer, mesh.base, mesh.capacity});
        for (size_t i = 0; i < freeRanges.size(); ++i) {
            auto& range = freeRanges[i];
            if (range.capacity >= count) {
                mesh.buffer = range.buffer;
                mesh.base = range.base;
                mesh.capacity = count;
                range.base += count;
                range.capacity -= count;
                if (!range.capacity) {
                    range = freeRanges.back();
                    freeRanges.pop_back();
                }
                return;
            }
        }
        for (auto& page : pages)
            if (page.capacity - page.used >= count) {
                mesh.buffer = page.buffer;
                mesh.base = page.used;
                mesh.capacity = count;
                page.used += count;
                return;
            }
        Page page;
        page.capacity = std::max(65536u, count);
        page.used = count;
        GenBuffers(1, &page.buffer);
        BindBuffer(GL_ARRAY_BUFFER, page.buffer);
        BufferData(GL_ARRAY_BUFFER, size_t(page.capacity) * sizeof(VulkanVertex), nullptr, GL_STATIC_DRAW);
        pages.push_back(page);
        mesh.buffer = page.buffer;
        mesh.base = 0;
        mesh.capacity = count;
    }
    GLuint stream = 0, transformed = 0;
    std::array<std::array<GLuint, 4>, 3> streams{};
    std::array<std::array<size_t, 4>, 3> streamCapacities{};
    const bool exactStreamSizes = std::getenv("FREEVOLT_GL_EXACT_STREAM_SIZES") != nullptr;
    void uploadStream(GLenum target, GLuint buffer, size_t bytes, const void* data, size_t& capacity) {
        // Keep orphaned allocations in stable size classes. Exact per-frame
        // sizes prevent some GL2 drivers from recycling their backing stores.
        // Orphan even when capacity is unchanged: queued draws may still read it.
        if (!bytes && !exactStreamSizes)
            return;
        BindBuffer(target, buffer);
        if (exactStreamSizes) {
            BufferData(target, bytes, nullptr, GL_STREAM_DRAW);
        } else {
            if (bytes > capacity) {
                capacity = std::max(size_t(65536), capacity);
                while (capacity < bytes)
                    capacity *= 2;
            }
            BufferData(target, capacity, nullptr, GL_STREAM_DRAW);
        }
        if (bytes)
            BufferSubData(target, 0, bytes, data);
    }
    GLuint indexStream = 0;
    std::vector<uint32_t> streamIndices;
    unsigned streamFrame = 0;
    Geometry dynamicGeometry;
    std::vector<uint32_t> retired, freeGeometry;
    std::vector<Vertex> scratch;
    struct PreparedDraw {
        uint32_t first = 0, end = 0, indexFirst = 0, indexCount = 0, totalCount = 0;
        bool raw = false, atlas = false, modelShader = false, canvasShader = false;
        GLuint modelBuffer = 0;
    };
    std::vector<PreparedDraw> prepared;
    ~Impl() {
        if (context) {
            wglMakeCurrent(dc, context);
            for (auto& entry : models)
                destroyBuffer(entry.second.buffer);
            for (auto& page : pages)
                destroyBuffer(page.buffer);
            for (auto& generation : streams)
                for (auto buffer : generation)
                    if (buffer)
                        destroyBuffer(buffer);
            for (auto& t : textures)
                glDeleteTextures(1, &t.id);
            for (const auto& sampler : samplers) DeleteSamplers(1, &sampler.second);
            if (program && DeleteProgram)
                DeleteProgram(program);
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(context);
        }
        if (dc)
            ReleaseDC(window, dc);
        if (ownWindow && window)
            DestroyWindow(window);
    }
    void activate() {
        if (wglGetCurrentContext() != context && !wglMakeCurrent(dc, context))
            throw std::runtime_error("OpenGL context activation failed");
    }
    GLuint shader(GLenum type, const char* source) {
        GLuint s = CreateShader(type);
        ShaderSource(s, 1, &source, nullptr);
        CompileShader(s);
        GLint ok = 0;
        GetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048]{};
            GetShaderInfoLog(s, sizeof(log), nullptr, log);
            DeleteShader(s);
            throw std::runtime_error(std::string("OpenGL 2.0 shader: ") + log);
        }
        return s;
    }
    void upload(Texture& t) {
        glBindTexture(GL_TEXTURE_2D, t.id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        auto pixels = t.pixels;
        unsigned w = t.width, h = t.height, level = 0;
        bool opaque = true;
        for (size_t i = 3; i < pixels.size(); i += 4)
            if (pixels[i] != 255) {
                opaque = false;
                break;
            }
        for (;;) {
            const bool fits = w <= unsigned(maxTextureSize) && h <= unsigned(maxTextureSize);
            if (fits) {
                if (!level) {
                    t.storageWidth = w;
                    t.storageHeight = h;
                }
                glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                             pixels.data());
                if (t.dynamic || (!opaque && !t.smooth) || (w == 1 && h == 1) || (t.smooth && level == 3))
                    break;
            }
            unsigned nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
            std::vector<uint8_t> next(size_t(nw) * nh * 4);
            for (unsigned y = 0; y < nh; ++y)
                for (unsigned x = 0; x < nw; ++x) {
                    unsigned sum[4]{}, weight = 0, count = 0;
                    for (unsigned dy = 0; dy < 2 && y * 2 + dy < h; ++dy)
                        for (unsigned dx = 0; dx < 2 && x * 2 + dx < w; ++dx) {
                            const auto* p = &pixels[((y * 2 + dy) * w + x * 2 + dx) * 4];
                            unsigned a = t.smooth ? p[3] : 1;
                            for (int c = 0; c < 3; ++c)
                                sum[c] += p[c] * a;
                            sum[3] += p[3];
                            weight += a;
                            ++count;
                        }
                    auto* q = &next[(y * nw + x) * 4];
                    for (int c = 0; c < 3; ++c)
                        q[c] = weight ? (sum[c] + weight / 2) / weight : 0;
                    q[3] = (sum[3] + count / 2) / count;
                }
            pixels.swap(next);
            w = nw;
            h = nh;
            if (fits)
                ++level;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        t.minFilter = GL_LINEAR;
        t.wrap = GL_CLAMP_TO_EDGE;
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL texture upload failed (size or memory limit)");
    }
};
OpenGLRenderer::OpenGLRenderer() : p(new Impl) {}
OpenGLRenderer::~OpenGLRenderer() = default;
void OpenGLRenderer::initialize(uint32_t w, uint32_t h, void* window) {
    auto& g = *p;
    g.width = w;
    g.height = h;
    g.logicalWidth = float(w);
    g.logicalHeight = float(h);
    g.window = (HWND)window;
    if (!g.window) {
        WNDCLASSW cls{};
        cls.style = CS_OWNDC;
        cls.lpfnWndProc = DefWindowProcW;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"FreeVoltOpenGLTest";
        RegisterClassW(&cls);
        g.window = CreateWindowW(cls.lpszClassName, L"", WS_POPUP, 0, 0, w, h, nullptr, nullptr,
                                 cls.hInstance, nullptr);
        g.ownWindow = true;
    }
    if (!g.window || !(g.dc = GetDC(g.window)))
        throw std::runtime_error("OpenGL window creation failed");
    PIXELFORMATDESCRIPTOR format{};
    format.nSize = sizeof(format);
    format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    format.iPixelType = PFD_TYPE_RGBA;
    format.cColorBits = 32;
    format.cAlphaBits = 8;
    format.cDepthBits = 24;
    format.cStencilBits = 8;
    int pixel = ChoosePixelFormat(g.dc, &format);
    if (!pixel || (!GetPixelFormat(g.dc) && !SetPixelFormat(g.dc, pixel, &format)))
        throw std::runtime_error("OpenGL pixel format unavailable");
    g.context = wglCreateContext(g.dc);
    if (!g.context || !wglMakeCurrent(g.dc, g.context))
        throw std::runtime_error("OpenGL context creation failed");
    const char* version = (const char*)glGetString(GL_VERSION);
    int major = 0, minor = 0;
    if (version)
        sscanf_s(version, "%d.%d", &major, &minor);
    if (major < 2)
        throw std::runtime_error(std::string("OpenGL 2.0 required; driver provides ") +
                                 (version ? version : "no OpenGL"));
#define LOAD(type, name)                                                                                     \
    g.name = reinterpret_cast<type>(proc("gl" #name));                                                       \
    if (!g.name)                                                                                             \
        throw std::runtime_error("Missing OpenGL 2.0 function gl" #name);
    GL_PROCS(LOAD)
#undef LOAD
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &g.maxTextureSize);
    if (const char* limit = std::getenv("FREEVOLT_TEST_GL_MAX_TEXTURE_SIZE"))
        g.maxTextureSize = std::max(1, std::min(g.maxTextureSize, atoi(limit)));
    g.swapInterval = reinterpret_cast<Impl::SwapInterval>(proc("wglSwapIntervalEXT"));
    const char* extensions = (const char*)glGetString(GL_EXTENSIONS);
    if (extensions && strstr(extensions, "GL_EXT_texture_filter_anisotropic"))
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &g.anisotropyLimit);
    if (extensions && strstr(extensions, "GL_ARB_vertex_array_object") &&
        !std::getenv("FREEVOLT_TEST_GL_NO_VAO")) {
        g.GenVertexArrays = reinterpret_cast<PFNGLGENVERTEXARRAYSPROC>(proc("glGenVertexArrays"));
        g.BindVertexArray = reinterpret_cast<PFNGLBINDVERTEXARRAYPROC>(proc("glBindVertexArray"));
        g.DeleteVertexArrays = reinterpret_cast<PFNGLDELETEVERTEXARRAYSPROC>(proc("glDeleteVertexArrays"));
        if (!g.GenVertexArrays || !g.BindVertexArray || !g.DeleteVertexArrays)
            g.BindVertexArray = nullptr;
    }
    // Modern drivers can change filtering/wrap without mutating in-flight textures.
    // Keep the original texture-state path on genuine OpenGL 2.0 hardware.
    if (!std::getenv("FREEVOLT_TEST_GL_NO_SAMPLERS") &&
        ((major > 3 || (major == 3 && minor >= 3)) ||
         (extensions && strstr(extensions, "GL_ARB_sampler_objects")))) {
        g.GenSamplers = reinterpret_cast<PFNGLGENSAMPLERSPROC>(proc("glGenSamplers"));
        g.DeleteSamplers = reinterpret_cast<PFNGLDELETESAMPLERSPROC>(proc("glDeleteSamplers"));
        g.BindSampler = reinterpret_cast<PFNGLBINDSAMPLERPROC>(proc("glBindSampler"));
        g.SamplerParameteri = reinterpret_cast<PFNGLSAMPLERPARAMETERIPROC>(proc("glSamplerParameteri"));
        g.SamplerParameterf = reinterpret_cast<PFNGLSAMPLERPARAMETERFPROC>(proc("glSamplerParameterf"));
        if (!g.GenSamplers || !g.DeleteSamplers || !g.SamplerParameteri || !g.SamplerParameterf)
            g.BindSampler = nullptr;
    }
    g.name = std::string("OpenGL 2.0: ") + (const char*)glGetString(GL_RENDERER);
    GLuint vertex = 0, fragment = 0;
    try {
        const char* compatibility = std::getenv("FREEVOLT_TEST_GL_CPU_MODELS");
        if (compatibility && strcmp(compatibility, "link"))
            throw std::runtime_error("forced compatibility path");
        vertex = g.shader(GL_VERTEX_SHADER, vertexSource);
    } catch (const std::exception& error) {
        std::string compatible = vertexSource;
        compatible.replace(compatible.find("#define GPU_MODELS 1"), 20, "#define GPU_MODELS 0\n");
        g.gpuModels = false;
        vertex = g.shader(GL_VERTEX_SHADER, compatible.c_str());
        fprintf(stdout, "OpenGL compatibility model path: %s\n", error.what());
    }
    try {
        fragment = g.shader(GL_FRAGMENT_SHADER, fragmentSource);
    } catch (...) {
        g.DeleteShader(vertex);
        throw;
    }
    g.program = g.CreateProgram();
    g.AttachShader(g.program, vertex);
    g.AttachShader(g.program, fragment);
    const char* names[] = {"position", "color", "uv", "fog", "atlas", "normal", "light"};
    for (int i = 0; i < 7; ++i)
        g.BindAttribLocation(g.program, i, names[i]);
    g.LinkProgram(g.program);
    g.DeleteShader(vertex);
    g.DeleteShader(fragment);
    GLint ok = 0;
    g.GetProgramiv(g.program, GL_LINK_STATUS, &ok);
    const char* compatibility = std::getenv("FREEVOLT_TEST_GL_CPU_MODELS");
    if (g.gpuModels && compatibility && !strcmp(compatibility, "link"))
        ok = 0;
    if (!ok && g.gpuModels) {
        // Some old drivers only report instruction/uniform limits at link time.
        g.DeleteProgram(g.program);
        g.program = 0;
        g.gpuModels = false;
        std::string compatible = vertexSource;
        compatible.replace(compatible.find("#define GPU_MODELS 1"), 20, "#define GPU_MODELS 0\n");
        vertex = g.shader(GL_VERTEX_SHADER, compatible.c_str());
        try {
            fragment = g.shader(GL_FRAGMENT_SHADER, fragmentSource);
        } catch (...) {
            g.DeleteShader(vertex);
            throw;
        }
        g.program = g.CreateProgram();
        g.AttachShader(g.program, vertex);
        g.AttachShader(g.program, fragment);
        for (int i = 0; i < 7; ++i)
            g.BindAttribLocation(g.program, i, names[i]);
        g.LinkProgram(g.program);
        g.DeleteShader(vertex);
        g.DeleteShader(fragment);
        g.GetProgramiv(g.program, GL_LINK_STATUS, &ok);
        fprintf(stdout, "OpenGL compatibility model path: driver program limit\n");
    }
    if (!ok) {
        char log[2048]{};
        g.GetProgramInfoLog(g.program, sizeof(log), nullptr, log);
        throw std::runtime_error(std::string("OpenGL program: ") + log);
    }
    g.UseProgram(g.program);
    g.Uniform1i(g.GetUniformLocation(g.program, "image"), 0);
    g.projection = g.GetUniformLocation(g.program, "projectionMode");
    g.camera = g.GetUniformLocation(g.program, "camera[0]");
    g.model = g.GetUniformLocation(g.program, "model[0]");
    g.canvas = g.GetUniformLocation(g.program, "canvas[0]");
    g.lights = g.GetUniformLocation(g.program, "lights[0]");
    for (auto& generation : g.streams)
        g.GenBuffers(4, generation.data());
    g.alpha = g.GetUniformLocation(g.program, "alpha");
    g.texel = g.GetUniformLocation(g.program, "texelSize");
    g.rect = g.GetUniformLocation(g.program, "clipRect");
    g.corner = g.GetUniformLocation(g.program, "clipCorner");
    for (unsigned i = 0; i < 5; ++i)
        g.EnableVertexAttribArray(i);
    const uint8_t white[] = {255, 255, 255, 255};
    createTexture(1, 1, white, false, false);
    glClearDepth(0);
    glDepthFunc(GL_GEQUAL);
    glFrontFace(GL_CW);
    glDisable(GL_DITHER);
    fprintf(stdout, "Renderer: %s (driver %s; GLSL 1.10)\n", g.name.c_str(), version);
}
void OpenGLRenderer::resize(uint32_t w, uint32_t h) {
    if (w && h) {
        p->width = w;
        p->height = h;
        if (p->ownWindow)
            SetWindowPos(p->window, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}
void OpenGLRenderer::setLogicalSize(float w, float h) {
    p->logicalWidth = w;
    p->logicalHeight = h;
}
uint32_t OpenGLRenderer::width() const {
    return p->width;
}
uint32_t OpenGLRenderer::height() const {
    return p->height;
}
const char* OpenGLRenderer::deviceName() const {
    return p->name.c_str();
}
void OpenGLRenderer::setVsync(bool v) {
    p->activate();
    if (p->vsync != int(v)) {
        if (p->swapInterval)
            p->swapInterval(v ? 1 : 0);
        p->vsync = v;
    }
}
void OpenGLRenderer::setTextureFiltering(bool t, float a) {
    p->trilinear = t;
    p->anisotropy = clamp(a, 1, p->anisotropyLimit);
}
float OpenGLRenderer::maxAnisotropy() const {
    return p->anisotropyLimit;
}
uint32_t OpenGLRenderer::createTexture(uint32_t w, uint32_t h, const uint8_t* rgba, bool dynamic,
                                       bool smooth) {
    if (!w || !h || !rgba)
        throw std::runtime_error("Invalid OpenGL texture");
    auto& g = *p;
    g.activate();
    size_t bytes = size_t(w) * h * 4;
    if (!dynamic)
        for (size_t i = 0; i < g.textures.size(); ++i) {
            auto& t = g.textures[i];
            if (!t.dynamic && t.width == w && t.height == h && t.smooth == smooth &&
                !memcmp(t.pixels.data(), rgba, bytes))
                return uint32_t(i);
        }
    Impl::Texture t;
    t.width = w;
    t.height = h;
    t.dynamic = dynamic;
    t.smooth = smooth;
    t.pixels.assign(rgba, rgba + bytes);
    glGenTextures(1, &t.id);
    try {
        g.upload(t);
        g.textures.push_back(std::move(t));
    } catch (...) {
        glDeleteTextures(1, &t.id);
        throw;
    }
    return uint32_t(g.textures.size() - 1);
}
void OpenGLRenderer::updateTexture(uint32_t id, const uint8_t* rgba) {
    p->activate();
    auto& t = p->textures.at(id);
    std::copy_n(rgba, t.pixels.size(), t.pixels.data());
    p->upload(t);
}
uint32_t OpenGLRenderer::createGeometry(const std::vector<VulkanVertex>& v) {
    auto& g = *p;
    g.activate();
    uint32_t id;
    if (g.freeGeometry.empty()) {
        id = uint32_t(g.geometry.size());
        g.geometry.emplace_back();
    } else {
        id = g.freeGeometry.back();
        g.freeGeometry.pop_back();
    }
    updateGeometry(id, v);
    return id;
}
void OpenGLRenderer::updateGeometry(uint32_t id, const std::vector<VulkanVertex>& v) {
    auto& g = *p;
    g.activate();
    auto& mesh = g.geometry.at(id);
    mesh.vertices = v;
    ++mesh.revision;
    mesh.describe(mesh.vertices);
    g.allocate(mesh, uint32_t(v.size()));
    g.BindBuffer(GL_ARRAY_BUFFER, mesh.buffer);
    if (!v.empty())
        g.BufferSubData(GL_ARRAY_BUFFER, size_t(mesh.base) * sizeof(VulkanVertex),
                        v.size() * sizeof(VulkanVertex), v.data());
}
void OpenGLRenderer::destroyGeometry(uint32_t id) {
    auto& g = *p;
    if (id && id < g.geometry.size() && g.geometry[id].buffer) {
        g.activate();
        for (auto it = g.baked.begin(); it != g.baked.end();) {
            if (it->first.first == id) {
                const auto& range = it->second.storage;
                g.freeRanges.push_back({range.buffer, range.base, range.capacity});
                it = g.baked.erase(it);
            } else
                ++it;
        }
        for (auto it = g.models.begin(); it != g.models.end();) {
            if (it->first.first == id) {
                g.destroyBuffer(it->second.buffer);
                it = g.models.erase(it);
            } else
                ++it;
        }
        const auto& mesh = g.geometry[id];
        g.freeRanges.push_back({mesh.buffer, mesh.base, mesh.capacity});
        g.geometry[id] = Impl::Geometry{};
        g.freeGeometry.push_back(id);
    }
}
void OpenGLRenderer::retireGeometry(uint32_t id) {
    p->retired.push_back(id);
}
void OpenGLRenderer::releaseRetiredGeometry() {
    for (auto id : p->retired)
        destroyGeometry(id);
    p->retired.clear();
}
void OpenGLRenderer::setBackgroundColor(uint32_t rgb) {
    p->background = rgb;
}
void OpenGLRenderer::render(const std::vector<VulkanVertex>& vertices,
                            const std::vector<VulkanBatch>& batches) {
    auto& g = *p;
    g.activate();
    g.presented = false;
    static CpuProfile<3> timing("opengl", {"upload", "prepare", "draw"});
    timing.begin();
    g.UseProgram(g.program);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(((g.background >> 16) & 255) / 255.f, ((g.background >> 8) & 255) / 255.f,
                 (g.background & 255) / 255.f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    float px = g.width / g.logicalWidth, py = g.height / g.logicalHeight;
    const auto streamSlot = g.streamFrame++ % g.streams.size();
    auto& streams = g.streams[streamSlot];
    auto& capacities = g.streamCapacities[streamSlot];
    g.stream = streams[0];
    g.transformed = streams[1];
    g.modelStream = streams[2];
    g.indexStream = streams[3];
    g.dynamicGeometry.describe(vertices);
    g.uploadStream(GL_ARRAY_BUFFER, g.stream, vertices.size() * sizeof(VulkanVertex),
                   vertices.data(), capacities[0]);
    timing.mark(0);
    // One streaming upload per frame for deformed/lit models and legacy UI.
    // Orphaning the buffer lets GL2 drivers retain storage used by queued draws.
    ++g.frame;
    for (auto it = g.models.begin(); it != g.models.end();) {
        if (it->second.frame + 120 < g.frame) {
            g.destroyBuffer(it->second.buffer);
            it = g.models.erase(it);
        } else
            ++it;
    }
    g.scratch.clear();
    g.modelStreamVertices.clear();
    g.prepared.resize(batches.size());
    for (size_t j = 0; j < batches.size(); ++j) {
        const auto& b = batches[j];
        auto& draw = g.prepared[j];
        draw = {};
        if (!b.count)
            continue;
        const auto& mesh = b.geometry ? g.geometry.at(b.geometry) : g.dynamicGeometry;
        const auto& data = b.geometry ? mesh.vertices : vertices;
        if (b.first > data.size() || b.count > data.size() - b.first)
            throw std::runtime_error("OpenGL draw outside geometry");
        draw.canvasShader = b.model && b.model->values[27] == 5;
        draw.raw = draw.canvasShader || mesh.complex[b.first + b.count] == mesh.complex[b.first];
        draw.atlas = !draw.canvasShader && mesh.atlas[b.first + b.count] != mesh.atlas[b.first];
        draw.first = b.first + (b.geometry ? mesh.base : 0);
        if (!draw.raw && b.model && b.model->values[27] != 5 &&
            (!b.model->lights || b.model->lights->size() <= 16) &&
            (g.gpuModels || (b.geometry && Impl::staticWorld(*b.model)))) {
            draw.modelShader = true;
            if (b.geometry && Impl::staticWorld(*b.model)) {
                const auto& baked = g.bakedBuffer(b.geometry, *b.model);
                draw.modelBuffer = baked.buffer;
                draw.first = baked.base + b.first;
                draw.modelShader = false;
            } else if (b.geometry && (b.model->retainVertices || b.model->values[27] == 4)) {
                draw.modelBuffer = g.modelBuffer(b.geometry, *b.model);
                draw.first = b.first;
            } else {
                draw.modelBuffer = g.modelStream;
                draw.first = uint32_t(g.modelStreamVertices.size());
                for (unsigned i = 0; i < b.count; ++i) {
                    ModelVertex vertex{};
                    vertex.vertex = data[b.first + i];
                    if (vertex.vertex.rhw < 0) {
                        const size_t index = size_t(-vertex.vertex.rhw - 1);
                        if (!b.model->vertices || index >= b.model->vertices->size())
                            throw std::runtime_error("OpenGL streamed attribute " + std::to_string(index) + "/" + std::to_string(b.model->vertices ? b.model->vertices->size() : 0) + " geometry " + std::to_string(b.geometry));
                        vertex.attributes = (*b.model->vertices)[index];
                    }
                    g.modelStreamVertices.push_back(vertex);
                }
            }
            draw.raw = true;
        }
        if (draw.raw)
            continue;
        draw.first = uint32_t(g.scratch.size());
        draw.atlas = false;
        for (unsigned i = 0; i < b.count; ++i) {
            auto vertex = transform(data[b.first + i], b, g.logicalWidth, g.logicalHeight);
            draw.atlas |= vertex.atlas[2] > vertex.atlas[0] && vertex.atlas[3] > vertex.atlas[1];
            g.scratch.push_back(vertex);
        }
    }
    g.uploadStream(GL_ARRAY_BUFFER, g.modelStream, g.modelStreamVertices.size() * sizeof(ModelVertex),
                   g.modelStreamVertices.data(), capacities[2]);
    g.uploadStream(GL_ARRAY_BUFFER, g.transformed, g.scratch.size() * sizeof(Vertex),
                   g.scratch.data(), capacities[1]);
    // Index buckets turn disjoint small ranges into one actual draw,
    // rather than one driver draw per range inside MultiDrawArrays. Never reorder.
    auto bufferFor = [&](size_t i) {
        const auto& d = g.prepared[i]; const auto& b = batches[i];
        return d.modelBuffer ? d.modelBuffer : d.raw ?
            (b.geometry ? g.geometry[b.geometry].buffer : g.stream) : g.transformed;
    };
    auto compatible = [&](size_t a, size_t c) {
        const auto& b = batches[a]; const auto& next = batches[c];
        const auto& d = g.prepared[a]; const auto& nd = g.prepared[c];
        return next.count && !next.clear && d.modelShader == nd.modelShader &&
            d.canvasShader == nd.canvasShader &&
            (!(d.modelShader || d.canvasShader) || next.model == b.model) &&
            nd.raw == d.raw && nd.atlas == d.atlas && next.texture == b.texture && next.wrap == b.wrap &&
            next.blend == b.blend && next.cull == b.cull && next.depthTest == b.depthTest &&
            next.depthWrite == b.depthWrite && next.alphaRef == b.alphaRef &&
            next.alphaModulate == b.alphaModulate && (!d.raw || next.camera == b.camera) &&
            !memcmp(next.viewport,b.viewport,sizeof(b.viewport)) &&
            !memcmp(next.scissor,b.scissor,sizeof(b.scissor)) &&
            !memcmp(next.clipCorner,b.clipCorner,sizeof(b.clipCorner)) && bufferFor(a) == bufferFor(c);
    };
    g.streamIndices.clear();
    for (size_t first = 0; first < batches.size();) {
        auto& draw = g.prepared[first];
        size_t end = first + 1;
        bool contiguous = true;
        uint32_t count = batches[first].count;
        if (count) while (end < batches.size() && compatible(first, end)) {
            contiguous &= g.prepared[end - 1].first + batches[end - 1].count == g.prepared[end].first;
            count += batches[end++].count;
        }
        draw.end = uint32_t(end);
        draw.totalCount = count;
        if (!contiguous) {
            draw.indexFirst = uint32_t(g.streamIndices.size());
            draw.indexCount = count;
            for (size_t part = first; part < end; ++part)
                for (uint32_t v = 0; v < batches[part].count; ++v)
                    g.streamIndices.push_back(g.prepared[part].first + v);
        }
        first = end;
    }
    if (!g.streamIndices.empty()) {
        g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.indexStream);
        g.BufferData(GL_ELEMENT_ARRAY_BUFFER, g.streamIndices.size() * sizeof(uint32_t),
                     g.streamIndices.data(), GL_STREAM_DRAW);
    }
    timing.mark(1);
    GLuint boundBuffer = ~0u, boundTexture = ~0u, boundSampler = ~0u;
    int vertexLayout = -1;
    const VulkanModelParams* lastModel = nullptr;
    const VulkanModelParams* lastCanvas = nullptr;
    bool lastCanvasTextured = false;
    const void* lastLights = nullptr;
    int lastLightCount = -1;
    const VulkanCamera* lastCamera = nullptr;
    int lastRaw = -1;
    VulkanBatch previous{};
    bool firstState = true;
    for (size_t batchIndex = 0; batchIndex < batches.size(); ++batchIndex) {
        const auto& b = batches[batchIndex];
        int left = 0, top = 0, right = int(g.width), bottom = int(g.height);
        if (b.scissor[2] > b.scissor[0] && b.scissor[3] > b.scissor[1]) {
            left = std::max(0, int(std::floor(b.scissor[0] * px)));
            top = std::max(0, int(std::floor(b.scissor[1] * py)));
            right = std::min(right, int(std::ceil(b.scissor[2] * px)));
            bottom = std::min(bottom, int(std::ceil(b.scissor[3] * py)));
        }
        if (right <= left || bottom <= top) {
            batchIndex = g.prepared[batchIndex].end - 1;
            continue;
        }
        if (firstState || memcmp(previous.scissor, b.scissor, sizeof(b.scissor)))
            glScissor(left, g.height - bottom, right - left, bottom - top);
        if (b.clear & VulkanClearRegion) {
            glDepthMask(GL_TRUE);
            glClearColor(((b.clear >> 16) & 255) / 255.f, ((b.clear >> 8) & 255) / 255.f,
                         (b.clear & 255) / 255.f, 1);
            GLbitfield mask =
                GL_DEPTH_BUFFER_BIT | ((b.clear & VulkanClearDepthOnly) ? 0 : GL_COLOR_BUFFER_BIT);
            if (b.clipCorner[0] > 0 && b.clipCorner[1] > 0) {
                for (int y = top; y < bottom; ++y) {
                    float edge = std::min(y + .5f - b.scissor[1] * py, b.scissor[3] * py - y - .5f);
                    float cut = std::max(0.f, 1 - edge / (b.clipCorner[1] * py)) * b.clipCorner[0] * px;
                    int x0 = std::max(left, int(std::ceil(b.scissor[0] * px + cut - .5f))),
                        x1 = std::min(right, int(std::floor(b.scissor[2] * px - cut - .5f)) + 1);
                    if (x1 > x0) {
                        glScissor(x0, g.height - y - 1, x1 - x0, 1);
                        glClear(mask);
                    }
                }
                glScissor(left, g.height - bottom, right - left, bottom - top);
            } else
                glClear(mask);
        }
        if (!b.count) {
            if (b.clear & VulkanClearRegion)
                firstState = true;
            continue;
        }
        if (firstState || memcmp(previous.viewport, b.viewport, sizeof(b.viewport))) {
            if (b.viewport[2] > 0)
                glViewport(int(b.viewport[0] * g.width), int((1 - b.viewport[1] - b.viewport[3]) * g.height),
                           int(b.viewport[2] * g.width), int(b.viewport[3] * g.height));
            else
                glViewport(0, 0, g.width, g.height);
        }
        if (firstState || previous.depthTest != b.depthTest)
            b.depthTest ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        if (firstState || previous.depthWrite != b.depthWrite || (b.clear & VulkanClearRegion))
            glDepthMask(b.depthWrite ? GL_TRUE : GL_FALSE);
        // Fixed-point GL2 depth needs a small raster offset for coplanar
        // overlays (road arrows, reflections and projected shadows).
        if (firstState || (previous.depthTest && !previous.depthWrite) != (b.depthTest && !b.depthWrite)) {
            if (b.depthTest && !b.depthWrite) {
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(0, 2);
            } else
                glDisable(GL_POLYGON_OFFSET_FILL);
        }
        if (firstState || previous.blend != b.blend) {
            if (b.blend) {
                glEnable(GL_BLEND);
                glBlendFunc(b.blend == 3   ? GL_ZERO
                            : b.blend == 2 ? GL_ONE
                                           : GL_SRC_ALPHA,
                            b.blend == 3   ? GL_ONE_MINUS_SRC_COLOR
                            : b.blend == 2 ? GL_ONE
                                           : GL_ONE_MINUS_SRC_ALPHA);
            } else
                glDisable(GL_BLEND);
        }
        if (firstState || previous.cull != b.cull) {
            if (b.cull) {
                glEnable(GL_CULL_FACE);
                glCullFace(b.cull == 1 ? GL_BACK : GL_FRONT);
            } else
                glDisable(GL_CULL_FACE);
        }
        const auto& mesh = b.geometry ? g.geometry.at(b.geometry) : g.dynamicGeometry;
        const auto& prepared = g.prepared[batchIndex];
        const bool raw = prepared.raw, atlas = prepared.atlas;
        if (raw && b.camera != lastCamera) {
            if (b.camera)
                g.Uniform4fv(g.camera, 5, b.camera->values);
            lastCamera = b.camera;
        }
        auto& t = g.textures.at(b.texture);
        if (boundTexture != t.id) {
            glBindTexture(GL_TEXTURE_2D, t.id);
            boundTexture = t.id;
        }
        // GL2 lacks explicit fragment texture LOD. Atlas faces use bilinear
        // level zero to avoid bleeding between adjacent glyph/skin regions.
        GLint minFilter = t.dynamic || atlas ? GL_LINEAR
                          : g.trilinear      ? GL_LINEAR_MIPMAP_LINEAR
                                             : GL_LINEAR_MIPMAP_NEAREST;
        GLint wrap = b.wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        float anisotropy = atlas ? 1 : g.anisotropy;
        if (g.BindSampler) {
            GLuint sampler = g.sampler(minFilter, wrap, anisotropy);
            if (boundSampler != sampler) {
                g.BindSampler(0, sampler);
                boundSampler = sampler;
            }
        } else {
            if (t.minFilter != minFilter) {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
                t.minFilter = minFilter;
            }
            if (t.wrap != wrap) {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
                t.wrap = wrap;
            }
            if (g.anisotropyLimit > 1 && t.anisotropy != anisotropy) {
                glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
                t.anisotropy = anisotropy;
            }
        }
        if (firstState || previous.alphaRef != b.alphaRef || previous.alphaModulate != b.alphaModulate)
            g.Uniform2f(g.alpha, b.alphaRef, float(b.alphaModulate));
        if (firstState || previous.texture != b.texture)
            g.Uniform2f(g.texel, 1.f / t.storageWidth, 1.f / t.storageHeight);
        if (firstState || memcmp(previous.scissor, b.scissor, sizeof(b.scissor)))
            g.Uniform4f(g.rect, b.scissor[0] * px, g.height - b.scissor[3] * py, b.scissor[2] * px,
                        g.height - b.scissor[1] * py);
        if (firstState || memcmp(previous.clipCorner, b.clipCorner, sizeof(b.clipCorner)))
            g.Uniform2f(g.corner, b.clipCorner[0] * px, b.clipCorner[1] * py);
        const int mode = prepared.canvasShader ? 3 : prepared.modelShader ? 2 : int(raw);
        if (prepared.canvasShader && (lastCanvas != b.model || lastCanvasTextured != (b.texture != 0))) {
            float values[8];
            std::copy_n(b.model->values, 8, values);
            if (!b.texture) values[0] = values[1] = 0;
            g.Uniform4fv(g.canvas, 2, values);
            lastCanvas = b.model;
            lastCanvasTextured = b.texture != 0;
        }
        const int lightCount = prepared.modelShader && b.model->lights ? int(b.model->lights->size()) : 0;
        if (mode == 2) {
            if (lastModel != b.model) {
                g.Uniform4fv(g.model, 12, b.model->values);
                lastModel = b.model;
            }
            if (lightCount && lastLights != b.model->lights.get()) {
                g.Uniform4fv(g.lights, lightCount * 6, b.model->lights->front().data());
                lastLights = b.model->lights.get();
            }
        }
        if (lastRaw != mode || lastLightCount != lightCount) {
            g.Uniform4f(g.projection, g.logicalWidth, g.logicalHeight, float(mode), float(lightCount));
            lastRaw = mode;
            lastLightCount = lightCount;
        }
        GLuint buffer = prepared.modelBuffer ? prepared.modelBuffer
                        : raw                ? (b.geometry ? mesh.buffer : g.stream)
                                             : g.transformed;
        const int layout = prepared.modelShader ? 2 : raw ? 1 : 0;
        bool pointers = buffer != boundBuffer || vertexLayout != layout;
        if (pointers && g.BindVertexArray) {
            auto& vao = g.vertexArrays[std::make_pair(buffer, layout)];
            const bool created = !vao;
            if (created) g.GenVertexArrays(1, &vao);
            g.BindVertexArray(vao);
            if (created) {
                g.BindBuffer(GL_ARRAY_BUFFER, buffer);
                for (unsigned i = 0; i < 5; ++i) g.EnableVertexAttribArray(i);
            } else {
                pointers = false;
                vertexLayout = layout;
            }
        } else if (pointers) {
            g.BindBuffer(GL_ARRAY_BUFFER, buffer);
        }
        boundBuffer = buffer;
        if (pointers) {
            if (mode != 2) {
                g.DisableVertexAttribArray(5);
                g.DisableVertexAttribArray(6);
            }
            vertexLayout = layout;
            if (mode == 2) {
                g.EnableVertexAttribArray(5);
                g.EnableVertexAttribArray(6);
                g.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                      (void*)offsetof(VulkanVertex, x));
                g.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ModelVertex),
                                      (void*)offsetof(VulkanVertex, rgba));
                g.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                      (void*)offsetof(VulkanVertex, u));
                g.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ModelVertex),
                                      (void*)offsetof(VulkanVertex, fog));
                g.VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                      (void*)offsetof(VulkanVertex, atlas));
                g.VertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                      (void*)offsetof(ModelVertex, attributes));
                g.VertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex),
                                      (void*)(offsetof(ModelVertex, attributes) + 16));
            } else if (raw) {
                g.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(VulkanVertex),
                                      (void*)offsetof(VulkanVertex, x));
                g.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(VulkanVertex),
                                      (void*)offsetof(VulkanVertex, rgba));
                g.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(VulkanVertex),
                                      (void*)offsetof(VulkanVertex, u));
                g.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(VulkanVertex),
                                      (void*)offsetof(VulkanVertex, fog));
                g.VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(VulkanVertex),
                                      (void*)offsetof(VulkanVertex, atlas));
            } else {
                g.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                      (void*)offsetof(Vertex, clip));
                g.VertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                      (void*)offsetof(Vertex, color));
                g.VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
                g.VertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, fog));
                g.VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                      (void*)offsetof(Vertex, atlas));
            }
        }
        if (prepared.indexCount) {
            // Element bindings belong to the VAO, including reused VAOs from prior frames.
            g.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.indexStream);
            glDrawElements(GL_TRIANGLES, prepared.indexCount, GL_UNSIGNED_INT,
                           reinterpret_cast<void*>(size_t(prepared.indexFirst) * sizeof(uint32_t)));
        } else {
            glDrawArrays(GL_TRIANGLES, prepared.first, prepared.totalCount);
        }
        batchIndex = prepared.end - 1;
        previous = b;
        firstState = false;
    }
    GLenum error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error("OpenGL rendering error " + std::to_string(error));
    timing.mark(2);
    timing.end();
}
bool OpenGLRenderer::present() {
    p->activate();
    if (IsIconic(p->window))
        return false;
    if (!SwapBuffers(p->dc))
        throw std::runtime_error("OpenGL presentation failed");
    p->presented = true;
    return true;
}
std::vector<uint8_t> OpenGLRenderer::readback() {
    auto& g = *p;
    g.activate();
    std::vector<uint8_t> data(size_t(g.width) * g.height * 4);
    glReadBuffer(g.presented ? GL_FRONT : GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, g.width, g.height, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    size_t stride = size_t(g.width) * 4;
    for (unsigned y = 0; y < g.height / 2; ++y)
        for (size_t x = 0; x < stride; ++x)
            std::swap(data[y * stride + x], data[(g.height - 1 - y) * stride + x]);
    return data;
}
} // namespace fr
