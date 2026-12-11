#include "disc_zip.h"
#include <string.h>

static unsigned fold(unsigned c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

static bool same(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) if (fold((unsigned char)a[i]) != fold((unsigned char)b[i])) return false;
    return true;
}

static bool suffix(const char *name, const char *ext)
{
    size_t n = strlen(name);
    return n >= 4 && same(name + n - 4, ext, 4);
}

/* Keep the same output paths on POSIX, Windows and browser storage. Never
 * interpret a ZIP entry as a link, drive name, device or alternate stream. */
bool disc_zip_safe_path(const char *path)
{
    for (;;) {
        const char *end = strchr(path, '/');
        size_t n = end ? (size_t)(end - path) : strlen(path);
        if (!n || n > 255 || *path == '.' || path[n-1] == ' ' || path[n-1] == '.') return false;
        size_t stem = 0;
        while (stem < n && path[stem] != '.') ++stem;
        while (stem && path[stem-1] == ' ') --stem;
        if (stem == 3 && (same(path,"con",3) || same(path,"prn",3) || same(path,"aux",3) || same(path,"nul",3))) return false;
        if ((stem == 4 && path[3] >= '0' && path[3] <= '9') ||
            (stem == 5 && (unsigned char)path[3] == 0xc2 && strchr("\xb9\xb2\xb3", path[4])))
            if (same(path,"com",3) || same(path,"lpt",3)) return false;
        for (size_t i = 0; i < n; ++i)
            if ((unsigned char)path[i] < 32 || strchr("\\:\"<>|?*", path[i])) return false;
        if (!end) return true;
        path = end + 1;
    }
}

static bool metadata(const char *path)
{
    return !strncmp(path,"__MACOSX/",9) || !strncmp(path,"._",2) || strstr(path,"/._") != NULL;
}

static bool entry_name(DiscZip *zip, mz_uint i, mz_zip_archive_file_stat *entry)
{
    return mz_zip_reader_file_stat(&zip->reader, i, entry) &&
        mz_zip_reader_get_filename(&zip->reader, i, NULL, 0) == strlen(entry->m_filename) + 1;
}

const char *disc_zip_scan(DiscZip *zip)
{
    zip->remaining = zip->music ? 4ULL << 30 : 1ULL << 30;
    if (zip->music) return NULL;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip->reader); ++i) {
        mz_zip_archive_file_stat entry;
        if (!entry_name(zip, i, &entry)) return "Invalid or excessively long ZIP member name";
        const char *name = entry.m_filename;
        if (entry.m_is_directory || metadata(name) || (!suffix(name,".cue") && !suffix(name,".chd"))) continue;
        if (*zip->descriptor) return "ZIP contains multiple disc images; select an archive with just one CUE or CHD";
        if (!disc_zip_safe_path(name)) return "Unsafe disc image path in ZIP";
        strcpy(zip->descriptor, name);
        zip->index = i;
        const char *slash = strrchr(name, '/');
        zip->prefix = slash ? (size_t)(slash + 1 - name) : 0;
        zip->cue = suffix(name,".cue");
    }
    return *zip->descriptor ? NULL : "No disc image in ZIP: expected a CHD or a CUE with its BIN files";
}

const char *disc_zip_member(DiscZip *zip, mz_uint i, mz_zip_archive_file_stat *entry)
{
    if (!entry_name(zip, i, entry)) return "";
    const char *name = entry->m_filename;
    if (entry->m_is_directory || metadata(name)) return NULL;
    if (zip->music) {
        if (!zip->music(name) || !entry->m_uncomp_size) return NULL;
    } else {
        if (i != zip->index && (!zip->cue || !suffix(name,".bin") || strncmp(name, zip->descriptor, zip->prefix) ||
                                strchr(name + zip->prefix, '/'))) return NULL;
        name += zip->prefix;
    }
    if (!disc_zip_safe_path(name) || entry->m_uncomp_size > zip->remaining ||
        (!zip->music && i == zip->index && zip->cue && entry->m_uncomp_size > (1U << 20))) return "";
    zip->remaining -= entry->m_uncomp_size;
    return name;
}
