package org.ship3out.game;

import android.content.Intent;
import android.net.Uri;
import java.io.IOException;
import java.io.InputStream;
import java.net.URL;
import javax.net.ssl.HttpsURLConnection;

/** Only included in APKs built with AUTO_UPDATE=1. */
public final class UpdateActivity extends ShipActivity {
    private static final int UPDATE_PERMISSION = 31004, UPDATE_INSTALLER = 31005;

    private static native boolean updateChunk(long sink, byte[] bytes, int count);

    // Runs on the native update worker, not on the UI thread. Zero sink = HEAD.
    private static String updateHttp(String path, long sink) throws IOException {
        URL url = new URL("https://codeberg.org" + path);
        long deadline = android.os.SystemClock.elapsedRealtime() + 90000;
        for (int hop = 0; hop <= 5 && "https".equals(url.getProtocol()); hop++) {
            HttpsURLConnection conn = (HttpsURLConnection)url.openConnection();
            try {
                conn.setInstanceFollowRedirects(false);
                conn.setConnectTimeout(15000);
                conn.setReadTimeout(15000);
                conn.setUseCaches(false);
                conn.setRequestProperty("User-Agent", "Ship3out updater");
                conn.setRequestMethod(sink == 0 ? "HEAD" : "GET");
                int status = conn.getResponseCode();
                if (status >= 300 && status < 400) {
                    String next = conn.getHeaderField("Location");
                    if (next == null) return null;
                    url = new URL(url, next);
                    if (sink == 0) return url.toString();
                    if (android.os.SystemClock.elapsedRealtime() >= deadline) return null;
                    continue;
                }
                if (sink == 0 || status != 200) return null;
                try (InputStream in = conn.getInputStream()) {
                    byte[] block = new byte[32768];
                    int count;
                    while ((count = in.read(block)) != -1) {
                        if (android.os.SystemClock.elapsedRealtime() >= deadline || !updateChunk(sink, block, count)) return null;
                    }
                }
                return "";
            } finally {
                conn.disconnect();
            }
        }
        return null;
    }

    public void installUpdate() {
        runOnUiThread(() -> {
            if (!getPackageManager().canRequestPackageInstalls()) {
                Intent allow = new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:" + getPackageName()));
                startActivityForResult(allow, UPDATE_PERMISSION);
            } else openUpdateInstaller();
        });
    }

    private void openUpdateInstaller() {
        Intent install = new Intent(Intent.ACTION_INSTALL_PACKAGE, UpdatePackage.URI)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                .putExtra(Intent.EXTRA_RETURN_RESULT, true);
        startActivityForResult(install, UPDATE_INSTALLER);
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request == UPDATE_PERMISSION) {
            if (getPackageManager().canRequestPackageInstalls()) openUpdateInstaller();
            return;
        }
        if (request == UPDATE_INSTALLER) {
            new java.io.File(getFilesDir(), "ship3out-update.apk").delete();
            if (result == RESULT_OK) {
                Intent restart = getPackageManager().getLaunchIntentForPackage(getPackageName());
                if (restart != null) startActivity(restart.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
            }
            return;
        }
        super.onActivityResult(request, result, data);
    }
}
