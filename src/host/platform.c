#define _GNU_SOURCE
#include "platform.h"
#ifdef __ANDROID__
#include "../android/back.h"
#include <jni.h>
#endif

#ifdef __ANDROID__
static SDL_AtomicInt android_back;
SDL_AtomicInt android_display_event;
/* Fold flex mode: half-opened with a horizontal hinge. Game above flex_top, touch controls below flex_bottom. */
SDL_AtomicInt android_flex_top, android_flex_bottom;

JNIEXPORT void JNICALL Java_org_ship3out_game_ShipActivity_flexFold(JNIEnv *env, jclass activity, jint top, jint bottom)
{
    (void)env;
    (void)activity;
    SDL_SetAtomicInt(&android_flex_bottom, bottom);
    SDL_SetAtomicInt(&android_flex_top, top);
}

JNIEXPORT void JNICALL Java_org_ship3out_game_ShipActivity_systemBack(JNIEnv *env, jclass activity)
{
    (void)env;
    (void)activity;
    SDL_SetAtomicInt(&android_back, 1);
}

bool ship_android_take_back(void)
{
    return SDL_SetAtomicInt(&android_back, 0) != 0;
}

JNIEXPORT void JNICALL Java_org_ship3out_game_ShipActivity_displayFrame(JNIEnv *env, jclass activity, jlong age_ns)
{
    (void)env;
    (void)activity;
    const Uint32 type = SDL_GetAtomicInt(&android_display_event);
    if (!type) return;
    const uint64_t now = SDL_GetTicksNS();
    /* Convert Choreographer's frame time to the simulation timer's epoch. */
    const uint64_t frame_ns = age_ns > 0 && (uint64_t)age_ns < now ? now - (uint64_t)age_ns : now;
    SDL_Event ev = {.common = {.type = type, .timestamp = frame_ns}};
    SDL_PushEvent(&ev);
}

bool android_set_frame_rate(float rate)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return false;
    if ((*env)->PushLocalFrame(env, 2) < 0) {
        (*env)->ExceptionClear(env);
        return false;
    }
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID method = cls ? (*env)->GetMethodID(env, cls, "setGameFrameRate", "(F)V") : NULL;
    if (method) (*env)->CallVoidMethod(env, activity, method, rate);
    const bool failed = (*env)->ExceptionCheck(env);
    if (failed) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return method && !failed;
}
#endif
