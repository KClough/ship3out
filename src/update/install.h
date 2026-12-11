/* Install only into supported package layouts. All downloaded bytes stay in
 * a newly created adjacent directory until the signed digest matches. */
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif
#if defined(_WIN32) || (!defined(__APPLE__) && !defined(__ANDROID__))
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_TIME
#include "miniz.h"

static bool extract(const char *archive, const char *next, const char *member)
{
    mz_zip_archive zip = {0};
    if (!mz_zip_reader_init_file(&zip, archive, 0)) return false;
    int i = mz_zip_reader_locate_file(&zip, member, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE);
    mz_zip_archive_file_stat st;
    bool ok = i >= 0 && mz_zip_reader_file_stat(&zip, i, &st) && !st.m_is_directory &&
        st.m_uncomp_size <= MAX_DOWNLOAD && mz_zip_reader_extract_to_file(&zip, i, next, 0);
    mz_zip_reader_end(&zip);
    return ok;
}
#endif

/* Refuse overlong paths rather than installing at a truncated name. */
enum { PATH_CAP = 4096 };
static char target[PATH_CAP];
static bool join(char *out, const char *dir, const char *name)
{
    int len = SDL_snprintf(out, PATH_CAP, "%s/%s", dir, name);
    return len > 0 && len < PATH_CAP;
}

int ship_update_supported(void)
{
#ifdef __ANDROID__
    return true;
#elif defined(_WIN32)
    WCHAR w[32768];
    DWORD len = GetModuleFileNameW(NULL, w, SDL_arraysize(w));
    return len && len < SDL_arraysize(w) && WideCharToMultiByte(CP_UTF8, 0, w, -1, target, sizeof target, NULL, NULL);
#elif defined(__APPLE__)
    char exe[PATH_CAP];
    uint32_t size = sizeof exe;
    if (_NSGetExecutablePath(exe, &size) || !realpath(exe, target)) return false;
    const char suffix[] = ".app/Contents/MacOS/ship3out";
    size_t len = strlen(target);
    if (len < sizeof suffix - 1 || strcmp(target + len - (sizeof suffix - 1), suffix)) return false;
    target[strlen(target) - strlen("/Contents/MacOS/ship3out")] = 0;
    return true;
#else
    const char *file = SDL_getenv("APPIMAGE"), *dir = SDL_getenv("APPDIR");
    return dir && *dir && file && *file == '/' && SDL_strlcpy(target, file, sizeof target) < sizeof target;
#endif
}

#ifdef _WIN32
static bool make_stage(const char *parent, char *stage)
{
    for (unsigned i = 0; i < 32; i++) {
        char leaf[64];
        SDL_snprintf(leaf, sizeof leaf, ".ship3out-update-%lu-%08x", (unsigned long)GetCurrentProcessId(), SDL_rand_bits());
        if (!join(stage, parent, leaf)) return false;
        wchar_t w[PATH_CAP];
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, stage, -1, w, PATH_CAP)) return false;
        if (!_wmkdir(w)) return true;
        if (errno != EEXIST) break;
    }
    return false;
}

static bool windows_swap(const char *stage)
{
    /* The mapped executable cannot be replaced until this process exits.
     * Pass paths as data, never as PowerShell expressions. */
    static const char script[] = "$ErrorActionPreference='Stop';"
        "$p=Get-Process -Id $env:SHIP_UPDATE_PID -ErrorAction SilentlyContinue;if($p){$p.WaitForExit()};"
        "$s=$env:SHIP_UPDATE_STAGE;$t=$env:SHIP_UPDATE_TARGET;$b=Join-Path $s previous.exe;"
        "[IO.File]::Replace((Join-Path $s next),$t,$b);"
        "try{Start-Process -FilePath $t}catch{[IO.File]::Copy($b,$t,$true);throw};"
        "Remove-Item -LiteralPath $s -Recurse -Force";
    char ps[PATH_CAP], pid[32];
    const char *root = SDL_getenv("SystemRoot");
    if (!root || !join(ps, root, "System32/WindowsPowerShell/v1.0/powershell.exe")) return false;
    SDL_snprintf(pid, sizeof pid, "%lu", (unsigned long)GetCurrentProcessId());
    const char *args[] = {ps,"-NoProfile","-NonInteractive","-Command",script,NULL};
    SDL_Environment *env = SDL_CreateEnvironment(true);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_Process *p = NULL;
    if (props && env && SDL_SetEnvironmentVariable(env,"SHIP_UPDATE_PID",pid,true) &&
        SDL_SetEnvironmentVariable(env,"SHIP_UPDATE_TARGET",target,true) && SDL_SetEnvironmentVariable(env,"SHIP_UPDATE_STAGE",stage,true) &&
        SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ARGS_POINTER,args) &&
        SDL_SetPointerProperty(props,SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER,env) &&
        SDL_SetBooleanProperty(props,SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN,true)) p = SDL_CreateProcessWithProperties(props);
    bool ok = p != NULL;
    SDL_DestroyProcess(p);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    return ok;
}
#else
static bool make_stage(const char *parent, char *stage)
{
    return join(stage, parent, ".ship3out-update-XXXXXX") && mkdtemp(stage);
}
#endif

