#include "r_gl_api.h"
#include "r_gl_shader.h"

#include <stddef.h>
#include <string.h>

enum { SOLID, TEXTURE, MIXED, SCREEN, GLYPH, SWEEP, FADE, OVERLAY, TRACK, TRACK_RAW,
       MODEL, MODEL_CONTACT, SKY_ATLAS, TRACK_BLEND, MODEL_OPAQUE, PROGRAMS };
enum { RAW = 1u << 28, FILTERED = 1u << 29, PICTURE = 1u << 30, BATCH = 4096 * 3 };

typedef struct {
    GLuint id;
    GLint projection, near_z, blend, display, next_page, transition, grid;
    GLint origin, rows, pose, walls, wall_count;
} Program;

/* A pass can have many short runs with different materials. Upload their
 * vertices together, but always replay the runs in authored order. */
typedef struct {
    unsigned first, kind;
    bool cull;
    RGLFade fade;
} Run;

struct RGLShaders {
    Program programs[PROGRAMS];
    GLuint buffer, vram;
    PFNGLMAPBUFFERRANGEEXTPROC map;
    PFNGLUNMAPBUFFEROESPROC unmap;
    uint64_t uploaded;
    SDL_Rect clip;
    float projection[4], near_z;
    float grid[4];
    RGLDepth depth;
    unsigned blend;
    bool pass;
    unsigned count, runs;
    unsigned cursor;
    uint32_t last_material;
    bool last_fade;
    GLuint layout_buffer, program;
    unsigned configured;
    const RTrackCamera *track_camera;
    unsigned track_programs;
    bool cull;
    Run run[256];
    RGLPacked vertices[BATCH];
};

static void page_origin(uint16_t page[4], uint32_t material)
{
    page[0] = (material & 15) * 64;
    page[1] = ((material >> 4) & 1) * 256;
    page[2] = ((material >> 9) & 63) * 16;
    page[3] = (material >> 15) & 511;
}

/* Modes 0..3 are VRAM formats. Mode 4 is untextured, 5 a decoded page. */
bool r_gl_pack_material(RGL *gl, RGLPacked *v, uint32_t material)
{
    const unsigned flags = material >> 24;
    const bool solid = !(flags & SCENE_DRAW_TEXTURED);
    const bool cached = gl && !solid && r_gl_atlas_page(gl, material, v->page);
    if (!cached) page_origin(v->page, material);
    v->flags[0] = solid ? 4 : cached ? 5 : (material >> 7) & 3;
    v->flags[1] = !!(flags & SCENE_DRAW_SEMI);
    v->flags[2] = !solid && (material & (RAW | FILTERED | PICTURE)) == RAW;
    v->flags[3] = 0;
    return cached || solid;
}

static bool program_create(RGL *gl, Program *p, const char *variant, const char *transform)
{
    char *source;
    if (SDL_asprintf(&source, "#define %s\n%s", variant, r_gl_fragment_source) < 0) return false;
    char *vertex = NULL;
    if (transform && SDL_asprintf(&vertex, "%s%s", transform, r_gl_vertex_source) < 0) {
        SDL_free(source);
        return false;
    }
    GLuint id = r_gl_program(gl, vertex ? vertex : r_gl_vertex_source, source);
    SDL_free(vertex);
    SDL_free(source);
    if (!id) return false;
    *p = (Program){ .id = id,
        .projection = gl->GetUniformLocation(id, "projection"), .near_z = gl->GetUniformLocation(id, "nearZ"),
        .blend = gl->GetUniformLocation(id, "blend"), .display = gl->GetUniformLocation(id, "display"),
        .grid = gl->GetUniformLocation(id, "grid"),
        .origin = gl->GetUniformLocation(id, "origin"), .rows = gl->GetUniformLocation(id, "rows[0]"),
        .pose = gl->GetUniformLocation(id, "pose[0]"), .walls = gl->GetUniformLocation(id, "walls[0]"),
        .wall_count = gl->GetUniformLocation(id, "wallCount"),
        .next_page = gl->GetUniformLocation(id, "nextPage"), .transition = gl->GetUniformLocation(id, "transition") };
    gl->UseProgram(id);
    gl->Uniform1i(gl->GetUniformLocation(id, "vram"), 0);
    gl->Uniform1i(gl->GetUniformLocation(id, "previous"), 1);
    gl->Uniform1i(gl->GetUniformLocation(id, "atlas"), 2);
    return true;
}

