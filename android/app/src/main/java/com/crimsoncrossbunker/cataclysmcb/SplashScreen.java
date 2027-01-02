package com.crimsoncrossbunker.cataclysmcb;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.Timer;
import java.util.TimerTask;
import java.util.TreeSet;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.AsyncTask;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.SystemClock;
import android.preference.PreferenceManager;
import android.provider.Settings;
import android.text.TextUtils;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

public class SplashScreen extends Activity {
    private static final String TAG = "Splash";
    private static final int STORAGE_PERMISSION_REQUEST = 1;
    private static final int ASSET_COPY_BUFFER_BYTES = 65536;
    private static final int PROGRESS_UPDATE_FILE_INTERVAL = 50;
    private static final long PROGRESS_UPDATE_MIN_INTERVAL_MS = 80L;

    private boolean waitingForManageStorage = false;
    private boolean showingStoragePermissionDialog = false;
    private boolean installInProgress = false;
    private boolean storagePrepInProgress = false;

    private LinearLayout progressContainer;
    private TextView progressText;
    private ProgressBar progressBar;

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private void applyImmersiveSplashWindow() {
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        getWindow().setStatusBarColor(Color.BLACK);
        getWindow().setNavigationBarColor(Color.BLACK);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            getWindow().setStatusBarContrastEnforced(false);
            getWindow().setNavigationBarContrastEnforced(false);
        }
        View decorView = getWindow().getDecorView();
        if (decorView != null) {
            decorView.setBackgroundColor(Color.BLACK);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            getWindow().setDecorFitsSystemWindows(false);
            WindowInsetsController controller = decorView != null
                ? decorView.getWindowInsetsController()
                : getWindow().getInsetsController();
            if (controller != null) {
                controller.setSystemBarsAppearance(
                    0,
                    WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                        | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS);
                controller.hide(WindowInsets.Type.systemBars());
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else if (decorView != null) {
            decorView.setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN);
        }
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
    }

    private void initSplashLayout() {
        FrameLayout root = new FrameLayout(this);
        root.setLayoutParams(new ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.MATCH_PARENT));

        progressContainer = new LinearLayout(this);
        progressContainer.setOrientation(LinearLayout.VERTICAL);
        progressContainer.setVisibility(View.GONE);
        int horizontalPad = dp(20);
        int verticalPad = dp(12);
        progressContainer.setPadding(horizontalPad, verticalPad, horizontalPad, verticalPad);

        GradientDrawable cardBg = new GradientDrawable();
        cardBg.setColor(0xCC14181E);
        cardBg.setCornerRadius(dp(12));
        progressContainer.setBackground(cardBg);

