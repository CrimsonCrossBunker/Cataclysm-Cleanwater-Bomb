package com.crimsoncrossbunker.cataclysmcb;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class StoragePathsTest {
    @Test
    public void normalizeStorageLocationDefaultsToAppData() {
        assertEquals(StoragePaths.STORAGE_LOCATION_APP_DATA,
            StoragePaths.normalizeStorageLocation(null));
        assertEquals(StoragePaths.STORAGE_LOCATION_APP_DATA,
            StoragePaths.normalizeStorageLocation(""));
        assertEquals(StoragePaths.STORAGE_LOCATION_APP_DATA,
            StoragePaths.normalizeStorageLocation("unknown"));
        assertEquals(StoragePaths.STORAGE_LOCATION_APP_DATA,
            StoragePaths.normalizeStorageLocation(StoragePaths.STORAGE_LOCATION_APP_DATA));
        assertEquals(StoragePaths.STORAGE_LOCATION_DOCUMENTS,
            StoragePaths.normalizeStorageLocation(StoragePaths.STORAGE_LOCATION_DOCUMENTS));
    }

    @Test
    public void isLegacyStorageLocationOnlyFalseForDocuments() {
        assertTrue(StoragePaths.isLegacyStorageLocation(null));
        assertTrue(StoragePaths.isLegacyStorageLocation(""));
        assertTrue(StoragePaths.isLegacyStorageLocation("unknown"));
        assertTrue(StoragePaths.isLegacyStorageLocation(StoragePaths.STORAGE_LOCATION_APP_DATA));
        assertFalse(StoragePaths.isLegacyStorageLocation(StoragePaths.STORAGE_LOCATION_DOCUMENTS));
    }
}
