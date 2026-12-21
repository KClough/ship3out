/* Bind P's probes to the exact resident program and frontend overlay on disc.
 * src/psx/disc.py writes the former at 80010000 and the latter as MENU.BIN. */
#include "psx_guest.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* The guest is always little-endian ELF32, including on hosts (macOS)
 * without a system ELF header. Only the fields used below are named. */
enum { ET_EXEC = 2, EM_MIPS = 8, SHT_SYMTAB = 2, SHT_NOBITS = 8, SHF_EXECINSTR = 4, SHN_ABS = 0xfff1 };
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

/* As on the console, only the first directory sector is used. */
static Image iso_file(Image disc, const char *name)
{
    const uint8_t *volume = span(disc, 16 * 2048, 2048);
    if (!volume || memcmp(volume, "\1CD001", 6)) return (Image){0};
    uint32_t sector, length;
    memcpy(&sector, volume + 156 + 2, 4);
    const uint8_t *dir = span(disc, (size_t)sector * 2048, 2048);
    if (!dir) return (Image){0};
    for (unsigned i = 0; i + 33 <= 2048 && dir[i] >= 33 && i + dir[i] <= 2048; i += dir[i]) {
        const uint8_t *entry = dir + i;
        if (entry[32] != strlen(name) || 33 + entry[32] > entry[0] || memcmp(entry + 33, name, entry[32]))
            continue;
        memcpy(&sector, entry + 2, 4);
        memcpy(&length, entry + 10, 4);
        return (Image){span(disc, (size_t)sector * 2048, length), length};
    }
    return (Image){0};
}

static bool symbols(PsxGuest *p, Image elf, Image disc)
{
    const Elf32_Ehdr *h = span(elf, 0, sizeof *h);
    if (!h || memcmp(h->e_ident, "\177ELF\1\1\1", 7) || h->e_type != ET_EXEC || h->e_machine != EM_MIPS ||
        h->e_entry != 0x80010000 || h->e_shentsize != sizeof(Elf32_Shdr) || h->e_shoff % 4) return false;
    const Elf32_Shdr *sections = span(elf, h->e_shoff, h->e_shnum * sizeof *sections);
    if (!sections) return false;
    const Elf32_Shdr *table = NULL;
    for (unsigned i = 0; i < h->e_shnum; ++i)
        if (sections[i].sh_type == SHT_SYMTAB) table = &sections[i];
    if (!table || table->sh_link >= h->e_shnum || table->sh_entsize != sizeof(Elf32_Sym) || table->sh_offset % 4)
        return false;
    const Elf32_Shdr *strings = sections + table->sh_link;
    const char *names = span(elf, strings->sh_offset, strings->sh_size);
    const Elf32_Sym *syms = span(elf, table->sh_offset, table->sh_size);
    if (!syms || !names || !strings->sh_size || names[strings->sh_size - 1]) return false;

    Image exe = iso_file(disc, "SCES_S3O.EXE;1"), menu = iso_file(disc, "MENU.BIN;1");
    if (!exe.data || !menu.data || exe.size < 2048 || memcmp(exe.data, "PS-X EXE", 8)) return false;
    uint32_t stock = 0, game = 0, host = 0, fps = 0;
    struct Binding {
        const char *name;
        uint32_t *address;
        unsigned size; /* zero for code; object sizes guard the member offsets below */
    } bindings[] = {
        {"__stock_ram", &stock, 0}, {"psx_fps", &fps, 4},
        {"game", &game, 66496}, {"game_host", &host, 82568},
        {"psx_race_view", &p->race_view, 4},
        {"psx_racing", &p->racing, 1}, {"race_phase", &p->phase, 4},
        {"race_ships", &p->ships, 4}, {"race_racers", &p->racers, 16 * 768},
        {"race_racer_count", &p->racer_count, 2}, {"race_countdown_state", &p->countdown, 14},
        {"run_frontend", &p->frontend, 0}, {"ship_game_frontend_input", &p->menu_input, 0},
        {"load_course", &p->load_course, 0}, {"psx_restart", &p->restart, 0},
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
            if (b->address == &stock) {
                if (stock != 1 || s->st_shndx != SHN_ABS) return false;
                continue;
            }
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
                /* PAL is PSX_FPS_PAL = 0 (BSS); 30 FPS has an initializer. */
                if (section->sh_type != SHT_NOBITS || s->st_size != b->size) return false;
            } else {
                if (!s->st_size || !(section->sh_flags & SHF_EXECINSTR)) return false;
                const void *code = span(elf, (size_t)section->sh_offset + offset, s->st_size);
                const void *on_disc = b->address == &p->menu_input ? span(menu, offset, s->st_size) :
                    span(exe, 2048 + s->st_value - h->e_entry, s->st_size);
                if (!code || !on_disc || memcmp(code, on_disc, s->st_size)) return false;
            }
        }
    }
    for (size_t i = 0; i < sizeof bindings / sizeof *bindings; ++i)
        if (!*bindings[i].address) {
            fprintf(stderr, "[P] missing PSX symbol %s\n", bindings[i].name);
            return false;
        }
    /* MIPS o32 offsetof(ShipGame, ...) and offsetof(ShipGameHost, ...). */
    p->quit = game + 440;       /* session.quit */
    p->random = game + 10736;   /* random_pickup */
    p->playback = game + 30344; /* race.playback_mode */
    p->clock = game + 53740;    /* race.timing.ticks, not race.frame_clock */
    p->ports = host + 2384;     /* controller.ports[2][40] */
    p->screen = host + 34060;   /* frontend.screen */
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
    Image elf = map_file(path), iso = map_file(disc);
    *guest = (PsxGuest){0};
    bool ok = elf.data && iso.data && symbols(guest, elf, iso);
    if (!ok) fprintf(stderr, "[P] expected matching stock 2 MB PAL disc and symbols: %s, %s\n", disc, path);
    if (elf.data) munmap((void *)elf.data, elf.size);
    if (iso.data) munmap((void *)iso.data, iso.size);
    return ok;
}
