import {copyMusicFolder, importedAssets, HostedAssets, linkMusicFolder, musicAccept, musicFormats,
    musicLocations, storeMusicFiles} from './assets.js';
import {bindDiscImport} from './disc-import.js';
import {mountSaveFiles, saveRoot} from './saves.js';

const canvas = document.querySelector('#canvas');
const launch = document.querySelector('#launch');
const start = launch.querySelector('button');
const runtimeReady = typeof createShipWindow === 'function';
const status = document.querySelector('#status');
const discImport = document.querySelector('#disc-import');
const discInput = document.querySelector('#disc-files');
const localFiles = Boolean(navigator.storage?.getDirectory);
const musicFiles = document.querySelector('#music-files');
const musicFolder = document.querySelector('#music-folder');
const musicStatus = document.querySelector('#music-status');
const chooseMusic = document.querySelector('#choose-music');
const musicDialog = document.querySelector('#music-dialog');
const browseMusic = document.querySelector('#browse-music');
const browseMusicFiles = document.querySelector('#browse-music-files');
const directoryHandles = typeof window.showDirectoryPicker === 'function';
const copyMusic = document.querySelector('#music-copy');
const linkMusic = document.querySelector('#music-link');
const musicChoiceHint = document.querySelector('#music-choice-hint');
const reconnectMusic = document.querySelector('#music-reconnect');
musicFiles.accept = `${musicAccept},.zip`;
document.querySelector('#music-formats').textContent = musicFormats;
const saveWarning = document.querySelector('#save-warning');
const cardTransfer = document.querySelector('#card-transfer');
const importCard = document.querySelector('#import-card');
const exportCard = document.querySelector('#export-card');
const cardStatus = document.querySelector('#card-status');
const missing = document.querySelector('#missing');
const missingQueue = [];

function nextMissing() {
    missing.hidden = !missingQueue.length;
    missing.reset();
    if (!missing.hidden) missing.querySelector('span').textContent = missingQueue[0].path;
}

function chooseFile(path) {
    if (path === 'manifest.txt') {
        discImport.open = true;
        return Promise.reject(new Error(localFiles ? 'No game disc found. Import a disc to start.'
            : 'No game disc found. Serve extracted files to play in this browser.'));
    }
    const waiting = Promise.withResolvers();
    missingQueue.push({path, waiting});
    if (missingQueue.length === 1) nextMissing();
    return waiting.promise;
}

function supplyFile(file) {
    const entry = missingQueue.shift();
    if (file) entry?.waiting.resolve(file);
    else entry?.waiting.reject(new Error('Missing game asset'));
    nextMissing();
    canvas.focus();
}

missing.addEventListener('submit', event => {
    event.preventDefault();
    supplyFile(missing.querySelector('input').files[0]);
});
document.querySelector('#cancel-file').addEventListener('click', () => supplyFile(null));
const commands = [];
const query = new URLSearchParams(location.search);
const dev = query.has('dev');
const ready = runtimeReady && crossOriginIsolated;
let session;
let assets;
let paint = 0;
let canvasBox;
new ResizeObserver(([entry]) => { canvasBox = entry.contentRect; }).observe(canvas);
let launching = false;
let transferring = false;
let playing = false;
let importing = false;
let savingMusic = false;
// Low byte matches LINK_MUSIC_*; the upper bits notify a running game to re-read its index.
const MUSIC = {UNAVAILABLE: 0, READY: 1, BUSY: 2, ADDED: 3, EMPTY: 4, ERROR: 5};
let musicState = localFiles ? MUSIC.READY : MUSIC.UNAVAILABLE;
let selectedFolder;
if (!localFiles) musicStatus.textContent = 'Adding music needs browser file storage.';
if (runtimeReady) status.textContent = '';
if (!crossOriginIsolated)
    status.textContent = 'The game needs HTTPS (or localhost) and cross-origin isolation headers: serve it with tools/serve_web.py.';
if (dev) window.ship3outCommand = text => { commands.push(text); };

function updateControls() {
    start.disabled = !ready || launching || transferring || importing || savingMusic;
    discInput.disabled = !localFiles || launching || importing;
    musicFiles.disabled = chooseMusic.disabled = !localFiles || savingMusic || (launching && !playing);
    importCard.disabled = cardTransfer.elements.image.disabled = !ready || launching || transferring;
    exportCard.disabled = !ready || transferring || (launching && !playing);
}

function reportSaveError(error) {
    saveWarning.textContent = error ? `Could not save to browser storage: ${error.message ?? error}` : '';
    if (error) console.error(saveWarning.textContent);
}

