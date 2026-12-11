const CHUNK = 256 * 1024;
const CACHE = 'ship3out-assets-v1';
const MUSIC_DIR = 'music';
const MUSIC_LOCK = 'ship3out-music';
export const musicFormats = musicCodecs ? 'WAV, FLAC, MP3, AAC/M4A, ALAC, Ogg, Opus, AIFF, WMA or WebM audio' : 'WAV';
export const musicAccept = musicCodecs
    ? '.wav,.wave,.flac,.mp3,.aac,.m4a,.mp4,.alac,.ogg,.oga,.opus,.aif,.aiff,.aifc,.wma,.webm,.mka' : '.wav,.wave';
const musicExtensions = new Set(musicAccept.split(','));

export function isMusicFile(path) {
    const dot = path.lastIndexOf('.');
    return dot >= 0 && musicExtensions.has(path.slice(dot).toLowerCase());
}

function isRelativePath(path) {
    return path.split('/').every(part => part && part !== '.' && part !== '..' && !/[\\\0]/.test(part));
}

async function opfsStorage(create = false) {
    if (!create && !navigator.storage?.getDirectory) return null;
    try {
        const root = await navigator.storage.getDirectory();
        return await root.getDirectoryHandle('ship3out', {create});
    } catch (error) {
        // Browser storage is optional when the game files are hosted.
        if (create || (error.name !== 'NotFoundError' && error.name !== 'SecurityError')) throw error;
        return null;
    }
}

async function visitFiles(dir, visit, prefix = '') {
    for await (const [name, entry] of dir.entries()) {
        const path = prefix + name;
        if (entry.kind === 'directory') await visitFiles(entry, visit, `${path}/`);
        else await visit(path, entry);
    }
}

async function musicFolderFiles(folder) {
    const files = [];
    await visitFiles(folder, (path, handle) => {
        if (isMusicFile(path) && isRelativePath(path)) files.push([`${folder.name}/${path}`, handle]);
    });
    return files;
}

// Directory handles are structured-cloneable in IndexedDB, not in localStorage.
async function musicDatabase(write) {
    const opening = indexedDB.open('ship3out-music', 1);
    opening.onupgradeneeded = () => opening.result.createObjectStore('sources');
    const opened = Promise.withResolvers();
    opening.onsuccess = () => opened.resolve(opening.result);
    opening.onerror = () => opened.reject(opening.error);
    const db = await opened.promise;
    try {
        const {promise, resolve, reject} = Promise.withResolvers();
        const tx = db.transaction('sources', write ? 'readwrite' : 'readonly');
        const store = tx.objectStore('sources');
        const request = write ? store.put(write, 'folders') : store.get('folders');
        tx.oncomplete = () => resolve(request.result);
        tx.onabort = () => reject(tx.error);
        return await promise;
    } finally {
        db.close();
    }
}

export async function musicLocations() {
    return typeof window.showDirectoryPicker === 'function' ? (await musicDatabase() ?? []) : [];
}

export async function linkMusicFolder(folder) {
    const files = await musicFolderFiles(folder);
    if (!files.length) return false;
    await navigator.locks.request(MUSIC_LOCK, async () => {
        const locations = await musicLocations();
        for (const location of locations)
            if (await location.isSameEntry(folder)) return;
        await musicDatabase([...locations, folder]);
    });
    return true;
}

export async function copyMusicFolder(folder) {
    const files = await musicFolderFiles(folder);
    return storeMusicTracks(files, folder.name);
}

export async function storeMusicFiles(files, folder = false) {
    const tracks = [];
    for (const file of files) {
        const path = file.webkitRelativePath || file.name;
        if (file.size && isMusicFile(path) && isRelativePath(path)) tracks.push([path, file]);
    }
    return storeMusicTracks(tracks, folder && tracks[0]?.[0].split('/')[0]);
}