bool r_gl_shaders_create(RGL *gl)
{
    RGLShaders *s = gl->shaders = SDL_calloc(1, sizeof *s);
    if (!s) return false;
    static const char *const variants[PROGRAMS] = {
        "SOLID", "TEXTURE", "MIXED", "SCREEN", "GLYPH", "SWEEP", "FADE", "OVERLAY",
        "OPAQUE_ATLAS", "TRACK_RAW", "MIXED", "MIXED", "OPAQUE_ATLAS", "NATIVE", "OPAQUE_MODEL"
    };
    static const char *const transforms[PROGRAMS] = {
        [TRACK] = "#define TRACK\n", [TRACK_RAW] = "#define TRACK\n",
        [TRACK_BLEND] = "#define TRACK\n", [MODEL_OPAQUE] = "#define MODEL\n",
        [MODEL] = "#define MODEL\n", [MODEL_CONTACT] = "#define MODEL\n#define CONTACT\n"
    };
    for (unsigned i = 0; i < PROGRAMS; i++)
        if (!program_create(gl, &s->programs[i], variants[i], transforms[i])) return false;
    gl->UseProgram(0);
    if (gl->es && SDL_GL_ExtensionSupported("GL_EXT_map_buffer_range") &&
        SDL_GL_ExtensionSupported("GL_OES_mapbuffer")) {
        s->map = (PFNGLMAPBUFFERRANGEEXTPROC)SDL_GL_GetProcAddress("glMapBufferRangeEXT");
        s->unmap = (PFNGLUNMAPBUFFEROESPROC)SDL_GL_GetProcAddress("glUnmapBufferOES");
        if (!s->unmap) s->map = NULL;
    }
    gl->GenBuffers(1, &s->buffer);
    s->cursor = BATCH;
    gl->GenTextures(1, &s->vram);
    gl->BindTexture(GL_TEXTURE_2D, s->vram);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, SCENE_VRAM_W, SCENE_VRAM_H, 0,
                   GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, NULL);
    GLenum error = gl->GetError();
    return !error || SDL_SetError("R GL shader resources: 0x%x", error);
}

void r_gl_shaders_destroy(RGL *gl)
{
    RGLShaders *s = gl->shaders;
    if (!s) return;
    for (unsigned i = 0; i < PROGRAMS; i++)
        if (s->programs[i].id) gl->DeleteProgram(s->programs[i].id);
    gl->DeleteBuffers(1, &s->buffer);
    gl->DeleteTextures(1, &s->vram);
    SDL_free(s);
    gl->shaders = NULL;
}

static void upload(RGL *gl, const DecodedScene *scene)
{
    RGLShaders *s = gl->shaders;
    uint64_t version = scene->texture_version;
    if (s->uploaded && version == s->uploaded) return;
    uint32_t first = 0, end = SCENE_VRAM_H;
    if (s->uploaded && version > s->uploaded && version - s->uploaded <= R_VRAM_LOG) {
        first = SCENE_VRAM_H;
        end = 0;
        for (uint64_t v = s->uploaded + 1; v <= version; v++) {
            const RVramWrite *w = &scene->vram_log[v % R_VRAM_LOG];
            if (w->version != v || w->first >= w->end || w->end > SCENE_VRAM_H) {
                first = 0;
                end = SCENE_VRAM_H;
                break;
            }
            first = SDL_min(first, w->first);
            end = SDL_max(end, w->end);
        }
    }
    gl->TexSubImage2D(GL_TEXTURE_2D, 0, 0, first, SCENE_VRAM_W, end - first,
                      GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, scene->vram + first * SCENE_VRAM_W);
}

