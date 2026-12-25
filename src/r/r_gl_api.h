#ifndef WIPE_R_GL_API_H
#define WIPE_R_GL_API_H

#include "r_gl.h"
#ifndef SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#endif
#include <SDL3/SDL_opengles2.h>
#include <SDL3/SDL_egl.h>

#define R_GL_FUNCTIONS(X) \
    X(FrontFace, FRONTFACE) X(CullFace, CULLFACE) \
    X(ActiveTexture, ACTIVETEXTURE) X(BindTexture, BINDTEXTURE) X(GenTextures, GENTEXTURES) \
    X(DeleteTextures, DELETETEXTURES) X(TexImage2D, TEXIMAGE2D) X(TexSubImage2D, TEXSUBIMAGE2D) \
    X(CopyTexImage2D, COPYTEXIMAGE2D) X(CopyTexSubImage2D, COPYTEXSUBIMAGE2D) \
    X(TexParameteri, TEXPARAMETERI) X(PixelStorei, PIXELSTOREI) X(GetError, GETERROR) \
    X(GetString, GETSTRING) X(GetIntegerv, GETINTEGERV) X(Finish, FINISH) X(ReadPixels, READPIXELS) \
    X(Flush, FLUSH) \
    X(GenBuffers, GENBUFFERS) X(DeleteBuffers, DELETEBUFFERS) X(BindBuffer, BINDBUFFER) \
    X(BufferData, BUFFERDATA) X(BufferSubData, BUFFERSUBDATA) X(DrawArrays, DRAWARRAYS) \
    X(DrawElements, DRAWELEMENTS) \
    X(VertexAttribPointer, VERTEXATTRIBPOINTER) X(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY) \
    X(VertexAttrib4f, VERTEXATTRIB4F) \
    X(DisableVertexAttribArray, DISABLEVERTEXATTRIBARRAY) X(BindAttribLocation, BINDATTRIBLOCATION) \
    X(GetUniformLocation, GETUNIFORMLOCATION) X(Uniform1i, UNIFORM1I) X(Uniform1f, UNIFORM1F) \
    X(Uniform2f, UNIFORM2F) X(Uniform3f, UNIFORM3F) X(Uniform4f, UNIFORM4F) X(Uniform4fv, UNIFORM4FV) \
    X(CreateShader, CREATESHADER) X(ShaderSource, SHADERSOURCE) X(CompileShader, COMPILESHADER) \
    X(GetShaderiv, GETSHADERIV) X(GetShaderInfoLog, GETSHADERINFOLOG) X(DeleteShader, DELETESHADER) \
    X(CreateProgram, CREATEPROGRAM) X(AttachShader, ATTACHSHADER) X(LinkProgram, LINKPROGRAM) \
    X(GetProgramiv, GETPROGRAMIV) X(GetProgramInfoLog, GETPROGRAMINFOLOG) \
    X(UseProgram, USEPROGRAM) X(DeleteProgram, DELETEPROGRAM) X(Enable, ENABLE) X(Disable, DISABLE) \
    X(BlendColor, BLENDCOLOR) X(BlendFunc, BLENDFUNC) X(BlendEquation, BLENDEQUATION) \
    X(BlendFuncSeparate, BLENDFUNCSEPARATE) X(DepthFunc, DEPTHFUNC) X(DepthMask, DEPTHMASK) \
    X(Scissor, SCISSOR) X(Viewport, VIEWPORT) X(ClearColor, CLEARCOLOR) X(Clear, CLEAR)

#define R_GL_FRAMEBUFFERS(X) \
    X(GenFramebuffers, GENFRAMEBUFFERS) X(DeleteFramebuffers, DELETEFRAMEBUFFERS) \
    X(BindFramebuffer, BINDFRAMEBUFFER) X(FramebufferTexture2D, FRAMEBUFFERTEXTURE2D) \
    X(GenRenderbuffers, GENRENDERBUFFERS) X(DeleteRenderbuffers, DELETERENDERBUFFERS) \
    X(BindRenderbuffer, BINDRENDERBUFFER) X(RenderbufferStorage, RENDERBUFFERSTORAGE) \
    X(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER) X(CheckFramebufferStatus, CHECKFRAMEBUFFERSTATUS)

