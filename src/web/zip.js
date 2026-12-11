// A closed tab releases its Web Lock even if its worker never ran finally.
// The caller holds the corresponding lock; never retire the active disc.
export async function cleanZipImports(storage, music) {
    if (music) {
        let root;
        try { root = await storage.getDirectoryHandle('music'); }
        catch (error) { if (error.name === 'NotFoundError') return; throw error; }
        for await (const [name, folder] of root.entries()) {
            if (folder.kind !== 'directory' || name === 'original') continue;
            try { await folder.getFileHandle('.ship3out-importing-zip'); }
            catch (error) { if (error.name === 'NotFoundError') continue; throw error; }
            await root.removeEntry(name, {recursive: true});
        }
    } else {
        let active;
        try { active = await (await (await storage.getFileHandle('active-disc')).getFile()).text(); }
        catch (error) { if (error.name !== 'NotFoundError') throw error; }
        for await (const name of storage.keys())
            if (/^disc-zip-[0-9a-f-]{36}$/.test(name) && name !== active)
                await storage.removeEntry(name, {recursive: true});
    }
}

// A worker owns the synchronous output handle. Disc-sized BINs never live in the JS heap.
export async function unpackZip(file, directory, makeModule, musicFilter, progress) {
    const mod = await makeModule();
    mod.FS.mkdir('/archive');
    mod.FS.mount(mod.WORKERFS, {blobs: [{name: 'input.zip', data: file}]}, '/archive');
    const files = new Map();
    try {
        mod.zipMusicFile = musicFilter;
        const error = mod._zip_open(Boolean(musicFilter));
        if (error) throw new Error(mod.UTF8ToString(error));
        const count = mod._zip_count();
        for (let i = 0; i < count; ++i) {
            const ptr = mod._zip_name(i);
            if (!ptr) continue;
            const path = mod.UTF8ToString(ptr);
            if (!path) throw new Error('Unsafe path or oversized file in ZIP');
            const key = path.toLowerCase();
            if (files.has(key)) throw new Error(`Duplicate filename in ZIP: ${path}`);
            progress(`Unpacking ${path}`);
            let dir = directory;
            const parts = path.split('/'), name = parts.pop();
            for (const part of parts) dir = await dir.getDirectoryHandle(part, {create: true});
            const handle = await dir.getFileHandle(name, {create: true});
            const output = await handle.createSyncAccessHandle();
            try {
                mod.zipOutput = output;
                const failure = mod._zip_extract(i);
                if (failure) throw new Error(`Could not unpack ${path}: ${mod.zipError || mod.UTF8ToString(failure)}`);
            } finally {
                mod.zipOutput = null;
                output.close();
            }
            files.set(key, handle);
        }
        return files;
    } finally {
        mod._zip_close();
        mod.FS.unmount('/archive');
    }
}
