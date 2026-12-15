#!/usr/bin/env python3
"""Unit tests for Lua Platform v1 loading in Generic Guns validation."""

import os
import sys
import tempfile
import unittest

SCRIPT_DIR = os.path.abspath(os.path.dirname(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import generic_guns_validator  # noqa: E402
import lua_content_loader  # noqa: E402
import util  # noqa: E402


class LuaContentLoaderTest(unittest.TestCase):
    def test_parse_item_migration_and_blacklist(self):
        sample = """
local ccb = require("ccb")
local content = ccb.content

ccb.content.define_item {
    id = "gun_base_sample",
    abstract = true,
    name = ccb.content.text_without_extraction("base gun"),
    gun = { skill = "pistol" },
}

ccb.content.define_item {
    id = "sample_pistol",
    copy_from = "gun_base_sample",
    name = ccb.content.text("Sample 9mm pistol"),
    flags = { "ALLOWS_BODY_BLOCK" },
    pockets = {
        { kind = "MAGAZINE", rigid = true, ammunition = { ["9mm"] = 15 } },
    },
    gun = { reload_noise_volume = 10 },
}

ccb.content.define_item {
    id = "sample_round",
    name = ccb.content.plural_text("sample round", "sample rounds"),
    ammunition = {
        type = "9mm",
        count = 50,
        damage = { type = "bullet", amount = 24 },
    },
}

content.add(content.ItemMigration {
    from = { "sample_pistol", "sample_round" },
    to = "pistol_ball",
})

do
    local blacklist = content.Blacklist { kind = "item" }
    for _, id in ipairs { "legacy_a", "legacy_b" } do
        blacklist:entry(id)
    end
    blacklist:entry("legacy_c")
    content.add(blacklist)
end
"""
        with tempfile.TemporaryDirectory() as tmpdir:
            lua_path = os.path.join(tmpdir, "sample.data.lua")
            with open(lua_path, "w", encoding="utf-8") as handle:
                handle.write(sample)
            records, errors = lua_content_loader.import_lua_data(
                tmpdir, "*.lua")

        self.assertEqual(errors, [])
        items = [r for r in records if r["type"] == "ITEM"]
        self.assertEqual(len(items), 3)
        self.assertEqual(items[0]["abstract"], "gun_base_sample")
        self.assertNotIn("id", items[0])
        self.assertEqual(items[1]["id"], "sample_pistol")
        self.assertEqual(items[1]["copy-from"], "gun_base_sample")
        self.assertIn("GUN", items[1]["subtypes"])
        self.assertEqual(
            items[1]["pocket_data"][0]["ammo_restriction"], {"9mm": 15})
        self.assertEqual(items[2]["ammo_type"], "9mm")
        self.assertEqual(items[2]["damage"], {"damage_type": "bullet"})

        migrations = generic_guns_validator.get_ids(
            generic_guns_validator.items_of_type(records, "MIGRATION"))
        self.assertEqual(migrations, {"sample_pistol", "sample_round"})

        blacklisted = generic_guns_validator.blacklisted_items(records)
        self.assertEqual(blacklisted, {"legacy_a", "legacy_b", "legacy_c"})

    def test_repository_generic_guns_validator_passes_with_nonempty_sets(self):
        core_lua, core_err = lua_content_loader.import_lua_data(
            util.JSON_DIR, "*.data.lua")
        gg_lua, gg_err = lua_content_loader.import_lua_data(
            generic_guns_validator.GG_DIR, "*.lua")
        self.assertEqual(core_err, [])
        self.assertEqual(gg_err, [])
        self.assertGreater(
            len(generic_guns_validator.items_of_subtype(core_lua, "GUN")),
            100)
        self.assertGreater(
            len(generic_guns_validator.items_of_subtype(
                core_lua, "MAGAZINE")),
            100)
        self.assertGreater(
            len(generic_guns_validator.items_of_subtype(core_lua, "AMMO")),
            100)
        self.assertGreater(
            len(generic_guns_validator.get_ids(
                generic_guns_validator.items_of_type(gg_lua, "MIGRATION"))),
            200)
        self.assertEqual(generic_guns_validator.main(), 0)


if __name__ == "__main__":
    unittest.main()
