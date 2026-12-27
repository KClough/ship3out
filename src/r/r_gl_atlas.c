#include "r_gl_api.h"

#include <string.h>

/* The lower right quarter holds road tiles. Keeping both coordinates
 * above 255 lets the unsigned page origin absorb the original UV offset. */
enum {
    PAGE = 256, SIZE = 1024, PAGES = 12,
    TILE = 32, ACROSS = SIZE / 2 / TILE, TILES = ACROSS * ACROSS,
    MISS = PAGES + TILES
};

struct RGLAtlas {
    GLuint texture;
    uint32_t generation;
    uint64_t epoch, version, banks;
    const uint16_t *vram;
    unsigned pages, tiles;
    uint16_t table[1024]; /* slot + 1, zero for empty */
    uint32_t key[MISS], page_palette[PAGES][256], tile_palette[TILES][16];
    bool solid[MISS];
    int8_t opaque[SCENE_TRACK_BANKS];
    uint32_t pixels[PAGE * PAGE];
};

/* Resident vertices retain the origin, so never evict a page or tile. */
static unsigned reserve(RGLAtlas *a, uint32_t key, bool insert)
{
    unsigned bucket = (key * 2654435769u) >> 22;
    while (a->table[bucket]) {
        const unsigned slot = a->table[bucket] - 1;
        if (a->key[slot] == key) return slot;
        bucket = (bucket + 1) % SDL_arraysize(a->table);
    }
    if (!insert) return MISS;
    unsigned slot;
    if (key >> 24) {
        if (a->tiles == TILES) return MISS;
        slot = PAGES + a->tiles++;
    } else {
        if (a->pages == PAGES) return MISS;
        slot = a->pages++;
    }
    a->table[bucket] = slot + 1;
    a->key[slot] = key;
    return slot;
}

/* A tile key holds the aligned UV cell above the page and palette bits.
 * Other formats and quads spanning cells retain the full-page path. */
static uint32_t tile_key(const SceneTextureTile *tile)
{
    if (tile->tpage & 0x180) return 0;
    const unsigned cell = tile->uv[0] & 0xe0e0;
    for (unsigned i = 1; i < 4; ++i)
        if ((tile->uv[i] & 0xe0e0) != cell) return 0;
    const unsigned column = (cell & 255) / TILE, row = (cell >> 8) / TILE;
    return (tile->tpage & 31u) | (tile->clut & 32767u) << 9 |
           (column << 24) | (row << 27) | (1u << 30);
}

static void origin(unsigned slot, unsigned *x, unsigned *y)
{
    if (slot < PAGES) {
        /* Two full rows, then two pages on the left of each remaining row. */
        const unsigned pos = slot < 10 ? slot : slot + 2;
        *x = pos % 4 * PAGE;
        *y = pos / 4 * PAGE;
    } else {
        *x = SIZE / 2 + (slot - PAGES) % ACROSS * TILE;
        *y = SIZE / 2 + (slot - PAGES) / ACROSS * TILE;
    }
}

static uint32_t decode(uint32_t word)
{
    const uint32_t rgb = ((word & 31u) << 3) | ((word & 0x3e0u) << 6) | ((word & 0x7c00u) << 9);
    const uint32_t alpha = !word ? 0 : (word & 0x8000u) ? 255 : 127;
    return SDL_Swap32LE(rgb | ((rgb >> 5) & 0x070707u) | (alpha << 24));
}

/* The recorded writes are already split at VRAM edges. Both the texture
 * and its palette can wrap horizontally, without advancing to the next row. */
static bool overlaps(const RVramWrite *w, unsigned x, unsigned width)
{
    const unsigned left = w->x;
    return (left < x + width && left + w->width > x) || SCENE_VRAM_W + left < x + width;
}

/* No write list means a new page or a gap in the VRAM log. Otherwise
 * upload only intersecting rows, unless an actual palette colour changed. */
