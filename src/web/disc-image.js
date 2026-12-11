/* Extract the same assets layout as src/disc_import.c. This runs in a
 * worker; the original image is read in chunks and never sent to a server. */
import {discTrackNames} from './disc-track-names.js';

const RAW = 2352, USER = 2048, BATCH = 256;
const modes = new Map([
    ['MODE1/2048', [2048, 0]], ['MODE1/2352', [RAW, 16]],
    ['MODE2/2336', [2336, 8]], ['MODE2/2352', [RAW, 24]],
    ['AUDIO', [RAW, 0]],
]);
const chdModes = new Map([
    ['MODE1', 'MODE1/2048'], ['MODE1_RAW', 'MODE1/2352'],
    ['MODE2', 'MODE2/2336'], ['MODE2_FORM_MIX', 'MODE2/2336'],
    ['MODE2_RAW', 'MODE2/2352'], ['AUDIO', 'AUDIO'],
]);
const text = new TextDecoder();
const encoder = new TextEncoder();
const originalMusic = 'music/original/';
// Leave room in the manifest's 191 bytes for the folder, track number and suffix.
const basenameBytes = new Uint8Array(191 - originalMusic.length - '99 .flac'.length);
const cueNameBytes = basenameBytes.subarray(0, 127);

function fitName(name, bytes) {
    return name.length * 3 <= bytes.length ? name : name.slice(0, encoder.encodeInto(name, bytes).read);
}

function requireDisc(condition, message) {
    if (!condition) throw new Error(message);
}

export async function cueImage(cue, files) {
    let base = 0, end = 0, filename, file, track, album;
    const tracks = [], missing = new Set();
    for (const source of (await cue.text()).split(/\r?\n/)) {
        const line = source.trim();
        let match;
        if ((match = /^FILE\s+(?:"([^"]+)"|(\S+))\s+(\S+)$/i.exec(line))) {
            filename = (match[1] || match[2]).split(/[/\\]/).pop();
            requireDisc(match[3].toUpperCase() === 'BINARY', `Unsupported CUE file type: ${match[3]}`);
            file = files.get(filename.toLowerCase());
            if (!file) missing.add(filename);
            base = end;
            track = null;
        } else if ((match = /^TRACK\s+(\d+)\s+(\S+)$/i.exec(line))) {
            requireDisc(filename, 'CUE track has no FILE');
            const mode = match[2].toUpperCase(), layout = modes.get(mode);
            requireDisc(layout, `Unsupported CUE track mode: ${mode}`);
            if (file) {
                requireDisc(!track || track.stride === layout[0], 'Mixed sector sizes in one BIN');
                requireDisc(file.size % layout[0] === 0, `${filename}: truncated sector`);
                end = base + file.size / layout[0];
            }
            track = { number: +match[1], mode, stride: layout[0], base, end, file, gap: 0 };
            tracks.push(track);
        } else if ((match = /^INDEX\s+(00|01)\s+(\d+):(\d+):(\d+)$/i.exec(line))) {
            requireDisc(track && +match[3] < 60 && +match[4] < 75, 'Invalid CUE index');
            const lba = base + (+match[2] * 60 + +match[3]) * 75 + +match[4];
            if (match[1] === '00') track.pregap = lba;
            else track.start = lba;
        } else if ((match = /^(PREGAP|POSTGAP)\s+(\d+):(\d+):(\d+)$/i.exec(line))) {
            requireDisc(track && +match[3] < 60 && +match[4] < 75, 'Invalid CUE gap');
            const length = (+match[2] * 60 + +match[3]) * 75 + +match[4];
            if (match[1].toUpperCase() === 'PREGAP') track.gap = length;
            else track.postgap = length;
        } else if ((match = /^(TITLE|PERFORMER)\s+(?:"([^"]*)"|([^"\s]+))/i.exec(line))) {
            const key = match[1].toLowerCase(), value = fitName(match[2] ?? match[3], cueNameBytes);
            if (track) track[key] = value;
            else if (key === 'title') album = value;
        }
    }
    if (missing.size) return { missing: [...missing] };
    let shift = 0;
    for (let i = 0; i < tracks.length; ++i) {
        const t = tracks[i], next = tracks[i + 1];
        const stop = Math.min(t.end, next?.pregap ?? next?.start ?? t.end);
        requireDisc(t.number === i + 1 && t.start >= t.base && t.start < stop &&
            (t.pregap === undefined || t.pregap >= t.base && t.pregap <= t.start), 'Invalid CUE track extent');
        t.count = stop - t.start;
        t.first = t.start - t.base;
        shift += i ? t.gap : 0;
        t.lba = t.start + shift;
        shift += t.postgap || 0;
    }
    return { tracks, album, async read(t, frame, count) {
        const start = (t.first + frame) * t.stride;
        return new Uint8Array(await t.file.slice(start, start + count * t.stride).arrayBuffer());
    } };
}