        progressText = new TextView(this);
        progressText.setTextColor(Color.WHITE);
        progressText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f);
        progressText.setSingleLine(true);
        progressText.setEllipsize(TextUtils.TruncateAt.END);
        progressContainer.addView(progressText, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT));

        progressBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progressBar.setIndeterminate(true);
        LinearLayout.LayoutParams barParams = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT);
        barParams.topMargin = dp(8);
        progressContainer.addView(progressBar, barParams);

        FrameLayout.LayoutParams containerParams = new FrameLayout.LayoutParams(
            dp(360),
            ViewGroup.LayoutParams.WRAP_CONTENT);
        containerParams.gravity = Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL;
        containerParams.bottomMargin = dp(28);
        root.addView(progressContainer, containerParams);

        setContentView(root);
    }

    private String getInstallationStamp() {
        try {
            Context context = getApplicationContext();
            PackageInfo pInfo = context.getPackageManager().getPackageInfo(context.getPackageName(), 0);
            return pInfo.versionName + ":" + pInfo.lastUpdateTime;
        } catch (Exception e) {
            e.printStackTrace();
            return "error";
        }
    }

    private boolean useLegacyStorage() {
        return StoragePaths.useLegacyStorage(getApplicationContext());
    }

    private String getGameUserDirectory() {
        return StoragePaths.getUserDirectory(getApplicationContext()).getPath();
    }

    private void ensureDefaultPreferences() {
        SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(getApplicationContext());
        SharedPreferences.Editor editor = prefs.edit();
        boolean changed = false;

        if (!prefs.contains("Software rendering")) {
            editor.putBoolean("Software rendering", false);
            changed = true;
        }
        if (!prefs.contains(CataclysmDDA.PREF_SYSTEM_UI_MODE)) {
            editor.putString(CataclysmDDA.PREF_SYSTEM_UI_MODE, CataclysmDDA.SYSTEM_UI_MODE_FULLSCREEN);
            changed = true;
        }
        if (!prefs.contains("Trap Back button")) {
            editor.putBoolean("Trap Back button", true);
            changed = true;
        }
        if (!prefs.contains("Native Android UI")) {
            editor.putBoolean("Native Android UI", true);
            changed = true;
        }
        if (!prefs.contains(StoragePaths.PREF_USE_LEGACY_STORAGE)
                || !prefs.getBoolean(StoragePaths.PREF_STORAGE_EXPLICIT, false)) {
            editor.putBoolean(StoragePaths.PREF_USE_LEGACY_STORAGE, false);
            changed = true;
        }

        if (changed) {
            editor.commit();
        }
    }

    private void showCrashAlert() {
        String userDirectory = getGameUserDirectory();
        File crashAlertPrompt = new File(userDirectory + "/config/crash.log.prompt");
        try {
            crashAlertPrompt.delete();
            if (crashAlertPrompt.exists()) { // Sometimes .delete() doesn't really delete the file and I don't know why
                crashAlertPrompt.getCanonicalFile().delete();
            }
        } catch (IOException e) {
            ensureDefaultPreferences();
            startGameActivity(false);
            return;
        }
        File crashLog = new File(userDirectory + "/config/crash.log");
        StringBuilder text = new StringBuilder();
        text.append(getString(R.string.crashMessage));
        text.append("\n\n");
        try {
            BufferedReader br = new BufferedReader(new FileReader(crashLog));
            String line;
            while ((line = br.readLine()) != null) {
                text.append(line);
                text.append("\n");
            }
            br.close();
        } catch (IOException e) {
            ensureDefaultPreferences();
            startGameActivity(false);
            return;
        }
        final String message = text.toString();
        this.runOnUiThread(new Runnable() {
            public void run() {
                if (isFinishing() || isDestroyed()) {
                    return;
                }
                AlertDialog errorAlert = new AlertDialog.Builder(SplashScreen.this)
                    .setTitle(getString(R.string.crashAlert))
                    .setCancelable(false)
                    .setMessage(message)
                    .setPositiveButton(getString(R.string.ok), new DialogInterface.OnClickListener() {
                        public void onClick(DialogInterface dialog, int id) {
                            ensureDefaultPreferences();
                            SplashScreen.this.startGameActivity(false);
                        }
                    }).create();
                errorAlert.show();
            }
        });
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        Log.e(TAG, "onCreate()");
        super.onCreate(savedInstanceState);
        initSplashLayout();
        applyImmersiveSplashWindow();
    }

    @Override
    protected void onStart() {
        Log.e(TAG, "onStart()");
        super.onStart();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveSplashWindow();
        }
    }

    @Override
    protected void onResume() {
        Log.e(TAG, "onResume()");
        super.onResume();
        applyImmersiveSplashWindow();

        if (waitingForManageStorage) {
            waitingForManageStorage = false;
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R &&
                !Environment.isExternalStorageManager()) {
                showStoragePermissionRequiredDialog();
                return;
            }
        }

        if (installInProgress || showingStoragePermissionDialog || storagePrepInProgress) {
            return;
        }
        installOrRun();
    }

    protected void installOrRun() {
        Log.e(TAG, "installOrRun()");
        if (getInstallationStamp().equals(PreferenceManager.getDefaultSharedPreferences(getApplicationContext()).getString("installed", ""))) {
            String userDirectory = getGameUserDirectory();
            File crashAlertPrompt = new File(userDirectory + "/config/crash.log.prompt");
            if (crashAlertPrompt.exists()) {
                showCrashAlert();
            } else {
                ensureDefaultPreferences();
                startGameActivity(false);
            }
        } else {
            installInProgress = true;
            new InstallProgramTask().execute();
        }
    }

    private void startGameActivity(boolean delay) {
        if (!delay) {
            runOnUiThread(new StartGameRunnable());
        } else {
            Timer timer = new Timer();
            TimerTask gameStartTask = new TimerTask() {
                @Override
                public void run() {
                    runOnUiThread(new StartGameRunnable());
                }
            };
            timer.schedule(gameStartTask, 1500);
        }
    }

    private final class StartGameRunnable implements Runnable {
        @Override
        public void run() {
            if (!useLegacyStorage() && Build.VERSION.SDK_INT >= Build.VERSION_CODES.M &&
                Build.VERSION.SDK_INT < Build.VERSION_CODES.R &&
                checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) !=
                PackageManager.PERMISSION_GRANTED) {
                requestPermissions(new String[] {
                    Manifest.permission.READ_EXTERNAL_STORAGE,
                    Manifest.permission.WRITE_EXTERNAL_STORAGE
                }, STORAGE_PERMISSION_REQUEST);
                return;
            }
            if (!useLegacyStorage() && Build.VERSION.SDK_INT >= Build.VERSION_CODES.R &&
                !Environment.isExternalStorageManager()) {
                Intent permissionIntent = new Intent(
                    Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName())
                );
                waitingForManageStorage = true;
                try {
                    startActivity(permissionIntent);
                } catch (ActivityNotFoundException e) {
                    try {
                        startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    } catch (ActivityNotFoundException fallbackError) {
                        waitingForManageStorage = false;
                        showStoragePermissionRequiredDialog();
                    }
                }
                return;
            }

            if (storagePrepInProgress) {
                return;
            }
            storagePrepInProgress = true;
            new PrepareStorageTask().execute();
        }
    }

    private void launchGameActivityNow() {
        if (isFinishing() || isDestroyed()) {
            return;
        }
        Intent intent = new Intent(SplashScreen.this, CataclysmDDA.class);
        intent.addFlags(Intent.FLAG_ACTIVITY_NO_ANIMATION);
        startActivity(intent);
        finish();
        overridePendingTransition(0, 0);
    }

    private class PrepareStorageTask extends AsyncTask<Void, Integer, Exception> {
        private boolean showProgress = false;
        private String baseTitle = "";

        @Override
        protected void onPreExecute() {
            showProgress = StoragePaths.needsLegacyMigration(getApplicationContext());
            if (showProgress) {
                baseTitle = getString(R.string.migratingUserDataTitle);
                progressText.setText(baseTitle);
                progressBar.setIndeterminate(true);
                progressContainer.setVisibility(View.VISIBLE);
            }
        }

        @Override
        protected Exception doInBackground(Void... params) {
            try {
                StoragePaths.prepareActiveUserDirectory(
                    getApplicationContext(),
                    new StoragePaths.MigrationProgressListener() {
                        @Override
                        public void onProgress(int copiedFiles) {
                            if (showProgress) {
                                publishProgress(copiedFiles);
                            }
                        }
                    }
                );
                return null;
            } catch (Exception e) {
                Log.e(TAG, "Storage preparation failed", e);
                return e;
            }
        }

        @Override
        protected void onProgressUpdate(Integer... values) {
            if (isFinishing() || isDestroyed() || !showProgress || values == null || values.length == 0) {
                return;
            }
            int copied = values[0];
            if (copied > 0) {
                progressText.setText(baseTitle + " (" + copied + ")");
            }
        }

        @Override
        protected void onPostExecute(Exception error) {
            storagePrepInProgress = false;
            if (isFinishing() || isDestroyed()) {
                return;
            }
            if (showProgress) {
                progressContainer.setVisibility(View.GONE);
            }
            if (error == null) {
                launchGameActivityNow();
            } else {
                new AlertDialog.Builder(SplashScreen.this)
                    .setTitle(getString(R.string.storagePermissionTitle))
                    .setCancelable(false)
                    .setMessage(error.getMessage() != null ? error.getMessage() : error.toString())
                    .setPositiveButton(getString(R.string.fallbackToAppStorage),
                        new DialogInterface.OnClickListener() {
                            @Override
                            public void onClick(DialogInterface dialog, int which) {
                                StoragePaths.setUseLegacyStorage(getApplicationContext(), true);
                                startGameActivity(false);
                            }
                        })
                    .setNegativeButton(getString(R.string.cancel),
                        new DialogInterface.OnClickListener() {
                            @Override
                            public void onClick(DialogInterface dialog, int which) {
                                SplashScreen.this.finish();
                            }
                        })
                    .show();
            }
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions,
            int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode != STORAGE_PERMISSION_REQUEST) {
            return;
        }
        boolean granted = grantResults.length > 0;
        for (int result : grantResults) {
            granted &= result == PackageManager.PERMISSION_GRANTED;
        }
        if (granted) {
            startGameActivity(false);
        } else {
            showStoragePermissionRequiredDialog();
        }
    }

    private void showStoragePermissionRequiredDialog() {
        if (isFinishing() || isDestroyed() || showingStoragePermissionDialog) {
            return;
        }
        showingStoragePermissionDialog = true;
        new AlertDialog.Builder(this)
            .setTitle(getString(R.string.storagePermissionTitle))
            .setMessage(getString(R.string.storagePermissionRequired))
            .setPositiveButton(getString(R.string.grantStoragePermission),
                new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        showingStoragePermissionDialog = false;
                        startGameActivity(false);
                    }
                })
            .setNegativeButton(getString(R.string.fallbackToAppStorage),
                new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        showingStoragePermissionDialog = false;
                        StoragePaths.setUseLegacyStorage(getApplicationContext(), true);
                        startGameActivity(false);
                    }
                })
            .setOnCancelListener(new DialogInterface.OnCancelListener() {
                @Override
                public void onCancel(DialogInterface dialog) {
                    showingStoragePermissionDialog = false;
                    finish();
                }
            })
            .show();
    }

    private class InstallProgramTask extends AsyncTask<Void, Integer, Boolean> {
        private static final String ASSET_MANIFEST = ".installed-assets.txt";
        private final List<String> PRESERVE_SUBFOLDERS = Arrays.asList("sound", "mods", "gfx"); // don't delete custom subfolders under these folders
        private final List<String> PRESERVE_FOLDERS = Arrays.asList("font"); // don't delete this folder
        private final List<String> PRESERVE_FILES = Arrays.asList("user-default-mods.json"); // don't delete this file
        private final Set<String> installedAssetPaths = new TreeSet<>();

        private int totalFiles = 0;
        private int installedFiles = 0;
        private String baseTitle = "";
        private String errorMessage = "";

        @Override
        protected void onPreExecute() {
            boolean cleanInstall = PreferenceManager.getDefaultSharedPreferences(getApplicationContext())
                .getString("installed", "").isEmpty();
            baseTitle = getString(cleanInstall ? R.string.installTitle : R.string.upgradeTitle);
            progressText.setText(baseTitle);
            progressBar.setIndeterminate(true);
            progressContainer.setVisibility(View.VISIBLE);
        }

        @Override
        protected Boolean doInBackground(Void... params) {
            AssetManager assetManager = getAssets();

            try {
                File extDir = getExternalFilesDir(null);
                if (extDir == null) {
                    throw new IOException("External files directory unavailable");
                }
                String externalFilesDir = extDir.getPath();

                // Remove files recorded from the previous APK while leaving untracked custom files alone.
                // Existing installations without a manifest use the legacy preservation rules once.
                if (!deletePreviouslyInstalledAssets(externalFilesDir)) {
                    deleteRecursive(assetManager, externalFilesDir, new File(externalFilesDir + "/data"));
                    deleteRecursive(assetManager, externalFilesDir, new File(externalFilesDir + "/gfx"));
                    deleteRecursive(assetManager, externalFilesDir, new File(externalFilesDir + "/lang"));
                }
                deleteGeneratedCaches(externalFilesDir);

                ArrayList<String> filesToCopy = new ArrayList<>(10000);
                collectAssetFiles(assetManager, "data", filesToCopy);
                collectAssetFiles(assetManager, "gfx", filesToCopy);
                collectAssetFiles(assetManager, "lang", filesToCopy);

                totalFiles = filesToCopy.size();
                publishProgress(0, totalFiles);

                byte[] copyBuffer = new byte[ASSET_COPY_BUFFER_BYTES];
                Set<String> createdDirs = new HashSet<>();
                long lastProgressUpdateMs = SystemClock.uptimeMillis();

                for (String assetPath : filesToCopy) {
                    File outFile = new File(externalFilesDir, assetPath);
                    File parentDir = outFile.getParentFile();
                    if (parentDir != null) {
                        String parentPath = parentDir.getPath();
                        if (createdDirs.add(parentPath) && !parentDir.isDirectory() &&
                            !parentDir.mkdirs() && !parentDir.isDirectory()) {
                            throw new IOException("Unable to create asset directory: " + parentPath);
                        }
                    }

                    try (InputStream in = assetManager.open(assetPath);
                         OutputStream out = new FileOutputStream(outFile)) {
                        int read;
                        while ((read = in.read(copyBuffer)) != -1) {
                            out.write(copyBuffer, 0, read);
                        }
                    }

                    installedAssetPaths.add(assetPath);
                    installedFiles++;

                    long now = SystemClock.uptimeMillis();
                    if (installedFiles == 1 ||
                        installedFiles % PROGRESS_UPDATE_FILE_INTERVAL == 0 ||
                        installedFiles == totalFiles ||
                        now - lastProgressUpdateMs >= PROGRESS_UPDATE_MIN_INTERVAL_MS) {
                        lastProgressUpdateMs = now;
                        publishProgress(installedFiles, totalFiles);
                    }
                }

                writeAssetManifest(externalFilesDir);
            } catch (Exception e) {
                Log.e(TAG, "Asset installation failed", e);
                errorMessage = e.getMessage() != null ? e.getMessage() : e.toString();
                return false;
            }

            // Remember which version the installed data is
            PreferenceManager.getDefaultSharedPreferences(getApplicationContext())
                .edit()
                .putString("installed", getInstallationStamp())
                .commit();

            Log.d(TAG, "Total number of files copied: " + installedFiles);
            return true;
        }

        private void collectAssetFiles(AssetManager assetManager, String assetPath,
                List<String> outFiles) throws IOException {
            String[] entries = assetManager.list(assetPath);
            if (entries == null || entries.length == 0) {
                return;
            }
            collectAssetFiles(assetManager, assetPath, outFiles, entries);
        }

        private void collectAssetFiles(AssetManager assetManager, String assetPath,
                List<String> outFiles, String[] entries) throws IOException {
            for (String entry : entries) {
                String childPath = assetPath + "/" + entry;
                String[] childEntries = assetManager.list(childPath);
                if (childEntries == null || childEntries.length == 0) {
                    outFiles.add(childPath);
                } else {
                    collectAssetFiles(assetManager, childPath, outFiles, childEntries);
                }
            }
        }

        private boolean isManagedAssetPath(String path) {
            return path.startsWith("data/") || path.startsWith("gfx/") ||
                path.startsWith("lang/");
        }

        private boolean deletePreviouslyInstalledAssets(String externalFilesDir) throws IOException {
            File manifest = new File(externalFilesDir, ASSET_MANIFEST);
            if (!manifest.isFile()) {
                return false;
            }

            String rootPath = new File(externalFilesDir).getCanonicalPath() + File.separator;
            try (BufferedReader reader = new BufferedReader(new FileReader(manifest))) {
                String assetPath;
                while ((assetPath = reader.readLine()) != null) {
                    if (assetPath.isEmpty()) {
                        continue;
                    }
                    if (!isManagedAssetPath(assetPath)) {
                        throw new IOException("Invalid installed asset path: " + assetPath);
                    }
                    File installedAsset = new File(externalFilesDir, assetPath);
                    if (!installedAsset.getCanonicalPath().startsWith(rootPath)) {
                        throw new IOException("Installed asset escaped storage root: " + assetPath);
                    }
                    if (installedAsset.isFile() && !installedAsset.delete()) {
                        throw new IOException("Unable to remove old installed asset: " + assetPath);
                    }
                }
            }

            deleteEmptyDirectories(new File(externalFilesDir, "data"), false);
            deleteEmptyDirectories(new File(externalFilesDir, "gfx"), false);
            deleteEmptyDirectories(new File(externalFilesDir, "lang"), false);
            return true;
        }

        private void deleteEmptyDirectories(File directory, boolean deleteRoot) {
            File[] children = directory.listFiles();
            if (children == null) {
                return;
            }
            for (File child : children) {
                if (child.isDirectory()) {
                    deleteEmptyDirectories(child, true);
                }
            }
            children = directory.listFiles();
            if (deleteRoot && children != null && children.length == 0) {
                directory.delete();
            }
        }

        private void deleteGeneratedDirectory(File directory) {
            File[] children = directory.listFiles();
            if (children != null) {
                for (File child : children) {
                    if (child.isDirectory()) {
                        deleteGeneratedDirectory(child);
                    } else {
                        child.delete();
                    }
                }
            }
            directory.delete();
        }

        private void deleteGeneratedCaches(String externalFilesDir) {
            deleteGeneratedDirectory(new File(externalFilesDir, "data/cache"));
            deleteGeneratedDirectory(new File(externalFilesDir, "cache"));

            File userDirectory = new File(getGameUserDirectory());
            deleteGeneratedDirectory(new File(userDirectory, "cache"));
            deleteGeneratedDirectory(new File(userDirectory, "config/cache"));
            deleteGeneratedDirectory(new File(userDirectory, "memorial/cache"));
        }

        private void writeAssetManifest(String externalFilesDir) throws IOException {
            File manifest = new File(externalFilesDir, ASSET_MANIFEST);
            File temporaryManifest = new File(externalFilesDir, ASSET_MANIFEST + ".new");
            try (BufferedWriter writer = new BufferedWriter(new FileWriter(temporaryManifest))) {
                for (String assetPath : installedAssetPaths) {
                    writer.write(assetPath);
                    writer.newLine();
                }
            }
            if (manifest.exists() && !manifest.delete()) {
                throw new IOException("Unable to replace installed asset manifest");
            }
            if (!temporaryManifest.renameTo(manifest)) {
                throw new IOException("Unable to save installed asset manifest");
            }
        }

        void deleteRecursive(AssetManager assetManager, String externalFilesDir, File fileOrDirectory) {
            File parent = fileOrDirectory.getParentFile();
            String parentFolder = parent != null ? parent.getName().toLowerCase() : "";
            String fileOrDirectoryName = fileOrDirectory.getName().toLowerCase();
            if (fileOrDirectory.isDirectory()) {
                // Don't delete the folder if it is in the preserve folders list
                if (PRESERVE_FOLDERS.contains(fileOrDirectoryName)) {
                    return;
                }

                // Don't delete the folder if its parent is in the preserve subfolders list, and it doesn't exist in the APK assets (so must be custom data)
                if (PRESERVE_SUBFOLDERS.contains(parentFolder) && !assetExists(assetManager, fileOrDirectory.getPath().substring(externalFilesDir.length() + 1))) {
                    return;
                }

                File[] children = fileOrDirectory.listFiles();
                if (children != null) {
                    for (File child : children) {
                        deleteRecursive(assetManager, externalFilesDir, child);
                    }
                }
            } else {
                // Don't delete the file if it's in the preserve files list
                if (PRESERVE_FILES.contains(fileOrDirectoryName)) {
                    return;
                }
            }

            fileOrDirectory.delete();
        }

        // Returns true if an asset exists in the APK (either a directory or a file)
        // eg. assetExists("data/sound") or assetExists("data/font", "unifont.ttf") would both return true
        private boolean assetExists(AssetManager assetManager, String assetPath) {
            return assetExists(assetManager, assetPath, "");
        }

        private boolean assetExists(AssetManager assetManager, String assetPath, String assetName) {
            try {
                String[] files = assetManager.list(assetPath);
                if (files == null) {
                    return false;
                }
                if (assetName.isEmpty()) {
                    return files.length > 0; // folder exists
                }
                for (String file : files) {
                    if (file.equalsIgnoreCase(assetName)) {
                        return true; // file exists
                    }
                }
                return false;
            } catch (Exception e) {
                e.printStackTrace();
                return false;
            }
        }

        @Override
        protected void onProgressUpdate(Integer... values) {
            if (isFinishing() || isDestroyed() || values == null || values.length == 0) {
                return;
            }
            int current = values[0];
            int total = values.length > 1 ? values[1] : totalFiles;
            if (total > 0) {
                progressBar.setIndeterminate(false);
                progressBar.setMax(total);
                progressBar.setProgress(current);
                progressText.setText(baseTitle + " (" + current + "/" + total + ")");
            }
        }

        @Override
        protected void onPostExecute(Boolean result) {
            installInProgress = false;
            if (isFinishing() || isDestroyed()) {
                return;
            }
            progressContainer.setVisibility(View.GONE);
            if (Boolean.TRUE.equals(result)) {
                ensureDefaultPreferences();
                startGameActivity(false);
            } else {
                new AlertDialog.Builder(SplashScreen.this)
                    .setTitle("Installation Failed")
                    .setCancelable(false)
                    .setMessage(errorMessage)
                    .setPositiveButton(getString(R.string.ok), new DialogInterface.OnClickListener() {
                        public void onClick(DialogInterface dialog, int id) {
                            SplashScreen.this.finish();
                        }
                    })
                    .show();
            }
        }
    }
}
