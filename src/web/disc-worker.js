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

function makeModule() {
    if (!chd) {
        importScripts(new URL('ship3out-disc-chd.js', base).href);
        chd = createShipCHD;
    }
    return chd({locateFile: name => new URL(name, base).href});
}

async function importMusicZip(file, storage, unpack, clean) {
    const {isMusicFile, musicFormats} = await import('./assets.js');
    return navigator.locks.request('ship3out-music', async () => {
        await clean(storage, true);
        const root = await storage.getDirectoryHandle('music', {create: true});
        const stem = file.name.slice(0, -4) || 'Music ZIP';
        let name = stem;
        for (let i = 2; ; ++i) {
            if (name !== '.' && name !== '..' && name.toLowerCase() !== 'original') {
                try { await root.getDirectoryHandle(name); }
                catch (error) {
                    if (error.name === 'NotFoundError') break;
                    if (error.name !== 'TypeMismatchError') throw error;
                }
            }
            name = `${stem} (${i})`;
        }
        const dir = await root.getDirectoryHandle(name, {create: true});
        try {
            await dir.getFileHandle('.ship3out-importing-zip', {create: true});
            const tracks = await unpack(file, dir, makeModule, isMusicFile, progress => postMessage({progress}));
            if (!tracks.size) throw new Error(`No supported music in ZIP. Expected ${musicFormats}.`);
            await dir.removeEntry('.ship3out-importing-zip');
            return tracks.size;
        } catch (error) {
            await root.removeEntry(name, {recursive: true});
            throw error;
        }
    });
}

async function importFiles(data) {
    let image, storage, id;
    try {
        const {cueImage, chdImage, extractImage} = await import('./disc-image.js');
        const {unpackZip, cleanZipImports} = await import('./zip.js');
        const root = await navigator.storage.getDirectory();
        storage = await root.getDirectoryHandle('ship3out', {create: true});
        if (data.musicZip) {
            postMessage({done: await importMusicZip(data.musicZip, storage, unpackZip, cleanZipImports)});
            return;
        }
        const descriptors = data.filter(file => /\.(cue|chd|zip)$/i.test(file.name));
        if (descriptors.length > 1) throw new Error('Select one disc image or ZIP at a time');
        if (descriptors.length) {
            pending = descriptors[0];
            files.clear();
        }
        for (const file of data) if (/\.bin$/i.test(file.name)) files.set(file.name.toLowerCase(), file);
        if (!pending) throw new Error('Select a CUE with its BIN files, a CHD, or a disc ZIP');
        let descriptor = pending, bins = files, stage;
        const archive = /\.zip$/i.test(pending.name);
        if (archive) {
            await cleanZipImports(storage, false);
            id = `disc-zip-${crypto.randomUUID()}`;
            stage = await storage.getDirectoryHandle(id, {create: true});
            const scratch = await stage.getDirectoryHandle('zip', {create: true});
            const members = await unpackZip(pending, scratch, makeModule, null, progress => postMessage({progress}));
            bins = new Map();
            for (const [key, handle] of members) {
                const file = await handle.getFile();
                if (/\.(cue|chd)$/.test(key)) descriptor = file;
                else bins.set(key, file);
            }
        }
        if (/\.cue$/i.test(descriptor.name)) {
            image = await cueImage(descriptor, bins);
            if (image.missing) {
                if (archive) throw new Error(`Missing BIN beside the CUE in ZIP: ${image.missing.join(', ')}`);
                postMessage({missing: image.missing});
                return;
            }
        } else {
            image = await chdImage(descriptor, makeModule);
        }
        if (!stage) {
            id = `disc-${crypto.randomUUID()}`;
            stage = await storage.getDirectoryHandle(id, {create: true});
        }
        const result = await extractImage(image, (path, bytes) => storageWrite(stage, path, bytes),
            musicCodecs ? getFlac : null, progress => postMessage({progress}));
        if (archive) {
            image.close?.();
            image = null;
            await stage.removeEntry('zip', {recursive: true});
        }
        let previous;
        try {
            previous = await (await (await storage.getFileHandle('active-disc')).getFile()).text();
        } catch (error) {
            if (error.name !== 'NotFoundError') throw error;
        }
        await storageWrite(storage, 'active-disc', id);
        id = null;
        if (/^disc-(zip-)?[0-9a-f-]{36}$/.test(previous ?? '')) {
            try { await storage.removeEntry(previous, {recursive: true}); }
            catch (error) { console.warn('Could not clean up the previous disc:', error); }
        }
        pending = null;
        files.clear();
        postMessage({done: result});
    } catch (error) {
        pending = null;
        files.clear();
        if (id) {
            try { await storage.removeEntry(id, {recursive: true}); }
            catch (cleanup) { console.warn('Could not clean up disc import:', cleanup); }
        }
        postMessage({error: error.message});
    } finally {
        image?.close?.();
    }
}

let busy = false;
onmessage = async ({data}) => {
    if (busy) return;
    busy = true;
    try {
        if (data.musicZip) await importFiles(data);
        else await navigator.locks.request('ship3out-disc-import', () => importFiles(data));
    } catch (error) {
        postMessage({error: error.message});
    } finally { busy = false; }
};