export async function chdImage(file, createCHD) {
    const mod = await createCHD();
    mod.FS.mkdir('/input');
    mod.FS.mount(mod.WORKERFS, { blobs: [{name: 'disc.chd', data: file}] }, '/input');
    let buffer = 0;
    function close() {
        mod._disc_close();
        mod._free(buffer);
        mod.FS.unmount('/input');
    }
    try {
        const error = mod._disc_open();
        if (error) throw new Error(mod.UTF8ToString(error));
        const tracks = [];
        let fileFrame = 0, lba = 0;
        for (let i = 0; i < 99; ++i) {
            const ptr = mod._disc_track(i);
            if (!ptr) break;
            const metadata = mod.UTF8ToString(ptr);
            const match = /^TRACK:(\d+) TYPE:(\S+) SUBTYPE:\S+ FRAMES:(\d+)(?: PREGAP:(\d+) PGTYPE:(\S+) PGSUB:\S+ POSTGAP:(\d+))?$/.exec(metadata);
            requireDisc(match, 'Invalid CHD track metadata');
            const [, number, type, frames, pregap, pgtype, postgap] = match;
            const mode = chdModes.get(type), gap = +pregap || 0;
            const storedGap = pgtype?.startsWith('V') ? gap : 0;
            requireDisc(mode && +number === i + 1 && +frames > storedGap, `Invalid CHD track ${number} (${type})`);
            lba += i ? gap : 0;
            tracks.push({ number: +number, mode, stride: RAW, first: fileFrame + storedGap,
                lba, count: +frames - storedGap, bigEndian: type === 'AUDIO' });
            lba += +frames - storedGap + (+postgap || 0);
            fileFrame += Math.ceil(+frames / 4) * 4;
        }
        buffer = mod._malloc(RAW * BATCH);
        requireDisc(buffer, 'Cannot allocate CD sector buffer');
        return { tracks, close, read(t, frame, count) {
            const error = mod._disc_read(t.first + frame, count, buffer);
            if (error) throw new Error(mod.UTF8ToString(error));
            // Borrowed until the next read. The extractor copies only the user data it needs.
            return mod.HEAPU8.subarray(buffer, buffer + count * RAW);
        } };
    } catch (error) {
        close();
        throw error;
    }
}

async function readExtent(image, track, lba, size, stream = false) {
    const width = stream ? 2336 : USER;
    const offset = stream ? (track.mode === 'MODE2/2352' ? 16 : 0) : modes.get(track.mode)[1];
    const start = lba - track.lba, count = Math.ceil(size / width);
    requireDisc(start >= 0 && start + count <= track.count, 'ISO extent outside the data track');
    const result = new Uint8Array(size);
    for (let i = 0; i < count; i += BATCH) {
        const n = Math.min(BATCH, count - i);
        const bytes = await image.read(track, start + i, n);
        requireDisc(bytes.length === n * track.stride, 'Short read in data track');
        for (let j = 0; j < n; ++j) {
            const at = (i + j) * width, from = j * track.stride + offset;
            result.set(bytes.subarray(from, from + Math.min(width, size - at)), at);
        }
    }
    return result;
}

async function* pcmBatches(image, track) {
    for (let i = 0; i < track.count; i += BATCH) {
        const count = Math.min(BATCH, track.count - i), bytes = await image.read(track, i, count);
        requireDisc(bytes.length === count * RAW, 'Short read in audio track');
        yield bytes;
    }
}

function vorbisComment(type, tags) {
    const vendor = encoder.encode('ship3out');
    const comments = Object.entries(tags).map(([name, value]) => encoder.encode(`${name}=${value}`));
    const size = comments.reduce((n, value) => n + 4 + value.length, 8 + vendor.length);
    const block = new Uint8Array(4 + size), view = new DataView(block.buffer);
    view.setUint32(0, type << 24 | size);
    view.setUint32(4, vendor.length, true);
    block.set(vendor, 8);
    let offset = 8 + vendor.length;
    view.setUint32(offset, comments.length, true);
    offset += 4;
    for (const value of comments) {
        view.setUint32(offset, value.length, true);
        block.set(value, offset + 4);
        offset += 4 + value.length;
    }
    return block;
}

