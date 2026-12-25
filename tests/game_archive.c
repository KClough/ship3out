/* Real NFE archive and original ISO metadata lookup; no file/CD/heap mocks. */
#define _POSIX_C_SOURCE 200809L
#include "resources.h"
#include "file_io.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "test_assets.h"

#define TEMP_BYTES 0x70000
#define MAIN_BYTES 0x20000
static heap_blk *temp, *main_heap;
static ShipFiles files;
static char files_root[sizeof test_assets + 8];
#define LIVE(x) (x)
static void initialize(void)
{
    temp = malloc(TEMP_BYTES); main_heap = malloc(MAIN_BYTES); assert(temp && main_heap);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX);
#endif
}
static void arenas(void)
{
    memset(temp, 0xa5, TEMP_BYTES); memset(main_heap, 0xa5, MAIN_BYTES);
    ship_heap_init(temp, TEMP_BYTES, main_heap, MAIN_BYTES);
}
static void open_archive(const char *path)
{
    ship_archive_open(&files, path);
}
static u32 entry_size(void)
{
    return ship_archive_entry_size();
}
static void *fetch(unsigned mode)
{
    return ship_archive_entry(mode);
}
static void unwind(unsigned skip)
{
    (void)skip; ship_archive_next();
}
static u32 cursor(void)
{
    return ship_archive.next;
}
int main(int argc, char **argv)
{
    test_assets_require("check-game-archive", (const char *const[]){"files/WIPEOUT3/NFE.PB", NULL});
    test_asset_path(files_root, sizeof files_root, "files"); files.root = files_root;
    assert(argc == 2); initialize(); FILE *capture = fopen(argv[1], "wb"); assert(capture);
    const u32 lengths[] = {3419, 192, 192, 20464, 52048, 136228};
    unsigned cases = 0;
    for (unsigned mode = 0; mode < 2; ++mode) {
        arenas(); open_archive("c:\\wipeout3\\nfe.pb");
        assert(cursor() == 5);
        assert(ship_archive_count() == 6);
        for (unsigned n = 6; n-- > 0;) {
            u32 length = entry_size(); assert(length == lengths[n]);
            u8 *payload = fetch(mode); assert(payload);
            assert(fwrite(&length, 4, 1, capture) == 1 && fwrite(payload, length, 1, capture) == 1);
            /* Owned rear results survive the cursor moving on. */
            u8 *saved = malloc(length); assert(saved); memcpy(saved, payload, length);
            unwind(0); assert(cursor() == n - 1);
            if (mode) {
                assert(memcmp(saved, payload, length) == 0);
                assert((uintptr_t)payload % _Alignof(heap_blk) == 0);
                ship_heap_free(temp, (uintptr_t)payload);
            } else if (!n) {
                /* Menu lines still reference the last entry after advance,
                 * including while the loading arena is repurposed. */
                arenas();
                assert(memcmp(saved, payload, length) == 0);
            }
            free(saved); ++cases;
        }
        assert(entry_size() == 0 && fetch(0) == NULL);
        assert(!temp->flag && !temp->next && temp->used == TEMP_BYTES - sizeof *temp);
    }
    /* Replacing a partially read archive must release its current loan. */
    open_archive("c:\\wipeout3\\nfe.pb");
    assert(fetch(0));
    open_archive("c:\\wipeout3\\nfe.pb");
    assert(!temp->flag && !temp->next && temp->used == TEMP_BYTES - sizeof *temp);
    /* Non-fetching consumption also sees NFE's genuine four-byte-only offset
     * 2492. A wider native header must never be constructed at that address. */
    arenas(); open_archive("c:\\wipeout3\\nfe.pb");
    while (cursor() != UINT32_MAX) { unwind(1); ++cases; }
    assert(!temp->flag && !temp->next && temp->used == TEMP_BYTES - sizeof *temp);
    ship_archive_close();
    assert(fclose(capture) == 0);
    free(temp); free(main_heap);
    printf("archive: %u real NFE load/reverse/unwind cases passed, pointer=%zu\n", cases, sizeof(void *));
    return 0;
}