bool r_gl_begin(RGL *gl, const DecodedScene *scene)
{
    RGLShaders *s = gl->shaders;
    s->pass = false;
    s->program = 0;
    s->track_camera = NULL;
    s->cull = false;
    gl->model_uploads = 0;
    s->count = 0;
    s->runs = 0;
    gl->ActiveTexture(GL_TEXTURE1);
    gl->BindTexture(GL_TEXTURE_2D, gl->previous);
    gl->ActiveTexture(GL_TEXTURE0);
    gl->BindTexture(GL_TEXTURE_2D, s->vram);
    upload(gl, scene);
    GLenum error = gl->GetError();
    if (error) return SDL_SetError("R GL VRAM upload: 0x%x", error);
    s->uploaded = scene->texture_version;
    r_gl_atlas_begin(gl, scene);
    s->layout_buffer = 0;
    for (unsigned i = 0; i < RGL_ATTRIBUTES; ++i) gl->EnableVertexAttribArray(i);
    gl->Enable(GL_SCISSOR_TEST);
    gl->DepthFunc(GL_GEQUAL);
    /* Clockwise on the top-down picture becomes CCW after the shader's Y flip. */
    gl->FrontFace(GL_CCW);
    gl->CullFace(GL_BACK);
    return true;
}

static void layout(RGL *gl, GLuint buffer, bool upload)
{
    /* VertexAttribPointer captures the bound buffer, not its data store. */
    if (upload || gl->shaders->layout_buffer != buffer) gl->BindBuffer(GL_ARRAY_BUFFER, buffer);
    if (gl->shaders->layout_buffer == buffer) return;
    gl->shaders->layout_buffer = buffer;
#define ATTR(slot, n, type, member) \
    gl->VertexAttribPointer(slot, n, type, GL_FALSE, sizeof(RGLPacked), (const void *)offsetof(RGLPacked, member))
    ATTR(RGL_POSITION, 3, GL_FLOAT, xyz);
    ATTR(RGL_UV, 2, GL_FLOAT, uv);
    ATTR(RGL_COLOR, 4, GL_UNSIGNED_BYTE, color);
    ATTR(RGL_PAGE, 4, GL_UNSIGNED_SHORT, page);
    ATTR(RGL_FLAGS, 3, GL_UNSIGNED_BYTE, flags);
#undef ATTR
}

static const Program *bind_program(RGL *gl, unsigned kind)
{
    RGLShaders *s = gl->shaders;
    const Program *p = &s->programs[kind];
    if (s->program != p->id) {
        gl->UseProgram(p->id);
        s->program = p->id;
    }
    /* Projection and blend are constant across every run of the pass. */
    if (!(s->configured & (1u << kind))) {
        gl->Uniform4fv(p->projection, 1, s->projection);
        gl->Uniform1f(p->near_z, s->near_z);
        gl->Uniform1f(p->blend, s->blend);
        s->configured |= 1u << kind;
    }
    return p;
}

static void set_cull(RGL *gl, bool enabled)
{
    if (gl->shaders->cull == enabled) return;
    gl->shaders->cull = enabled;
    if (enabled) gl->Enable(GL_CULL_FACE);
    else gl->Disable(GL_CULL_FACE);
}

