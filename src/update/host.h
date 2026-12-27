#ifndef SHIP_UPDATE_HOST_H
#define SHIP_UPDATE_HOST_H
#include "wipe/config.h"
#include <SDL3/SDL.h>
#include <time.h>

/* Only opt-in builds link the network client. */
int ship_update_supported(void);
int ship_update_check(int release);
int ship_update_install(const char *private_dir);
int ship_update_restart(void);

typedef struct {
    int page;
    SDL_Thread *worker;
    bool restart;
} StartupUpdate;

static int SDLCALL update_worker(void *context)
{
    if (!context) return ship_update_check(SHIP_RELEASE);
#ifdef __ANDROID__
    return ship_update_install(SDL_GetAndroidInternalStoragePath());
#else
    return ship_update_install("");
#endif
}

static inline void update_command(StartupUpdate *u, Config *cfg, unsigned op)
{
    if (u->page == UPDATE_CONSENT && op == LINK_UPDATE_DISABLE) {
        cfg->startup_updates = 0;
        u->page = config_save(cfg) ? 0 : UPDATE_FAILED;
    } else if ((u->page == UPDATE_CONSENT && op == LINK_UPDATE_ENABLE) || (u->page == UPDATE_DUE && op == LINK_UPDATE_CHECK)) {
        cfg->startup_updates = 1;
        cfg->last_update_check = time(NULL);
        u->worker = config_save(cfg) ? SDL_CreateThread(update_worker, "release-check", NULL) : NULL;
        u->page = u->worker ? UPDATE_CHECKING : UPDATE_FAILED;
    } else if (u->page > 0 && op == LINK_UPDATE_INSTALL) {
        u->worker = SDL_CreateThread(update_worker, "release-install", u);
        u->page = u->worker ? UPDATE_INSTALLING : UPDATE_FAILED;
    } else if ((u->page > 0 || u->page == UPDATE_FAILED) && op == LINK_UPDATE_DISMISS) u->page = 0;
}

#ifdef __ANDROID__
#include <jni.h>
static bool update_android_install(void)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 2) < 0) return false;
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID method = cls ? (*env)->GetMethodID(env, cls, "installUpdate", "()V") : NULL;
    if (method) (*env)->CallVoidMethod(env, activity, method);
    const bool ok = method && !(*env)->ExceptionCheck(env);
    if (!ok) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return ok;
}
#endif
static inline void update_poll(StartupUpdate *u)
{
    if (!u->worker || SDL_GetThreadState(u->worker) != SDL_THREAD_COMPLETE) return;
    int result;
    SDL_WaitThread(u->worker, &result);
    u->worker = NULL;
    if (result < 0) u->page = UPDATE_FAILED;
    else if (u->page == UPDATE_CHECKING) u->page = result;
#ifdef __ANDROID__
    else u->page = update_android_install() ? 0 : UPDATE_FAILED;
#else
    else u->restart = true;
#endif
}
#endif
