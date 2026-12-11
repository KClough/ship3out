#include "transport.h"
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

typedef struct { UpdateWrite write; void *ctx; } Sink;
static size_t body(char *p, size_t unit, size_t count, void *user)
{
    Sink *s = user;
    size_t n = unit * count; /* libcurl specifies unit == 1. */
    return s->write(s->ctx, p, n) ? n : 0;
}

bool ship_update_http(const char *path, UpdateWrite write, void *ctx, char *location)
{
    char url[512];
    int len = snprintf(url, sizeof url, UPDATE_ORIGIN "%s", path);
    if (len < 0 || (size_t)len >= sizeof url) return false;
    CURL *c = curl_easy_init();
    if (!c) return false;
    Sink s = {write, ctx};
    long status = 0;
    bool ok = !curl_easy_setopt(c, CURLOPT_URL, url) && !curl_easy_setopt(c, CURLOPT_USERAGENT, "Ship3out updater") &&
        !curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L) && !curl_easy_setopt(c, CURLOPT_TIMEOUT, 90L) &&
        !curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L) && !curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L) &&
        !curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https") && !curl_easy_setopt(c, CURLOPT_NOBODY, location ? 1L : 0L) &&
        !curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, location ? 0L : 1L) && !curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, body) &&
        !curl_easy_setopt(c, CURLOPT_WRITEDATA, &s) && !curl_easy_perform(c) && !curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (ok && location) {
        char *redirect = NULL;
        ok = status >= 300 && status < 400 && !curl_easy_getinfo(c, CURLINFO_REDIRECT_URL, &redirect) && redirect && strlen(redirect) < UPDATE_LOCATION;
        if (ok) strcpy(location, redirect);
    } else ok = ok && status == 200;
    curl_easy_cleanup(c);
    return ok;
}