async function createSession() {
    const module = await createShipWindow({
        canvas,
        noInitialRun: true,
        preRun: [({ENV}) => {
            // C initializes its environment before createShipWindow resolves.
            ENV.XDG_CONFIG_HOME = saveRoot;
            ENV.XDG_DATA_HOME = saveRoot;
            ENV.SDL_EMSCRIPTEN_KEYBOARD_ELEMENT = '#canvas';
        }],
        print: text => console.log(text),
        printErr: text => console.error(text),
        devCommand: () => commands.shift(),
        presentationFrame: () => paint,
        musicSources: () => musicState,
        chooseMusic: openMusicDialog,
        touchScale: () => canvasBox?.width && canvasBox.height
            ? Math.max(canvas.width / canvasBox.width, canvas.height / canvasBox.height) : 1,
        // G's thread waits on this (library.js).
        assetIO: (path, offset, size) => assets.io(module.FS, path, offset, size),
    });
    return {module, files: mountSaveFiles(module, reportSaveError), started: false};
}

function withSavedFiles(task, startGame = false) {
    // IDBFS reconciles the whole mount. Don't let a stale snapshot from
    // another tab overwrite a running game's settings or progress.
    return navigator.locks.request('ship3out-saves', {ifAvailable: true}, async lock => {
        if (!lock) throw new Error('Another tab has the save files open. Quit the game there and retry.');
        if (!session || (startGame && session.started)) session = await createSession();
        await session.files.load();
        return task(session);
    });
}

cardTransfer.addEventListener('submit', async event => {
    event.preventDefault();
    const exporting = event.submitter === exportCard;
    if ((exporting ? exportCard : importCard).disabled) return;
    const slot = cardTransfer.elements.slot.value;
    const name = `card${slot}.mcd`;
    const file = cardTransfer.elements.image.files[0];
    transferring = true;
    updateControls();
    cardStatus.textContent = exporting ? 'Opening card…' : 'Importing card…';
    try {
        if (exporting) {
            const data = playing ? session.files.readCard(name)
                : await withSavedFiles(({files}) => files.readCard(name));
            const link = document.createElement('a');
            link.href = URL.createObjectURL(new Blob([data], {type: 'application/octet-stream'}));
            link.download = name;
            link.click();
            setTimeout(() => URL.revokeObjectURL(link.href), 0);
            cardStatus.textContent = `Downloading card ${slot}.`;
        } else {
            if (!file) throw new Error('Choose a card image to import.');
            await withSavedFiles(({files}) => files.importCard(name, file));
            cardTransfer.elements.image.value = '';
            cardStatus.textContent = `Card ${slot} imported.`;
        }
    } catch (error) {
        cardStatus.textContent = error.message ?? error;
    } finally {
        transferring = false;
        updateControls();
    }
});

launch.addEventListener('submit', async event => {
    event.preventDefault();
    if (start.disabled) return;
    launching = true;
    updateControls();
    status.textContent = 'Starting…';
    canvas.focus();
    let raf = requestAnimationFrame(function nextPaint() {
        paint++;
        raf = requestAnimationFrame(nextPaint);
    });
    try {
        await withSavedFiles(async saved => {
            const {module, files} = saved;
            const fs = module.FS;
            const root = '/assets';
            assets = new HostedAssets(root, location.href, chooseFile, await importedAssets());
            fs.mkdirTree(root);
            await assets.prepare(fs);
            fs.chdir(saveRoot);
            const args = [root];
            if (dev) args.push('--dev', 'browser');
            const options = query.getAll('arg');
            if (!options.some(arg => /^--(view|preset|renderer)(=|$)/.test(arg)) &&
                !await navigator.gpu?.requestAdapter({powerPreference: 'high-performance'}).catch(() => null))
                args.push('--renderer', 'classic');
            args.push(...options);
            saved.started = playing = true;
            status.textContent = 'Running';
            updateControls();
            try {
                const result = module.callMain(args);
                const done = module.Asyncify.currData ? await module.Asyncify.whenDone() : result;
                status.textContent = done ? 'Game stopped with an error' : 'Game stopped';
            } finally {
                playing = false;
                updateControls();
                await files.flush();
            }
        }, true);
    } catch (error) {
        status.textContent = error.message ?? error;
        console.error(error);
    } finally {
        cancelAnimationFrame(raf);
        for (const {waiting} of missingQueue.splice(0)) waiting.reject(new Error('The game stopped'));
        nextMissing();
        assets = null;
        launching = false;
        updateControls();
    }
});
bindDiscImport(discInput, busy => {
    importing = busy;
    updateControls();
});
function setMusicState(status) {
    musicState = (((musicState >>> 8) + (status === MUSIC.ADDED ? 1 : 0)) << 8) | status;
}

async function addMusic(task, verb) {
    savingMusic = true;
    setMusicState(MUSIC.BUSY);
    updateControls();
    musicStatus.textContent = `${verb} music…`;
    try {
        const found = await task();
        if (found && playing) {
            await assets.refreshMusic(session.module.FS);
        }
        setMusicState(found ? MUSIC.ADDED : MUSIC.EMPTY);
        musicStatus.textContent = found ? 'Music added.' : `No ${musicFormats} tracks found.`;
    } catch (error) {
        setMusicState(MUSIC.ERROR);
        musicStatus.textContent = `Could not add music: ${error.message ?? error}`;
    } finally {
        savingMusic = false;
        updateControls();
    }
}

