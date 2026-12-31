package io.github.papercutencore;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;
import android.view.Display;
import android.view.Window;
import android.view.WindowManager;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import org.libsdl.app.SDLActivity;

/**
 * What Paper Cut's own code asks of Android (extern/paper_cut/include/port/android_pc.h), as Paper Cut's app answers it: files
 * and folders that the player picks, saves through a cloud's folder, the internet, the network's changes, the display's
 * rate, an update's installer. The native side is features/paper_cut/android.cpp and extern/paper_cut/settings/http.cpp.
 */
abstract class SystemBridge extends SDLActivity {
    private static final String TAG = "PaperCutEncore";

    /*
     * Online play (core/src/common/statesync_net_pc.c): the system's default
     * network changing (another Wi-Fi, Wi-Fi to cellular, lost, back) is
     * counted here; the game reads the count (android_pc.c
     * portAndroidNetChanges) and connects again at once, instead of waiting
     * for the old connection to go quiet. ACCESS_NETWORK_STATE (manifest).
     */
    public static volatile int sNetChanges;
    private static android.net.ConnectivityManager.NetworkCallback sNetCallback;

    protected void watchNetwork() {
        if (sNetCallback != null) {
            return; // (one for the app's life: a remade activity keeps it)
        }
        try {
            android.net.ConnectivityManager cm =
                (android.net.ConnectivityManager) getApplicationContext().getSystemService(Context.CONNECTIVITY_SERVICE);
            if (cm == null) {
                return;
            }
            sNetCallback = new android.net.ConnectivityManager.NetworkCallback() {
                private android.net.Network current;
                private boolean seen; // (the first is the network the app started on: no change)

                @Override
                public void onAvailable(android.net.Network network) {
                    if (seen && (current == null || !current.equals(network))) {
                        sNetChanges++; // (another network now, or one back after none: connect again)
                    }
                    seen = true;
                    current = network;
                }

                @Override
                public void onLost(android.net.Network network) {
                    if (network.equals(current)) {
                        sNetChanges++;
                        current = null;
                    }
                }
            };
            cm.registerDefaultNetworkCallback(sNetCallback);
        } catch (Exception e) {
            Log.w(TAG, "network callback: " + e);
            sNetCallback = null;
        }
    }