async function* extractFlac(image, track, flac) {
    const id = flac.create_libflac_encoder(44100, 2, 16, 5, track.count * 588, false, 0);
    requireDisc(id, 'Cannot allocate the FLAC encoder');
    try {
        const chunks = [];
        let tagged = false;
        // The raw FLAC encoder emits one block per callback and supplies an
        // empty VORBIS_COMMENT. Replace only that block, preserving its last bit.
        requireDisc(flac.init_encoder_stream(id, (data, _, samples) => {
            if (samples === 0 && (data[0] & 0x7f) === 4) {
                data = vorbisComment(data[0], track.tags);
                tagged = true;
            }
            chunks.push(data);
        }) === 0, 'Cannot start the FLAC encoder');
        requireDisc(tagged, 'Cannot tag the FLAC stream');
        yield* chunks;
        chunks.length = 0;
        const samples = new Int32Array(BATCH * RAW / 2);
        for await (const bytes of pcmBatches(image, track)) {
            const pcm = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
            for (let j = 0; j < bytes.length / 2; ++j) samples[j] = pcm.getInt16(j * 2, !track.bigEndian);
            requireDisc(flac.FLAC__stream_encoder_process_interleaved(id, samples, bytes.length / 4),
                'Cannot encode CD audio');
            yield* chunks;
            chunks.length = 0;
        }
        requireDisc(flac.FLAC__stream_encoder_finish(id), 'Cannot finish the FLAC stream');
        yield* chunks;
    } finally {
        flac.FLAC__stream_encoder_delete(id);
    }
}

function waveHeader(track) {
    const ids = {TITLE: 'INAM', ALBUM: 'IPRD', TRACKNUMBER: 'ITRK', ARTIST: 'IART'};
    const fields = Object.entries(track.tags).map(([key, value]) => [ids[key], encoder.encode(value)]);
    const infoSize = fields.reduce((size, [, bytes]) => {
        const n = bytes.length + 1; // RIFF INFO strings are NUL-terminated.
        return size + 8 + n + (n & 1);
    }, 4);
    const dataSize = track.count * RAW, riffSize = 44 + infoSize + dataSize;
    requireDisc(riffSize <= 0xffffffff, 'Track is too large for RIFF/WAV');
    const header = new Uint8Array(riffSize + 8 - dataSize), view = new DataView(header.buffer);
    const fourcc = (at, id) => {
        for (let i = 0; i < 4; ++i) header[at + i] = id.charCodeAt(i);
    };
    fourcc(0, 'RIFF');
    view.setUint32(4, riffSize, true);
    fourcc(8, 'WAVE');
    fourcc(12, 'fmt ');
    view.setUint32(16, 16, true);
    view.setUint16(20, 1, true);
    view.setUint16(22, 2, true);
    view.setUint32(24, 44100, true);
    view.setUint32(28, 44100 * 4, true);
    view.setUint16(32, 4, true);
    view.setUint16(34, 16, true);
    fourcc(36, 'LIST');
    view.setUint32(40, infoSize, true);
    fourcc(44, 'INFO');
    let at = 48;
    for (const [id, bytes] of fields) {
        const n = bytes.length + 1;
        fourcc(at, id);
        view.setUint32(at + 4, n, true);
        header.set(bytes, at + 8);
        at += 8 + n + (n & 1);
    }
    fourcc(at, 'data');
    view.setUint32(at + 4, dataSize, true);
    return header;
}

async function* extractWave(image, track) {
    yield waveHeader(track);
    for await (const bytes of pcmBatches(image, track)) {
        if (track.bigEndian) {
            for (let i = 0; i < bytes.length; i += 2) {
                const hi = bytes[i];
                bytes[i] = bytes[i + 1];
                bytes[i + 1] = hi;
            }
        }
        yield bytes;
    }
}

