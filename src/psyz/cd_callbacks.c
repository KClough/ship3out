/* Native libcd callback ownership. */
#include "cd_stream.h"
#include <libapi.h>
#include <libetc.h>

CdlCB CD_cbsync, CD_cbready;

CdlCB CdSyncCallback(CdlCB callback)
{
    CdlCB previous = CD_cbsync;
    CD_cbsync = callback;
    return previous;
}

CdlCB CdReadyCallback(CdlCB callback)
{
    CdlCB previous = CD_cbready;
    CD_cbready = callback;
    return previous;
}

void *CdDataCallback(void (*callback)())
{
    return DMACallback(3, callback);
}

#include "../../third_party/psyz/decomp/src/libcd/c_003.c"