    /**
     * A content:// URI the picker gave (features/paper_cut/android.cpp,
     * portAndroidContentInfo): null if it can't be read now (gone, or the
     * grant lost), else its size and its name as the file manager shows it,
     * "size\nname". Such a URI is no file path: stat() can't see it, and it
     * often holds no file name (".../document/msf%3A1234"). Called on the
     * game's threads.
     */
    public static String contentInfo(String address) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null) {
            return null;
        }
        Uri uri = Uri.parse(address);
        android.content.ContentResolver resolver = context.getContentResolver();
        long size = -1;
        String name = null;
        try (android.os.ParcelFileDescriptor fd = resolver.openFileDescriptor(uri, "r")) {
            if (fd == null) {
                return null;
            }
            size = fd.getStatSize();
        } catch (Throwable e) {
            Log.w(TAG, "can't read " + address + ": " + e);
            return null;
        }
        String[] columns = {android.provider.OpenableColumns.DISPLAY_NAME, android.provider.OpenableColumns.SIZE};
        try (android.database.Cursor row = resolver.query(uri, columns, null, null, null)) {
            if (row != null && row.moveToFirst()) {
                if (!row.isNull(0)) {
                    name = row.getString(0);
                }
                if (size < 0 && !row.isNull(1)) {
                    size = row.getLong(1);
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "no name for " + address + ": " + e);
        }
        if (name == null || name.isEmpty()) {
            name = uri.getLastPathSegment() != null ? uri.getLastPathSegment() : "";
            int slash = name.lastIndexOf('/');
            name = slash >= 0 ? name.substring(slash + 1) : name;
        }
        return Math.max(size, 0) + "\n" + name.replace('\n', ' ');
    }

    /**
     * A folder the player picks (features/paper_cut/android.cpp, portAndroidPickTree): for
     * the linked games. Android's own folder picker; the answer waits in
     * sPickedTree (a tree URI, "" cancelled) until pickedTree takes it. listTree and openFd read the files
     * under it through the content resolver, on the game's threads. Nothing is copied.
     */
    private static final int PICK_TREE = 0x7e3a;
    private static volatile String sPickedTree;

    /**
     * Frame rate (Settings > Display): the game's window asks the display for the mode at its size whose refresh
     * fits the setting ("90", "120"...: the slowest at or above it, else the fastest; "display": the fastest), so a
     * phone that runs apps at 30 or 60 Hz by default shows the frames drawn (an HONOR X6B stayed at 30 fps on 120).
     * Called on the game's thread at each settings apply; the window is changed on the UI thread, only when the
     * mode asked for changes. 1 when asked, 0 with no activity.
     */
    private static int sAskedMode = -1;

    public static int frameRate(String rate) {
        final Context context = SDLActivity.getContext();
        if (!(context instanceof android.app.Activity)) {
            return 0;
        }
        final android.app.Activity activity = (android.app.Activity) context;
        activity.runOnUiThread(() -> {
            try {
                Display d = activity.getWindowManager().getDefaultDisplay();
                Display.Mode now = d.getMode();
                if (now == null) {
                    return;
                }
                float want;
                try {
                    want = "display".equals(rate) ? Float.MAX_VALUE : Float.parseFloat(rate);
                } catch (NumberFormatException e) {
                    want = 60f;
                }
                Display.Mode fit = null, fastest = null;
                for (Display.Mode m : d.getSupportedModes()) {
                    if (m.getPhysicalWidth() != now.getPhysicalWidth() || m.getPhysicalHeight() != now.getPhysicalHeight()) {
                        continue;
                    }
                    if (fastest == null || m.getRefreshRate() > fastest.getRefreshRate()) {
                        fastest = m;
                    }
                    // (119.88 counts as 120)
                    if (m.getRefreshRate() >= want - 1f && (fit == null || m.getRefreshRate() < fit.getRefreshRate())) {
                        fit = m;
                    }
                }
                Display.Mode best = fit != null ? fit : fastest;
                if (best == null || best.getModeId() == sAskedMode) {
                    return;
                }
                sAskedMode = best.getModeId();
                Window w = activity.getWindow();
                WindowManager.LayoutParams lp = w.getAttributes();
                lp.preferredDisplayModeId = best.getModeId();
                w.setAttributes(lp);
                Log.i(TAG, "frame rate " + rate + ": display mode " + best.getRefreshRate() + " Hz (was " +
                               now.getRefreshRate() + ")");
            } catch (Throwable e) {
                Log.w(TAG, "frame rate: no display mode asked", e);
            }
        });
        return 1;
    }

    public static int pickTree() {
        final Context context = SDLActivity.getContext();
        if (!(context instanceof android.app.Activity)) {
            return 0;
        }
        final android.app.Activity activity = (android.app.Activity) context;
        sPickedTree = null;
        activity.runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            try {
                activity.startActivityForResult(intent, PICK_TREE);
            } catch (Exception e) {
                Log.w(TAG, "no folder picker: " + e);
                sPickedTree = "";
            }
        });
        return 1;
    }

    public static String pickedTree() {
        String picked = sPickedTree;
        sPickedTree = null;
        return picked;
    }

    // A picked folder's listing (TreeLister: a folder that gives no whole answer is asked again, then counted with the
    // reason). Each file a line: its name, a tab, its document URI, a tab, its path under the folder picked
    // ("msg/US_English_Final/hint.msbt": every language has a hint.msbt, so its name alone finds the wrong one).
    // sLister: the one under way or the last one, for the count, Cancel and what it couldn't read. Any thread.
    private static volatile TreeLister sLister;
    private static volatile boolean sListCancel;

    public static String listTree(String address) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null) {
            return null;
        }
        final Uri tree = Uri.parse(address);
        final TreeLister lister = new TreeLister(new DocumentSource(context.getContentResolver(), tree));
        lister.cancel = sListCancel;
        sLister = lister;
        if (sListCancel) { // (Cancel pressed between the two lines above)
            lister.cancel = true;
        }
        try {
            final String out = lister.list(android.provider.DocumentsContract.getTreeDocumentId(tree));
            Log.i(TAG, (out == null ? "listing cancelled: " : "listed from " + tree.getAuthority() + ": ") + listTreeNote());
            return out;
        } catch (Throwable e) {
            // (a tree moved, deleted or its grant lost; or out of memory on a huge one: an Error is no Exception,
            // and one let through here reached the native side as a pending exception: never the game's end)
            Log.w(TAG, "can't list " + address + ": " + e + "; " + listTreeNote());
            return null;
        }
    }

    // Android's answer for a folder of the picked tree
    private static final class DocumentSource implements TreeLister.Source {
        private static final String[] COLUMNS = {android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                                 android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                                 android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE};
        private final android.content.ContentResolver resolver;
        private final Uri tree;

        DocumentSource(android.content.ContentResolver resolver, Uri tree) {
            this.resolver = resolver;
            this.tree = tree;
        }

        @Override
        public TreeLister.Answer query(String folder) {
            final Uri children = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder);
            try (android.database.Cursor row = resolver.query(children, COLUMNS, null, null, null)) {
                if (row == null) {
                    return null;
                }
                final TreeLister.Answer a = new TreeLister.Answer();
                final android.os.Bundle extras = row.getExtras();
                if (extras != null) {
                    a.loading = extras.getBoolean(android.provider.DocumentsContract.EXTRA_LOADING, false);
                    a.error = extras.getString(android.provider.DocumentsContract.EXTRA_ERROR);
                }
                a.count = row.getCount();
                while (row.moveToNext()) {
                    a.rows.add(new String[] {
                        row.getString(0), row.getString(1),
                        android.provider.DocumentsContract.Document.MIME_TYPE_DIR.equals(row.getString(2)) ? "d" : ""});
                }
                return a;
            }
        }

        @Override
        public String address(String file) {
            return android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, file).toString();
        }

        @Override
        public void sleep(long ms) {
            android.os.SystemClock.sleep(ms);
        }

        @Override
        public void log(String line) {
            Log.w(TAG, line);
        }
    }

    // the last listing: files, folders without a whole answer, the reason, empty ones, ones too far down, Android's level
    public static String listTreeNote() {
        final TreeLister l = sLister;
        return l == null ? null
                         : "files " + l.listed + " missed " + l.missed + " reason " + l.reason + " empty " + l.empty +
                               " deep " + l.deep + " android " + android.os.Build.VERSION.SDK_INT;
    }

    // A listing's files so far (the link's stage counts them: core/src/common/link_wait_pc.c), and Cancel asked
    // (a listing under way stops at its next file and gives none; "0": listings run again, the count from none).
    public static int listTreeCount() {
        final TreeLister l = sLister;
        return l == null ? 0 : l.listed;
    }

    public static int listTreeCancel(String on) {
        sListCancel = "1".equals(on);
        final TreeLister l = sLister;
        if (l != null) {
            if (sListCancel) {
                l.cancel = true;
            } else {
                l.listed = 0; // (a new link: its count from none)
            }
        }
        return 1;
    }

    /** The name the next save picker suggests (extern/paper_cut/settings/file_export.h): SDL's dialog asks without one. */
    private static volatile String sSaveName;

    public static int saveName(String name) {
        sSaveName = name;
        return 1;
    }

    @Override
    public void startActivityForResult(Intent intent, int requestCode, android.os.Bundle options) {
        final String name = sSaveName;
        if (intent != null && Intent.ACTION_CREATE_DOCUMENT.equals(intent.getAction())) {
            sSaveName = null;
            if (name != null && !name.isEmpty() && !intent.hasExtra(Intent.EXTRA_TITLE)) {
                intent.putExtra(Intent.EXTRA_TITLE, name);
            }
        }
        super.startActivityForResult(intent, requestCode, options);
    }

    /** A document the save picker made that couldn't be filled (extern/paper_cut/settings/file_export.h): deleted. */
    public static int deleteDocument(String address) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null) {
            return 0;
        }
        try {
            return android.provider.DocumentsContract.deleteDocument(context.getContentResolver(), Uri.parse(address)) ? 1 : 0;
        } catch (Throwable e) {
            Log.w(TAG, "can't delete " + address + ": " + e);
            return 0;
        }
    }

    public static int openFd(String address) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null) {
            return -1;
        }
        try {
            android.os.ParcelFileDescriptor fd = context.getContentResolver().openFileDescriptor(Uri.parse(address), "r");
            return fd != null ? fd.detachFd() : -1;
        } catch (Throwable e) {
            Log.w(TAG, "can't open " + address + ": " + e);
            return -1;
        }
    }

    /**
     * Save sync through a folder (features/paper_cut/android_sync.cpp): a folder the player picks with
     * Android's own picker (Google Drive, Dropbox, a Syncthing folder...), read and write access kept across
     * restarts. The answer waits in sPickedSync (a tree URI, "" cancelled) until pickedSyncTree takes it. The
     * card's files are under it as on a computer: <region>/Card A/<name>.gci. Called on the game's threads.
     */
    private static final int PICK_SYNC = 0x7e3b;
    private static volatile String sPickedSync;

    public static int pickSyncTree() {
        final Context context = SDLActivity.getContext();
        if (!(context instanceof android.app.Activity)) {
            return 0;
        }
        final android.app.Activity activity = (android.app.Activity) context;
        sPickedSync = null;
        activity.runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION |
                            Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            try {
                activity.startActivityForResult(intent, PICK_SYNC);
            } catch (Exception e) {
                Log.w(TAG, "no folder picker: " + e);
                sPickedSync = "";
            }
        });
        return 1;
    }

    public static String pickedSyncTree() {
        String picked = sPickedSync;
        sPickedSync = null;
        return picked;
    }

    // the document id of the folder at path ("USA/Card A") under the tree, made when make is set; null none
    private static String syncDir(android.content.ContentResolver resolver, Uri tree, String path, boolean make)
        throws Exception {
        String parent = android.provider.DocumentsContract.getTreeDocumentId(tree);
        for (String part : path.split("/")) {
            if (part.isEmpty()) {
                continue;
            }
            String found = null;
            final String[] columns = {android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                      android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                      android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE};
            Uri children = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(tree, parent);
            try (android.database.Cursor row = resolver.query(children, columns, null, null, null)) {
                while (row != null && row.moveToNext()) {
                    if (part.equals(row.getString(1)) &&
                        android.provider.DocumentsContract.Document.MIME_TYPE_DIR.equals(row.getString(2))) {
                        found = row.getString(0);
                        break;
                    }
                }
            }
            if (found == null) {
                if (!make) {
                    return null;
                }
                Uri made = android.provider.DocumentsContract.createDocument(
                    resolver, android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, parent),
                    android.provider.DocumentsContract.Document.MIME_TYPE_DIR, part);
                if (made == null) {
                    return null;
                }
                found = android.provider.DocumentsContract.getDocumentId(made);
            }
            parent = found;
        }
        return parent;
    }

    /** The files in the folder dir under the tree (made if missing): "name\turi\tmodified ms\tsize\n" each, or
     *  null when the tree can't be read (the grant lost, the folder gone). */
    public static String syncList(String address, String dir) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null || dir == null) {
            return null;
        }
        Uri tree = Uri.parse(address);
        android.content.ContentResolver resolver = context.getContentResolver();
        StringBuilder out = new StringBuilder();
        try {
            String id = syncDir(resolver, tree, dir, true);
            if (id == null) {
                return null;
            }
            final String[] columns = {android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                      android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                      android.provider.DocumentsContract.Document.COLUMN_MIME_TYPE,
                                      android.provider.DocumentsContract.Document.COLUMN_LAST_MODIFIED,
                                      android.provider.DocumentsContract.Document.COLUMN_SIZE};
            Uri children = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
            try (android.database.Cursor row = resolver.query(children, columns, null, null, null)) {
                while (row != null && row.moveToNext()) {
                    String docId = row.getString(0);
                    String name = row.getString(1);
                    if (docId == null || name == null ||
                        android.provider.DocumentsContract.Document.MIME_TYPE_DIR.equals(row.getString(2))) {
                        continue;
                    }
                    Uri document = android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, docId);
                    out.append(name.replace('\t', ' ').replace('\n', ' ')).append('\t').append(document).append('\t')
                        .append(row.isNull(3) ? 0 : row.getLong(3)).append('\t').append(row.isNull(4) ? 0 : row.getLong(4))
                        .append('\n');
                }
            }
        } catch (Throwable e) {
            Log.w(TAG, "can't list the sync folder " + address + ": " + e);
            return null;
        }
        return out.toString();
    }

    /** A document copied whole to a local file (through a temporary one beside it): 1 done, 0 not. */
    public static int syncRead(String address, String path) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null || path == null) {
            return 0;
        }
        File to = new File(path), temp = new File(path + ".sync");
        try (InputStream in = context.getContentResolver().openInputStream(Uri.parse(address));
             OutputStream out = new java.io.FileOutputStream(temp)) {
            if (in == null) {
                return 0;
            }
            byte[] buffer = new byte[1 << 16];
            for (int n; (n = in.read(buffer)) > 0;) {
                out.write(buffer, 0, n);
            }
        } catch (Throwable e) {
            Log.w(TAG, "can't copy " + address + " here: " + e);
            temp.delete();
            return 0;
        }
        return temp.renameTo(to) ? 1 : 0;
    }

    /** A local file written as name in the folder dir under the tree (made, or written over): the document's
     *  modified time after it (ms; 0 unknown), -1 failed. */
    public static long syncWrite(String address, String dir, String name, String path) {
        final Context context = SDLActivity.getContext();
        if (context == null || address == null || dir == null || name == null || path == null) {
            return -1;
        }
        Uri tree = Uri.parse(address);
        android.content.ContentResolver resolver = context.getContentResolver();
        try {
            String id = syncDir(resolver, tree, dir, true);
            if (id == null) {
                return -1;
            }
            Uri document = null;
            final String[] columns = {android.provider.DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                      android.provider.DocumentsContract.Document.COLUMN_DISPLAY_NAME};
            Uri children = android.provider.DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
            try (android.database.Cursor row = resolver.query(children, columns, null, null, null)) {
                while (row != null && row.moveToNext()) {
                    if (name.equals(row.getString(1))) {
                        String docId = row.getString(0);
                        if (docId != null) {
                            document = android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, docId);
                            break;
                        }
                    }
                }
            }
            if (document == null) {
                document = android.provider.DocumentsContract.createDocument(
                    resolver, android.provider.DocumentsContract.buildDocumentUriUsingTree(tree, id),
                    "application/octet-stream", name);
            }
            if (document == null) {
                return -1;
            }
            try (InputStream in = new FileInputStream(path); OutputStream out = resolver.openOutputStream(document, "wt")) {
                if (out == null) {
                    return -1;
                }
                byte[] buffer = new byte[1 << 16];
                for (int n; (n = in.read(buffer)) > 0;) {
                    out.write(buffer, 0, n);
                }
            }
            long modified = 0;
            final String[] when = {android.provider.DocumentsContract.Document.COLUMN_LAST_MODIFIED};
            try (android.database.Cursor row = resolver.query(document, when, null, null, null)) {
                if (row != null && row.moveToFirst() && !row.isNull(0)) {
                    modified = row.getLong(0);
                }
            }
            return modified;
        } catch (Throwable e) {
            Log.w(TAG, "can't write " + name + " to the sync folder: " + e);
            return -1;
        }
    }

    protected void keepAccess(Uri uri) {
        if (uri == null || !"content".equals(uri.getScheme())) {
            return;
        }
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "no persistable access to " + uri + "; it must be picked again after a restart", e);
        }
    }

    /**
     * An https:// GET for extern/paper_cut/settings/http.cpp (the update check, the mod
     * browser), called on a thread of the game's own: the body goes to
     * httpData in chunks as it arrives, for the transfer at handle. Returns
     * null once it all arrived, else why not. Redirects are followed only
     * to https:// (HttpURLConnection never follows a change of protocol).
     */
    public static String httpGet(String address, String accept, long handle) {
        HttpURLConnection connection = null;
        try {
            URL url = new URL(address);
            if (!"https".equals(url.getProtocol())) {
                return "not an https:// address";
            }
            connection = (HttpURLConnection) url.openConnection();
            connection.setConnectTimeout(15000);
            connection.setReadTimeout(30000);
            connection.setInstanceFollowRedirects(true);
            connection.setUseCaches(false);
            connection.setRequestProperty("User-Agent", "PaperCut");
            if (accept != null) {
                connection.setRequestProperty("Accept", accept);
            }
            int status = connection.getResponseCode();
            if (status != HttpURLConnection.HTTP_OK) {
                return "the server answered " + status;
            }
            if (!"https".equals(connection.getURL().getProtocol())) {
                return "redirected away from https://";
            }
            long total = Math.max(connection.getContentLengthLong(), 0);
            byte[] buffer = new byte[65536];
            try (InputStream in = connection.getInputStream()) {
                int n;
                while ((n = in.read(buffer)) >= 0) {
                    if (n > 0 && !PaperCutEncoreActivity.httpData(handle, buffer, n, total)) {
                        return "stopped";
                    }
                }
            }
            return null;
        } catch (Exception e) {
            Log.w(TAG, "download of " + address + " failed", e);
            String message = e.getMessage();
            return message != null ? message : e.toString();
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }

    /**
     * An https:// POST for extern/paper_cut/settings/http.cpp (the relay's paper notes and
     * leaderboards), as httpGet: body sent with contentType, the answer's body
     * to httpData whatever its status. Returns the status, or -1 when no answer
     * came (no redirects: a POST's answer is the relay's own).
     */
    public static int httpPost(String address, byte[] body, String contentType, long handle) {
        HttpURLConnection connection = null;
        try {
            URL url = new URL(address);
            if (!"https".equals(url.getProtocol())) {
                return -1;
            }
            connection = (HttpURLConnection) url.openConnection();
            connection.setConnectTimeout(15000);
            connection.setReadTimeout(30000);
            connection.setInstanceFollowRedirects(false);
            connection.setUseCaches(false);
            connection.setDoOutput(true);
            connection.setRequestMethod("POST");
            connection.setRequestProperty("User-Agent", "PaperCut");
            connection.setRequestProperty("Content-Type", contentType != null ? contentType : "application/octet-stream");
            connection.setFixedLengthStreamingMode(body.length);
            try (java.io.OutputStream out = connection.getOutputStream()) {
                out.write(body);
            }
            int status = connection.getResponseCode();
            long total = Math.max(connection.getContentLengthLong(), 0);
            byte[] buffer = new byte[65536];
            InputStream stream = status >= 400 ? connection.getErrorStream() : connection.getInputStream();
            if (stream != null) {
                try (InputStream in = stream) {
                    int n;
                    while ((n = in.read(buffer)) >= 0) {
                        if (n > 0 && !PaperCutEncoreActivity.httpData(handle, buffer, n, total)) {
                            return -1;
                        }
                    }
                }
            }
            return status;
        } catch (Exception e) {
            Log.w(TAG, "post to " + address + " failed", e);
            return -1;
        } finally {
            if (connection != null) {
                connection.disconnect();
            }
        }
    }

    /*
     * Updates (features/updates, docs/UPDATES.md): the
     * release's APK for this app, downloaded to the cache and checked against
     * the release's SHA-256 by the game, then handed to Android's own
     * installer with a PackageInstaller session. Android always asks: the
     * session requires the player's action, so the player taps Install in
     * Android's dialog (never a silent install). Android installs it over
     * this app only when both are signed with the same key.
     */
    private static final String ACTION_INSTALL_RESULT = "io.github.papercutencore.INSTALL_RESULT";
    private static BroadcastReceiver sInstallReceiver;
    private static volatile String sInstallResult; // "code\nmessage" for installResult, once

    /**
     * The APK at path to Android's installer, from the game's threads: 0 when
     * Android's dialog is coming, 1 when this app may not install apps yet
     * (Android's "Install unknown apps" screen for it is opened instead), -1
     * when it failed.
     */
    public static int installApk(String path) {
        final Context context = SDLActivity.getContext();
        if (!(context instanceof SystemBridge) || path == null) {
            return -1;
        }
        final SystemBridge activity = (SystemBridge) context;
        if (!activity.getPackageManager().canRequestPackageInstalls()) {
            activity.runOnUiThread(() -> {
                try {
                    activity.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + activity.getPackageName())));
                } catch (Exception e) {
                    Log.w(TAG, "no Install unknown apps screen", e);
                }
            });
            return 1;
        }
        sInstallResult = null;
        try {
            activity.listenForInstall();
            File file = new File(path);
            PackageInstaller installer = activity.getPackageManager().getPackageInstaller();
            PackageInstaller.SessionParams params =
                    new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
            params.setAppPackageName(activity.getPackageName());
            params.setSize(file.length());
            if (Build.VERSION.SDK_INT >= 31) {
                // (an app that installed itself could otherwise update itself without asking)
                params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_REQUIRED);
            }
            int id = installer.createSession(params);
            try (PackageInstaller.Session session = installer.openSession(id)) {
                try (InputStream in = new FileInputStream(file);
                     OutputStream out = session.openWrite("base.apk", 0, file.length())) {
                    byte[] buffer = new byte[65536];
                    int n;
                    while ((n = in.read(buffer)) >= 0) {
                        out.write(buffer, 0, n);
                    }
                    session.fsync(out);
                }
                Intent result = new Intent(ACTION_INSTALL_RESULT).setPackage(activity.getPackageName());
                // mutable: the installer adds the status to it
                int flags = PendingIntent.FLAG_UPDATE_CURRENT | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
                PendingIntent pending = PendingIntent.getBroadcast(activity, id, result, flags);
                session.commit(pending.getIntentSender());
            }
            return 0;
        } catch (Exception e) {
            Log.w(TAG, "the update's install failed", e);
            return -1;
        }
    }

    /** What became of installApk's install, once: "code\nmessage" (android_pc.h, portAndroidInstallResult), or null. */
    public static String installResult() {
        String result = sInstallResult;
        sInstallResult = null;
        return result;
    }

    // The session's answers: Android's dialog to show, or how it ended.
    private void listenForInstall() {
        if (sInstallReceiver != null) {
            return;
        }
        sInstallReceiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE);
                String message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE);
                Log.i(TAG, "update install: status " + status + (message != null ? " (" + message + ")" : ""));
                switch (status) {
                case PackageInstaller.STATUS_PENDING_USER_ACTION: {
                    Intent confirm = Build.VERSION.SDK_INT >= 33
                            ? intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent.class)
                            : intent.getParcelableExtra(Intent.EXTRA_INTENT);
                    if (confirm != null) {
                        try {
                            startActivity(confirm);
                        } catch (Exception e) {
                            Log.w(TAG, "can't show Android's install dialog", e);
                            sInstallResult = "4\n" + e;
                        }
                    }
                    break;
                }
                case PackageInstaller.STATUS_SUCCESS:
                    break; // (this app is replaced and ends)
                case PackageInstaller.STATUS_FAILURE_ABORTED:
                    sInstallResult = "3\n";
                    break;
                case PackageInstaller.STATUS_FAILURE_CONFLICT:
                case PackageInstaller.STATUS_FAILURE_INCOMPATIBLE:
                    sInstallResult = "2\n" + (message != null ? message : "");
                    break;
                default:
                    sInstallResult = "4\n" + (message != null ? message : "status " + status);
                    break;
                }
            }
        };
        IntentFilter filter = new IntentFilter(ACTION_INSTALL_RESULT);
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(sInstallReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            registerReceiver(sInstallReceiver, filter);
        }
    }

    /** A chunk of httpGet's or httpPost's body (settings/http.cpp registers it); false stops the transfer. */

    @Override
    protected void onCreate(android.os.Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        watchNetwork();
    }

    @Override
    protected void onDestroy() {
        if (sInstallReceiver != null) {
            try {
                unregisterReceiver(sInstallReceiver);
            } catch (Exception e) {
                // (not registered with this activity)
            }
            sInstallReceiver = null;
        }
        super.onDestroy();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == PICK_TREE) {
            // the folder picker (pickTree): its tree's read access kept, its URI for pickedTree
            Uri tree = resultCode == RESULT_OK && data != null ? data.getData() : null;
            if (tree != null) {
                keepAccess(tree);
            }
            sPickedTree = tree != null ? tree.toString() : "";
            return;
        }
        if (requestCode == PICK_SYNC) {
            // the sync folder's picker (pickSyncTree): read and write access kept, its URI for pickedSyncTree
            Uri tree = resultCode == RESULT_OK && data != null ? data.getData() : null;
            if (tree != null) {
                try {
                    getContentResolver().takePersistableUriPermission(
                        tree, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                } catch (SecurityException e) {
                    Log.w(TAG, "no lasting access to the sync folder " + tree, e);
                }
            }
            sPickedSync = tree != null ? tree.toString() : "";
            return;
        }
        // SDL's own pickers: the access lasts beyond this start.
        if (resultCode == RESULT_OK && data != null) {
            keepAccess(data.getData());
            ClipData clip = data.getClipData();
            for (int i = 0; clip != null && i < clip.getItemCount(); i++) {
                keepAccess(clip.getItemAt(i).getUri());
            }
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    // --- Paper Cut, the app for the GameCube version (features/paper_cut/other_program.cpp) ---

    private static Intent paperCutStart() {
        final Context context = SDLActivity.getContext();
        return context == null ? null : context.getPackageManager().getLaunchIntentForPackage("dev.ttyd.port.us");
    }

    public static int hasPaperCut() {
        return paperCutStart() != null ? 1 : 0;
    }

    /** 0: it isn't there, or doesn't start. */
    public static int openPaperCut() {
        final Intent start = paperCutStart();
        if (start == null) {
            return 0;
        }
        try {
            SDLActivity.getContext().startActivity(start.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            return 1;
        } catch (Exception e) {
            Log.w(TAG, "Paper Cut doesn't start", e);
            return 0;
        }
    }

    // --- The app started again, for a setting or for the launcher (features/paper_cut/restart.cpp) ---

    private static final String START_FILE = "next_start.txt";

    /** Ends this process and starts the app in a new one, with these arguments, one a line. 0: it couldn't. */
    public static int startAgain(String arguments) {
        final Context context = SDLActivity.getContext();
        if (!(context instanceof Activity)) {
            return 0;
        }
        final Activity activity = (Activity) context;
        try (OutputStream out = new java.io.FileOutputStream(new File(activity.getFilesDir(), START_FILE))) {
            out.write(arguments.getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (java.io.IOException e) {
            Log.w(TAG, "can't start again", e);
            return 0;
        }
        final boolean[] started = new boolean[1];
        final Object done = new Object();
        activity.runOnUiThread(() -> {
            try {
                activity.startActivity(new Intent(activity, RelaunchActivity.class)
                    .putExtra(RelaunchActivity.EXTRA_PID, android.os.Process.myPid())
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                started[0] = true;
            } catch (Exception e) {
                Log.w(TAG, "can't start again", e);
            }
            synchronized (done) {
                done.notifyAll();
            }
        });
        synchronized (done) {
            try {
                done.wait(5000);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
        // (RelaunchActivity ends this process once it is there)
        return started[0] ? 1 : 0;
    }

    /** The text of START_FILE; null when there is none, which is an ordinary start. */
    private static String readStart(File file) {
        try (InputStream in = new FileInputStream(file)) {
            java.io.ByteArrayOutputStream all = new java.io.ByteArrayOutputStream();
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0;) {
                all.write(buffer, 0, n);
            }
            return all.toString("UTF-8");
        } catch (java.io.IOException e) {
            return null;
        }
    }

    /** NAME=VALUE: a test's switch, as the other systems have them in the environment (tests/android_start.py). */
    private static boolean isSwitch(String line) {
        return line.indexOf('=') > 0 && (line.startsWith("PCE_") || line.startsWith("TTYD_"));
    }

    /** Before anything of the program is loaded, which reads them once. */
    static void setSwitches(android.content.Context context) {
        String text = readStart(new File(context.getFilesDir(), START_FILE));
        for (String line : text != null ? text.split("\n") : new String[0]) {
            if (isSwitch(line)) {
                int at = line.indexOf('=');
                try {
                    android.system.Os.setenv(line.substring(0, at), line.substring(at + 1), true);
                } catch (android.system.ErrnoException e) {
                    Log.w(TAG, "not set: " + line, e);
                }
            }
        }
    }

    /** SDL's, for main(): what the last process left for this one, or what the app's caller says ("args", a text). */
    @Override
    protected String[] getArguments() {
        File file = new File(getFilesDir(), START_FILE);
        String text = readStart(file);
        file.delete();
        if (text == null || text.isEmpty()) {
            return new String[0];
        }
        java.util.ArrayList<String> given = new java.util.ArrayList<>();
        for (String line : text.split("\n")) {
            if (!isSwitch(line)) {
                given.add(line);
            }
        }
        return given.toArray(new String[0]);
    }

    // --- A text or a yes asked for in Android's own window (host/src/window.cpp) ---

    private volatile int askState; // -1 open, 0 cancelled, 1 answered
    private volatile String askText = "";

    public void askBegin(byte[] question, byte[] first, int maxLength) {
        final String title = new String(question, java.nio.charset.StandardCharsets.UTF_8);
        final String text = first != null ? new String(first, java.nio.charset.StandardCharsets.UTF_8) : null;
        askState = -1;
        askText = "";
        runOnUiThread(() -> {
            try {
                showAsk(title, text, maxLength);
            } catch (Exception e) { // (no window now: the app is being closed)
                Log.w(TAG, "can't ask", e);
                askState = 0;
            }
        });
    }

    private void showAsk(String title, String first, int maxLength) {
        final android.widget.EditText line = first != null ? new android.widget.EditText(this) : null;
        android.app.AlertDialog.Builder builder = new android.app.AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setTitle(line != null ? title : null)
            .setMessage(line != null ? null : title)
            .setNegativeButton(android.R.string.cancel, (dialog, which) -> askState = 0)
            .setPositiveButton(android.R.string.ok, (dialog, which) -> {
                askText = line != null ? line.getText().toString() : "";
                askState = 1;
            })
            .setOnCancelListener(dialog -> askState = 0);
        if (line != null) {
            line.setText(first);
            line.setSelection(line.length());
            line.setSingleLine(true);
            line.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            // (in letters: one beyond the first 65536 counts once, though Java keeps it as two)
            line.setFilters(new android.text.InputFilter[] {(source, start, end, dest, from, to) -> {
                String rest = dest.toString().substring(0, from) + dest.toString().substring(to);
                int room = maxLength - rest.codePointCount(0, rest.length());
                String more = source.subSequence(start, end).toString();
                if (more.codePointCount(0, more.length()) <= room) {
                    return null;
                }
                return room <= 0 ? "" : more.substring(0, more.offsetByCodePoints(0, room));
            }});
            // The keyboard doesn't take the whole screen of a phone that lies down.
            line.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            builder.setView(line);
        }
        final android.app.AlertDialog dialog = builder.create();
        if (line != null) {
            line.setOnEditorActionListener((view, action, event) -> {
                dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick();
                return true;
            });
            dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        }
        dialog.show();
        if (line != null) {
            line.requestFocus();
        }
    }

    public int askPoll() {
        return askState;
    }

    public byte[] askAnswer() {
        return askText.getBytes(java.nio.charset.StandardCharsets.UTF_8);
    }
}