async function storeMusicTracks(tracks, folder) {
    if (!tracks.length) return {added: 0, existing: 0};
    return navigator.locks.request(MUSIC_LOCK, async () => {
        const storage = await opfsStorage(true);
        const root = await storage.getDirectoryHandle(MUSIC_DIR, {create: true});
        let destination = folder;
        if (folder) {
            for (let i = 2; destination === 'original' || await root.getDirectoryHandle(destination).then(
                () => true, error => {
                    if (error.name === 'NotFoundError') return false;
                    if (error.name === 'TypeMismatchError') return true;
                    throw error;
                }); i++) destination = `${folder} (${i})`;
        }
        let added = 0, existing = 0;
        for (const [relative, source] of tracks) {
            const path = folder ? destination + relative.slice(folder.length) : relative;
            const file = source.kind === 'file' ? await source.getFile() : source;
            if (!file.size) continue;
            const parts = path.split('/');
            const name = parts.pop();
            let dir = root;
            for (const part of parts) dir = await dir.getDirectoryHandle(part, {create: true});
            const handle = await dir.getFileHandle(name, {create: true});
            // An interrupted import can leave an empty placeholder.
            if ((await handle.getFile()).size) {
                existing++;
                continue;
            }
            try {
                await file.stream().pipeTo(await handle.createWritable());
            } catch (error) {
                await dir.removeEntry(name).catch(cleanup => console.warn(`Could not remove ${path}:`, cleanup));
                throw error;
            }
            added++;
        }
        return {added, existing};
    });
}

export async function importedAssets() {
    const storage = await opfsStorage();
    if (!storage) return null;
    try {
        const marker = await storage.getFileHandle('active-disc');
        const dir = await storage.getDirectoryHandle(await (await marker.getFile()).text());
        const blobs = [];
        await visitFiles(dir, async (name, entry) => {
            blobs.push({name, data: await entry.getFile()});
        });
        return blobs;
    } catch (error) {
        if (error.name !== 'NotFoundError') throw error;
        return null;
    }
}

// Reads M's assets from an imported disc in browser storage, or from the
// server's extracted tree (temporary local demo: to remove after test).
export class HostedAssets {
    constructor(root, base, choose, imported) {
        this.root = root;
        this.base = new URL('assets/', base);
        this.choose = choose;
        this.imported = imported && new Map(imported.map(({name, data}) => [name, data]));
        this.cache = globalThis.caches?.open(CACHE);
        this.entries = new Map([['manifest.txt', 'data']]);
        this.media = new Map();
        this.extraMusic = new Map();
        this.baseMusic = new Set();
        this.linkedMusic = new Map();
    }

    async request(url, init) {
        try {
            return await fetch(url, init);
        } catch (error) {
            if (!(error instanceof TypeError)) throw error;
            return null;
        }
    }

    async asset(path) {
        if (!path.startsWith(`${this.root}/`)) return null;
        const name = path.slice(this.root.length + 1);
        const kind = this.entries.get(name);
        if (!kind) return null;
        const url = new URL(name.split('/').map(encodeURIComponent).join('/'), this.base);
        const cache = await this.cache;
        const manifest = name === 'manifest.txt';
        if (!manifest) {
            const saved = await cache?.match(url);
            if (saved) return saved;
            if (kind !== 'data') return this.openMedia(name, url, cache);
        }
        // An older extraction can name the same disc's files differently.
        const response = await this.request(url, manifest ? {cache: 'no-store'} : undefined);
        if (manifest && !response?.ok) {
            const saved = await cache?.match(url);
            if (saved) return saved;
        }
        const content = response?.ok ? response : new Response(await this.choose(name));
        await cache?.put(url, content.clone());
        return content;
    }

