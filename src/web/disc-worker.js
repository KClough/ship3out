let pending;
const files = new Map();
let flac, chd;
const base = self.location.href;

async function getFlac() {
    if (!flac) {
        self.FLAC_SCRIPT_LOCATION = new URL('.', base).href;
        importScripts(new URL('libflac.min.wasm.js', base).href);
        flac = new Promise(resolve => {
            if (Flac.isReady()) resolve(Flac);
            else Flac.onready = () => resolve(Flac);
        });
    }
    return flac;
}

async function storageWrite(dir, path, content) {
    const parts = path.split('/');
    const name = parts.pop();
    for (const part of parts) dir = await dir.getDirectoryHandle(part, {create: true});
    const handle = await dir.getFileHandle(name, {create: true});
    const writer = await handle.createWritable();
    try {
        if (content[Symbol.asyncIterator]) {
            for await (const chunk of content) await writer.write(chunk);
        } else {
            await writer.write(content);
        }
        await writer.close();
    } catch (error) {
        await writer.abort();
        throw error;
    }
}

let busy = false;
onmessage = async ({data}) => {
    if (busy) return;
    busy = true;
    let image, storage, id;
    try {
        const {cueImage, chdImage, extractImage} = await import('./disc-image.js');
        const descriptors = data.filter(file => /\.(cue|chd)$/i.test(file.name));
        if (descriptors.length > 1) throw new Error('Select one CUE or CHD at a time');
        if (descriptors.length) {
            pending = descriptors[0];
            files.clear();
        }
        for (const file of data) if (/\.bin$/i.test(file.name)) files.set(file.name.toLowerCase(), file);
        if (!pending) throw new Error('Select a CUE with its BIN files, or a CHD');
        if (/\.cue$/i.test(pending.name)) {
            image = await cueImage(pending, files);
            if (image.missing) {
                postMessage({missing: image.missing});
                return;
            }
        } else {
            if (!chd) {
                importScripts(new URL('ship3out-disc-chd.js', base).href);
                chd = createShipCHD;
            }
            image = await chdImage(pending, () => chd({locateFile: name => new URL(name, base).href}));
        }
        const root = await navigator.storage.getDirectory();
        storage = await root.getDirectoryHandle('ship3out', {create: true});
        id = `disc-${crypto.randomUUID()}`;
        const stage = await storage.getDirectoryHandle(id, {create: true});
        const result = await extractImage(image, (path, bytes) => storageWrite(stage, path, bytes),
            musicCodecs ? getFlac : null, progress => postMessage({progress}));
        let previous;
        try {
            previous = await (await (await storage.getFileHandle('active-disc')).getFile()).text();
        } catch (error) {
            if (error.name !== 'NotFoundError') throw error;
        }
        await storageWrite(storage, 'active-disc', id);
        id = null;
        if (/^disc-[0-9a-f-]{36}$/.test(previous ?? '')) {
            try { await storage.removeEntry(previous, {recursive: true}); }
            catch (error) { console.warn('Could not clean up the previous disc:', error); }
        }
        pending = null;
        files.clear();
        postMessage({done: result});
    } catch (error) {
        if (id) {
            try { await storage.removeEntry(id, {recursive: true}); }
            catch (cleanup) { console.warn('Could not clean up disc import:', cleanup); }
        }
        postMessage({error: error.message});
    } finally {
        image?.close?.();
        busy = false;
    }
};
