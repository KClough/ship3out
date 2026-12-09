// M runs on a thread of the window; the page's asset reader runs on the
// browser's main thread. M's thread waits while the page reads.
addToLibrary({
    // Reads up to `bytes` at `offset` into `buffer`; at offset -1, the size.
    ship_web_asset_io__deps: ['$UTF8ToString'],
    ship_web_asset_io__proxy: 'sync',
    ship_web_asset_io__async: 'auto',
    ship_web_asset_io: (path, offset, buffer, bytes) =>
        Module['assetIO'](UTF8ToString(path), offset, bytes).then(data => {
            if (typeof data === 'number') return data;
            HEAPU8.set(data, buffer);
            return data.length;
        }, error => {
            err(error.message);
            return -1;
        }),
});
