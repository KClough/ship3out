/* Bind P's probes to the exact resident program and frontend overlay on disc.
 * src/psx/disc.py writes the former at 80010000 and the latter as MENU.BIN. */
#include "psx_guest.h"
#include "wipe/psx_layout.h"

#include <fcntl.h>
#include <libchdr/cdrom.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* The guest is always little-endian ELF32, including on hosts (macOS)
 * without a system ELF header. Only the fields used below are named. */
enum { ET_EXEC = 2, EM_MIPS = 8, SHT_PROGBITS = 1, SHT_SYMTAB = 2, SHT_NOBITS = 8,
       SHF_ALLOC = 2, SHF_EXECINSTR = 4, SHN_ABS = 0xfff1 };
typedef struct {
    uint8_t e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t version, e_entry, phoff, e_shoff, flags;
    uint16_t ehsize, phentsize, phnum, e_shentsize, e_shnum, shstrndx;
} Elf32_Ehdr;
typedef struct {
    uint32_t name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, sh_link, info, align, sh_entsize;
} Elf32_Shdr;
typedef struct {
    uint32_t st_name, st_value, st_size;
    uint8_t info, other;
    uint16_t st_shndx;
} Elf32_Sym;
_Static_assert(sizeof(Elf32_Ehdr) == 52 && sizeof(Elf32_Shdr) == 40 && sizeof(Elf32_Sym) == 16,
               "ELF32 disk layout");

typedef struct {
    const uint8_t *data;
    size_t size;
} Image;

static Image map_file(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return (Image){0};
    struct stat st;
    void *data = MAP_FAILED;
    if (!fstat(fd, &st) && st.st_size > 0)
        data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (data == MAP_FAILED) return (Image){0};
    return (Image){data, st.st_size};
}

static const void *span(Image file, size_t at, size_t length)
{
    return at <= file.size && length <= file.size - at ? file.data + at : NULL;
}

/* Only track 1 is needed to match probes. The generated CUE and CHD
 * both contain raw Mode 2 Form 1 sectors, starting at file sector 0. */
typedef struct {
    Image file;
    chd_file *chd;
    uint8_t *hunk;
    uint32_t frames, cached;
    bool raw;
} Disc;

static bool open_disc(Disc *disc, const char *path, size_t dir)
{
    const char *ext = strrchr(path, '.');
    if (ext && !strcasecmp(ext, ".chd")) {
        if (chd_open(path, CHD_OPEN_READ, NULL, &disc->chd) != CHDERR_NONE) return false;
        const chd_header *header = chd_get_header(disc->chd);
        if (header->unitbytes != CD_FRAME_SIZE || !header->hunkbytes || header->hunkbytes % CD_FRAME_SIZE)
            return false;
        disc->frames = header->hunkbytes / CD_FRAME_SIZE;
        disc->cached = UINT32_MAX;
        disc->hunk = malloc(header->hunkbytes);
        return disc->hunk != NULL;
    }
    if (ext && !strcasecmp(ext, ".cue")) {
        FILE *cue = fopen(path, "r");
        if (!cue) return false;
        char bin[4096], name[256];
        int end = 0;
        int fields = fscanf(cue, " FILE \"%255[^\"]\" BINARY TRACK 01 MODE2/2352 INDEX 01 00:00:00%n", name, &end);
        fclose(cue);
        if (fields != 1 || !end || strchr(name, '/') || dir + strlen(name) >= sizeof bin) return false;
        memcpy(bin, path, dir);
        strcpy(bin + dir, name);
        disc->file = map_file(bin);
        disc->raw = true;
    } else {
        disc->file = map_file(path);
    }
    return disc->file.data != NULL;
}

static const uint8_t *sector_data(Disc *disc, uint32_t lba)
{
    if (disc->chd) {
        uint32_t index = lba / disc->frames;
        if (index >= chd_get_header(disc->chd)->hunkcount) return NULL;
        if (index != disc->cached) {
            if (chd_read(disc->chd, index, disc->hunk) != CHDERR_NONE) return NULL;
            disc->cached = index;
        }
        return disc->hunk + (lba % disc->frames) * CD_FRAME_SIZE + 24;
    }
    uint64_t at = disc->raw ? (uint64_t)lba * 2352 + 24 : (uint64_t)lba * 2048;
    return at <= disc->file.size ? span(disc->file, at, 2048) : NULL;
}

typedef struct { uint32_t lba, size; } Extent;

