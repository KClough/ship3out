#include "../src/update/release.c"
#include <curl/curl.h>
#include <assert.h>

/* Route the real libcurl transfers to the test's private loopback origin. */
static const char *origin;
CURLcode __real_curl_easy_perform(CURL *c);
CURLcode __wrap_curl_easy_perform(CURL *c)
{
    char *url = NULL, local[256];
    assert(!curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &url));
    const char prefix[] = UPDATE_ORIGIN UPDATE_REPO;
    assert(url && !strncmp(url, prefix, sizeof prefix-1));
    SDL_snprintf(local, sizeof local, "%s%s", origin, url + sizeof prefix - 1);
    assert(!curl_easy_setopt(c, CURLOPT_URL, local));
    assert(!curl_easy_setopt(c, CURLOPT_NOPROXY, "*"));
    return __real_curl_easy_perform(c);
}

static void contents(const char *path, const char *text)
{
    size_t len;
    char *data = SDL_LoadFile(path, &len);
    assert(data && len == strlen(text) && !memcmp(data, text, len));
    SDL_free(data);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    origin = argv[1];
    assert(ship_update_supported());
    size_t size;
    unsigned char *key = SDL_LoadFile("public.pem", &size);
    assert(key && size <= INT_MAX);
    assert(check_release(7, key, size) == 0);
    assert(ship_update_check(6) == -1); /* Wrong signing key. */
    assert(!rename("SHA512SUMS", "saved") && SDL_SaveFile("SHA512SUMS", "changed", 7));
    assert(check_release(6, key, size) == -1 && ship_update_install("") == -1);
    assert(!rename("saved", "SHA512SUMS"));
    assert(check_release(6, key, size) == 7);
    assert(!rename("payload", "saved") && SDL_SaveFile("payload", "tampered", 8));
    assert(ship_update_install("") == -1);
    contents(target, "installed");
    assert(!rename("saved", "payload"));
    assert(!ship_update_install(""));
    contents(target, "replacement");
    assert(!access(target, X_OK));
    SDL_free(key);
    return 0;
}
