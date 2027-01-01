package io.github.papercutencore;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.util.Log;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.util.List;

/**
 * Why the last start ended before there was a game. A crash in the game has a report of its own, which the launcher shows; one in
 * the launcher or before it would leave nothing that a player could send. PrepareActivity shows what is found here.
 */
final class LastStart {
    private static final String TAG = "PaperCutEncore";
    private static final String JAVA_CRASH = "logs/java_crash.txt";
    private static final String TOLD = "logs/last_exit_told.txt"; // the time of the newest end that was looked at
    private static final String LAUNCHER_LOG = "logs/launcher.txt"; // host/src/main.cpp
    private static final String GAME_LOG = "logs/log.txt";
    private static final int TAIL = 12000; // of each log
    private static boolean isWatching;

    private LastStart() {}

    /** Errors of the Java side are kept for the next start; the system goes on with them as before. */
    static synchronized void watch(Context context) {
        if (isWatching) {
            return;
        }
        isWatching = true;
        final File file = new File(context.getFilesDir(), JAVA_CRASH);
        final Thread.UncaughtExceptionHandler before = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) -> {
            try {
                StringWriter words = new StringWriter();
                error.printStackTrace(new PrintWriter(words, true));
                write(file, "Thread " + thread.getName() + "\n" + words);
            } catch (Throwable another) {
                Log.w(TAG, "no note of the crash", another);
            }
            if (before != null) {
                before.uncaughtException(thread, error);
            }
        });
    }

    /** The report of a start that crashed before the game began, once; null when there was none. */
    static String takeReport(Context context) {
        try {
            return findReport(context);
        } catch (Exception e) {
            Log.w(TAG, "the last start can't be looked at", e); // (the game starts all the same)
            return null;
        }
    }

    private static String findReport(Context context) throws IOException {
        File files = context.getFilesDir();
        File javaFile = new File(files, JAVA_CRASH), launcher = new File(files, LAUNCHER_LOG), game = new File(files, GAME_LOG);
        String javaCrash = read(javaFile);
        javaFile.delete();
        String launcherLog = read(launcher).replaceAll("(?m)^.*: there is no text .*\n", ""); // (thousands of lines, and harmless)
        String end = Build.VERSION.SDK_INT >= Build.VERSION_CODES.R ? findEnd(context) : null;
        boolean isFromGame = game.lastModified() > launcher.lastModified();
        boolean hasCrashed = !javaCrash.isEmpty() || end != null || launcherLog.contains("\nCrash: ");
        if (!hasCrashed || (isFromGame && javaCrash.isEmpty())) {
            return null;
        }
        StringBuilder text = new StringBuilder("Paper Cut Encore for Android closed before the game began\n\n");
        text.append(describeDevice(context));
        add(text, "How Android says it ended", end);
        add(text, "Error in the app's Java side", javaCrash);
        add(text, "The launcher's log", launcherLog);
        add(text, "Android's log of this app", readSystemLog());
        return text.toString();
    }

    private static void add(StringBuilder text, String title, String part) {
        if (part != null && !part.isEmpty()) {
            text.append("\n== ").append(title).append("\n")
                .append(part.length() > TAIL ? part.substring(part.length() - TAIL) : part).append("\n");
        }
    }

    private static String describeDevice(Context context) {
        StringBuilder text = new StringBuilder();
        try {
            PackageInfo own = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            text.append("App: ").append(own.versionName).append(" (").append(own.getLongVersionCode()).append(")\n");
        } catch (PackageManager.NameNotFoundException e) {
            text.append("App: ?\n");
        }
        text.append("Device: ").append(Build.MANUFACTURER).append(" ").append(Build.MODEL).append(" (").append(Build.HARDWARE);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            text.append(", ").append(Build.SOC_MANUFACTURER).append(" ").append(Build.SOC_MODEL);
        }
        text.append(")\nAndroid: ").append(Build.VERSION.RELEASE).append(", API ").append(Build.VERSION.SDK_INT).append(", ")
            .append(Build.DISPLAY).append("\n");
        ActivityManager.MemoryInfo memory = new ActivityManager.MemoryInfo();
        ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
        manager.getMemoryInfo(memory);
        text.append("Memory: ").append(memory.totalMem >> 20).append(" MB, free ").append(memory.availMem >> 20).append(" MB\n");
        text.append("Storage free: ").append(context.getFilesDir().getUsableSpace() >> 20).append(" MB\n");
        text.append("Vulkan: ");
        for (android.content.pm.FeatureInfo feature : context.getPackageManager().getSystemAvailableFeatures()) {
            if (PackageManager.FEATURE_VULKAN_HARDWARE_VERSION.equals(feature.name)) {
                text.append(feature.version >> 22 & 0x7f).append(".").append(feature.version >> 12 & 0x3ff);
            }
        }
        text.append(", OpenGL ES ").append(manager.getDeviceConfigurationInfo().getGlEsVersion()).append("\n");
        return text.append("Files written out: ").append(PaperCutEncoreActivity.isUnpacked(context) ? "yes" : "no").append("\n").toString();
    }

    /** The app's newest end, if it was a crash that nobody has looked at yet. */
    @android.annotation.TargetApi(Build.VERSION_CODES.R)
    private static String findEnd(Context context) throws IOException {
        ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
        List<ApplicationExitInfo> ends = manager.getHistoricalProcessExitReasons(context.getPackageName(), 0, 8);
        File toldFile = new File(context.getFilesDir(), TOLD);
        String told = read(toldFile).trim();
        long before = told.isEmpty() ? 0 : Long.parseLong(told);
        for (ApplicationExitInfo end : ends) {
            if (!context.getPackageName().equals(end.getProcessName())) {
                continue; // (RelaunchActivity's)
            }
            if (end.getTimestamp() <= before) {
                return null;
            }
            write(toldFile, String.valueOf(end.getTimestamp()));
            return describeEnd(end);
        }
        return null;
    }

    @android.annotation.TargetApi(Build.VERSION_CODES.R)
    private static String describeEnd(ApplicationExitInfo end) {
        String reason;
        // What the system ends while the player is elsewhere is no crash.
        boolean wasSeen = end.getImportance() <= ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND;
        switch (end.getReason()) {
        case ApplicationExitInfo.REASON_CRASH: reason = "crash (Java)"; break;
        case ApplicationExitInfo.REASON_CRASH_NATIVE: reason = "crash (native)"; break;
        case ApplicationExitInfo.REASON_ANR: reason = "no answer"; break;
        case ApplicationExitInfo.REASON_INITIALIZATION_FAILURE: reason = "didn't start"; break;
        case ApplicationExitInfo.REASON_LOW_MEMORY: reason = wasSeen ? "too little memory" : null; break;
        case ApplicationExitInfo.REASON_SIGNALED: reason = wasSeen ? "ended by a signal" : null; break;
        default: reason = null;
        }
        if (reason == null) {
            return null;
        }
        StringBuilder text = new StringBuilder(reason).append(", status ").append(end.getStatus()).append(", memory used ")
            .append(end.getPss() >> 10).append(" MB");
        if (end.getDescription() != null) {
            text.append("\n").append(end.getDescription());
        }
        try (InputStream trace = end.getTraceInputStream()) {
            if (trace != null) {
                byte[] bytes = readAll(trace, 8 << 20);
                text.append("\n").append(end.getReason() == ApplicationExitInfo.REASON_CRASH_NATIVE ? Tombstone.describe(bytes)
                    : new String(bytes, 0, Math.min(bytes.length, TAIL / 2), StandardCharsets.UTF_8));
            }
        } catch (IOException | RuntimeException e) {
            text.append("\n(its trace can't be read: ").append(e).append(")");
        }
        return text.toString();
    }

    /** An app may read what it has written there itself, with the starts before this one. */
    private static String readSystemLog() {
        try {
            Process process = new ProcessBuilder("logcat", "-d", "-t", "400", "-v", "time").redirectErrorStream(true).start();
            process.getOutputStream().close();
            try (InputStream in = process.getInputStream()) {
                return new String(readAll(in, 1 << 20), StandardCharsets.UTF_8);
            }
        } catch (IOException e) {
            return "";
        }
    }

    static void write(File file, String text) throws IOException {
        File folder = file.getParentFile();
        if (folder != null) {
            folder.mkdirs();
        }
        try (OutputStream out = new FileOutputStream(file)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    private static String read(File file) {
        try (InputStream in = new FileInputStream(file)) {
            return new String(readAll(in, 4 << 20), StandardCharsets.UTF_8);
        } catch (IOException e) {
            return "";
        }
    }

    private static byte[] readAll(InputStream in, int most) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        int read;
        while (out.size() < most && (read = in.read(buffer)) != -1) {
            out.write(buffer, 0, read);
        }
        return out.toByteArray();
    }

    /**
     * Android's record of a native crash (tombstone.proto of debuggerd), only as far as a report needs it: what happened, and the
     * callers in the thread that crashed. Memory and registers, which it has too, are left out.
     */
    private static final class Tombstone {
        private final byte[] data;
        private int at;
        private final int end;
        private int field, kind;
        private long number;
        private int from, to; // of a text or a message

        private Tombstone(byte[] data, int at, int end) {
            this.data = data;
            this.at = at;
            this.end = end;
        }

        static String describe(byte[] data) {
            StringBuilder text = new StringBuilder();
            long crashed = -1;
            for (Tombstone all = new Tombstone(data, 0, data.length); all.next();) {
                switch (all.field) {
                case 6: crashed = all.kind == 0 ? all.number : crashed; break; // tid
                case 10: // signal_info: number 1, name 2, code 3, code_name 4, has_fault_address 8, fault_address 9
                    for (Tombstone signal = all.inside(); signal.next();) {
                        if (signal.field == 2 || signal.field == 4) {
                            text.append(signal.text()).append(" ");
                        } else if (signal.field == 9) {
                            text.append("at 0x").append(Long.toHexString(signal.number));
                        }
                    }
                    text.append("\n");
                    break;
                case 14: text.append("Abort message: ").append(all.text()).append("\n"); break;
                case 15: // causes: human_readable 1
                    for (Tombstone cause = all.inside(); cause.next();) {
                        if (cause.field == 1 && cause.kind == 2) {
                            text.append("Cause: ").append(cause.text()).append("\n");
                        }
                    }
                    break;
                default:
                }
            }
            for (Tombstone all = new Tombstone(data, 0, data.length); all.next();) {
                if (all.field == 16 && all.kind == 2) { // threads: a map, key 1 and value 2
                    long id = -1;
                    Tombstone thread = null;
                    for (Tombstone entry = all.inside(); entry.next();) {
                        id = entry.field == 1 ? entry.number : id;
                        thread = entry.field == 2 ? entry.inside() : thread;
                    }
                    if (id == crashed && thread != null) {
                        addFrames(text, thread);
                    }
                }
            }
            return text.toString();
        }

        private static void addFrames(StringBuilder text, Tombstone thread) {
            int count = 0;
            while (thread.next()) {
                if (thread.field == 2 && thread.kind == 2) {
                    text.append("Thread: ").append(thread.text()).append("\n");
                } else if (thread.field == 4 && thread.kind == 2 && count < 48) { // rel_pc 1, function_name 4, file_name 6
                    String name = "", file = "?";
                    long place = 0;
                    for (Tombstone frame = thread.inside(); frame.next();) {
                        place = frame.field == 1 ? frame.number : place;
                        name = frame.field == 4 ? frame.text() : name;
                        file = frame.field == 6 ? frame.text() : file;
                    }
                    text.append("  #").append(count++).append(" ").append(file.substring(file.lastIndexOf('/') + 1)).append("+0x")
                        .append(Long.toHexString(place)).append(" ").append(name).append("\n");
                }
            }
        }

        private Tombstone inside() {
            return new Tombstone(data, kind == 2 ? from : 0, kind == 2 ? to : 0);
        }

        private String text() {
            return kind == 2 ? new String(data, from, to - from, StandardCharsets.UTF_8) : "";
        }

        private long readNumber() {
            long value = 0;
            for (int shift = 0; at < end && shift < 64; shift += 7) {
                byte part = data[at++];
                value |= (long) (part & 0x7f) << shift;
                if (part >= 0) {
                    break;
                }
            }
            return value;
        }

        private boolean next() {
            if (at >= end) {
                return false;
            }
            long key = readNumber();
            field = (int) (key >>> 3);
            kind = (int) (key & 7);
            number = 0;
            switch (kind) {
            case 0: number = readNumber(); return true;
            case 1: at += 8; return at <= end;
            case 2:
                long length = readNumber();
                if (length < 0 || length > end - at) {
                    return false;
                }
                from = at;
                to = at += (int) length;
                return true;
            case 5: at += 4; return at <= end;
            default: return false;
            }
        }
    }
}
