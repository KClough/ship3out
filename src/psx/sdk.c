#include <stddef.h>
#include <kernel.h>
#include <libcd.h>
#include <libgpu.h>
#include <libspu.h>

/* The binary SDK reads these structures directly from the game's memory. */
_Static_assert(sizeof(OT_TYPE) == 4 && sizeof(DRAWENV) == 0x5c, "libgpu packet layout");
_Static_assert(sizeof(CdlFILE) == 24 && offsetof(CdlFILE, name) == 8, "libcd file layout");
_Static_assert(sizeof(struct DIRENTRY) == 40 && offsetof(struct DIRENTRY, size) == 24,
               "BIOS directory entry layout");
_Static_assert(sizeof(SpuVoiceAttr) == 64 && offsetof(SpuVoiceAttr, addr) == 28 &&
               offsetof(SpuVoiceAttr, adsr2) == 60, "libspu voice layout");
_Static_assert(sizeof(SpuCommonAttr) == 40 && offsetof(SpuCommonAttr, cd) == 16,
               "libspu common layout");
_Static_assert(sizeof(SpuReverbAttr) == 20, "libspu reverb layout");

/* SCES_028.45 linked SetTile but inlined the one-pixel variant. */
void SetTile1(TILE_1 *tile)
{
    setTile1(tile);
}