static void draw_run(RGL *gl, const Run *run, unsigned end, const RTrackCamera *camera)
{
    RGLShaders *s = gl->shaders;
    const Program *p = bind_program(gl, run->kind);
    if (camera) {
        /* Each prepared view owns an immutable camera for this picture. */
        if (s->track_camera != camera) {
            s->track_camera = camera;
            s->track_programs = 0;
        }
        if (!(s->track_programs & (1u << run->kind))) {
            gl->Uniform3f(p->origin, camera->origin[0], camera->origin[1], camera->origin[2]);
            gl->Uniform4fv(p->rows, 3, camera->row[0]);
            s->track_programs |= 1u << run->kind;
        }
    }
    if (p->grid >= 0) {
        if (s->near_z == 0) gl->Uniform4fv(p->grid, 1, s->grid);
        else gl->Uniform4f(p->grid, 0, 0, 0, 0);
    }
    if (run->kind == SCREEN) {
        const int *d = gl->screen_display;
        gl->Uniform4f(p->display, d[0], d[1], d[2], d[3]);
    } else if (run->kind == FADE || run->kind == SWEEP) {
        uint16_t page[4];
        page_origin(page, run->fade.material);
        gl->Uniform4f(p->next_page, page[0], page[1], page[2], page[3]);
        gl->Uniform4f(p->transition, run->fade.uv & 255, (run->fade.uv >> 8) & 255,
                      (run->fade.material >> 7) & 3, run->fade.weight);
    }
    set_cull(gl, run->cull);
    if (camera) {
        const uintptr_t offset = run->first * sizeof(uint16_t);
        gl->DrawElements(GL_TRIANGLES, end - run->first, GL_UNSIGNED_SHORT, (const void *)offset);
    } else gl->DrawArrays(GL_TRIANGLES, s->cursor + run->first, end - run->first);
}

static void flush(RGL *gl)
{
    RGLShaders *s = gl->shaders;
    if (!s->count) return;
    layout(gl, s->buffer, true);
    const GLsizeiptr bytes = s->count * sizeof(RGLPacked);
    if (s->map) {
        /* The driver may serialize BufferSubData against earlier draws
         * even for disjoint ranges. Never map submitted bytes again. */
        if (s->cursor + s->count > BATCH) {
            gl->BufferData(GL_ARRAY_BUFFER, sizeof s->vertices, NULL, GL_STREAM_DRAW);
            s->cursor = 0;
        }
        void *dst = s->map(GL_ARRAY_BUFFER, s->cursor * sizeof(RGLPacked), bytes,
                           GL_MAP_WRITE_BIT_EXT | GL_MAP_UNSYNCHRONIZED_BIT_EXT);
        if (dst) memcpy(dst, s->vertices, bytes);
        if (!dst || !s->unmap(GL_ARRAY_BUFFER)) s->map = NULL;
    }
    if (!s->map) {
        s->cursor = 0;
        gl->BufferData(GL_ARRAY_BUFFER, bytes, s->vertices, GL_STREAM_DRAW);
    }
    for (unsigned i = 0; i < s->runs; ++i)
        draw_run(gl, &s->run[i], i + 1 < s->runs ? s->run[i + 1].first : s->count, NULL);
    s->cursor += s->count;
    s->runs = 0;
    s->count = 0;
}

void r_gl_resident(RGL *gl, GLuint buffer, unsigned first, unsigned count,
                   const RTrackCamera *camera, bool cull, bool native, const uint8_t *tint)
{
    flush(gl);
    layout(gl, buffer, false);
    const unsigned kind = !native ? TRACK_RAW : gl->shaders->blend ? TRACK_BLEND : TRACK;
    const Run run = { .first = first, .kind = kind, .cull = cull };
    if (tint) {
        gl->DisableVertexAttribArray(RGL_COLOR);
        gl->VertexAttrib4f(RGL_COLOR, tint[0], tint[1], tint[2], 255);
    }
    draw_run(gl, &run, first + count, camera);
    if (tint) gl->EnableVertexAttribArray(RGL_COLOR);
}