/* As on the console, only the first directory sector is used. */
static Extent iso_file(Disc *disc, const char *name)
{
    const uint8_t *volume = sector_data(disc, 16);
    if (!volume || memcmp(volume, "\1CD001", 6)) return (Extent){0};
    uint32_t sector, length;
    memcpy(&sector, volume + 156 + 2, 4);
    const uint8_t *dir = sector_data(disc, sector);
    if (!dir) return (Extent){0};
    for (unsigned i = 0; i + 33 <= 2048 && dir[i] >= 33 && i + dir[i] <= 2048; i += dir[i]) {
        const uint8_t *entry = dir + i;
        if (entry[32] != strlen(name) || 33 + entry[32] > entry[0] || memcmp(entry + 33, name, entry[32]))
            continue;
        memcpy(&sector, entry + 2, 4);
        memcpy(&length, entry + 10, 4);
        return (Extent){sector, length};
    }
    return (Extent){0};
}

static bool matches(Disc *disc, Extent file, uint32_t offset, const uint8_t *code, size_t length)
{
    if (offset > file.size || length > file.size - offset) return false;
    while (length) {
        if (file.lba > UINT32_MAX - offset / 2048) return false;
        const uint8_t *data = sector_data(disc, file.lba + offset / 2048);
        size_t n = 2048 - offset % 2048;
        if (n > length) n = length;
        if (!data || memcmp(data + offset % 2048, code, n)) return false;
        offset += n;
        code += n;
        length -= n;
    }
    return true;
}

static bool probe_layout(Image elf, const Elf32_Ehdr *h, const Elf32_Shdr *sections, PsxLayout *layout)
{
    if (h->shstrndx >= h->e_shnum) return false;
    const Elf32_Shdr *strings = sections + h->shstrndx;
    const char *names = span(elf, strings->sh_offset, strings->sh_size);
    if (!names || !strings->sh_size || names[strings->sh_size - 1]) return false;
    const void *data = NULL;
    for (unsigned i = 0; i < h->e_shnum; ++i) {
        const Elf32_Shdr *s = sections + i;
        if (s->name >= strings->sh_size) return false;
        if (strcmp(names + s->name, PSX_LAYOUT_SECTION)) continue;
        if (data || s->sh_type != SHT_PROGBITS || (s->sh_flags & SHF_ALLOC) || s->sh_size != sizeof *layout)
            return false;
        data = span(elf, s->sh_offset, s->sh_size);
        if (!data) return false;
    }
    if (!data) return false;
    memcpy(layout, data, sizeof *layout);
    /* Check every access against its owning BSS object before adding its
     * guest address. The controller bridge writes both 40-byte records. */
    if (layout->game_size < 4 || layout->host_size < 80) return false;
    const uint32_t last = layout->game_size - 4;
    return layout->quit <= last && layout->random <= last && layout->playback <= last &&
           layout->clock <= last && layout->ports <= layout->host_size - 80 &&
           layout->screen <= layout->host_size - 4;
}

