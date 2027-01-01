package io.github.papercutencore;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.speech.tts.TextToSpeech;
import android.speech.tts.UtteranceProgressListener;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import org.json.JSONException;
import org.json.JSONObject;

public class PaperCutEncoreActivity extends SystemBridge {
    /** A piece of what SystemBridge's httpGet or httpPost fetches. (here: extern/paper_cut/settings/http.cpp gives it to this class) */
    static native boolean httpData(long handle, byte[] data, int length, long total);

    private static final String TAG = "PaperCutEncore";
    private static final String ASSETS_VERSION_ASSET = "pce_assets_version.txt";
    private static final String ASSETS_VERSION_FILE = ".pce_assets_version";
    private static final String[] BUNDLED_DIRS = new String[] { "assets", "features" };
    private static final int COPY_BUFFER_SIZE = 8192;
    private static final int REQ_PICK_FOLDER = 0x5043;
    private static final int REQ_PICK_DRIVER_ZIP = 0x5044;
    private static final int REQ_READ_FILES = 0x5045;
    private static final String DRIVER_DIR_NAME = "custom_driver";
    private static final String DRIVER_META_FILE = "active_driver.txt";
    private static final String DRIVER_BOOT_SENTINEL = "boot_pending";
    private static final String DRIVER_STATUS_FILE = "last_driver_status.txt";
    private static final long MAX_DRIVER_EXTRACT_BYTES = 128L * 1024L * 1024L;

    private final Object ttsLock = new Object();
    private TextToSpeech tts;
    private boolean ttsInitializing;
    private boolean ttsDestroyed;
    private volatile boolean ttsReady;
    private volatile boolean ttsMissing;
    private volatile boolean ttsSpeaking;
    private String pendingText;
    private String pendingLang;
    private int pendingRate;
    private long utteranceSeq;
    private String activeUtteranceId;

    private final Object pickerLock = new Object();
    private volatile int pickFolderState; // -1 open, 0 cancelled, 1 picked
    private volatile String pickFolderPath = "";
    private String unreadFolder; // picked, and waits until the player lets the app read it (UI thread only)
    private boolean asksForFiles;

    private final Object driverLock = new Object();
    private volatile int pickDriverState; // -1 open, 0 cancelled/failed, 1 installed
    private volatile String customDriverStatus = "system";

