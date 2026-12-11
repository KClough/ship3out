#include "transport.h"
#include <windows.h>
#include <winhttp.h>

bool ship_update_http(const char *path, UpdateWrite write, void *ctx, char *location)
{
    WCHAR wide[512];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 512)) return false;
    HINTERNET session = WinHttpOpen(L"Ship3out updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    HINTERNET conn = session ? WinHttpConnect(session, L"codeberg.org", INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
    HINTERNET req = conn ? WinHttpOpenRequest(conn, location ? L"HEAD" : L"GET", wide, NULL, NULL, NULL, WINHTTP_FLAG_SECURE) : NULL;
    DWORD policy = location ? WINHTTP_OPTION_REDIRECT_POLICY_NEVER : WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    DWORD hops = 5, status = 0, size = sizeof status;
    bool ok = req && WinHttpSetTimeouts(req, 15000, 15000, 15000, 90000) &&
        WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy) &&
        WinHttpSetOption(req, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &hops, sizeof hops) &&
        WinHttpSendRequest(req, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(req, NULL) &&
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL);
    if (ok && location) {
        WCHAR value[UPDATE_LOCATION];
        size = sizeof value;
        ok = status >= 300 && status < 400 && WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, NULL, value, &size, NULL) &&
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, location, UPDATE_LOCATION, NULL, NULL) > 0;
    } else if (ok && status == 200) {
        char buf[32768];
        DWORD n;
        ULONGLONG start = GetTickCount64();
        do {
            ok = GetTickCount64() - start < 90000 && WinHttpReadData(req, buf, sizeof buf, &n) && (!n || write(ctx, buf, n));
        } while (ok && n);
    } else ok = false;
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    return ok;
}