static bool symbols(PsxGuest *p, Image elf, Disc *disc)
{
    const Elf32_Ehdr *h = span(elf, 0, sizeof *h);
    if (!h || memcmp(h->e_ident, "\177ELF\1\1\1", 7) || h->e_type != ET_EXEC || h->e_machine != EM_MIPS ||
        h->e_entry != 0x80010000 || h->e_shentsize != sizeof(Elf32_Shdr) || h->e_shoff % 4) return false;
    const Elf32_Shdr *sections = span(elf, h->e_shoff, h->e_shnum * sizeof *sections);
    if (!sections) return false;
    PsxLayout layout;
    if (!probe_layout(elf, h, sections, &layout)) {
        fprintf(stderr, "[P] missing or invalid " PSX_LAYOUT_SECTION " in ship3out.elf; rebuild with 'make psx'\n");
        return false;
    }
    const Elf32_Shdr *table = NULL;
    for (unsigned i = 0; i < h->e_shnum; ++i)
        if (sections[i].sh_type == SHT_SYMTAB) table = &sections[i];
    if (!table || table->sh_link >= h->e_shnum || table->sh_entsize != sizeof(Elf32_Sym) || table->sh_offset % 4)
        return false;
    const Elf32_Shdr *strings = sections + table->sh_link;
    const char *names = span(elf, strings->sh_offset, strings->sh_size);
    const Elf32_Sym *syms = span(elf, table->sh_offset, table->sh_size);
    if (!syms || !names || !strings->sh_size || names[strings->sh_size - 1]) return false;

    Extent exe = iso_file(disc, "SCES_S3O.EXE;1"), menu = iso_file(disc, "MENU.BIN;1");
    if (!menu.size || exe.size < 2048 || !matches(disc, exe, 0, (const uint8_t *)"PS-X EXE", 8)) return false;
    uint32_t game = 0, host = 0, fps = 0;
    struct Binding {
        const char *name;
        uint32_t *address;
        unsigned size; /* zero for code; object sizes guard the member offsets below */
    } bindings[] = {
        {"psx_fps", &fps, 4},
        {"game", &game, layout.game_size}, {"game_host", &host, layout.host_size},
        {"psx_race_view", &p->race_view, 4},
        {"psx_racing", &p->racing, 1}, {"race_phase", &p->phase, 4},
        {"race_ships", &p->ships, 4}, {"race_racers", &p->racers, 16 * 768},
        {"race_racer_count", &p->racer_count, 2}, {"race_countdown_state", &p->countdown, 14},
        {"run_frontend", &p->frontend, 0}, {"ship_game_frontend_input", &p->menu_input, 0},
        {"load_course", &p->load_course, 0}, {"ship_game_race_restart", &p->restart, 0},
        {"ship_game_race_frame_input", &p->update, 0}, {"ship_controller_poll", &p->poll, 0},
        {"PutDispEnv", &p->flip, 0}, {"ship_sound_update", &p->sound, 0},
    };
    for (size_t i = 0; i < table->sh_size / sizeof *syms; ++i) {
        const Elf32_Sym *s = syms + i;
        if (s->st_name >= strings->sh_size) return false;
        const char *name = names + s->st_name;
        for (size_t j = 0; j < sizeof bindings / sizeof *bindings; ++j) {
            const struct Binding *b = bindings + j;
            const size_t n = strlen(b->name);
            /* GCC LTO appends .constprop.N, .part.N and .lto_priv.N. */
            if (strncmp(name, b->name, n) || (name[n] && name[n] != '.')) continue;
            if (*b->address) return false;
            *b->address = s->st_value;
            if (s->st_value < 0x80010000 || s->st_value >= 0x80200000 || s->st_size > 0x80200000 - s->st_value)
                return false;
            if (b->address == &p->flip) {
                if (s->st_shndx != SHN_ABS || p->flip != 0x8015d74c) return false;
                continue;
            }
            if (s->st_shndx >= h->e_shnum) return false;
            const Elf32_Shdr *section = sections + s->st_shndx;
            uint32_t offset = s->st_value - section->sh_addr;
            if (offset >= section->sh_size || s->st_size > section->sh_size - offset) return false;
            if (b->size) {
                /* PAL is PSX_FPS_PAL = 0 (BSS). */
                if (section->sh_type != SHT_NOBITS || s->st_size != b->size) return false;
            } else {
                if (!s->st_size || !(section->sh_flags & SHF_EXECINSTR)) return false;
                const void *code = span(elf, (size_t)section->sh_offset + offset, s->st_size);
                bool overlay = b->address == &p->menu_input;
                if (!code || !matches(disc, overlay ? menu : exe, overlay ? offset : 2048 + s->st_value - h->e_entry,
                                      code, s->st_size)) return false;
            }
        }
    }
    for (size_t i = 0; i < sizeof bindings / sizeof *bindings; ++i)
        if (!*bindings[i].address) {
            fprintf(stderr, "[P] missing PSX symbol %s\n", bindings[i].name);
            return false;
        }
    p->quit = game + layout.quit;
    p->random = game + layout.random;
    p->playback = game + layout.playback;
    p->clock = game + layout.clock;
    p->ports = host + layout.ports;
    p->screen = host + layout.screen;
    return true;
}

bool psx_guest_load(PsxGuest *guest, const char *disc)
{
    const char *slash = strrchr(disc, '/');
    size_t dir = slash ? (size_t)(slash + 1 - disc) : 0;
    char path[4096];
    if (dir + sizeof "ship3out.elf" > sizeof path) return false;
    memcpy(path, disc, dir);
    strcpy(path + dir, "ship3out.elf");
    Image elf = map_file(path);
    Disc image = {0};
    *guest = (PsxGuest){0};
    bool ok = elf.data && open_disc(&image, disc, dir) && symbols(guest, elf, &image);
    if (!ok) fprintf(stderr, "[P] expected matching PAL disc and symbols: %s, %s\n", disc, path);
    if (elf.data) munmap((void *)elf.data, elf.size);
    if (image.file.data) munmap((void *)image.file.data, image.file.size);
    if (image.chd) chd_close(image.chd);
    free(image.hunk);
    return ok;
}
