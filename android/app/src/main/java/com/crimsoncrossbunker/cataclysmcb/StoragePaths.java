package com.crimsoncrossbunker.cataclysmcb;

import android.content.Context;
import android.os.Environment;
import android.preference.PreferenceManager;

import java.io.File;

final class StoragePaths {
    static final String PREF_USE_LEGACY_STORAGE = "Use Legacy Storage";
    static final String PREF_STORAGE_LOCATION = "Android storage location";
    static final String STORAGE_LOCATION_APP_DATA = "app_data";
    static final String STORAGE_LOCATION_DOCUMENTS = "documents";
    private static final String PUBLIC_USER_DIRECTORY = "cataclysm-ccb";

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

    static boolean useLegacyStorage(Context context) {
        return PreferenceManager.getDefaultSharedPreferences(context.getApplicationContext())
            .getBoolean(PREF_USE_LEGACY_STORAGE, true);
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
            .commit();
    }

    static boolean setStorageLocation(Context context, String location) {
        return setUseLegacyStorage(context, isLegacyStorageLocation(location));
    }

    static File getUserDirectory(Context context) {
        if (useLegacyStorage(context)) {
            return context.getExternalFilesDir(null);
        }
        return new File(
            Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS),
            PUBLIC_USER_DIRECTORY
        );
    }
}