void r_gl_model_draw(RGL *gl, GLuint vertices, GLuint indices, const RGLModelRun *runs,
                     unsigned first, unsigned count, const ModelPose *pose, const RModelCamera *camera,
                     const RContacts *contacts)
{
    static const float identity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const unsigned walls = (pose->flags >> 16) & 255u;
    flush(gl);
    layout(gl, vertices, false);
    gl->BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    const unsigned kind = walls ? MODEL_CONTACT : gl->shaders->blend ? MODEL : MODEL_OPAQUE;
    const Program *p = bind_program(gl, kind);
    gl->Uniform4fv(p->pose, 3, pose->row[0]);
    gl->Uniform4fv(p->rows, 3, pose->flags & POSE_RESOLVED ? identity : camera->row[0]);
    if (walls) {
        const unsigned start = (pose->flags >> 8) & 255u;
        gl->Uniform1i(p->wall_count, walls);
        gl->Uniform4fv(p->walls, walls, contacts->plane[start].normal);
    }
    uintptr_t offset = first * sizeof(uint16_t);
    for (unsigned i = 0; i < count; ++i) {
        set_cull(gl, runs[i].cull);
        unsigned n = runs[i].count;
        while (i + 1 < count && runs[i + 1].cull == runs[i].cull) n += runs[++i].count;
        gl->DrawElements(GL_TRIANGLES, n, GL_UNSIGNED_SHORT, (const void *)offset);
        offset += n * sizeof(uint16_t);
    }
}

