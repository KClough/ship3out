/* SDL owns the window context and the final static texture. A second context
 * shares its texture objects, but never touches the renderer's cached state. */
#include "r_gl_api.h"
#include "../shot_png.h"

/* Cross-context GPU waits are optional on both GL 2.1 and ES 2.0.
 * VC4 has EGL fences even though its ES context has no GL sync objects. */
static void load_sync(RGL *gl)
{
    if (SDL_GL_ExtensionSupported("GL_ARB_sync") ||
        (gl->es && SDL_strncmp((const char *)gl->GetString(GL_VERSION), "OpenGL ES 3.", 12) == 0)) {
        gl->wait = (void (GL_APIENTRYP)(void *, GLbitfield, uint64_t))SDL_GL_GetProcAddress("glWaitSync");
        gl->delete_sync = (void (GL_APIENTRYP)(void *))SDL_GL_GetProcAddress("glDeleteSync");
        if (gl->wait && gl->delete_sync)
            gl->fence = (void *(GL_APIENTRYP)(GLenum, GLbitfield))SDL_GL_GetProcAddress("glFenceSync");
        if (gl->fence) return;
    }
    if (!gl->es) return;
    gl->egl = SDL_EGL_GetCurrentDisplay();
    if (!gl->egl) return;
    PFNEGLQUERYSTRINGPROC query = (PFNEGLQUERYSTRINGPROC)SDL_EGL_GetProcAddress("eglQueryString");
    const char *extensions = query ? query(gl->egl, EGL_EXTENSIONS) : NULL;
    if (!extensions || !SDL_strstr(extensions, "EGL_KHR_fence_sync") ||
        !SDL_strstr(extensions, "EGL_KHR_wait_sync")) return;
    gl->wait_sync = (PFNEGLWAITSYNCKHRPROC)SDL_EGL_GetProcAddress("eglWaitSyncKHR");
    gl->client_wait = (PFNEGLCLIENTWAITSYNCKHRPROC)SDL_EGL_GetProcAddress("eglClientWaitSyncKHR");
    gl->destroy_sync = (PFNEGLDESTROYSYNCKHRPROC)SDL_EGL_GetProcAddress("eglDestroySyncKHR");
    if (gl->wait_sync && gl->destroy_sync)
        gl->create_sync = (PFNEGLCREATESYNCKHRPROC)SDL_EGL_GetProcAddress("eglCreateSyncKHR");
}