static void refresh(RGL *gl, unsigned slot, const RVramWrite *const *writes, unsigned count)
{
    RGLAtlas *a = gl->atlas;
    const uint32_t key = a->key[slot];
    const bool tile = slot >= PAGES;
    const unsigned size = tile ? TILE : PAGE;
    const unsigned x = (key & 15) * 64 + ((key >> 24) & 7) * (TILE / 4);
    const unsigned y = ((key >> 4) & 1) * PAGE + ((key >> 27) & 7) * TILE;
    const unsigned cx = ((key >> 9) & 63) * 16, cy = (key >> 15) & 511;
    const unsigned mode = (key >> 7) & 3, colors = mode == 0 ? 16 : mode == 1 ? 256 : 0;
    unsigned first = count ? y + size : y, end = count ? y : y + size;
    bool palette_dirty = !count;
    for (unsigned i = 0; i < count; ++i) {
        const RVramWrite *w = writes[i];
        if (colors && w->first <= cy && cy < w->end && overlaps(w, cx, colors)) palette_dirty = true;
        if (w->first < y + size && w->end > y && overlaps(w, x, (size / 4) << mode)) {
            first = SDL_min(first, SDL_max(y, w->first));
            end = SDL_max(end, SDL_min(y + size, w->end));
        }
    }
    uint32_t *palette = tile ? a->tile_palette[slot - PAGES] : a->page_palette[slot];
    if (palette_dirty) {
        const uint16_t *row = a->vram + cy * SCENE_VRAM_W;
        for (unsigned i = 0; i < colors; ++i) {
            const uint32_t color = decode(row[(cx + i) % SCENE_VRAM_W]);
            if (palette[i] != color) {
                palette[i] = color;
                first = y;
                end = y + size;
            }
        }
    }
    if (first >= end) return;
    uint32_t *out = a->pixels;
    for (unsigned j = first; j < end; ++j) {
        const uint16_t *row = a->vram + j * SCENE_VRAM_W;
        if (!mode) {
            for (unsigned i = 0; i < size / 4; ++i) {
                const uint16_t indices = row[x + i];
                *out++ = palette[indices & 15];
                *out++ = palette[(indices >> 4) & 15];
                *out++ = palette[(indices >> 8) & 15];
                *out++ = palette[indices >> 12];
            }
        } else if (mode == 1) {
            for (unsigned i = 0; i < PAGE / 2; ++i) {
                const uint16_t indices = row[(x + i) % SCENE_VRAM_W];
                *out++ = palette[indices & 255];
                *out++ = palette[indices >> 8];
            }
        } else {
            for (unsigned i = 0; i < PAGE; ++i) *out++ = decode(row[(x + i) % SCENE_VRAM_W]);
        }
    }
    if (tile) {
        /* A nonzero decoded word always has alpha. A partial upload no
         * longer proves coverage for the untouched rows of this tile. */
        a->solid[slot] = first == y && end == y + size;
        for (const uint32_t *p = a->pixels; a->solid[slot] && p < out; ++p)
            if (!*p) a->solid[slot] = false;
        memset(a->opaque, 0, sizeof a->opaque);
    }
    unsigned dx, dy;
    origin(slot, &dx, &dy);
    gl->TexSubImage2D(GL_TEXTURE_2D, 0, dx, dy + first - y, size, end - first,
                      GL_RGBA, GL_UNSIGNED_BYTE, a->pixels);
}

static void create(RGL *gl)
{
    RGLAtlas *a = gl->atlas = SDL_calloc(1, sizeof *a);
    if (!a) return;
    GLint limit;
    gl->GetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (limit < SIZE) return;
    gl->GenTextures(1, &a->texture);
    gl->BindTexture(GL_TEXTURE_2D, a->texture);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    if (gl->GetError()) {
        gl->DeleteTextures(1, &a->texture);
        a->texture = 0;
    }
}

