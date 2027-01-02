package com.crimsoncrossbunker.cataclysmcb;

import android.Manifest;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;
import android.preference.PreferenceManager;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class StoragePaths {
    static final String PREF_USE_LEGACY_STORAGE = "Use Legacy Storage";
    static final String PREF_STORAGE_LOCATION = "Android storage location";
    static final String PREF_STORAGE_EXPLICIT = "Android storage location explicit";
    static final String PREF_PUBLIC_STORAGE_MIGRATED = "Public Documents Storage Migrated v1";
    static final String STORAGE_LOCATION_APP_DATA = "app_data";
    static final String STORAGE_LOCATION_DOCUMENTS = "documents";
    static final String PUBLIC_USER_DIRECTORY = "cataclysm-ccb";
    static final String ASSET_MANIFEST_NAME = ".installed-assets.txt";
    static final String VERSION_FILE_NAME = "VERSION.txt";

    interface MigrationProgressListener {
        void onProgress(int copiedFiles);
    }

    private static final int COPY_BUFFER_BYTES = 65536;
    private static final int PROGRESS_REPORT_FILE_INTERVAL = 20;
    private static final long PROGRESS_REPORT_MIN_INTERVAL_MS = 80L;
    private static final List<String> USER_SUBDIRECTORIES = Collections.unmodifiableList(Arrays.asList(
        "save", "mods", "sound", "gfx", "font", "config", "templates", "memorial", "graveyard"
    ));
    private static final List<String> MIGRATABLE_USER_DIRECTORIES = Collections.unmodifiableList(Arrays.asList(
        "save", "mods", "sound", "font", "config", "templates", "memorial", "graveyard"
    ));
    private static final List<String> MIGRATABLE_ROOT_FILES = Collections.unmodifiableList(Arrays.asList(
        "user-default-mods.json"
    ));

    private StoragePaths() {
    }

    static String normalizeStorageLocation(String location) {
        return STORAGE_LOCATION_DOCUMENTS.equals(location)
            ? STORAGE_LOCATION_DOCUMENTS
            : STORAGE_LOCATION_APP_DATA;
    }

    static boolean isLegacyStorageLocation(String location) {
        return !STORAGE_LOCATION_DOCUMENTS.equals(normalizeStorageLocation(location));
    }

    static boolean hasPublicStoragePermission(Context context) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            return Environment.isExternalStorageManager();
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            return context.getApplicationContext().checkSelfPermission(
                Manifest.permission.WRITE_EXTERNAL_STORAGE
            ) == PackageManager.PERMISSION_GRANTED;
        }
        return true;
    }

    static File getPublicUserDirectory() {
        return new File(
            Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS),
            PUBLIC_USER_DIRECTORY
        );
    }

    static boolean useLegacyStorage(Context context) {
        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(
            context.getApplicationContext()
        );
        if (!prefs.getBoolean(PREF_STORAGE_EXPLICIT, false)) {
            return false;
        }
        return prefs.getBoolean(PREF_USE_LEGACY_STORAGE, false);
    }

    static String getStorageLocation(Context context) {
        return useLegacyStorage(context)
            ? STORAGE_LOCATION_APP_DATA
            : STORAGE_LOCATION_DOCUMENTS;
    }

    static boolean setUseLegacyStorage(Context context, boolean useLegacy) {
        return PreferenceManager.getDefaultSharedPreferences(context.getApplicationContext())
            .edit()
            .putBoolean(PREF_USE_LEGACY_STORAGE, useLegacy)
            .putBoolean(PREF_STORAGE_EXPLICIT, true)
            .commit();
    }

    static boolean setStorageLocation(Context context, String location) {
        return setUseLegacyStorage(context, isLegacyStorageLocation(location));
    }

    static File getUserDirectory(Context context) {
        Context appContext = context.getApplicationContext();
        if (useLegacyStorage(appContext)) {
            return appContext.getExternalFilesDir(null);
        }
        return getPublicUserDirectory();
    }

    static void prepareActiveUserDirectory(Context context) {
        prepareActiveUserDirectory(context, null);
    }

    static boolean needsLegacyMigration(Context context) {
        Context appContext = context.getApplicationContext();
        if (useLegacyStorage(appContext) || !hasPublicStoragePermission(appContext)) {
            return false;
        }
        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(appContext);
        return !prefs.getBoolean(PREF_PUBLIC_STORAGE_MIGRATED, false);
    }

    static void prepareActiveUserDirectory(Context context, MigrationProgressListener listener) {
        Context appContext = context.getApplicationContext();
        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(appContext);
        if (!useLegacyStorage(appContext)) {
            if (!hasPublicStoragePermission(appContext)) {
                return;
            }
            File publicDir = getPublicUserDirectory();
            ensureUserSubdirectories(publicDir);
            if (!prefs.getBoolean(PREF_PUBLIC_STORAGE_MIGRATED, false)) {
                migrateLegacyUserData(appContext.getExternalFilesDir(null), publicDir, listener);
                prefs.edit()
                    .putBoolean(PREF_USE_LEGACY_STORAGE, false)
                    .putBoolean(PREF_PUBLIC_STORAGE_MIGRATED, true)
                    .commit();
            }
            syncVersionMetadataForContext(appContext, publicDir);
            return;
        }

        File legacyDir = appContext.getExternalFilesDir(null);
        if (legacyDir != null) {
            ensureUserSubdirectories(legacyDir);
            syncVersionMetadataForContext(appContext, legacyDir);
        }
    }

    private static void syncVersionMetadataForContext(Context appContext, File userDir) {
        String packageName = appContext.getPackageName();
        String versionName = "";
        long lastUpdateTime = 0L;
        try {
            PackageInfo info = appContext.getPackageManager().getPackageInfo(packageName, 0);
            if (info.versionName != null) {
                versionName = info.versionName;
            }
            lastUpdateTime = info.lastUpdateTime;
        } catch (Exception ignored) {
        }
        writeVersionMetadata(userDir, packageName, versionName, lastUpdateTime);
    }

    static void ensureUserSubdirectories(File userDir) {
        if (userDir == null) {
            return;
        }
        if (!userDir.exists()) {
            userDir.mkdirs();
        }
        for (String sub : USER_SUBDIRECTORIES) {
            File child = new File(userDir, sub);
            if (!child.exists()) {
                child.mkdirs();
            }
        }
    }

    static int migrateLegacyUserData(File legacyDir, File publicDir) {
        return migrateLegacyUserData(legacyDir, publicDir, null);
    }

    static int migrateLegacyUserData(
            File legacyDir,
            File publicDir,
            MigrationProgressListener listener) {
        if (legacyDir == null || publicDir == null || !legacyDir.isDirectory()) {
            return 0;
        }
        try {
            if (legacyDir.getCanonicalPath().equals(publicDir.getCanonicalPath())) {
                return 0;
            }
        } catch (IOException ignored) {
        }

        ensureUserSubdirectories(publicDir);
        int[] copiedFiles = new int[] { 0 };
        long[] lastReportMs = new long[] { 0L };

        for (String folderName : MIGRATABLE_USER_DIRECTORIES) {
            File source = new File(legacyDir, folderName);
            if (source.isDirectory()) {
                copyMissingRecursive(
                    source, new File(publicDir, folderName), copiedFiles, lastReportMs, listener);
            }
        }

        for (String fileName : MIGRATABLE_ROOT_FILES) {
            File source = new File(legacyDir, fileName);
            File target = new File(publicDir, fileName);
            if (source.isFile() && !target.exists() && copySingleFile(source, target)) {
                recordCopiedFile(copiedFiles, lastReportMs, listener);
            }
        }

        // Migrate custom (non-stock) user tileset directories from legacyDir/gfx.
        File legacyGfx = new File(legacyDir, "gfx");
        if (legacyGfx.isDirectory()) {
            Set<String> stockGfxTopFolders = readInstalledGfxTopFolders(
                new File(legacyDir, ASSET_MANIFEST_NAME)
            );
            File[] children = legacyGfx.listFiles();
            if (children != null && !stockGfxTopFolders.isEmpty()) {
                for (File child : children) {
                    if (child.isDirectory() && !stockGfxTopFolders.contains(child.getName())) {
                        copyMissingRecursive(
                            child,
                            new File(new File(publicDir, "gfx"), child.getName()),
                            copiedFiles,
                            lastReportMs,
                            listener
                        );
                    }
                }
            }
        }

        if (listener != null) {
            listener.onProgress(copiedFiles[0]);
        }
        return copiedFiles[0];
    }

    static Set<String> readInstalledGfxTopFolders(File manifestFile) {
        if (manifestFile == null || !manifestFile.isFile()) {
            return Collections.emptySet();
        }
        Set<String> folders = new HashSet<>();
        try (BufferedReader reader = new BufferedReader(new FileReader(manifestFile))) {
            String line;
            while ((line = reader.readLine()) != null) {
                if (line.startsWith("gfx/")) {
                    int slash = line.indexOf('/', 4);
                    if (slash > 4) {
                        folders.add(line.substring(4, slash));
                    }
                }
            }
        } catch (IOException ignored) {
            return Collections.emptySet();
        }
        return folders;
    }

    static String extractReleaseTagFromVersionName(String versionName) {
        if (versionName == null) {
            return "";
        }
        String normalized = versionName.trim();
        if (normalized.endsWith("-new-ui")) {
            normalized = normalized.substring(0, normalized.length() - "-new-ui".length());
        }
        if (normalized.length() > 11
                && Character.isDigit(normalized.charAt(0))
                && Character.isDigit(normalized.charAt(1))
                && Character.isDigit(normalized.charAt(2))
                && Character.isDigit(normalized.charAt(3))
                && normalized.charAt(4) == '-'
                && Character.isDigit(normalized.charAt(5))
                && Character.isDigit(normalized.charAt(6))
                && normalized.charAt(7) == '-'
                && Character.isDigit(normalized.charAt(8))
                && Character.isDigit(normalized.charAt(9))
                && normalized.charAt(10) == '-') {
            String stripped = normalized.substring(11);
            if (!stripped.isEmpty()) {
                return stripped;
            }
        }
        return normalized;
    }

    static boolean writeVersionMetadata(
            File userDir,
            String packageName,
            String versionName,
            long lastUpdateTime) {
        if (userDir == null) {
            return false;
        }
        if (!userDir.exists() && !userDir.mkdirs() && !userDir.isDirectory()) {
            return false;
        }
        String safePkg = packageName == null ? "" : packageName.trim();
        String safeVer = versionName == null ? "" : versionName.trim();
        String releaseTag = extractReleaseTagFromVersionName(safeVer);
        String channel = safePkg.endsWith(".experimental") ? "experimental" : "stable";

        File versionFile = new File(userDir, VERSION_FILE_NAME);
        File tempFile = new File(userDir, VERSION_FILE_NAME + ".tmp");
        try (BufferedWriter writer = new BufferedWriter(new FileWriter(tempFile))) {
            writer.write("build type: android-arm64");
            writer.newLine();
            writer.write("package name: " + safePkg);
            writer.newLine();
            writer.write("version name: " + safeVer);
            writer.newLine();
            writer.write("release channel: " + channel);
            writer.newLine();
            if (!releaseTag.isEmpty()) {
                writer.write("release tag: " + releaseTag);
                writer.newLine();
            }
            writer.write("lua api: 1");
            writer.newLine();
            if (lastUpdateTime > 0L) {
                writer.write("updated unix ms: " + lastUpdateTime);
                writer.newLine();
            }
        } catch (IOException ignored) {
            tempFile.delete();
            return false;
        }
        if (versionFile.exists() && !versionFile.delete()) {
            tempFile.delete();
            return false;
        }
        return tempFile.renameTo(versionFile);
    }

    private static void recordCopiedFile(
            int[] copiedFiles,
            long[] lastReportMs,
            MigrationProgressListener listener) {
        copiedFiles[0]++;
        if (listener == null) {
            return;
        }
        long now = System.currentTimeMillis();
        if (copiedFiles[0] == 1
                || copiedFiles[0] % PROGRESS_REPORT_FILE_INTERVAL == 0
                || now - lastReportMs[0] >= PROGRESS_REPORT_MIN_INTERVAL_MS) {
            lastReportMs[0] = now;
            listener.onProgress(copiedFiles[0]);
        }
    }

    private static void copyMissingRecursive(
            File source,
            File target,
            int[] copiedFiles,
            long[] lastReportMs,
            MigrationProgressListener listener) {
        if (source.isDirectory()) {
            if (!target.exists() && !target.mkdirs() && !target.isDirectory()) {
                return;
            }
            File[] children = source.listFiles();
            if (children == null) {
                return;
            }
            for (File child : children) {
                copyMissingRecursive(
                    child, new File(target, child.getName()), copiedFiles, lastReportMs, listener);
            }
            return;
        }
        if (source.isFile() && !target.exists()) {
            if (copySingleFile(source, target)) {
                recordCopiedFile(copiedFiles, lastReportMs, listener);
            }
        }
    }

    private static boolean copySingleFile(File source, File target) {
        File parent = target.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs() && !parent.isDirectory()) {
            return false;
        }
        byte[] buffer = new byte[COPY_BUFFER_BYTES];
        File tempTarget = new File(target.getPath() + ".migrating");
        if (tempTarget.exists()) {
            tempTarget.delete();
        }
        try (InputStream in = new FileInputStream(source);
             OutputStream out = new FileOutputStream(tempTarget, false)) {
            int read;
            while ((read = in.read(buffer)) != -1) {
                out.write(buffer, 0, read);
            }
        } catch (IOException ignored) {
            tempTarget.delete();
            return false;
        }
        if (target.exists()) {
            tempTarget.delete();
            return false;
        }
        return tempTarget.renameTo(target);
    }
}
