#ifndef SHIP_UPDATE_TRANSPORT_H
#define SHIP_UPDATE_TRANSPORT_H
#include <stdbool.h>
#include <stddef.h>

#define UPDATE_HOST "codeberg.org"
#define UPDATE_ORIGIN "https://" UPDATE_HOST
#define UPDATE_REPO "/hueponik/ship3out"
enum { UPDATE_LOCATION = 256 };
typedef bool (*UpdateWrite)(void *ctx, const void *bytes, size_t len);
/* Synchronous on the update worker. HEAD captures the first redirect; GET
 * follows HTTPS-only redirects and streams a 200 response to the bounded sink. */
bool ship_update_http(const char *path, UpdateWrite write, void *ctx, char *location);
#endif