static bool load_gl(RGL *gl)
{
#define LOAD(name, upper) gl->name = (PFNGL##upper##PROC)SDL_GL_GetProcAddress("gl" #name);
    R_GL_FUNCTIONS(LOAD)
    R_GL_FRAMEBUFFERS(LOAD)
#undef LOAD
    if (!gl->es && !SDL_GL_ExtensionSupported("GL_ARB_framebuffer_object") &&
        SDL_GL_ExtensionSupported("GL_EXT_framebuffer_object")) {
#define LOAD_EXT(name, upper) gl->name = (PFNGL##upper##PROC)SDL_GL_GetProcAddress("gl" #name "EXT");
        R_GL_FRAMEBUFFERS(LOAD_EXT)
#undef LOAD_EXT
    }
#define REQUIRE(name, upper) if (!gl->name) return SDL_SetError("Missing GL entry point gl" #name);
    R_GL_FUNCTIONS(REQUIRE)
    R_GL_FRAMEBUFFERS(REQUIRE)
#undef REQUIRE
    if (gl->es) {
        PFNGLCLEARDEPTHFPROC clear_depth = (PFNGLCLEARDEPTHFPROC)SDL_GL_GetProcAddress("glClearDepthf");
        if (!clear_depth) return false;
        gl->DepthRangef = (PFNGLDEPTHRANGEFPROC)SDL_GL_GetProcAddress("glDepthRangef");
        if (!gl->DepthRangef) return false;
        clear_depth(0);
    } else {
        typedef void (GL_APIENTRYP ClearDepth)(double);
        ClearDepth clear_depth = (ClearDepth)SDL_GL_GetProcAddress("glClearDepth");
        if (!clear_depth) return false;
        gl->DepthRange = (void (GL_APIENTRYP)(double, double))SDL_GL_GetProcAddress("glDepthRange");
        if (!gl->DepthRange) return false;
        clear_depth(0);
    }
    if (gl->es && SDL_GL_ExtensionSupported("GL_EXT_discard_framebuffer"))
        gl->discard = (void (GL_APIENTRYP)(GLenum, GLsizei, const GLenum *))SDL_GL_GetProcAddress("glDiscardFramebufferEXT");
    else if (SDL_GL_ExtensionSupported("GL_ARB_invalidate_subdata") ||
             (gl->es && !SDL_strncmp((const char *)gl->GetString(GL_VERSION), "OpenGL ES 3.", 12)))
        gl->discard = (void (GL_APIENTRYP)(GLenum, GLsizei, const GLenum *))SDL_GL_GetProcAddress("glInvalidateFramebuffer");
    load_sync(gl);
    SDL_Log("R GL renderer: %s; version: %s; %s reader sync: %s; discard depth: %s", (const char *)gl->GetString(GL_RENDERER),
            (const char *)gl->GetString(GL_VERSION), SDL_GetCurrentVideoDriver(),
            gl->fence ? "GL" : gl->create_sync ? "EGL" : "finish", gl->discard ? "yes" : "no");
    return true;
}

void r_gl_depth_range(RGL *gl, float low, float high)
{
    if (gl->es) gl->DepthRangef(low, high);
    else gl->DepthRange(low, high);
}

static GLuint compile(RGL *gl, GLenum stage, const char *source)
{
    GLuint shader = gl->CreateShader(stage);
    const char *parts[] = { gl->es ? "#version 100\n" : "#version 120\n", source };
    gl->ShaderSource(shader, 2, parts, NULL);
    gl->CompileShader(shader);
    GLint ok = 0;
    gl->GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char message[2048] = { 0 };
    gl->GetShaderInfoLog(shader, sizeof message, NULL, message);
    SDL_SetError("R GL %s shader: %s", stage == GL_VERTEX_SHADER ? "vertex" : "fragment", message);
    gl->DeleteShader(shader);
    return 0;
}

GLuint r_gl_program(RGL *gl, const char *vert, const char *frag)
{
    GLuint vs = compile(gl, GL_VERTEX_SHADER, vert);
    if (!vs) return 0;
    GLuint fs = compile(gl, GL_FRAGMENT_SHADER, frag);
    if (!fs) {
        gl->DeleteShader(vs);
        return 0;
    }
    GLuint program = gl->CreateProgram();
    gl->AttachShader(program, vs);
    gl->AttachShader(program, fs);
    gl->DeleteShader(vs);
    gl->DeleteShader(fs);
    /* One vertex layout across all material programs. */
    gl->BindAttribLocation(program, RGL_POSITION, "position");
    gl->BindAttribLocation(program, RGL_UV, "texcoord");
    gl->BindAttribLocation(program, RGL_COLOR, "color");
    gl->BindAttribLocation(program, RGL_PAGE, "page");
    gl->BindAttribLocation(program, RGL_FLAGS, "material");
    gl->LinkProgram(program);
    GLint ok = 0;
    gl->GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok) return program;
    char message[2048] = { 0 };
    gl->GetProgramInfoLog(program, sizeof message, NULL, message);
    SDL_SetError("R GL link: %s", message);
    gl->DeleteProgram(program);
    return 0;
}

static bool check_gl(RGL *gl, const char *operation)
{
    GLenum error = gl->GetError();
    if (!error) return true;
    while (gl->GetError()) { }
    return SDL_SetError("R GL %s: error 0x%x", operation, error);
}

