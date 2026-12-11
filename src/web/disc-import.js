import {cleanZipImports} from './zip.js';

export function bindDiscImport(input, setBusy) {
    const drop = document.querySelector('#disc-drop');
    const status = document.querySelector('#disc-status');
    const missing = document.querySelector('#disc-missing');
    let worker;
    if (!navigator.storage?.getDirectory)
        status.textContent = 'Local disc import needs browser file storage. Hosted game files can still be used.';
    else if (navigator.locks) {
        navigator.storage.getDirectory().then(root => root.getDirectoryHandle('ship3out')).then(storage =>
            Promise.all(['ship3out-disc-import', 'ship3out-music'].map((name, i) =>
                navigator.locks.request(name, {ifAvailable: true}, lock => lock && cleanZipImports(storage, i === 1))))
        ).catch(error => { if (error.name !== 'NotFoundError') console.warn('Could not clean interrupted ZIP import:', error); });
    }

    function openWorker() {
        const instance = new Worker(new URL('disc-worker.js', import.meta.url));
        instance.addEventListener('message', ({data}) => {
            if (data.progress) {
                status.textContent = data.progress;
                return;
            }
            setBusy(false);
            if (data.missing) {
                status.textContent = 'Choose the BIN files listed below. The CUE is already loaded; no need to choose it again.';
                for (const file of data.missing) {
                    const item = document.createElement('li');
                    item.textContent = file;
                    missing.append(item);
                }
            } else {
                status.textContent = data.done ? 'Disc ready. Select Start to play.' : data.error;
            }
        });
        instance.addEventListener('error', event => {
            instance.terminate();
            worker = undefined;
            setBusy(false);
            status.textContent = event.message || 'Could not open the disc importer.';
        });
        return instance;
    }

    function submit(files) {
        if (input.disabled || !files.length) return;
        try {
            worker ??= openWorker();
            missing.replaceChildren();
            status.textContent = 'Opening disc…';
            setBusy(true);
            worker.postMessage([...files]);
        } catch (error) {
            setBusy(false);
            status.textContent = error.message ?? String(error);
        }
    }

    input.addEventListener('change', () => {
        submit(input.files);
        input.value = '';
    });
    // Don't let a local file dropped elsewhere on the page become a file: navigation.
    window.addEventListener('dragover', event => {
        if (event.dataTransfer.types.includes('Files')) event.preventDefault();
    });
    window.addEventListener('drop', event => {
        if (event.dataTransfer.types.includes('Files')) event.preventDefault();
    });
    drop.addEventListener('dragover', event => event.preventDefault());
    drop.addEventListener('drop', event => {
        event.preventDefault();
        if (input.disabled) return;
        if (event.dataTransfer.files.length) submit(event.dataTransfer.files);
        else status.textContent = 'Drop the actual disc files from your file manager, or use the file picker. Local file links cannot be opened.';
    });
}