function musicChoice(folder) {
    selectedFolder = folder;
    const canLink = Boolean(folder?.handle);
    browseMusic.hidden = Boolean(folder) || !directoryHandles;
    browseMusicFiles.hidden = Boolean(folder) || directoryHandles;
    copyMusic.hidden = linkMusic.hidden = !folder;
    linkMusic.disabled = !canLink;
    musicChoiceHint.textContent = folder ? `${folder.name}: Copy into the game's music folder, or play from location.`
        + (canLink ? '' : ' This browser can only copy folders.') : 'Choose a folder that contains music.';
    let preferLink = false;
    try {
        preferLink = localStorage.getItem('ship3out-music-choice') === 'link';
    } catch { /* Storage is optional for the default choice. */ }
    (folder ? canLink && preferLink ? linkMusic : copyMusic : directoryHandles ? browseMusic : musicFolder).focus();
}

function openMusicDialog() {
    if (chooseMusic.disabled || musicDialog.open) return;
    setMusicState(MUSIC.BUSY);
    musicDialog.showModal();
    musicChoice();
    reconnectMusic.replaceChildren();
    musicLocations().then(async folders => {
        for (const folder of folders) {
            if (await folder.queryPermission({mode: 'read'}) === 'granted') continue;
            const button = document.createElement('button');
            button.type = 'button';
            button.textContent = `Restore access to ${folder.name}`;
            button.addEventListener('click', async () => {
                const access = folder.requestPermission({mode: 'read'});
                musicDialog.close();
                await addMusic(async () => {
                    if (await access !== 'granted') throw new Error('Folder access was not granted.');
                    return true;
                }, 'Restoring');
            });
            reconnectMusic.append(button);
        }
    }).catch(error => console.warn('Could not list linked music folders:', error));
}

chooseMusic.addEventListener('click', openMusicDialog);
document.querySelector('#browse-music-zip').addEventListener('click', () => {
    musicDialog.close();
    musicFiles.click();
});
browseMusic.addEventListener('click', async () => {
    try {
        const handle = await window.showDirectoryPicker({id: 'ship3out-music', mode: 'read'});
        musicChoice({name: handle.name, handle});
    } catch (error) {
        if (error.name !== 'AbortError') musicChoiceHint.textContent = error.message ?? String(error);
    }
});
musicFolder.addEventListener('change', () => {
    const files = Array.from(musicFolder.files);
    musicFolder.value = '';
    if (!files.length || chooseMusic.disabled) return;
    openMusicDialog();
    musicChoice({name: files[0].webkitRelativePath.split('/')[0], files});
});
musicDialog.addEventListener('close', () => {
    if (!savingMusic && (musicState & 255) === MUSIC.BUSY) setMusicState(MUSIC.READY);
    selectedFolder = null;
    if (playing) canvas.focus();
});
document.querySelector('#music-cancel').addEventListener('click', () => musicDialog.close());
for (const button of [copyMusic, linkMusic]) {
    button.addEventListener('click', () => {
        const folder = selectedFolder;
        if (!folder || savingMusic) return;
        selectedFolder = null;
        musicDialog.close();
        const link = button === linkMusic;
        void addMusic(async () => {
            const found = link ? await linkMusicFolder(folder.handle)
                : (await (folder.handle ? copyMusicFolder(folder.handle) : storeMusicFiles(folder.files, true))).added > 0;
            if (found) {
                try {
                    localStorage.setItem('ship3out-music-choice', link ? 'link' : 'copy');
                } catch { /* The tracks themselves were saved. */ }
            }
            return found;
        }, link ? 'Linking' : 'Copying');
    });
}
musicFiles.addEventListener('change', () => {
    if (musicFiles.disabled || !musicFiles.files.length) return;
    const files = Array.from(musicFiles.files);
    musicFiles.value = '';
    void addMusic(async () => {
        const zips = files.filter(file => /\.zip$/i.test(file.name));
        if (zips.length) {
            if (files.length !== 1) throw new Error('Choose one music ZIP at a time.');
            const worker = new Worker(new URL('disc-worker.js', import.meta.url));
            const {promise, resolve, reject} = Promise.withResolvers();
            try {
                worker.onmessage = ({data}) => {
                    if (data.progress) musicStatus.textContent = data.progress;
                    else if (data.error) reject(new Error(data.error));
                    else resolve(data.done > 0);
                };
                worker.onerror = event => reject(new Error(event.message));
                worker.postMessage({musicZip: zips[0]});
                return await promise;
            } finally { worker.terminate(); }
        }
        const {added, existing} = await storeMusicFiles(files);
        return added > 0 || existing > 0;
    }, 'Copying');
});
updateControls();
