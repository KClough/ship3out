export const saveRoot = '/persist';
const cardDirectory = `${saveRoot}/ship3out/memcard`;
const cardSize = 128 * 1024;

export function mountSaveFiles({FS: fs, IDBFS: idbfs}, reportError) {
    let loading = false;
    let dirty = false;
    let pending = null;
    let saveError = null;

    function sync(populate) {
        const {promise, resolve, reject} = Promise.withResolvers();
        fs.syncfs(populate, error => error ? reject(error) : resolve());
        return promise;
    }

    function warnBeforeUnload(event) {
        event.preventDefault();
        event.returnValue = true;
    }

    // Keep IDBFS's write tracking, but await its transactions and surface failures.
    // Restoring files from IndexedDB must not queue writes back into it.
    idbfs.queuePersist = () => {
        if (loading) return;
        dirty = true;
        if (pending) return;
        window.addEventListener('beforeunload', warnBeforeUnload);
        pending = Promise.resolve().then(async () => {
            try {
                while (dirty) {
                    dirty = false;
                    try {
                        await sync(false);
                        saveError = null;
                    } catch (error) {
                        saveError = error;
                    }
                    reportError(saveError);
                }
            } finally {
                pending = null;
                window.removeEventListener('beforeunload', warnBeforeUnload);
            }
        });
    };
    fs.mkdir(saveRoot);
    fs.mount(idbfs, {autoPersist: true}, saveRoot);

    async function flush() {
        await pending;
        if (saveError) throw saveError;
    }

    return {
        async load() {
            loading = true;
            try {
                await sync(true);
                saveError = null;
                reportError(null);
            } finally {
                loading = false;
            }
        },
        flush,
        async importCard(name, file) {
            if (file.size !== cardSize) throw new Error('Choose a raw 128 KiB PlayStation memory card image.');
            const data = new Uint8Array(await file.arrayBuffer());
            if (data[0] !== 0x4d || data[1] !== 0x43) throw new Error('Not a raw PlayStation memory card image (missing MC header).');
            fs.mkdirTree(cardDirectory);
            const path = `${cardDirectory}/${name}`;
            const temporary = `${path}.import`;
            try {
                fs.writeFile(temporary, data, {canOwn: true});
                fs.rename(temporary, path);
            } finally {
                if (fs.analyzePath(temporary).exists) fs.unlink(temporary);
            }
            await flush();
        },
        readCard(name) {
            const path = `${cardDirectory}/${name}`;
            if (!fs.analyzePath(path).exists) throw new Error('This slot has no card yet. Start the game or import a card first.');
            return fs.readFile(path);
        },
    };
}