RGL *r_gl_create(SDL_Renderer *renderer, int *limit)
{
    RGL *gl = SDL_calloc(1, sizeof *gl);
    if (!gl) return NULL;
    gl->renderer = renderer;
    gl->window = SDL_GetRenderWindow(renderer);
    gl->es = SDL_strcmp(SDL_GetRendererName(renderer), "opengles2") == 0;
    if (!SDL_FlushRenderer(renderer)) goto failed;
    gl->original = SDL_GL_GetCurrentContext();
    if (!gl->original || SDL_GL_GetCurrentWindow() != gl->window) {
        SDL_SetError("R GL needs the window renderer context current");
        goto failed;
    }
    int share = 0;
    SDL_GL_GetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, &share);
    if (!SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1)) goto failed;
    gl->context = SDL_GL_CreateContext(gl->window);
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, share);
    if (!gl->context || !load_gl(gl)) goto failed;
    GLint texture, depth, viewport[2];
    gl->GetIntegerv(GL_MAX_TEXTURE_SIZE, &texture);
    gl->GetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &depth);
    gl->GetIntegerv(GL_MAX_VIEWPORT_DIMS, viewport);
    *limit = SDL_min(SDL_min(texture, depth), SDL_min(viewport[0], viewport[1]));
    gl->Disable(GL_DITHER);
    gl->GenFramebuffers(1, &gl->framebuffer);
    gl->BindFramebuffer(GL_FRAMEBUFFER, gl->framebuffer);
    gl->GenRenderbuffers(1, &gl->depth);
    gl->GenTextures(1, &gl->previous);
    gl->BindTexture(GL_TEXTURE_2D, gl->previous);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const Uint8 black[4] = { 0, 0, 0, 255 };
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
    gl->world = r_gl_world_create();
    if (!gl->world || !r_gl_shaders_create(gl) || !check_gl(gl, "setup")) goto failed;
    if (!SDL_GL_MakeCurrent(gl->window, gl->original)) goto failed;
    return gl;
failed:
    r_gl_destroy(gl);
    return NULL;
}

void r_gl_destroy(RGL *gl)
{
    if (!gl) return;
    if (gl->submitted) gl->destroy_sync(gl->egl, gl->submitted);
    if (gl->context) {
        if (SDL_GL_MakeCurrent(gl->window, gl->context) && gl->framebuffer) {
            r_gl_track_release(gl);
            r_gl_models_release(gl);
            r_gl_atlas_destroy(gl);
            r_gl_shaders_destroy(gl);
            if (gl->resolve) gl->DeleteProgram(gl->resolve);
            gl->DeleteFramebuffers(1, &gl->framebuffer);
            gl->DeleteRenderbuffers(1, &gl->depth);
            gl->DeleteTextures(1, &gl->raster);
            gl->DeleteTextures(1, &gl->previous);
        }
        SDL_GL_MakeCurrent(gl->window, gl->original);
        SDL_GL_DestroyContext(gl->context);
    }
    if (gl->shown) SDL_DestroyTexture(gl->shown);
    if (gl->video) SDL_DestroySurface(gl->video);
    if (gl->world) r_world_destroy(gl->world);
    SDL_free(gl);
}

static bool target(RGL *gl, int w, int h)
{
    if (gl->shown && w == gl->width && h == gl->height) return true;
    SDL_Texture *shown = SDL_CreateTexture(gl->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!shown) return false;
    SDL_PropertiesID properties = SDL_GetTextureProperties(shown);
    GLuint output = (GLuint)SDL_GetNumberProperty(properties, gl->es ? SDL_PROP_TEXTURE_OPENGLES2_TEXTURE_NUMBER :
                                                 SDL_PROP_TEXTURE_OPENGL_TEXTURE_NUMBER, 0);
    if (!output || !SDL_SetTextureBlendMode(shown, SDL_BLENDMODE_NONE) ||
        !SDL_SetTextureScaleMode(shown, SDL_SCALEMODE_NEAREST)) {
        SDL_DestroyTexture(shown);
        if (!output) SDL_SetError("SDL renderer has no native RGBA32 GL texture");
        return false;
    }
    if (gl->shown) SDL_DestroyTexture(gl->shown);
    gl->shown = shown;
    gl->output = output;
    gl->width = w;
    gl->height = h;
    gl->serial = 0;
    return true;
}

