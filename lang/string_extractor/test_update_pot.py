from pathlib import Path
import re
import shlex
import subprocess
import unittest


ROOT = Path(__file__).resolve().parents[2]
UPDATE_POT = ROOT / "lang/update_pot.sh"

EXCLUDED_LUA_FILES = (
    "data/json/npcs/TALK_TEST.data.lua",
    "data/json/items/tool/debug_tools.data.lua",
    "data/core/sentinels.data.lua",
    "data/json/furniture_and_terrain/terrain-regional-pseudo.data.lua",
    "data/json/furniture_and_terrain/furniture-regional-pseudo.data.lua",
    "data/json/debug/teleportation.data.lua",
    "data/mods/Magiclysm/Spells/debug.data.lua",
    "data/mods/dda/generic_items/debug/teleportation.lua",
    "data/mods/dda/inherited_items/items/tool/debug_tools.lua",
)

EXPECTED_LUA_FILES = (
    "data/core/main.lua",
    "data/json/items/ammo.data.lua",
)


class UpdatePotScriptTest(unittest.TestCase):
    def test_json_extract_paths_exist(self):
        text = UPDATE_POT.read_text(encoding="utf-8")
        start = text.index("lang/extract_json_strings.py")
        end = text.index("-n \"$package $version\"", start)
        block = text[start:end]
        paths = re.findall(r"(?:^|\s)-[ixX]\s+([^\s\\]+)", block)
        self.assertGreater(len(paths), 0)
        for rel in paths:
            with self.subTest(path=rel):
                self.assertTrue((ROOT / rel).exists(), rel)

    def test_lua_globs_exclude_debug_and_test_files(self):
        text = UPDATE_POT.read_text(encoding="utf-8")
        marker = "git ls-files -z --"
        start = text.index(marker) + len(marker)
        end = text.index(")", start)
        raw_block = text[start:end].replace("\\\n", " ")
        pathspecs = shlex.split(raw_block)
        result = subprocess.run(
            ["git", "ls-files", "-z", "--", *pathspecs],
            cwd=ROOT,
            capture_output=True,
            check=True,
        )
        matched = set(
            p for p in result.stdout.decode("utf-8").split("\0") if p
        )
        for excluded in EXCLUDED_LUA_FILES:
            with self.subTest(excluded=excluded):
                self.assertNotIn(excluded, matched)
        for expected in EXPECTED_LUA_FILES:
            with self.subTest(expected=expected):
                self.assertIn(expected, matched)


if __name__ == "__main__":
    unittest.main()