    async prepare(fs) {
        const music = new Set();
        if (this.imported) {
            for (const name of this.imported.keys()) {
                if (name.startsWith('music/')) {
                    if (isMusicFile(name)) music.add(name);
                    continue;
                }
                const slash = name.lastIndexOf('/');
                if (slash >= 0) fs.mkdirTree(`${this.root}/${name.slice(0, slash)}`);
            }
        } else {
            const content = await this.asset(`${this.root}/manifest.txt`);
            const manifest = await content.text();
            for (const line of manifest.split('\n')) {
                const entry = /^\d+ \d+ \d+ (data|stream|audio) (.+)$/.exec(line);
                if (!entry) continue;
                const [, kind, name] = entry;
                if (!isRelativePath(name)) continue;
                if (kind === 'audio') {
                    if (!name.startsWith('music/') || !isMusicFile(name)) continue;
                    this.entries.set(name, kind);
                    music.add(name);
                } else {
                    const path = `files/${name}`;
                    this.entries.set(path, kind);
                    fs.mkdirTree(`${this.root}/${path.slice(0, path.lastIndexOf('/'))}`);
                }
            }
            if (this.entries.size === 1) throw new Error('Not an extracted Ship3out manifest');
            fs.writeFile(`${this.root}/manifest.txt`, manifest);
            const index = await this.request(new URL('music-index', this.base), {cache: 'no-store'});
            if (index?.ok) {
                for (const name of (await index.text()).split('\0')) {
                    if (!name.startsWith('music/') || !isMusicFile(name) || !isRelativePath(name)) continue;
                    this.entries.set(name, 'audio');
                    music.add(name);
                }
            }
        }
        this.baseMusic = music;
        await this.refreshMusic(fs);
    }

    async refreshMusic(fs) {
        const index = [];
        for (const path of this.baseMusic) index.push(path, path);
        const extra = new Map(), linked = new Map();
        const storage = await opfsStorage();
        if (storage) {
            await navigator.locks.request(MUSIC_LOCK, async () => {
                let dir;
                try {
                    dir = await storage.getDirectoryHandle(MUSIC_DIR);
                } catch (error) {
                    if (error.name !== 'NotFoundError') throw error;
                    return;
                }
                await visitFiles(dir, async (path, entry) => {
                    if (!isMusicFile(path) || !isRelativePath(path)) return;
                    const file = await entry.getFile();
                    if (!file.size) return;
                    const name = `music-copy/${path}`;
                    extra.set(name, file);
                    index.push(name, `music/${path}`);
                });
            });
        }
        const locations = await musicLocations();
        // The array is append-only: disconnection or another import cannot rename a linked track.
        for (const [id, folder] of locations.entries()) {
            try {
                if (await folder.queryPermission({mode: 'read'}) !== 'granted') continue;
                const files = await musicFolderFiles(folder);
                for (const [path, handle] of files) {
                    const name = `music-link/${id}/${path}`;
                    linked.set(name, handle);
                    index.push(name, `music/${path}`);
                }
            } catch (error) {
                console.warn(`Could not read linked music folder ${folder.name}:`, error);
            }
        }
        for (const name of this.linkedMusic.keys())
            if (!linked.has(name)) this.media.delete(`${this.root}/${name}`);
        this.extraMusic = extra;
        this.linkedMusic = linked;
        const bytes = new TextEncoder().encode(index.length ? `${index.join('\0')}\0` : '');
        fs.writeFile(`${this.root}/music-index`, bytes, {canOwn: true});
    }

    async openMedia(name, url, cache) {
        const first = new URL(url);
        first.searchParams.set('chunk', 0);
        const saved = await cache?.match(first);
        const resumed = Number(saved?.headers.get('X-Asset-Size'));
        if (resumed > 0) return {size: resumed, url, cache};
        const response = await this.request(url, {headers: {Range: `bytes=0-${CHUNK - 1}`}});
        if (response?.status === 206) {
            const size = Number(response.headers.get('Content-Range')?.split('/')[1]);
            if (!Number.isSafeInteger(size) || size <= 0) throw new Error(`Invalid range length for ${name}`);
            const bytes = await response.arrayBuffer();
            await cache?.put(first, new Response(bytes, {headers: {'X-Asset-Size': size}}));
            return {size, url, cache};
        }
        if (!response?.ok) {
            if (this.entries.get(name) === 'audio') return null;
            const blob = await this.choose(name);
            await cache?.put(url, new Response(blob));
            return {size: blob.size, blob};
        }
        // Without Range, use a browser-backed Blob for audio rather than retaining its chunks.
        const size = Number(response.headers.get('Content-Length'));
        if (this.entries.get(name) === 'audio' || size <= 0 || !response.body) {
            const blob = await response.blob();
            await cache?.put(url, new Response(blob));
            return {size: blob.size, blob};
        }
        void cache?.put(url, response.clone()).catch(error => console.warn(`Cannot cache ${name}:`, error));
        return {size, reader: response.body.getReader(), chunks: [], pending: new Uint8Array(0)};
    }

