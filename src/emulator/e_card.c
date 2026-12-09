#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "e_card.h"
#include "wipe/card_image.h"

/* GooseStation's libretro core names its shared slots itself. */
#define GOOSE_CARD_FILENAME "shared_card_%u.mcd"

const char *e_card_mount(ECardMount *mount, const char *directory, bool snapshot)
{
    if (snapshot) strcpy(mount->work, "/tmp/ship3out-e-card-XXXXXX");
    else if (snprintf(mount->work, sizeof mount->work, "%s/.goose-XXXXXX", directory) >= (int)sizeof mount->work) {
        mount->work[0] = 0;
        return NULL;
    }
    if (!mkdtemp(mount->work)) { mount->work[0] = 0; return NULL; }
    uint8_t image[MC_SIZE];
    for (unsigned i = 1; i <= 2; ++i) {
        char from[sizeof mount->work + 32], to[sizeof mount->work + 32];
        if (snprintf(from, sizeof from, "%s/" SHIP_CARD_FILENAME, directory, i) >= (int)sizeof from) break;
        snprintf(to, sizeof to, "%s/" GOOSE_CARD_FILENAME, mount->work, i);
        if (!mc_read(from, image) || !mc_save(to, image)) break;
        if (i == 2) return mount->work;
    }
    e_card_unmount(mount);
    return NULL;
}

bool e_card_commit(ECardMount *mount, const char *directory)
{
    for (unsigned i = 1; i <= 2; ++i) {
        if (!mount->inserted[i - 1]) continue;
        char from[sizeof mount->work + 32], to[sizeof mount->work + 32];
        snprintf(from, sizeof from, "%s/" GOOSE_CARD_FILENAME, mount->work, i);
        snprintf(to, sizeof to, "%s/" SHIP_CARD_FILENAME, directory, i);
        if (rename(from, to) != 0) return false;
    }
    return true;
}

void e_card_unmount(ECardMount *mount)
{
    if (!mount->work[0]) return;
    for (unsigned i = 1; i <= 2; ++i) {
        char path[sizeof mount->work + 32];
        snprintf(path, sizeof path, "%s/" GOOSE_CARD_FILENAME, mount->work, i);
        unlink(path);
    }
    rmdir(mount->work);
    mount->work[0] = 0;
}