void r_gl_pass(RGL *gl, const SDL_Rect *clip, const float projection[4], RGLDepth depth, unsigned blend)
{
    RGLShaders *s = gl->shaders;
    SDL_Rect rect = clip ? *clip : (SDL_Rect){ 0, 0, gl->w, gl->h };
    float near_z = !projection ? 0 : depth == RGL_WORLD ? 16 : 1;
    if (s->pass && s->depth == depth && s->blend == blend && SDL_RectsEqual(&s->clip, &rect) &&
        near_z == s->near_z && (!projection || !memcmp(projection, s->projection, sizeof s->projection))) return;
    flush(gl);
    s->pass = true;
    s->configured = 0;
    s->depth = depth;
    s->blend = blend;
    s->near_z = near_z;
    if (projection) memcpy(s->projection, projection, sizeof s->projection);
    s->clip = rect;
    gl->Scissor(rect.x, rect.y, rect.w, rect.h);
    if (depth == RGL_FLAT) gl->Disable(GL_DEPTH_TEST);
    else gl->Enable(GL_DEPTH_TEST);
    gl->DepthMask(depth != RGL_FLAT && depth != RGL_SKY && !blend);
    if (depth == RGL_SKY) r_gl_depth_range(gl, 0, 0);
    else if (depth == RGL_COCKPIT) r_gl_depth_range(gl, 0.875f, 1);
    else if (depth == RGL_WORLD) r_gl_depth_range(gl, 0, 0.875f);
    if (!blend) gl->Disable(GL_BLEND);
    else {
        gl->Enable(GL_BLEND);
        gl->BlendEquation(blend == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
        gl->BlendFuncSeparate(blend == 5 ? GL_ONE : GL_SRC_ALPHA,
                              blend == 1 || blend == 5 ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE, GL_ZERO, GL_ONE);
    }
}

void r_gl_overlay_grid(RGL *gl, float sx, float sy, float x, float y)
{
    RGLShaders *s = gl->shaders;
    const float grid[] = { sx, sy, x, y };
    if (!memcmp(grid, s->grid, sizeof grid)) return;
    flush(gl);
    memcpy(s->grid, grid, sizeof grid);
}

static inline void append_triangle(RGLShaders *s, const RGLVertex vertices[3], const RGLPacked *material)
{
    _Static_assert(offsetof(RGLPacked, page) == offsetof(RGLVertex, material), "shared vertex prefix");
    for (unsigned i = 0; i < 3; ++i) {
        RGLPacked *v = &s->vertices[s->count++];
        memcpy(v, &vertices[i], offsetof(RGLPacked, page));
        memcpy(v->page, material->page, sizeof v->page);
        memcpy(v->flags, material->flags, sizeof v->flags);
    }
}

void r_gl_triangle(RGL *gl, const RGLVertex vertices[3], const RGLFade *fade)
{
    RGLShaders *s = gl->shaders;
    uint32_t m = vertices[0].material;
    if (s->count == BATCH) flush(gl);
    /* Adjacent faces (especially the two halves of a quad) share the
     * current run, texture lookup and all packed material attributes. */
    if (s->count && !fade && !s->last_fade && s->last_material == m) {
        append_triangle(s, vertices, &s->vertices[s->count - 1]);
        return;
    }
    unsigned flags = m >> 24;
    bool cull = flags & SCENE_DRAW_CULL, semi = flags & SCENE_DRAW_SEMI;
    unsigned kind = TEXTURE;
    if (m & FILTERED) kind = GLYPH;
    else if (!(flags & SCENE_DRAW_TEXTURED)) {
        if (semi != (s->blend != 0)) return;
        kind = SOLID;
    } else if (m & PICTURE) {
        if (s->blend) return;
        kind = SCREEN;
    } else if (fade && (fade->material & (1u << 31))) kind = SWEEP;
    else if (fade && fade->weight > 0) kind = FADE;
    else if (!s->near_z) kind = OVERLAY;
    RGLPacked packed;
    /* Sky repeats the same few pages across large bands. Leave other
     * streams on VRAM so that cache misses don't split their runs. */
    const bool sky = s->depth == RGL_SKY && kind == TEXTURE;
    if (r_gl_pack_material(sky ? gl : NULL, &packed, m) && sky) kind = SKY_ATLAS;
    Run *last = s->runs ? &s->run[s->runs - 1] : NULL;
    const bool transition = kind == SWEEP || kind == FADE;
    if (last && last->cull == cull && ((kind == SKY_ATLAS && last->kind == SOLID) ||
                                      (kind == SOLID && last->kind == SKY_ATLAS))) {
        /* A band and its solid background share one decoded draw. */
        last->kind = SKY_ATLAS;
    } else if (last && last->cull == cull && (kind == SOLID || kind == TEXTURE) &&
        (last->kind == SOLID || last->kind == TEXTURE || last->kind == MIXED)) {
        /* Keep pure runs on the cheaper shaders. Only mixed runs need
         * to distinguish solid faces from VRAM samples per fragment. */
        if (last->kind != kind) last->kind = MIXED;
    } else if (!last || last->kind != kind || last->cull != cull ||
               (transition && (last->fade.material != fade->material || last->fade.uv != fade->uv ||
                               last->fade.weight != fade->weight))) {
        if (s->runs == SDL_arraysize(s->run)) flush(gl);
        Run *run = &s->run[s->runs++];
        run->first = s->count;
        run->kind = kind;
        run->cull = cull;
        if (transition) run->fade = *fade;
    }
    s->last_material = m;
    s->last_fade = fade != NULL;
    append_triangle(s, vertices, &packed);
}

bool r_gl_end(RGL *gl)
{
    flush(gl);
    for (unsigned i = 0; i < RGL_ATTRIBUTES; ++i) gl->DisableVertexAttribArray(i);
    gl->BindBuffer(GL_ARRAY_BUFFER, 0);
    gl->BindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    gl->Disable(GL_SCISSOR_TEST);
    gl->Disable(GL_DEPTH_TEST);
    gl->Disable(GL_CULL_FACE);
    gl->Disable(GL_BLEND);
    gl->DepthMask(GL_TRUE);
    r_gl_depth_range(gl, 0, 1);
    gl->ActiveTexture(GL_TEXTURE1);
    gl->BindTexture(GL_TEXTURE_2D, 0);
    gl->ActiveTexture(GL_TEXTURE0);
    GLenum error = gl->GetError();
    return !error || SDL_SetError("R GL drawing: 0x%x", error);
}
