package com.crimsoncrossbunker.cataclysmcb;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public class StoragePathsTest {
    @Rule
    public TemporaryFolder temp = new TemporaryFolder();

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

    @Test
    public void ensureUserSubdirectoriesCreatesLauncherReadyLayout() throws IOException {
        File publicDir = new File(temp.getRoot(), "Documents/cataclysm-ccb");
        StoragePaths.ensureUserSubdirectories(publicDir);

        assertTrue(new File(publicDir, "save").isDirectory());
        assertTrue(new File(publicDir, "mods").isDirectory());
        assertTrue(new File(publicDir, "sound").isDirectory());
        assertTrue(new File(publicDir, "gfx").isDirectory());
        assertTrue(new File(publicDir, "font").isDirectory());
        assertTrue(new File(publicDir, "config").isDirectory());
        assertTrue(new File(publicDir, "templates").isDirectory());
        assertTrue(new File(publicDir, "memorial").isDirectory());
        assertTrue(new File(publicDir, "graveyard").isDirectory());
    }

    @Test
    public void migrateLegacyUserDataCopiesSavesModsAndCustomTilesetsWithoutOverwriting()
            throws IOException {
        File legacyDir = temp.newFolder("legacy_files");
        File publicDir = temp.newFolder("public_documents");

        writeText(new File(legacyDir, "save/AlphaWorld/worldoptions.json"), "{\"world\":\"alpha\"}");
        writeText(new File(legacyDir, "mods/my_lua_mod/main.lua"), "return {}");
        writeText(new File(legacyDir, "config/options.json"), "{\"old\":true}");
        writeText(new File(legacyDir, "user-default-mods.json"), "[\"dda\"]");
        writeText(new File(legacyDir, StoragePaths.ASSET_MANIFEST_NAME),
            "data/core/game_balance.json\ngfx/UltimateCataclysm/tile_config.json\n");
        writeText(new File(legacyDir, "gfx/UltimateCataclysm/tile_config.json"), "stock");
        writeText(new File(legacyDir, "gfx/CustomUserPack/tile_config.json"), "custom-pack");

        // Pre-populate publicDir with a newer options.json and launcher-installed mod.
        writeText(new File(publicDir, "config/options.json"), "{\"newer\":true}");
        writeText(new File(publicDir, "mods/launcher_mod/main.lua"), "return {v=2}");

        int copied = StoragePaths.migrateLegacyUserData(legacyDir, publicDir);

        assertEquals(4, copied);
        assertEquals(
            "{\"world\":\"alpha\"}",
            readText(new File(publicDir, "save/AlphaWorld/worldoptions.json"))
        );
        assertEquals(
            "return {}",
            readText(new File(publicDir, "mods/my_lua_mod/main.lua"))
        );
        assertEquals(
            "return {v=2}",
            readText(new File(publicDir, "mods/launcher_mod/main.lua"))
        );
        assertEquals(
            "{\"newer\":true}",
            readText(new File(publicDir, "config/options.json"))
        );
        assertEquals(
            "[\"dda\"]",
            readText(new File(publicDir, "user-default-mods.json"))
        );
        assertEquals(
            "custom-pack",
            readText(new File(publicDir, "gfx/CustomUserPack/tile_config.json"))
        );
        assertFalse(new File(publicDir, "gfx/UltimateCataclysm/tile_config.json").exists());
        assertTrue(new File(legacyDir, "save/AlphaWorld/worldoptions.json").isFile());
    }

    @Test
    public void extractReleaseTagAndWriteVersionMetadataMatchLauncherContract()
            throws IOException {
        assertEquals(
            "cdda-experimental-2026-12-30-2223",
            StoragePaths.extractReleaseTagFromVersionName(
                "2026-12-30-cdda-experimental-2026-12-30-2223-new-ui"
            )
        );
        assertEquals(
            "0.1.0",
            StoragePaths.extractReleaseTagFromVersionName("2026-12-31-0.1.0")
        );

        File publicDir = temp.newFolder("version_dir");
        assertTrue(StoragePaths.writeVersionMetadata(
            publicDir,
            "com.crimsoncrossbunker.cataclysmcb.experimental",
            "2026-12-30-cdda-experimental-2026-12-30-2223",
            1798700000000L
        ));

        String text = readText(new File(publicDir, StoragePaths.VERSION_FILE_NAME));
        assertTrue(text.contains("package name: com.crimsoncrossbunker.cataclysmcb.experimental"));
        assertTrue(text.contains("release channel: experimental"));
        assertTrue(text.contains("release tag: cdda-experimental-2026-12-30-2223"));
        assertTrue(text.contains("lua api: 1"));
    }

    private static void writeText(File file, String content) throws IOException {
        File parent = file.getParentFile();
        if (parent != null && !parent.exists()) {
            assertTrue(parent.mkdirs() || parent.isDirectory());
        }
        Files.write(file.toPath(), content.getBytes(StandardCharsets.UTF_8));
    }

    private static String readText(File file) throws IOException {
        return new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8);
    }
}
