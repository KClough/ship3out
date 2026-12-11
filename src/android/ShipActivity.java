package org.ship3out.game;

import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.view.Choreographer;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.Surface;
import java.nio.charset.StandardCharsets;
import java.io.BufferedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayDeque;
import java.util.Locale;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class ShipActivity extends SDLActivity {
    private static final int PICK_IMAGE = 31001, PICK_FOLDER = 31002, PICK_MUSIC = 31003, PICK_MUSIC_ZIP = 31004;
    private static final int READ = Intent.FLAG_GRANT_READ_URI_PERMISSION;
    private int pickerEvent;
    private Uri cue;
    private String cueName;
    private GameSurface gameSurface;

    private static native void imagePicked(int event, String path, String error, boolean zip);
    private static native void systemBack();
    private static native void displayFrame(long ageNs);

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        gameSurface = new GameSurface(context);
        return gameSurface;
    }

    public void setGameFrameRate(float rate) {
        runOnUiThread(() -> {
            gameSurface.targetRate = rate;
            if (gameSurface.active) gameSurface.applyFrameRate();
        });
    }

    private static final class GameSurface extends SDLSurface implements Choreographer.FrameCallback {
        private final Choreographer choreographer = Choreographer.getInstance();
        private float targetRate; // Negative: follow the display. Zero: no vote.
        private boolean active;

        GameSurface(Context context) {
            super(context);
        }

        private void applyFrameRate() {
            Surface surface = getHolder().getSurface();
            Display display = getDisplay();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && surface.isValid() && display != null) {
                Display.Mode current = display.getMode();
                float maxRate = current.getRefreshRate();
                for (Display.Mode mode : display.getSupportedModes()) {
                    if (mode.getPhysicalWidth() == current.getPhysicalWidth() &&
                        mode.getPhysicalHeight() == current.getPhysicalHeight()) {
                        maxRate = Math.max(maxRate, mode.getRefreshRate());
                    }
                }
                // Keep the current resolution; let Android decide when it can switch rates.
                surface.setFrameRate(targetRate < 0 ? maxRate : Math.min(targetRate, maxRate),
                                     Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
            }
            choreographer.removeFrameCallback(this);
            if (targetRate < 0) choreographer.postFrameCallback(this);
        }

        @Override
        protected void handleResume() {
            super.handleResume();
            active = true;
            applyFrameRate();
        }

        @Override
        protected void handlePause() {
            active = false;
            choreographer.removeFrameCallback(this);
            super.handlePause();
        }

        @Override
        public void doFrame(long frameTimeNanos) {
            displayFrame(System.nanoTime() - frameTimeNanos);
            choreographer.postFrameCallback(this);
        }
    }

    public float horizontalPixelsPerInch() {
        return getResources().getDisplayMetrics().xdpi;
    }

    public void pickDiscImage(int event) {
        runOnUiThread(() -> {
            pickerEvent = event;
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            launchPicker(intent, PICK_IMAGE);
        });
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (!mBrokenLibraries && event.getKeyCode() == KeyEvent.KEYCODE_BACK &&
                !event.isFromSource(InputDevice.SOURCE_MOUSE)) {
            if (event.getAction() == KeyEvent.ACTION_DOWN) {
                if (event.getRepeatCount() == 0) systemBack();
                return true;
            }
            if (event.getAction() == KeyEvent.ACTION_UP) return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public void onBackPressed() {
        if (mBrokenLibraries || isFinishing()) {
            super.onBackPressed();
            return;
        }
        systemBack();
    }

    public void pickMusicFolder(int event) {
        runOnUiThread(() -> {
            pickerEvent = event;
            new AlertDialog.Builder(this).setTitle("Add music")
                .setItems(new String[]{"Music ZIP (copy)", "Music folder"}, (dialog, choice) -> {
                    if (choice == 0) launchPicker(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                        .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), PICK_MUSIC_ZIP);
                    else launchPicker(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_MUSIC);
                }).setOnCancelListener(dialog -> finishPicker(null, null)).show();
        });
    }

    private void launchPicker(Intent intent, int request) {
        try {
            startActivityForResult(intent.addFlags(READ | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), request);
        } catch (RuntimeException ex) {
            finishPicker(null, "Android could not open the document picker.");
        }
    }

    private void finishPicker(Uri path, String error) {
        cue = null;
        cueName = null;
        imagePicked(pickerEvent, path == null ? null : path.toString(), error, false);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request != PICK_IMAGE && request != PICK_FOLDER && request != PICK_MUSIC && request != PICK_MUSIC_ZIP) {
            super.onActivityResult(request, result, data);
            return;
        }
        Uri uri = result == RESULT_OK && data != null ? data.getData() : null;
        if (uri == null) {
            finishPicker(null, null);
            return;
        }
        try {
            if (request == PICK_MUSIC) {
                getContentResolver().takePersistableUriPermission(uri, READ);
                finishPicker(uri, null);
                return;
            }
            if (request == PICK_FOLDER) {
                Uri document = cueInFolder(uri);
                if (document == null) {
                    finishPicker(null, "Choose the folder that contains the selected CUE and its BIN files.");
                    return;
                }
                getContentResolver().takePersistableUriPermission(uri, READ);
                finishPicker(document, null);
                return;
            }
            String name = "";
            try (Cursor rows = getContentResolver().query(uri, new String[]{OpenableColumns.DISPLAY_NAME},
                                                          null, null, null)) {
                if (rows != null && rows.moveToFirst() && !rows.isNull(0))
                    name = rows.getString(0);
            }
            String extension = name.toLowerCase(Locale.ROOT);
            if (extension.endsWith(".zip")) {
                // Import finishes on this grant; never retain access to an archive.
                imagePicked(pickerEvent, uri.toString(), null, true);
            } else if (request == PICK_MUSIC_ZIP) {
                finishPicker(null, "Choose a ZIP archive containing music files.");
            } else if (extension.endsWith(".chd")) {
                getContentResolver().takePersistableUriPermission(uri, READ);
                finishPicker(uri, null);
            } else if (extension.endsWith(".cue")) {
                cue = uri;
                cueName = name;
                new AlertDialog.Builder(this)
                    .setMessage("Allow access to the folder containing this CUE and its BIN files.")
                    .setPositiveButton("Choose folder", (dialog, which) -> launchPicker(
                        new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                            .putExtra(DocumentsContract.EXTRA_INITIAL_URI, uri), PICK_FOLDER))
                    .setNegativeButton("Cancel", (dialog, which) -> finishPicker(null, null))
                    .setOnCancelListener(dialog -> finishPicker(null, null))
                    .show();
            } else {
                finishPicker(null, "Choose a CUE, CHD, or ZIP containing a disc image.");
            }
        } catch (IOException | RuntimeException ex) {
            finishPicker(null, "Android could not access the selected disc or folder.");
        }
    }

    // Pairs of UTF-8 logical filenames and content URIs; document IDs are not filenames.
    public byte[] musicDocuments(String folder) {
        Uri tree = Uri.parse(folder);
        String root = DocumentsContract.getTreeDocumentId(tree);
        Uri document = DocumentsContract.buildDocumentUriUsingTree(tree, root);
        final String id = DocumentsContract.Document.COLUMN_DOCUMENT_ID;
        final String name = DocumentsContract.Document.COLUMN_DISPLAY_NAME;
        final String mime = DocumentsContract.Document.COLUMN_MIME_TYPE;
        try {
            String base;
            try (Cursor row = getContentResolver().query(document, new String[]{name}, null, null, null)) {
                if (row == null || !row.moveToFirst()) return null;
                base = row.getString(0);
            }
            if (!musicName(base)) return null;
            ArrayDeque<String[]> pending = new ArrayDeque<>();
            pending.push(new String[]{root, base});
            StringBuilder files = new StringBuilder();
            while (!pending.isEmpty()) {
                String[] parent = pending.pop();
                Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parent[0]);
                try (Cursor rows = getContentResolver().query(children, new String[]{id, name, mime}, null, null, null)) {
                    if (rows == null) return null;
                    while (rows.moveToNext()) {
                        String child = rows.getString(0), display = rows.getString(1);
                        if (!musicName(display)) continue;
                        String path = parent[1] + "/" + display;
                        if (DocumentsContract.Document.MIME_TYPE_DIR.equals(rows.getString(2)))
                            pending.push(new String[]{child, path});
                        else files.append(path).append('\0')
                                  .append(DocumentsContract.buildDocumentUriUsingTree(tree, child)).append('\0');
                    }
                }
            }
            return files.toString().getBytes(StandardCharsets.UTF_8);
        } catch (RuntimeException ex) {
            return null;
        }
    }

    private static boolean musicName(String name) {
        return name != null && !name.isEmpty() && !name.equals(".") && !name.equals("..")
            && name.indexOf('/') < 0 && name.indexOf('\\') < 0 && name.indexOf('\0') < 0;
    }

    private Cursor folderChildren(Uri tree, String... columns) {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
        return getContentResolver().query(children, columns, null, null, null);
    }

    private Uri cueInFolder(Uri tree) throws IOException {
        if (cue == null) return null;
        String id = tree.getAuthority().equals(cue.getAuthority()) ? DocumentsContract.getDocumentId(cue) : null;
        Uri sameName = null;
        try (Cursor rows = folderChildren(tree, DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                              DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                              DocumentsContract.Document.COLUMN_MIME_TYPE)) {
            while (rows != null && rows.moveToNext()) {
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(rows.getString(2))) continue;
                String child = rows.getString(0);
                if (child.equals(id)) return DocumentsContract.buildDocumentUriUsingTree(tree, child);
                if (cueName.equals(rows.getString(1)))
                    sameName = DocumentsContract.buildDocumentUriUsingTree(tree, child);
            }
        }
        // Downloads (msf:...) and the storage provider can expose the same file with different IDs.
        if (sameName == null) return null;
        try (InputStream original = getContentResolver().openInputStream(cue);
             InputStream candidate = getContentResolver().openInputStream(sameName)) {
            if (original == null || candidate == null) return null;
            BufferedInputStream a = new BufferedInputStream(original);
            BufferedInputStream b = new BufferedInputStream(candidate);
            int value;
            do {
                value = a.read();
                if (value != b.read()) return null;
            } while (value != -1);
        }
        return sameName;
    }

    public String discSibling(String cueUri, byte[] filename) {
        Uri tree = Uri.parse(cueUri);
        String name = new String(filename, StandardCharsets.UTF_8);
        String match = null;
        try (Cursor rows = folderChildren(tree, DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                              DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                              DocumentsContract.Document.COLUMN_MIME_TYPE)) {
            while (rows != null && rows.moveToNext()) {
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(rows.getString(2))) continue;
                String display = rows.getString(1);
                if (name.equals(display)) {
                    match = rows.getString(0);
                    break;
                }
                if (match == null && name.equalsIgnoreCase(display)) match = rows.getString(0);
            }
            return match == null ? null : DocumentsContract.buildDocumentUriUsingTree(tree, match).toString();
        } catch (RuntimeException ex) {
            return null;
        }
    }
}
