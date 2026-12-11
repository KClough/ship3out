#include "transport.h"
#include <SDL3/SDL.h>
#include <jni.h>
#include <stdint.h>

typedef struct { UpdateWrite write; void *ctx; } Sink;
/* The Java transfer calls this synchronously and never retains the sink. */
JNIEXPORT jboolean JNICALL Java_org_ship3out_game_UpdateActivity_updateChunk(JNIEnv *env, jclass cls, jlong handle, jbyteArray chunk, jint n)
{
    (void)cls;
    Sink *s = (Sink *)(intptr_t)handle;
    if (!s || n < 0 || n > (*env)->GetArrayLength(env, chunk)) return JNI_FALSE;
    jbyte *bytes = (*env)->GetByteArrayElements(env, chunk, NULL);
    if (!bytes) return JNI_FALSE;
    bool ok = s->write(s->ctx, bytes, (size_t)n);
    (*env)->ReleaseByteArrayElements(env, chunk, bytes, JNI_ABORT);
    return ok;
}

bool ship_update_http(const char *path, UpdateWrite write, void *ctx, char *location)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 6) < 0) return false;
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID method = cls ? (*env)->GetStaticMethodID(env, cls, "updateHttp", "(Ljava/lang/String;J)Ljava/lang/String;") : NULL;
    Sink sink = {write, ctx};
    jstring p = method ? (*env)->NewStringUTF(env, path) : NULL;
    jstring result = p ? (*env)->CallStaticObjectMethod(env, cls, method, p, location ? (jlong)0 : (jlong)(intptr_t)&sink) : NULL;
    bool ok = !(*env)->ExceptionCheck(env) && result;
    if (ok && location) {
        const char *value = (*env)->GetStringUTFChars(env, result, NULL);
        ok = value && SDL_strlcpy(location, value, UPDATE_LOCATION) < UPDATE_LOCATION;
        if (value) (*env)->ReleaseStringUTFChars(env, result, value);
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return ok;
}