    private SecondScreen secondScreen; // of a handheld with two

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        LastStart.watch(getApplicationContext());
        // Extract bundled assets/ and features/ before SDL loads libmain.so and launches SDL_main.
        // (PrepareActivity has done it already, unless something other than the home screen started the game)
        extractBundledAssets(this);
        setSwitches(this);
        // Configure optional AdrenoTools / Turnip custom Vulkan driver with boot-crash sentinel revert.
        prepareCustomVulkanDriver();
        if (Build.MODEL != null && Build.MODEL.toLowerCase(java.util.Locale.ROOT).contains("quest")) {
            try {
                // A Meta Quest's pointer is a mouse to Android: its clicks are fingers for the on-screen controls.
                android.system.Os.setenv("TTYD_TOUCH_MOUSE", "1", false);
            } catch (android.system.ErrnoException e) {
                Log.w(TAG, "TTYD_TOUCH_MOUSE not set: " + e);
            }
        }
        super.onCreate(savedInstanceState);
        if (getRequestedOrientation() != ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE) {
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        }
        Window window = getWindow();
        if (window != null) {
            window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        }
        hideSystemUi();
        takeInvite(getIntent());
    }

    /** A friend's invite link, papercut-encore://join/CODE, goes to the game as a dropped file does (features/paper_cut/device_start.cpp). */
    private static void takeInvite(Intent intent) {
        if (intent != null && Intent.ACTION_VIEW.equals(intent.getAction()) && intent.getData() != null
                && "papercut-encore".equals(intent.getData().getScheme())) {
            onNativeDropFile(intent.getDataString());
        }
    }

    /** One that is opened while the game runs. */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        takeInvite(intent);
    }

    @Override
    protected void onResume() {
        super.onResume();
        setAway(false);
        if (secondScreen == null) {
            secondScreen = new SecondScreen(this);
        }
        secondScreen.start();
        hideSystemUi();
        if (asksForFiles) {
            asksForFiles = false;
            endAskForFiles();
        }
    }

    /** Whoever leaves the app while a graphics driver starts doesn't make that driver a broken one (host/src/android_driver.c). */
    private static native void nativeSetAway(boolean isAway);

    private static void setAway(boolean isAway) {
        try {
            nativeSetAway(isAway);
        } catch (UnsatisfiedLinkError e) {
            // (the program's library isn't there yet, or has no such drivers)
        }
    }

    @Override
    protected void onPause() {
        setAway(true);
        if (secondScreen != null) {
            secondScreen.stop();
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        TextToSpeech toShutdown;
        synchronized (ttsLock) {
            ttsDestroyed = true;
            ttsReady = false;
            ttsSpeaking = false;
            pendingText = null;
            pendingLang = null;
            activeUtteranceId = null;
            toShutdown = tts;
            tts = null;
        }
        if (toShutdown != null) {
            try {
                toShutdown.stop();
                toShutdown.shutdown();
            } catch (Exception e) {
                Log.w(TAG, "Error shutting down TextToSpeech", e);
            }
        }
        super.onDestroy();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQ_PICK_FOLDER) {
            String resolved = "";
            if (resultCode == Activity.RESULT_OK && data != null) {
                Uri treeUri = data.getData();
                if (treeUri != null) {
                    try {
                        int takeFlags = data.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION;
                        if (takeFlags == 0) {
                            takeFlags = Intent.FLAG_GRANT_READ_URI_PERMISSION;
                        }
                        getContentResolver().takePersistableUriPermission(treeUri, takeFlags);
                    } catch (SecurityException | IllegalArgumentException e) {
                        Log.w(TAG, "Unable to persist folder URI permission", e);
                    }
                    resolved = resolveTreeUriToPath(treeUri);
                }
            }
            if (resolved.isEmpty() || canReadFilesIn(resolved)) {
                endPickFolder(resolved);
            } else {
                askForFiles(resolved);
            }
            return;
        }
        if (requestCode == REQ_PICK_DRIVER_ZIP) {
            boolean ok = false;
            if (resultCode == Activity.RESULT_OK && data != null && data.getData() != null) {
                ok = pceInstallCustomDriverZip(data.getData());
            }
            synchronized (driverLock) {
                pickDriverState = ok ? 1 : 0;
            }
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    private void endPickFolder(String path) {
        synchronized (pickerLock) {
            pickFolderPath = path;
            pickFolderState = path.isEmpty() ? 0 : 1;
        }
    }

    // --- Reading the game's folder where the player keeps it ---
    //
    // The game is thousands of files, read all the time by their paths. Android's document pickers give them one by one
    // through another app, too slowly for that, and a copy would take 5 GB more. So outside the app's own folder the player
    // is asked once for the access to files that Android has for such apps.

    private boolean canReadFilesIn(String folder) {
        File own = getExternalFilesDir(null);
        if (own != null && (folder + "/").startsWith(own.getAbsolutePath() + "/")) {
            return true;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return android.os.Environment.isExternalStorageManager();
        }
        return checkSelfPermission(android.Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED;
    }

    private void askForFiles(String folder) {
        unreadFolder = folder;
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            requestPermissions(new String[] { android.Manifest.permission.READ_EXTERNAL_STORAGE }, REQ_READ_FILES);
            return;
        }
        File own = getExternalFilesDir(null);
        new android.app.AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
            .setMessage("Android lets an app read a folder of games only with the access to all files. Paper Cut Encore reads "
                + "the folder you choose and nothing else.\n\nWithout it, copy the game into this app's own folder"
                + (own != null ? ":\n" + own.getAbsolutePath() : "."))
            .setNegativeButton(android.R.string.cancel, (dialog, which) -> endAskForFiles())
            .setOnCancelListener(dialog -> endAskForFiles())
            .setPositiveButton("Settings", (dialog, which) -> {
                asksForFiles = true; // (onResume looks what became of it)
                Intent intent = new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName()));
                try {
                    startActivity(intent);
                } catch (ActivityNotFoundException e) {
                    try {
                        startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    } catch (ActivityNotFoundException none) {
                        Log.w(TAG, "No settings for the access to files", none);
                        asksForFiles = false;
                        endAskForFiles();
                    }
                }
            })
            .show();
    }

    private void endAskForFiles() {
        String folder = unreadFolder;
        unreadFolder = null;
        if (folder != null) {
            endPickFolder(canReadFilesIn(folder) ? folder : "");
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        if (requestCode == REQ_READ_FILES) {
            endAskForFiles();
            return;
        }
        super.onRequestPermissionsResult(requestCode, permissions, results);
    }

    /** A picked document's path, if the app can read it there: a disc is read in place then. "": it has none. */
    public String pcePathOfDocument(String address) {
        String path = "";
        try {
            String id = DocumentsContract.getDocumentId(Uri.parse(address));
            if (id.startsWith("raw:")) {
                path = id.substring(4);
            } else if ("com.android.externalstorage.documents".equals(Uri.parse(address).getAuthority())) {
                path = pathOfDocumentId(id);
            }
        } catch (IllegalArgumentException e) {
            return "";
        }
        return !path.isEmpty() && new File(path).canRead() ? path : "";
    }

    public void pceTtsSay(String text, String language, int rate) {
        if (text == null || text.isEmpty()) {
            pceTtsStop();
            return;
        }
        boolean startInit = false;
        synchronized (ttsLock) {
            if (ttsDestroyed || ttsMissing) {
                ttsSpeaking = false;
                return;
            }
            pendingText = text;
            pendingLang = language;
            pendingRate = rate;
            ttsSpeaking = true;
            if (!ttsReady && !ttsInitializing) {
                ttsInitializing = true;
                startInit = true;
            }
        }
        if (startInit) {
            runOnUiThread(this::initTtsOnUiThread);
        } else {
            runOnUiThread(this::flushPendingTtsOnUiThread);
        }
    }

    public void pceTtsStop() {
        TextToSpeech engine;
        synchronized (ttsLock) {
            pendingText = null;
            pendingLang = null;
            activeUtteranceId = null;
            ttsSpeaking = false;
            engine = tts;
        }
        if (engine != null) {
            runOnUiThread(() -> {
                try {
                    engine.stop();
                } catch (Exception e) {
                    Log.w(TAG, "Error stopping TextToSpeech", e);
                }
            });
        }
    }

    public boolean pceTtsIsSpeaking() {
        return ttsSpeaking;
    }

    public boolean pceTtsIsMissing() {
        return ttsMissing;
    }

    private void initTtsOnUiThread() {
        synchronized (ttsLock) {
            if (ttsDestroyed || ttsReady || ttsMissing) {
                ttsInitializing = false;
                return;
            }
        }
        final TextToSpeech[] holder = new TextToSpeech[1];
        try {
            holder[0] = new TextToSpeech(getApplicationContext(), status -> {
                TextToSpeech engine = holder[0];
                if (status == TextToSpeech.SUCCESS && engine != null) {
                    try {
                        engine.setOnUtteranceProgressListener(new UtteranceProgressListener() {
                            @Override
                            public void onStart(String utteranceId) {
                                synchronized (ttsLock) {
                                    if (utteranceId != null && utteranceId.equals(activeUtteranceId)) {
                                        ttsSpeaking = true;
                                    }
                                }
                            }

                            @Override
                            public void onDone(String utteranceId) {
                                clearSpeakingIfActive(utteranceId);
                            }

                            @Override
                            @Deprecated
                            public void onError(String utteranceId) {
                                clearSpeakingIfActive(utteranceId);
                            }

                            @Override
                            public void onError(String utteranceId, int errorCode) {
                                clearSpeakingIfActive(utteranceId);
                            }

                            @Override
                            public void onStop(String utteranceId, boolean interrupted) {
                                clearSpeakingIfActive(utteranceId);
                            }
                        });
                    } catch (Exception e) {
                        Log.w(TAG, "Failed to attach UtteranceProgressListener", e);
                    }
                }
                boolean shouldShutdown = false;
                boolean shouldFlush = false;
                synchronized (ttsLock) {
                    ttsInitializing = false;
                    if (ttsDestroyed) {
                        shouldShutdown = true;
                    } else if (status == TextToSpeech.SUCCESS && engine != null) {
                        tts = engine;
                        ttsReady = true;
                        ttsMissing = false;
                        shouldFlush = (pendingText != null);
                    } else {
                        ttsMissing = true;
                        ttsReady = false;
                        ttsSpeaking = false;
                        pendingText = null;
                        pendingLang = null;
                        activeUtteranceId = null;
                        shouldShutdown = (engine != null);
                    }
                }
                if (shouldShutdown && engine != null) {
                    try {
                        engine.shutdown();
                    } catch (Exception e) {
                        Log.w(TAG, "Error shutting down failed/late TextToSpeech", e);
                    }
                    return;
                }
                if (shouldFlush) {
                    runOnUiThread(this::flushPendingTtsOnUiThread);
                }
            });
            boolean shutdownNow = false;
            synchronized (ttsLock) {
                if (ttsDestroyed && holder[0] != null) {
                    ttsInitializing = false;
                    shutdownNow = true;
                } else if (!ttsReady && !ttsMissing) {
                    tts = holder[0];
                }
            }
            if (shutdownNow) {
                holder[0].shutdown();
            }
        } catch (Exception e) {
            Log.w(TAG, "Failed to initialize TextToSpeech", e);
            synchronized (ttsLock) {
                ttsInitializing = false;
                ttsReady = false;
                ttsMissing = true;
                ttsSpeaking = false;
                pendingText = null;
                pendingLang = null;
                activeUtteranceId = null;
            }
        }
    }

    private void flushPendingTtsOnUiThread() {
        TextToSpeech engine;
        String text;
        String language;
        int rate;
        String utteranceId;
        synchronized (ttsLock) {
            if (ttsDestroyed || !ttsReady || tts == null || pendingText == null) {
                return;
            }
            engine = tts;
            text = pendingText;
            language = pendingLang;
            rate = pendingRate;
            pendingText = null;
            pendingLang = null;
            utteranceId = "pce-" + (++utteranceSeq);
            activeUtteranceId = utteranceId;
            ttsSpeaking = true;
        }
        try {
            Locale target = resolveTtsLocale(language);
            if (engine.isLanguageAvailable(target) >= TextToSpeech.LANG_AVAILABLE) {
                engine.setLanguage(target);
            } else {
                Locale fallback = Locale.getDefault();
                if (engine.isLanguageAvailable(fallback) >= TextToSpeech.LANG_AVAILABLE) {
                    engine.setLanguage(fallback);
                }
            }
            float speechRate = Math.max(0.25f, Math.min(3.0f, (float) Math.pow(2.0, rate / 10.0)));
            engine.setSpeechRate(speechRate);
            int res = engine.speak(text, TextToSpeech.QUEUE_FLUSH, null, utteranceId);
            if (res != TextToSpeech.SUCCESS) {
                clearSpeakingIfActive(utteranceId);
            }
        } catch (Exception e) {
            Log.w(TAG, "TextToSpeech speak failed", e);
            clearSpeakingIfActive(utteranceId);
        }
    }

    private void clearSpeakingIfActive(String utteranceId) {
        synchronized (ttsLock) {
            if (utteranceId != null && utteranceId.equals(activeUtteranceId)) {
                activeUtteranceId = null;
                ttsSpeaking = false;
            }
        }
    }

    private static Locale resolveTtsLocale(String language) {
        if (language == null || language.trim().isEmpty()) {
            return Locale.getDefault();
        }
        Locale locale = Locale.forLanguageTag(language.trim().replace('_', '-'));
        return locale.getLanguage().isEmpty() ? Locale.getDefault() : locale;
    }

    public int pcePickFolderBegin() {
        if (isFinishing() || isDestroyed()) {
            return 0;
        }
        synchronized (pickerLock) {
            if (pickFolderState == -1) {
                return 1;
            }
            pickFolderState = -1;
            pickFolderPath = "";
        }
        runOnUiThread(() -> {
            try {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                startActivityForResult(intent, REQ_PICK_FOLDER);
            } catch (ActivityNotFoundException | SecurityException | IllegalStateException e) {
                Log.w(TAG, "Unable to launch folder picker", e);
                synchronized (pickerLock) {
                    pickFolderPath = "";
                    pickFolderState = 0;
                }
            }
        });
        return 1;
    }

    /** Whether the game's files there can be read (host/src/launch.cpp). The player can take the access back at any time. */
    public int pceCanReadFilesIn(String place) {
        return canReadFilesIn(place) || (place + "/").startsWith(getDataDir().getAbsolutePath() + "/") ? 1 : 0;
    }

    /** Asks for that access again; pceAskForFilesPoll says when the player has answered. */
    public int pceAskForFilesBegin(String place) {
        if (isFinishing() || isDestroyed()) {
            return 0;
        }
        synchronized (pickerLock) {
            pickFolderState = -1;
            pickFolderPath = "";
        }
        runOnUiThread(() -> {
            try {
                askForFiles(place);
            } catch (RuntimeException e) { // (no window now: the app is being closed)
                Log.w(TAG, "can't ask for the access to files", e);
                endAskForFiles();
            }
        });
        return 1;
    }

    public int pceAskForFilesPoll(String place) {
        return pickFolderState;
    }

    public int pcePickFolderPoll() {
        return pickFolderState;
    }

    public String pcePickFolderPath() {
        String path = pickFolderPath;
        return path != null ? path : "";
    }

    public int pcePickDriverZipBegin() {
        if (isFinishing() || isDestroyed()) {
            return 0;
        }
        synchronized (driverLock) {
            if (pickDriverState == -1) {
                return 1;
            }
            pickDriverState = -1;
        }
        runOnUiThread(() -> {
            try {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                intent.setType("application/zip");
                intent.putExtra(Intent.EXTRA_MIME_TYPES,
                    new String[] { "application/zip", "application/x-zip-compressed", "application/octet-stream" });
                startActivityForResult(intent, REQ_PICK_DRIVER_ZIP);
            } catch (ActivityNotFoundException | SecurityException | IllegalStateException e) {
                Log.w(TAG, "Unable to launch custom Vulkan driver zip picker", e);
                synchronized (driverLock) {
                    pickDriverState = 0;
                }
            }
        });
        return 1;
    }

    public int pcePickDriverZipPoll() {
        return pickDriverState;
    }

    public String pceGetCustomDriverStatus() {
        return customDriverStatus != null ? customDriverStatus : "system";
    }

    public void pceClearCustomDriver() {
        File filesDir = getFilesDir();
        if (filesDir == null) {
            return;
        }
        File driverDir = new File(filesDir, DRIVER_DIR_NAME);
        deleteRecursively(driverDir);
        unsetDriverEnv();
        synchronized (driverLock) {
            customDriverStatus = "system";
        }
    }

    public boolean pceInstallCustomDriverZip(Uri zipUri) {
        File filesDir = getFilesDir();
        if (filesDir == null || zipUri == null) {
            return false;
        }
        File driverDir = new File(filesDir, DRIVER_DIR_NAME);
        File tmpDir = new File(filesDir, DRIVER_DIR_NAME + ".tmp");
        deleteRecursively(tmpDir);
        if (!tmpDir.mkdirs()) {
            Log.e(TAG, "Failed to create temp directory for custom Vulkan driver");
            return false;
        }
        try {
            long totalExtracted = 0L;
            String tmpCanonical = tmpDir.getCanonicalPath() + File.separator;
            String firstSoName = null;
            byte[] buffer = new byte[COPY_BUFFER_SIZE];
            try (InputStream rawIn = getContentResolver().openInputStream(zipUri)) {
                if (rawIn == null) {
                    throw new IOException("Unable to open driver zip stream");
                }
                try (ZipInputStream zip = new ZipInputStream(rawIn)) {
                    ZipEntry entry;
                    while ((entry = zip.getNextEntry()) != null) {
                        String entryName = entry.getName();
                        if (entryName == null || entryName.isEmpty() || entry.isDirectory()) {
                            zip.closeEntry();
                            continue;
                        }
                        File target = new File(tmpDir, entryName);
                        String targetCanonical = target.getCanonicalPath();
                        if (!targetCanonical.startsWith(tmpCanonical)) {
                            throw new IOException("Blocked zip-slip entry: " + entryName);
                        }
                        File parent = target.getParentFile();
                        if (parent != null && !parent.exists() && !parent.mkdirs()) {
                            throw new IOException("Failed to create driver subdir: " + parent.getAbsolutePath());
                        }
                        try (OutputStream out = new FileOutputStream(target)) {
                            int read;
                            while ((read = zip.read(buffer)) != -1) {
                                totalExtracted += read;
                                if (totalExtracted > MAX_DRIVER_EXTRACT_BYTES) {
                                    throw new IOException("Custom Vulkan driver archive exceeds size limit");
                                }
                                out.write(buffer, 0, read);
                            }
                        }
                        // Ensure extracted shared library is readable/executable for dlopen on Android.
                        if (entryName.endsWith(".so")) {
                            //noinspection ResultOfMethodCallIgnored
                            target.setReadable(true, true);
                            //noinspection ResultOfMethodCallIgnored
                            target.setExecutable(true, true);
                            if (firstSoName == null) {
                                firstSoName = targetCanonical.substring(tmpCanonical.length()).replace('\\', '/');
                            }
                        }
                        zip.closeEntry();
                    }
                }
            }
            String libraryRelPath = resolveDriverLibrary(tmpDir, firstSoName);
            if (libraryRelPath == null || libraryRelPath.isEmpty()) {
                throw new IOException("No Vulkan driver .so found inside archive");
            }
            writeTextFileAtomically(new File(tmpDir, DRIVER_META_FILE), libraryRelPath);
            //noinspection ResultOfMethodCallIgnored
            new File(tmpDir, DRIVER_BOOT_SENTINEL).delete();
            writeTextFileAtomically(new File(tmpDir, DRIVER_STATUS_FILE), "installed:" + libraryRelPath);
            replaceDirectory(tmpDir, driverDir);
            synchronized (driverLock) {
                customDriverStatus = "installed:" + libraryRelPath;
            }
            Log.i(TAG, "Installed custom Vulkan driver: " + libraryRelPath);
            return true;
        } catch (IOException | SecurityException e) {
            Log.e(TAG, "Failed to install custom Vulkan driver zip", e);
            deleteRecursively(tmpDir);
            synchronized (driverLock) {
                customDriverStatus = "install_failed";
            }
            return false;
        }
    }

    private static String resolveDriverLibrary(File driverRoot, String fallbackRelPath) {
        File metaJson = new File(driverRoot, "meta.json");
        if (metaJson.isFile()) {
            String raw = readTextFile(metaJson);
            if (raw != null && !raw.isEmpty()) {
                try {
                    JSONObject obj = new JSONObject(raw);
                    String libName = obj.optString("libraryName", "").trim();
                    if (!libName.isEmpty() && !libName.contains("..") && !libName.startsWith("/")) {
                        File candidate = new File(driverRoot, libName);
                        if (candidate.isFile()) {
                            return libName;
                        }
                    }
                } catch (JSONException e) {
                    Log.w(TAG, "Invalid AdrenoTools meta.json in driver archive", e);
                }
            }
        }
        return fallbackRelPath;
    }

    private void prepareCustomVulkanDriver() {
        unsetDriverEnv();
        File filesDir = getFilesDir();
        if (filesDir == null) {
            return;
        }
        File driverDir = new File(filesDir, DRIVER_DIR_NAME);
        File metaFile = new File(driverDir, DRIVER_META_FILE);
        File sentinelFile = new File(driverDir, DRIVER_BOOT_SENTINEL);
        File statusFile = new File(driverDir, DRIVER_STATUS_FILE);
        if (!driverDir.isDirectory()) {
            return;
        }
        // Boot-crash sentinel: if the previous launch failed before VkDevice init completed, revert automatically.
        if (sentinelFile.exists()) {
            Log.w(TAG, "Previous custom Vulkan driver boot failed; reverting to system libvulkan.so");
            //noinspection ResultOfMethodCallIgnored
            sentinelFile.delete();
            //noinspection ResultOfMethodCallIgnored
            metaFile.delete();
            try {
                writeTextFileAtomically(statusFile, "reverted_after_crash");
            } catch (IOException e) {
                Log.w(TAG, "Failed to write driver revert status", e);
            }
            synchronized (driverLock) {
                customDriverStatus = "reverted_after_crash";
            }
            return;
        }
        String relPath = readTextFile(metaFile);
        if (relPath == null || relPath.isEmpty() || relPath.contains("..") || relPath.startsWith("/")) {
            return;
        }
        File soFile = new File(driverDir, relPath);
        if (!soFile.isFile()) {
            return;
        }
        try {
            writeTextFileAtomically(sentinelFile, relPath);
            Os.setenv("PCE_CUSTOM_VK_DRIVER", soFile.getAbsolutePath(), true);
            Os.setenv("PCE_CUSTOM_VK_DRIVER_DIR", driverDir.getAbsolutePath(), true);
            Os.setenv("PCE_CUSTOM_VK_DRIVER_SENTINEL", sentinelFile.getAbsolutePath(), true);
            synchronized (driverLock) {
                customDriverStatus = "active:" + relPath;
            }
            Log.i(TAG, "Armed custom Vulkan driver: " + soFile.getAbsolutePath());
        } catch (IOException | ErrnoException e) {
            Log.w(TAG, "Failed to arm custom Vulkan driver; using system libvulkan.so", e);
            //noinspection ResultOfMethodCallIgnored
            sentinelFile.delete();
            unsetDriverEnv();
        }
    }

    private static void unsetDriverEnv() {
        try {
            Os.unsetenv("PCE_CUSTOM_VK_DRIVER");
            Os.unsetenv("PCE_CUSTOM_VK_DRIVER_DIR");
            Os.unsetenv("PCE_CUSTOM_VK_DRIVER_SENTINEL");
        } catch (ErrnoException e) {
            Log.w(TAG, "Failed to clear custom driver env vars", e);
        }
    }

    private static String resolveTreeUriToPath(Uri treeUri) {
        if (!"com.android.externalstorage.documents".equals(treeUri.getAuthority())) {
            return "";
        }
        final String docId;
        try {
            docId = DocumentsContract.getTreeDocumentId(treeUri);
        } catch (IllegalArgumentException e) {
            return "";
        }
        return docId != null ? pathOfDocumentId(docId) : "";
    }

    private static String pathOfDocumentId(String docId) {
        int colon = docId.indexOf(':');
        if (colon < 0) {
            return "";
        }
        String volume = docId.substring(0, colon);
        String rel = docId.substring(colon + 1);
        if ("raw".equalsIgnoreCase(volume)) {
            return rel.startsWith("/") ? rel : "";
        }
        if ("primary".equalsIgnoreCase(volume)) {
            return rel.isEmpty() ? "/storage/emulated/0" : "/storage/emulated/0/" + rel;
        }
        if ("home".equalsIgnoreCase(volume)) {
            return rel.isEmpty() ? "/storage/emulated/0/Documents" : "/storage/emulated/0/Documents/" + rel;
        }
        if (volume.isEmpty() || ".".equals(volume) || "..".equals(volume)
                || volume.indexOf('/') >= 0 || volume.indexOf('\\') >= 0) {
            return "";
        }
        return rel.isEmpty() ? "/storage/" + volume : "/storage/" + volume + "/" + rel;
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemUi();
        }
    }

    /** The row "Show the system bars" (features/paper_cut/android.cpp tells it). */
    private static volatile boolean sShowsBars = false;

    public static int systemBars(String shows) {
        sShowsBars = "1".equals(shows);
        final Object activity = getContext();  // (SDL keeps it)
        if (!(activity instanceof PaperCutEncoreActivity)) {
            return 0;
        }
        ((PaperCutEncoreActivity) activity).runOnUiThread(((PaperCutEncoreActivity) activity)::hideSystemUi);
        return 1;
    }

    private void hideSystemUi() {
        Window window = getWindow();
        if (window == null) {
            return;
        }
        WindowManager.LayoutParams attrs = window.getAttributes();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            attrs.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            window.setAttributes(attrs);
            window.setDecorFitsSystemWindows(false);
            // Ensure the decor view exists before querying the insets controller.
            window.getDecorView();
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
                );
                int bars = WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars();
                if (sShowsBars) {
                    controller.show(bars);
                } else {
                    controller.hide(bars);
                }
            }
        } else {
            attrs.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(attrs);
            View decor = window.getDecorView();
            decor.setSystemUiVisibility(sShowsBars ? View.SYSTEM_UI_FLAG_LAYOUT_STABLE :
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
            );
        }
    }

    /** How many of the bundled files have been written by now, for PrepareActivity. */
    static volatile int unpackedFiles;

    static boolean isUnpacked(Context context) {
        File filesDir = context.getFilesDir();
        return filesDir != null && hasExtractedDirs(filesDir)
            && buildAssetsStamp(context).equals(readTextFile(new File(filesDir, ASSETS_VERSION_FILE)));
    }

    static synchronized void extractBundledAssets(Context context) {
        File filesDir = context.getFilesDir();
        if (filesDir == null) {
            Log.e(TAG, "getFilesDir() returned null; skipping bundled asset extraction");
            return;
        }

        AssetManager assetManager = context.getAssets();
        String expectedStamp = buildAssetsStamp(context);
        File markerFile = new File(filesDir, ASSETS_VERSION_FILE);
        String installedStamp = readTextFile(markerFile);
        if (expectedStamp.equals(installedStamp) && hasExtractedDirs(filesDir)) {
            return;
        }

        File[] tmpDirs = new File[BUNDLED_DIRS.length];
        try {
            for (int i = 0; i < BUNDLED_DIRS.length; i++) {
                tmpDirs[i] = new File(filesDir, BUNDLED_DIRS[i] + ".tmp");
                deleteRecursively(tmpDirs[i]);
                extractAssetDir(assetManager, BUNDLED_DIRS[i], tmpDirs[i]);
            }

            for (int i = 0; i < BUNDLED_DIRS.length; i++) {
                replaceDirectory(tmpDirs[i], new File(filesDir, BUNDLED_DIRS[i]));
                tmpDirs[i] = null;
            }

            writeTextFileAtomically(markerFile, expectedStamp);
            Log.i(TAG, "Extracted bundled assets (" + expectedStamp + ") to " + filesDir.getAbsolutePath());
        } catch (IOException e) {
            Log.e(TAG, "Failed to extract bundled assets", e);
            for (File tmpDir : tmpDirs) {
                if (tmpDir != null) {
                    deleteRecursively(tmpDir);
                }
            }
        }
    }

    private static boolean hasExtractedDirs(File filesDir) {
        return new File(filesDir, "assets/fonts").isDirectory()
            && new File(filesDir, "features").isDirectory();
    }

    private static String buildAssetsStamp(Context context) {
        String bundledVersion = readBundledVersion(context.getAssets());
        PackageInfo info = getOwnPackageInfo(context);
        if (info == null) {
            return bundledVersion != null ? bundledVersion : "unknown";
        }
        String packageVersion = info.getLongVersionCode() + "-" + (info.versionName != null ? info.versionName : "0");
        String versionPart = (bundledVersion != null && !bundledVersion.isEmpty()) ? bundledVersion : packageVersion;
        // Include lastUpdateTime so dev reinstalls with unchanged versionCode still refresh extracted files.
        return versionPart + ":" + info.lastUpdateTime;
    }

    private static PackageInfo getOwnPackageInfo(Context context) {
        try {
            PackageManager pm = context.getPackageManager();
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                return pm.getPackageInfo(context.getPackageName(), PackageManager.PackageInfoFlags.of(0));
            }
            return pm.getPackageInfo(context.getPackageName(), 0);
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, "Unable to read PackageInfo", e);
            return null;
        }
    }

    private static String readBundledVersion(AssetManager assetManager) {
        try (InputStream in = assetManager.open(ASSETS_VERSION_ASSET)) {
            return readAllUtf8(in).trim();
        } catch (IOException e) {
            return null;
        }
    }

    private static void extractAssetDir(AssetManager assetManager, String rootDir, File destDir) throws IOException {
        String[] children = assetManager.list(rootDir);
        if (children == null || children.length == 0) {
            throw new IOException("Missing or empty bundled asset directory: " + rootDir);
        }
        copyAssetTree(assetManager, rootDir, destDir, children);
    }

    private static void copyAssetTree(AssetManager assetManager, String assetPath, File outFile, String[] children)
            throws IOException {
        if (children != null && children.length > 0) {
            if (!outFile.exists() && !outFile.mkdirs()) {
                throw new IOException("Failed to create directory: " + outFile.getAbsolutePath());
            }
            for (String child : children) {
                if (child == null || child.isEmpty() || ".".equals(child) || "..".equals(child)
                        || child.indexOf('/') >= 0 || child.indexOf('\\') >= 0) {
                    continue;
                }
                String childAsset = assetPath + "/" + child;
                String[] grandChildren = assetManager.list(childAsset);
                copyAssetTree(assetManager, childAsset, new File(outFile, child), grandChildren);
            }
            return;
        }

        File parent = outFile.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs()) {
            throw new IOException("Failed to create parent directory: " + parent.getAbsolutePath());
        }
        byte[] buffer = new byte[COPY_BUFFER_SIZE];
        try (InputStream in = assetManager.open(assetPath);
             OutputStream out = new FileOutputStream(outFile)) {
            int read;
            while ((read = in.read(buffer)) != -1) {
                out.write(buffer, 0, read);
            }
        }
        unpackedFiles++;
    }

    private static void replaceDirectory(File tmpDir, File destDir) throws IOException {
        File oldDir = new File(destDir.getParentFile(), destDir.getName() + ".old");
        deleteRecursively(oldDir);
        boolean movedOld = false;
        if (destDir.exists()) {
            if (destDir.renameTo(oldDir)) {
                movedOld = true;
            } else {
                deleteRecursively(destDir);
            }
        }
        if (!tmpDir.renameTo(destDir)) {
            if (movedOld) {
                // Best-effort rollback so the previous extraction stays intact.
                //noinspection ResultOfMethodCallIgnored
                oldDir.renameTo(destDir);
            }
            throw new IOException("Failed to move extracted directory into place: " + destDir.getAbsolutePath());
        }
        if (movedOld) {
            deleteRecursively(oldDir);
        }
    }

    private static void deleteRecursively(File target) {
        if (!target.exists()) {
            return;
        }
        File[] children = target.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteRecursively(child);
            }
        }
        if (!target.delete()) {
            Log.w(TAG, "Failed to delete: " + target.getAbsolutePath());
        }
    }

    private static String readTextFile(File file) {
        if (!file.isFile()) {
            return null;
        }
        try (InputStream in = new FileInputStream(file)) {
            return readAllUtf8(in).trim();
        } catch (IOException e) {
            return null;
        }
    }

    private static String readAllUtf8(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[1024];
        int read;
        while ((read = in.read(buffer)) != -1) {
            out.write(buffer, 0, read);
        }
        return new String(out.toByteArray(), StandardCharsets.UTF_8);
    }

    private static void writeTextFileAtomically(File target, String content) throws IOException {
        File tmp = new File(target.getParentFile(), target.getName() + ".tmp");
        try (OutputStream out = new FileOutputStream(tmp)) {
            out.write((content + "\n").getBytes(StandardCharsets.UTF_8));
        }
        if (!tmp.renameTo(target)) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            throw new IOException("Failed to update marker file: " + target.getAbsolutePath());
        }
    }
}