/* Let the CPU simulate while the previous picture finishes, but never
 * submit a second picture behind it. SDL's read still precedes reuse. */
static bool enter(RGL *gl)
{
    if (gl->submitted) {
        EGLint result = gl->client_wait(gl->egl, gl->submitted, 0, EGL_FOREVER_KHR);
        gl->destroy_sync(gl->egl, gl->submitted);
        gl->submitted = EGL_NO_SYNC_KHR;
        if (result != EGL_CONDITION_SATISFIED_KHR) return SDL_SetError("R GL: EGL completion wait failed");
    }
    if (!SDL_FlushRenderer(gl->renderer)) return false;
    const GLenum gpu_commands_complete = 0x9117; /* GL_SYNC_GPU_COMMANDS_COMPLETE */
    void *fence = gl->fence ? gl->fence(gpu_commands_complete, 0) : NULL;
    EGLSyncKHR sync = gl->create_sync ? gl->create_sync(gl->egl, EGL_SYNC_FENCE_KHR, NULL) : EGL_NO_SYNC_KHR;
    if (fence || sync) gl->Flush();
    else gl->Finish();
    bool ok = SDL_GL_MakeCurrent(gl->window, gl->context);
    if (fence) {
        if (ok) gl->wait(fence, 0, UINT64_MAX);
        gl->delete_sync(fence);
    } else if (sync) {
        if (ok && !gl->wait_sync(gl->egl, sync, 0)) {
            SDL_GL_MakeCurrent(gl->window, gl->original);
            ok = SDL_SetError("R GL: EGL reader wait failed");
        }
        gl->destroy_sync(gl->egl, sync);
    }
    return ok;
}

static bool leave(RGL *gl, bool ok)
{
    if (ok && gl->create_sync && gl->client_wait)
        gl->submitted = gl->create_sync(gl->egl, EGL_SYNC_FENCE_KHR, NULL);
    if (gl->submitted) gl->Flush();
    else gl->Finish();
    if (ok) ok = check_gl(gl, "frame");
    if (!SDL_GL_MakeCurrent(gl->window, gl->original)) return false;
    if (gl->submitted && !gl->wait_sync(gl->egl, gl->submitted, 0))
        return SDL_SetError("R GL: EGL producer wait failed");
    return ok;
}

static bool attach(RGL *gl, GLuint texture, GLuint depth)
{
    gl->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    gl->FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    GLenum status = gl->CheckFramebufferStatus(GL_FRAMEBUFFER);
    return status == GL_FRAMEBUFFER_COMPLETE || SDL_SetError("R GL framebuffer incomplete: 0x%x", status);
}

static bool prepare(RGL *gl, int w, int h, bool post)
{
    if (gl->w != w || gl->h != h) {
        gl->BindRenderbuffer(GL_RENDERBUFFER, gl->depth);
        if (!gl->es || SDL_GL_ExtensionSupported("GL_OES_depth24")) {
            gl->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24_OES, w, h);
            if (gl->GetError()) gl->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        } else {
            gl->RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        }
        if (!check_gl(gl, "depth allocation")) return false;
        gl->w = w;
        gl->h = h;
        gl->DeleteTextures(1, &gl->raster);
        gl->raster = 0;
    }
    if (post && !gl->raster) {
        gl->GenTextures(1, &gl->raster);
        gl->BindTexture(GL_TEXTURE_2D, gl->raster);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        if (!check_gl(gl, "raster allocation")) {
            gl->DeleteTextures(1, &gl->raster);
            gl->raster = 0;
            return false;
        }
    }
    return attach(gl, post ? gl->raster : gl->output, gl->depth);
}