#ifdef __APPLE__
static bool run(char *const *args)
{
    pid_t pid;
    if (posix_spawn(&pid, args[0], NULL, NULL, args, environ)) return false;
    int st;
    while (waitpid(pid, &st, 0) < 0) if (errno != EINTR) return false;
    return WIFEXITED(st) && !WEXITSTATUS(st);
}
#endif

static bool apply(const char *archive, const char *stage, const char *parent, bool *keep)
{
    char next[PATH_CAP];
#ifdef __ANDROID__
    (void)stage; (void)keep;
    return join(next, parent, "ship3out-update.apk") && !rename(archive, next);
#elif defined(__APPLE__)
    (void)parent;
    char backup[PATH_CAP];
    if (!join(next, stage, "Ship3out.app") || !join(backup, stage, "previous.app") ||
        !run((char *[]){"/usr/bin/ditto","-x","-k",(char *)archive,(char *)stage,NULL}) ||
        !run((char *[]){"/usr/bin/codesign","--verify","--deep",next,NULL}) || rename(target, backup)) return false;
    if (!rename(next, target)) return true;
    if (rename(backup, target)) { *keep = true; SDL_Log("Previous app retained at %s", backup); }
    return false;
#elif defined(_WIN32)
    (void)parent;
    if (!join(next, stage, "next") || !extract(archive, next, "ship3out.exe") || !windows_swap(stage)) return false;
    *keep = true;
    return true;
#else
    (void)parent; (void)keep;
    char member[80];
    SDL_snprintf(member, sizeof member, "ship3out-v%d-linux-" CPU ".AppImage", offered);
    return join(next, stage, "next") && extract(archive, next, member) && !chmod(next, 0755) && !rename(next, target);
#endif
}

int ship_update_install(const char *private_dir)
{
    if (!offered) return -1;
    char parent[PATH_CAP], stage[PATH_CAP], archive[PATH_CAP], name[80];
#ifdef __ANDROID__
    if (!private_dir || !*private_dir || SDL_strlcpy(parent, private_dir, sizeof parent) >= sizeof parent) return -1;
#else
    (void)private_dir;
    SDL_strlcpy(parent, target, sizeof parent);
    char *slash = strrchr(parent, '/');
#ifdef _WIN32
    char *back = strrchr(parent, '\\');
    if (back && (!slash || back > slash)) slash = back;
#endif
    if (!slash) return -1;
    *slash = 0;
#endif
    if (!make_stage(parent, stage)) return -1;
    SDL_snprintf(name, sizeof name, "ship3out-v%d-" SUFFIX, offered);
    bool keep = false;
    bool ok = join(archive, stage, "download") && download(name, archive) && apply(archive, stage, parent, &keep);
    if (!keep) {
#ifdef __APPLE__
        run((char *[]){"/bin/rm","-rf",stage,NULL});
#else
        char path[PATH_CAP];
        if (join(path, stage, "next")) SDL_RemovePath(path);
        if (join(path, stage, "download")) SDL_RemovePath(path);
        SDL_RemovePath(stage);
#endif
    }
    return ok ? 0 : -1;
}

int ship_update_restart(void)
{
#if defined(__ANDROID__) || defined(_WIN32)
    return 0; /* System installer or replacement helper owns restart. */
#else
    const char *exe = target;
#ifdef __APPLE__
    char path[PATH_CAP];
    if (!join(path, target, "Contents/MacOS/ship3out")) return 1;
    exe = path;
#endif
    execl(exe, exe, (char *)NULL);
    return 1;
#endif
}