typedef struct RGLAtlas RGLAtlas;
typedef struct RGLTrack RGLTrack;
typedef struct RGLModels RGLModels;
typedef struct {
    unsigned count;
    bool cull;
} RGLModelRun;
enum { RGL_POSITION, RGL_UV, RGL_COLOR, RGL_PAGE, RGL_FLAGS, RGL_ATTRIBUTES };
typedef struct {
    float xyz[3], uv[2];
    uint8_t color[4];
    uint16_t page[4];
    uint8_t flags[4];
} RGLPacked;

typedef struct RGLShaders RGLShaders;
struct RGL {
#define R_GL_FIELD(name, upper) PFNGL##upper##PROC name;
    R_GL_FUNCTIONS(R_GL_FIELD)
    R_GL_FRAMEBUFFERS(R_GL_FIELD)
#undef R_GL_FIELD
    bool es;
    PFNGLDEPTHRANGEFPROC DepthRangef;
    void (GL_APIENTRYP discard)(GLenum, GLsizei, const GLenum *);
    void (GL_APIENTRYP DepthRange)(double, double);
    int w, h;
    GLuint previous;
    int screen_display[4];
    RGLShaders *shaders;
    RGLAtlas *atlas;
    RGLTrack *track;
    RGLModels *models;
    unsigned model_uploads;
    EGLDisplay egl;
    PFNEGLCREATESYNCKHRPROC create_sync;
    PFNEGLWAITSYNCKHRPROC wait_sync;
    PFNEGLCLIENTWAITSYNCKHRPROC client_wait;
    EGLSyncKHR submitted;
    PFNEGLDESTROYSYNCKHRPROC destroy_sync;
    void *(GL_APIENTRYP fence)(GLenum, GLbitfield);
    void (GL_APIENTRYP wait)(void *, GLbitfield, uint64_t);
    void (GL_APIENTRYP delete_sync)(void *);

    SDL_Renderer *renderer;
    SDL_Window *window;
    SDL_GLContext context, original;
    SDL_Texture *shown;
    RWorld *world;
    GLuint output, framebuffer, raster, depth, resolve;
    SDL_Surface *video;
    int width, height, factor, previous_w, previous_h;
    uint32_t generation, serial;
    uint64_t resource_epoch;
    int16_t display[4];
};

/* Adds the platform's GLSL version directive before both sources. */
GLuint r_gl_program(RGL *gl, const char *vert, const char *frag);
void r_gl_depth_range(RGL *gl, float low, float high);
bool r_gl_shaders_create(RGL *gl);
void r_gl_shaders_destroy(RGL *gl);
bool r_gl_begin(RGL *gl, const DecodedScene *scene);
bool r_gl_end(RGL *gl);
void r_gl_atlas_begin(RGL *gl, const DecodedScene *scene);
bool r_gl_atlas_page(RGL *gl, uint32_t material, uint16_t page[4]);
bool r_gl_atlas_tile(RGL *gl, const SceneTextureTile *tile, uint16_t page[4]);
bool r_gl_opaque_bank(RGL *gl, const DecodedScene *scene, unsigned bank);
void r_gl_atlas_destroy(RGL *gl);
/* A NULL context packs raw page addresses without reserving atlas slots. */
bool r_gl_pack_material(RGL *gl, RGLPacked *v, uint32_t material);
void r_gl_resident(RGL *gl, GLuint buffer, unsigned first, unsigned count,
                   const RTrackCamera *camera, bool cull, bool native, const uint8_t *tint);
void r_gl_track_release(RGL *gl);
void r_gl_model_draw(RGL *gl, GLuint vertices, GLuint indices, const RGLModelRun *runs,
                     unsigned first, unsigned count, const ModelPose *pose, const RModelCamera *camera,
                     const RContacts *contacts);
void r_gl_models_release(RGL *gl);

#endif