export async function extractImage(image, write, getFlac, progress) {
    const [data, ...audio] = image.tracks;
    requireDisc(data && data.mode !== 'AUDIO' && audio.every(t => t.mode === 'AUDIO'),
        'Expected one ISO data track followed by CD audio tracks');
    const read = (lba, size, stream) => readExtent(image, data, lba, size, stream);
    const pvd = await read(16, USER);
    requireDisc(pvd[0] === 1 && text.decode(pvd.subarray(1, 6)) === 'CD001', 'No ISO9660 volume at sector 16');
    const root = new DataView(pvd.buffer, 156);
    const files = [], manifest = [], seen = new Set();
    const todo = [{ path: '', lba: root.getUint32(2, true), size: root.getUint32(10, true) }];
    while (todo.length) {
        const dir = todo.pop();
        requireDisc(dir.size <= 16 * 1024 * 1024 && !seen.has(dir.lba), 'Invalid ISO directory extent');
        seen.add(dir.lba);
        const bytes = await read(dir.lba, dir.size), view = new DataView(bytes.buffer);
        for (let at = 0; at < bytes.length;) {
            const len = bytes[at];
            if (!len) { at = (Math.floor(at / USER) + 1) * USER; continue; }
            requireDisc(len >= 34 && len <= USER - at % USER && at + len <= bytes.length &&
                bytes[at + 32] <= len - 33, 'Malformed ISO directory record');
            const name = bytes.subarray(at + 33, at + 33 + bytes[at + 32]);
            if (name.length !== 1 || name[0] > 1) {
                const part = text.decode(name).split(';', 1)[0];
                requireDisc(/^[\x21-\x7e]+$/.test(part) && !/[\\/]/.test(part) && part !== '.' && part !== '..',
                    'Unsafe ISO filename');
                const entry = {path: dir.path ? `${dir.path}/${part}` : part,
                    lba: view.getUint32(at + 2, true), size: view.getUint32(at + 10, true)};
                (bytes[at + 25] & 2 ? todo : files).push(entry);
            }
            at += len;
        }
    }
    requireDisc(files.some(f => f.path === 'SCES_028.45' && f.size && f.lba >= data.lba &&
        f.lba + Math.ceil(f.size / USER) <= data.lba + data.count),
        'Expected SCES_028.45 on CD data track 1 (European WipEout 3 disc)');
    const extension = getFlac ? 'flac' : 'wav';
    for (const track of audio) {
        const pair = (track.number - 2) * 2;
        const number = String(track.number), prefix = number.padStart(2, '0');
        const fallback = `Track ${prefix}`;
        const title = track.title || discTrackNames[pair + 1] || fallback;
        const artist = track.title ? track.performer : discTrackNames[pair];
        const display = artist ? `${artist} - ${title}` : title;
        const stem = fitName(display, basenameBytes).replace(/[\x00-\x1f<>:"/\\|?*]/g, '_').replace(/[ .]+$/, '') || fallback;
        track.musicPath = `${originalMusic}${prefix} ${stem}.${extension}`;
        track.tags = { TITLE: title, ALBUM: image.album || 'Wip3out', TRACKNUMBER: number };
        if (artist) track.tags.ARTIST = artist;
    }
    const byLba = new Map(audio.map(t => [t.lba, t]));
    files.sort((a, b) => a.path < b.path ? -1 : a.path > b.path ? 1 : 0);
    for (const {path, lba, size} of files) {
        const sectors = Math.ceil(size / USER);
        if (lba >= data.lba + data.count) {
            const t = byLba.get(lba);
            requireDisc(t, `No CD audio track for ${path} at LBA ${lba}`);
            manifest.push(`${lba} ${sectors} ${size} audio ${t.musicPath}`);
            byLba.delete(lba);
        } else {
            const stream = path.toUpperCase().endsWith('.STR') && data.mode.startsWith('MODE2/');
            const length = stream ? sectors * 2336 : size;
            progress(`Extracting ${path}`);
            await write(`files/${path}`, await read(lba, length, stream));
            manifest.push(`${lba} ${sectors} ${length} ${stream ? 'stream' : 'data'} ${path}`);
        }
    }
    for (const t of byLba.values()) manifest.push(`${t.lba} ${t.count} ${t.count * USER} audio ${t.musicPath}`);
    const flac = audio.length && getFlac ? await getFlac() : null;
    for (const track of audio) {
        const path = track.musicPath;
        progress(`Encoding ${path}`);
        await write(path, flac ? extractFlac(image, track, flac) : extractWave(image, track));
    }
    await write('manifest.txt', manifest.join('\n') + '\n');
    return { files: files.length, tracks: audio.length };
}