void r_gl_atlas_begin(RGL *gl, const DecodedScene *scene)
{
    if (scene->field.head.flags & SCENE_FIELD_UI) {
        if (gl->atlas) gl->atlas->vram = NULL;
        return;
    }
    gl->ActiveTexture(GL_TEXTURE2);
    if (!gl->atlas) create(gl);
    else if (gl->atlas->texture) gl->BindTexture(GL_TEXTURE_2D, gl->atlas->texture);
    RGLAtlas *a = gl->atlas;
    if (!a || !a->texture) {
        gl->ActiveTexture(GL_TEXTURE0);
        return;
    }
    a->vram = scene->vram;
    if (a->generation != scene->generation || a->epoch != scene->resource_epoch) {
        memset(a->table, 0, sizeof a->table);
        a->generation = scene->generation;
        a->epoch = scene->resource_epoch;
        a->banks = a->pages = a->tiles = 0;
    }
    /* Resident draws need not call r_gl_atlas_page again. Refresh their
     * slots before issuing any draws, including after skipped scenes. */
    if ((a->pages || a->tiles) && a->version != scene->texture_version) {
        const RVramWrite *writes[R_VRAM_LOG];
        const uint64_t pending = scene->texture_version - a->version;
        unsigned count = 0;
        if (pending <= R_VRAM_LOG) {
            for (unsigned i = 0; i < pending; ++i) {
                const uint64_t v = a->version + i + 1;
                const RVramWrite *w = &scene->vram_log[v % R_VRAM_LOG];
                if (w->version != v) break;
                writes[count++] = w;
            }
        }
        for (unsigned i = 0; i < a->pages; ++i) refresh(gl, i, writes, count == pending ? count : 0);
        for (unsigned i = 0; i < a->tiles; ++i) refresh(gl, PAGES + i, writes, count == pending ? count : 0);
    }
    a->version = scene->texture_version;
    /* Decode new banks together before the GPU starts reading the atlas. */
    if (a->banks != scene->track_bank_version) {
        memset(a->opaque, 0, sizeof a->opaque);
        const unsigned loaded = a->tiles;
        for (unsigned b = 0; b < SCENE_TRACK_BANKS && a->tiles < TILES; ++b) {
            if (!scene->bank_present[b]) continue;
            for (unsigned t = 0; t < SCENE_TRACK_TILES; ++t) {
                const uint32_t key = tile_key(&scene->track_banks[b][t]);
                if (key) reserve(a, key, true);
            }
        }
        for (unsigned i = loaded; i < a->tiles; ++i) refresh(gl, PAGES + i, NULL, 0);
        a->banks = scene->track_bank_version;
    }
    gl->ActiveTexture(GL_TEXTURE0);
    /* Reserve sky pages before scenery can fill the atlas. The sky covers
     * much of the screen even on tracks with many distinct materials. */
    if (!a->pages) {
        for (unsigned v = 0; v < scene->view_count; ++v) {
            const DecodedView *view = &scene->views[v];
            uint32_t previous = UINT32_MAX;
            for (size_t i = view->sky_first; i < view->end; ++i) {
                const SceneDraw *draw = &scene->draws[i];
                if (!(draw->flags & SCENE_DRAW_TEXTURED)) continue;
                uint16_t page[4];
                const uint32_t material = (draw->tpage & 511u) | (draw->clut & 32767u) << 9;
                if (material == previous) continue;
                if (!r_gl_atlas_page(gl, material, page)) break;
                previous = material;
            }
        }
    }
}

bool r_gl_opaque_bank(RGL *gl, const DecodedScene *scene, unsigned bank)
{
    RGLAtlas *a = gl->atlas;
    if (!a || !a->vram || !scene->bank_present[bank]) return false;
    if (a->opaque[bank]) return a->opaque[bank] > 0;
    a->opaque[bank] = -1;
    for (unsigned i = 0; i < SCENE_TRACK_TILES; ++i) {
        const uint32_t key = tile_key(&scene->track_banks[bank][i]);
        if (!key) return false;
        const unsigned slot = reserve(a, key, false);
        if (slot == MISS || !a->solid[slot]) return false;
    }
    a->opaque[bank] = 1;
    return true;
}

bool r_gl_atlas_tile(RGL *gl, const SceneTextureTile *tile, uint16_t page[4])
{
    RGLAtlas *a = gl->atlas;
    if (!a || !a->vram) return false;
    const uint32_t key = tile_key(tile);
    if (!key) return false;
    const unsigned slot = reserve(a, key, false);
    if (slot == MISS) return false;
    unsigned x, y;
    origin(slot, &x, &y);
    page[0] = x - (tile->uv[0] & 0xe0);
    page[1] = y - ((tile->uv[0] >> 8) & 0xe0);
    page[2] = page[3] = 0;
    return true;
}

bool r_gl_atlas_page(RGL *gl, uint32_t material, uint16_t page[4])
{
    RGLAtlas *a = gl->atlas;
    if (!a || !a->vram) return false;
    const unsigned loaded = a->pages;
    /* Blend mode doesn't affect texels, and direct modes ignore the CLUT. */
    const uint32_t key = material & ((material & 0x100u) ? 0x11fu : 0xffff9fu);
    const unsigned slot = reserve(a, key, true);
    if (slot == MISS) return false;
    if (slot == loaded) {
        gl->ActiveTexture(GL_TEXTURE2);
        refresh(gl, slot, NULL, 0);
        gl->ActiveTexture(GL_TEXTURE0);
    }
    unsigned x, y;
    origin(slot, &x, &y);
    page[0] = x;
    page[1] = y;
    page[2] = page[3] = 0;
    return true;
}

void r_gl_atlas_destroy(RGL *gl)
{
    RGLAtlas *a = gl->atlas;
    if (!a) return;
    if (a->texture) gl->DeleteTextures(1, &a->texture);
    SDL_free(a);
    gl->atlas = NULL;
}