    async readChunk(media, index) {
        if (media.chunks?.[index]) return media.chunks[index];
        const start = index * CHUNK;
        const end = Math.min(media.size, start + CHUNK);
        if (media.reader) {
            while (media.chunks.length <= index) {
                const size = Math.min(CHUNK, media.size - media.chunks.length * CHUNK);
                const bytes = new Uint8Array(size);
                for (let at = 0; at < size;) {
                    if (!media.pending.length) {
                        const {value, done} = await media.reader.read();
                        if (done) throw new Error('Truncated media');
                        media.pending = value;
                    }
                    const take = Math.min(size - at, media.pending.length);
                    bytes.set(media.pending.subarray(0, take), at);
                    media.pending = media.pending.subarray(take);
                    at += take;
                }
                media.chunks.push(bytes);
            }
            return media.chunks[index];
        }
        const key = new URL(media.url);
        key.searchParams.set('chunk', index);
        const saved = await media.cache?.match(key);
        if (saved) return new Uint8Array(await saved.arrayBuffer());
        const response = await this.request(media.url, {headers: {Range: `bytes=${start}-${end - 1}`}});
        if (response?.status !== 206) throw new Error(`Cannot stream ${media.url.pathname} at byte ${start}`);
        const bytes = await response.arrayBuffer();
        if (bytes.byteLength !== end - start) throw new Error('Truncated media range');
        await media.cache?.put(key, new Response(bytes));
        return new Uint8Array(bytes);
    }

    // Bytes at `offset`, or the size at offset -1; a whole small file is
    // written to `fs` instead, and its length returned.
    async io(fs, path, offset, size) {
        let media = this.media.get(path);
        const name = path.startsWith(`${this.root}/`) ? path.slice(this.root.length + 1) : '';
        const handle = this.linkedMusic.get(name);
        if (handle && (offset < 0 || !media)) {
            try {
                const blob = await handle.getFile();
                media = {size: blob.size, blob};
                this.media.set(path, media);
            } catch {
                return -1;
            }
        }
        if (!media) {
            const blob = this.imported?.get(name) ?? this.extraMusic.get(name);
            if (blob) {
                media = {size: blob.size, blob};
            } else if (this.imported) {
                return -1;
            } else {
                const source = await this.asset(path);
                if (!source) return -1;
                if (!(source instanceof Response)) {
                    media = source;
                } else if (this.entries.get(name) !== 'data') {
                    const blob = await source.blob();
                    media = {size: blob.size, blob};
                } else {
                    const bytes = new Uint8Array(await source.arrayBuffer());
                    fs.writeFile(path, bytes, {canOwn: true});
                    return bytes.length;
                }
            }
            this.media.set(path, media);
        }
        if (offset < 0) return media.size;
        if (media.blob) return new Uint8Array(await media.blob.slice(offset, offset + size).arrayBuffer());
        const data = new Uint8Array(Math.max(0, Math.min(size, media.size - offset)));
        for (let done = 0; done < data.length;) {
            const at = (offset + done) % CHUNK;
            const bytes = await this.readChunk(media, Math.floor((offset + done) / CHUNK));
            const take = Math.min(bytes.length - at, data.length - done);
            if (take <= 0) return data.subarray(0, done);
            data.set(bytes.subarray(at, at + take), done);
            done += take;
        }
        return data;
    }
}