/* ES 2.0 requires constant loop bounds. Specialize only when the box size
 * changes. Keep the integer colour reconstruction and dither of r_box.frag. */
static bool resolve(RGL *gl, int factor, ColourMode color)
{
    if (gl->factor != factor) {
        char source[2048];
        SDL_snprintf(source, sizeof source,
            "#ifdef GL_ES\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n#endif\n"
            "const int n=%d; uniform sampler2D raster; uniform vec2 stepUV; uniform int mode;\n"
            "void main(){vec2 p=floor(gl_FragCoord.xy);vec3 sum=vec3(0.0);\n"
            "for(int y=0;y<n;++y)for(int x=0;x<n;++x)"
            "sum+=texture2D(raster,(p*float(n)+vec2(float(x),float(y))+0.5)*stepUV).rgb;\n"
            "vec3 rgb=sum/float(n*n);if(mode!=2){float offset=0.0;if(mode==1){"
            "vec2 a=mod(p,2.0);vec2 b=mod(floor(p*0.5),2.0);"
            "offset=-4.0+4.0*abs(a.x-a.y)+2.0*a.y+abs(b.x-b.y);}"
            "vec3 code=floor(clamp(floor(rgb*255.0+0.5)+offset,0.0,255.0)/8.0);"
            "rgb=(code*8.0+floor(code/4.0))/255.0;}gl_FragColor=vec4(rgb,1.0);}", factor);
        GLuint program = r_gl_program(gl, "attribute vec2 position;void main(){gl_Position=vec4(position,0.0,1.0);}", source);
        if (!program) return false;
        if (gl->resolve) gl->DeleteProgram(gl->resolve);
        gl->resolve = program;
        gl->factor = factor;
    }
    if (!attach(gl, gl->output, 0)) return false;
    gl->Viewport(0, 0, gl->width, gl->height);
    gl->Disable(GL_DEPTH_TEST);
    gl->Disable(GL_CULL_FACE);
    gl->Disable(GL_BLEND);
    gl->Disable(GL_SCISSOR_TEST);
    gl->UseProgram(gl->resolve);
    gl->ActiveTexture(GL_TEXTURE0);
    gl->BindTexture(GL_TEXTURE_2D, gl->raster);
    gl->Uniform2f(gl->GetUniformLocation(gl->resolve, "stepUV"), 1.0f / gl->w, 1.0f / gl->h);
    gl->Uniform1i(gl->GetUniformLocation(gl->resolve, "mode"), color);
    static const GLfloat triangle[] = { -1, -1, 3, -1, -1, 3 };
    gl->BindBuffer(GL_ARRAY_BUFFER, 0);
    gl->EnableVertexAttribArray(RGL_POSITION);
    gl->VertexAttribPointer(RGL_POSITION, 2, GL_FLOAT, GL_FALSE, 0, triangle);
    gl->DrawArrays(GL_TRIANGLES, 0, 3);
    gl->DisableVertexAttribArray(RGL_POSITION);
    return true;
}

static bool capture(RGL *gl)
{
    if (!attach(gl, gl->output, 0)) return false;
    gl->BindTexture(GL_TEXTURE_2D, gl->previous);
    if (gl->previous_w != gl->width || gl->previous_h != gl->height) {
        gl->CopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 0, 0, gl->width, gl->height, 0);
        if (!check_gl(gl, "screen allocation")) return false;
        gl->previous_w = gl->width;
        gl->previous_h = gl->height;
    } else {
        gl->CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, gl->width, gl->height);
    }
    for (int i = 0; i < 4; ++i) gl->screen_display[i] = gl->display[i];
    gl->screen_display[1] &= 255;
    return true;
}

