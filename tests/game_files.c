/* Extracted-disc loading, tails, paths and handle ownership. */
#define _POSIX_C_SOURCE 200809L
#include "files.h"
#include "file_io.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SPAN 8224
static uint8_t *output;
static char root[1024];
static ShipFiles files;
static uint32_t load(const char *path)
{
    return ship_read_file(&files, path, output + 4);
}
static uint32_t open_file(const char *path)
{
    ShipFile *file = ship_file_open(&files, path, NULL);
    return file ? (uint32_t)(file - files.handles + 1) : UINT32_MAX;
}
static void close_file(uint32_t fd)
{
    ship_file_close(ship_file_handle(&files, fd));
}
static uint32_t read_sector(uint32_t fd)
{
    return ship_file_read(ship_file_handle(&files, fd), output + 4, 1);
}
static uint8_t pattern(unsigned i) { return (uint8_t)(i * 61 + (i >> 5) + 19); }
static void write_file(const char *name, unsigned length)
{
    char path[1200]; assert(snprintf(path, sizeof path, "%s/%s", root, name) > 0);
    FILE *file = fopen(path, "wb"); assert(file);
    for (unsigned i = 0; i < length; ++i) assert(fputc(pattern(i), file) != EOF);
    assert(fclose(file) == 0);
}
static void snapshot(FILE *capture, uint32_t size)
{
    assert(fwrite(&size, sizeof size, 1, capture) == 1);
    assert(fwrite(output, SPAN, 1, capture) == 1);
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    char temporary[] = "/tmp/ship3out-files-XXXXXX"; assert(mkdtemp(temporary));
    assert(snprintf(root, sizeof root, "%s/files", temporary) > 0);
    assert(mkdir(root, 0700) == 0);
    char directory[1200]; snprintf(directory, sizeof directory, "%s/DIR", root);
    assert(mkdir(directory, 0700) == 0);
    char manifest[1200]; snprintf(manifest, sizeof manifest, "%s/manifest.txt", temporary);
    FILE *index = fopen(manifest, "w"); assert(index);
    assert(fputs("0 1 1 data BOUNDARY.BIN\n", index) >= 0 && fclose(index) == 0);
    files.root = root;
    output = malloc(SPAN); assert(output);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)output > UINT32_MAX);
#endif
    FILE *capture = fopen(argv[1], "wb"); assert(capture);
    const unsigned lengths[] = {0, 1, 2, 3, 4, 2047, 2048, 2049, 4095, 4096, 4097, 8191};
    const char *aliases[] = {"c:\\boundary.bin", "C:/BOUNDARY.BIN;1", "\\\\boundary.bin\\", "boundary.bin"};
    unsigned cases = 0;
    for (unsigned n = 0; n < sizeof lengths / sizeof *lengths; ++n) {
        unsigned length = lengths[n]; write_file("BOUNDARY.BIN", length);
        assert(ship_file_size(&files, aliases[0]) == length);
        for (unsigned alias = 0; alias < sizeof aliases / sizeof *aliases; ++alias) {
            memset(output, 0xa5, SPAN);
            uint32_t loaded = load(aliases[alias]); assert(loaded == length);
            unsigned rounded = (length + 3) & ~3u;
            for (unsigned i = 0; i < SPAN; ++i) {
                uint8_t expected = i < 4 || i >= rounded + 4 ? 0xa5 :
                                   i < length + 4 ? pattern(i - 4) : 0;
                assert(output[i] == expected);
            }
            snapshot(capture, loaded); ++cases;
        }
    }
    assert(open_file("c:\\dir\\") == UINT32_MAX);
    assert(ship_file_size(&files, "c:\\dir\\") == 0);
    ++cases;
    memset(output, 0xa5, SPAN); assert(load("c:\\MISSING.BIN") == 0);
    for (unsigned i = 0; i < SPAN; ++i) assert(output[i] == 0xa5);
    snapshot(capture, 0); ++cases;
    uint32_t descriptors[SHIP_FILE_HANDLES];
    for (unsigned i = 0; i < SHIP_FILE_HANDLES; ++i) {
        descriptors[i] = open_file("BOUNDARY.BIN"); assert(descriptors[i] == i + 1);
    }
    assert(open_file("BOUNDARY.BIN") == UINT32_MAX);
    memset(output, 0xa5, SPAN); assert(load("BOUNDARY.BIN") == 0);
    for (unsigned i = 0; i < SPAN; ++i) assert(output[i] == 0xa5);
    snapshot(capture, 0); ++cases;
    close_file(descriptors[5]); assert(open_file("BOUNDARY.BIN") == descriptors[5]);
    for (unsigned i = 0; i < SHIP_FILE_HANDLES; ++i) close_file(descriptors[i]);
    write_file("BOUNDARY.BIN", 3);
    uint32_t fd = open_file("BOUNDARY.BIN"); assert(fd == 1);
    memset(output, 0xa5, SPAN); assert(read_sector(fd) == 1);
    for (unsigned i = 0; i < SHIP_FILE_SECTOR; ++i)
        assert(output[i + 4] == (i < 3 ? pattern(i) : 0));
    snapshot(capture, SHIP_FILE_SECTOR); ++cases;
    memset(output, 0xa5, SPAN); assert(read_sector(fd) == 1);
    for (unsigned i = 0; i < SHIP_FILE_SECTOR; ++i) assert(output[i + 4] == 0);
    snapshot(capture, SHIP_FILE_SECTOR); ++cases;
    close_file(fd); memset(output, 0xa5, SPAN); assert(read_sector(fd) == 0);
    for (unsigned i = 0; i < SPAN; ++i) assert(output[i] == 0xa5);
    snapshot(capture, 0); ++cases;
    /* The byte-buffer API has no host-word alignment prerequisite. */
    memset(output, 0xa5, SPAN); assert(ship_read_file(&files, "BOUNDARY.BIN", output + 1) == 3);
    assert(output[0] == 0xa5 && output[1] == pattern(0) && output[2] == pattern(1));
    assert(output[3] == pattern(2) && output[4] == 0 && output[5] == 0xa5);
    assert(ship_file_size(&files, "MISSING.BIN") == 0); free(output);
    assert(fclose(capture) == 0);
    char path[1200]; snprintf(path, sizeof path, "%s/BOUNDARY.BIN", root); assert(unlink(path) == 0);
    assert(rmdir(directory) == 0 && rmdir(root) == 0 && unlink(manifest) == 0 && rmdir(temporary) == 0);
    printf("files: %u real file/path/tail/ownership cases passed, pointer=%zu\n", cases, sizeof(void *));
    return 0;
}