SDL_Texture *r_gl_draw(RGL *gl, const DecodedScene *scene, RSample sample, int w, int h, int factor, ColourMode color,
                       int width, int height, float horizontal, RProfiler *profile)
{
    /* Stage CPU geometry while the GPU finishes the previous picture. */
    const uint8_t *clear = r_gl_world_prepare(gl->world, scene, sample, w * factor, h * factor,
                                              width, height, horizontal, profile);
    if (!clear || !target(gl, w, h) || !enter(gl)) return NULL;
    const uint32_t generation = scene->field.head.flags & SCENE_FIELD_UI ? 0 : scene->field.generation;
    const bool post = factor > 1 || color != COLOUR_TRUE;
    bool ok = true;
    gl->ActiveTexture(GL_TEXTURE0);
    if (!generation || generation != gl->generation || scene->resource_epoch != gl->resource_epoch)
        gl->screen_display[2] = gl->screen_display[3] = 0;
    else if (scene->remastered.screen_faces && gl->serial && gl->serial != scene->field.serial)
        ok = capture(gl);
    if (ok) ok = prepare(gl, w * factor, h * factor, post);
    if (ok) {
        gl->Viewport(0, 0, gl->w, gl->h);
        gl->Disable(GL_SCISSOR_TEST);
        gl->DepthMask(GL_TRUE);
        gl->ClearColor(clear[0] / 255.0f, clear[1] / 255.0f, clear[2] / 255.0f, 1);
        gl->Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ok = r_gl_begin(gl, scene);
    }
    if (ok) {
        r_gl_world_draw(gl->world, gl, scene, gl->w, gl->h, width, height, profile);
        ok = r_gl_end(gl);
    }
    /* This picture's depth is dead before resolve switches attachments.
     * Colour is still needed by the display and by screen materials. */
    if (ok && gl->discard) {
        const GLenum depth = GL_DEPTH_ATTACHMENT;
        gl->discard(GL_FRAMEBUFFER, 1, &depth);
    }
    if (ok && post) ok = resolve(gl, factor, color);
    if (!leave(gl, ok)) return NULL;
    gl->generation = generation;
    gl->resource_epoch = scene->resource_epoch;
    gl->serial = scene->field.serial;
    SDL_memcpy(gl->display, scene->field.display, sizeof gl->display);
    return gl->shown;
}

SDL_Texture *r_gl_video(RGL *gl, const uint8_t *rgb, int w, int h, int pitch)
{
    if (!target(gl, w, h)) return NULL;
    if (!gl->video || gl->video->w != w || gl->video->h != h) {
        if (gl->video) SDL_DestroySurface(gl->video);
        gl->video = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (!gl->video) return NULL;
    }
    if (!SDL_ConvertPixels(w, h, SDL_PIXELFORMAT_RGB24, rgb, pitch, SDL_PIXELFORMAT_RGBA32,
                           gl->video->pixels, gl->video->pitch) ||
        !SDL_UpdateTexture(gl->shown, NULL, gl->video->pixels, gl->video->pitch)) return NULL;
    gl->serial = 0;
    return gl->shown;
}

bool r_gl_read(RGL *gl, const char *path, uint32_t *crc)
{
    if (!gl->shown) return SDL_SetError("R has drawn nothing yet");
    if (!enter(gl)) return false;
    const size_t bytes = (size_t)gl->width * gl->height * 4;
    uint8_t *rgba = SDL_malloc(bytes);
    bool ok = rgba && attach(gl, gl->output, 0);
    if (ok) gl->ReadPixels(0, 0, gl->width, gl->height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    ok = leave(gl, ok);
    if (ok) {
        if (crc) *crc = SDL_crc32(0, rgba, bytes);
        else if (!ship_shot_png(path, gl->width, gl->height, 4, rgba)) ok = SDL_SetError("cannot write %s", path);
    }
    SDL_free(rgba);
    return ok;
}
