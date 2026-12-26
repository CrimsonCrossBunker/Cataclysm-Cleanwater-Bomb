"""Unit and contract tests for release-only LTO + 2-stage PGO tooling."""

from __future__ import annotations

import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[2]
BUILD_SCRIPTS_DIR = ROOT / "build-scripts"
if str(BUILD_SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(BUILD_SCRIPTS_DIR))

_SPEC = importlib.util.spec_from_file_location(
    "pgo_release", BUILD_SCRIPTS_DIR / "pgo-release.py"
)
assert _SPEC and _SPEC.loader
pgo_release = importlib.util.module_from_spec(_SPEC)
sys.modules["pgo_release"] = pgo_release
_SPEC.loader.exec_module(pgo_release)


class ReleasePresetsContractTest(unittest.TestCase):
    """Verify release-only LTO/PGO presets stay isolated from dev/PR."""

    def setUp(self) -> None:
        self.presets = json.loads(
            (ROOT / "CMakePresets.json").read_text(encoding="utf-8")
        )
        self.by_name = {
            item["name"]: item for item in self.presets["configurePresets"]
        }
        self.build_names = {
            item["name"] for item in self.presets["buildPresets"]
        }

    def test_release_presets_exist_and_isolate_ccache(self) -> None:
        expected = (
            "release-linux-tiles",
            "release-lto",
            "release-pgo-gen",
            "release-pgo",
            "release-headless",
            "release-headless-lto",
            "release-headless-pgo-gen",
            "release-headless-pgo",
            "windows-release-pgo-gen",
            "windows-release-pgo",
        )
        for name in expected:
            self.assertIn(name, self.by_name)
            self.assertIn(name, self.build_names)

        self.assertEqual(
            self.by_name["release-headless"]["cacheVariables"]["TILES"], "OFF"
        )
        self.assertEqual(
            self.by_name["release-headless"]["cacheVariables"]["SOUND"], "OFF"
        )
        self.assertEqual(
            self.by_name["release-headless-pgo"]["cacheVariables"]["CATA_PGO"],
            "USE",
        )
        self.assertEqual(
            self.by_name["release-headless-pgo"]["cacheVariables"][
                "CATA_CCACHE"
            ],
            "OFF",
        )

        self.assertEqual(
            self.by_name["release-pgo-gen"]["cacheVariables"]["CATA_PGO"],
            "GENERATE",
        )
        self.assertEqual(
            self.by_name["release-pgo-gen"]["cacheVariables"]["CATA_CCACHE"],
            "OFF",
        )
        self.assertEqual(
            self.by_name["release-pgo"]["cacheVariables"]["CATA_PGO"], "USE"
        )
        self.assertEqual(
            self.by_name["release-pgo"]["cacheVariables"]["LTO"], "ON"
        )
        self.assertEqual(
            self.by_name["release-pgo"]["cacheVariables"]["CATA_CCACHE"],
            "OFF",
        )
        self.assertEqual(
            self.by_name["release-lto"]["cacheVariables"]["CATA_PGO"], "OFF"
        )
        self.assertEqual(
            self.by_name["release-lto"]["cacheVariables"]["LTO"], "ON"
        )

    def test_dev_presets_and_pr_workflows_skip_pgo_and_lto(self) -> None:
        for name in ("dev-fast", "dev-headless", "dev-tests"):
            vars_map = self.by_name[name]["cacheVariables"]
            self.assertNotIn("LTO", vars_map)
            self.assertNotIn("CATA_PGO", vars_map)

        for wf_rel in (
            ".github/workflows/matrix.yml",
            ".github/workflows/msvc-full-features.yml",
        ):
            text = (ROOT / wf_rel).read_text(encoding="utf-8")
            self.assertNotIn("CATA_PGO", text, wf_rel)
            self.assertNotIn("release-pgo", text, wf_rel)
            self.assertNotIn("CDDA_PGO", text, wf_rel)

    def test_release_workflow_wires_pgo_and_release_lto(self) -> None:
        text = (ROOT / ".github/workflows/release.yml").read_text(
            encoding="utf-8"
        )
        self.assertIn("build-scripts/pgo-release.py", text)
        self.assertIn("--prebuilt-shaders", text)
        self.assertIn("--lto-only", text)
        self.assertIn("--use-ccache", text)
        self.assertIn("needs.release.outputs.channel == 'experimental'", text)
        self.assertIn("needs.release.outputs.channel != 'experimental'", text)
        self.assertIn("patchelf", text)
        self.assertNotIn("-p:CDDA_LTO=true", text)
        props = (ROOT / "msvc-full-features/Cataclysm-common.props").read_text(
            encoding="utf-8"
        )
        self.assertIn("CDDA_LTO", props)
        self.assertIn("-Pthinlto=true", text)
        android_gradle = (ROOT / "android/app/build.gradle").read_text(
            encoding="utf-8"
        )
        self.assertIn("CATA_ANDROID_THINLTO=ON", android_gradle)


class PgoReleaseScriptTest(unittest.TestCase):
    """Exercise 2-stage orchestration, cache isolation, and LTO fallback."""

    def test_dry_run_tiles_and_headless_stages_disable_ccache(self) -> None:
        recorded: list[tuple[list[str], dict[str, str] | None]] = []

        def fake_run(cmd, *, cwd, env=None, dry_run=False):
            recorded.append((list(cmd), env))

        with mock.patch.object(pgo_release, "_run_cmd", side_effect=fake_run):
            rc_tiles = pgo_release.main(
                [
                    "--target-mode",
                    "tiles",
                    "--compiler",
                    "clang-18",
                    "--pgo-dir",
                    "out/pgo-test-dir",
                    "--extra-targets",
                    "zzip",
                    "--skip-bindist",
                    "--dry-run",
                ]
            )
            self.assertEqual(rc_tiles, 0)
            tiles_cmds = [" ".join(cmd) for cmd, _ in recorded]
            self.assertTrue(
                any("--preset release-pgo-gen" in c for c in tiles_cmds)
            )
            self.assertFalse(
                any(
                    "--preset release-pgo-gen" in c and "ccb_headless" in c
                    for c in tiles_cmds
                )
            )
            self.assertTrue(
                any("A_day C_real_drive determinism" in c for c in tiles_cmds)
            )
            self.assertTrue(any("merge -output" in c for c in tiles_cmds))
            self.assertTrue(
                any("--preset release-pgo" in c for c in tiles_cmds)
            )

            recorded.clear()
            rc_headless = pgo_release.main(
                [
                    "--target-mode",
                    "headless",
                    "--compiler",
                    "clang-18",
                    "--pgo-dir",
                    "out/pgo-headless-test",
                    "--skip-bindist",
                    "--dry-run",
                ]
            )
            self.assertEqual(rc_headless, 0)
            headless_cmds = [" ".join(cmd) for cmd, _ in recorded]
            self.assertTrue(
                any(
                    "--preset release-headless-pgo-gen" in c
                    for c in headless_cmds
                )
            )
            self.assertTrue(any("--turns 120" in c for c in headless_cmds))
            self.assertTrue(
                any(
                    "--preset release-headless-pgo" in c
                    for c in headless_cmds
                )
            )
            for _, env in recorded:
                assert env is not None
                self.assertEqual(env.get("CCACHE_DISABLE"), "1")

    def test_prebuilt_shaders_flag_forwarded_to_cmake(self) -> None:
        recorded: list[str] = []

        def fake_run(cmd, *, cwd, env=None, dry_run=False):
            recorded.append(" ".join(cmd))

        with mock.patch.object(pgo_release, "_run_cmd", side_effect=fake_run):
            rc = pgo_release.main(
                ["--prebuilt-shaders", "--skip-bindist", "--dry-run"]
            )
            self.assertEqual(rc, 0)
            self.assertTrue(
                any(
                    "--preset release-pgo-gen" in c and
                    "-DCATA_PREBUILT_SHADERS=ON" in c
                    for c in recorded
                )
            )
            self.assertTrue(
                any(
                    "--preset release-pgo " in c and
                    "-DCATA_PREBUILT_SHADERS=ON" in c
                    for c in recorded
                )
            )

    def test_fallback_to_release_lto_for_tiles_and_headless(self) -> None:
        presets_built: list[str] = []

        def fake_cfg_build(
            root,
            *,
            preset,
            targets,
            cmake_args,
            expected_cxx,
            jobs,
            env,
            dry_run,
        ):
            presets_built.append(preset)
            return root / "out" / "build" / preset

        with tempfile.TemporaryDirectory() as tmp:
            with (
                mock.patch.object(
                    pgo_release.shutil,
                    "which",
                    return_value="/usr/bin/llvm-profdata-18",
                ),
                mock.patch.object(
                    pgo_release,
                    "_configure_and_build",
                    side_effect=fake_cfg_build,
                ),
                mock.patch.object(
                    pgo_release,
                    "_collect_profiles",
                    side_effect=RuntimeError("synthetic profraw failure"),
                ),
            ):
                rc_fallback = pgo_release.main(
                    [
                        "--target-mode",
                        "tiles",
                        "--compiler",
                        "clang-18",
                        "--pgo-dir",
                        tmp,
                        "--skip-bindist",
                    ]
                )
                self.assertEqual(rc_fallback, 0)
                self.assertEqual(
                    presets_built, ["release-pgo-gen", "release-lto"]
                )

                presets_built.clear()
                rc_headless_fallback = pgo_release.main(
                    [
                        "--target-mode",
                        "headless",
                        "--compiler",
                        "clang-18",
                        "--pgo-dir",
                        tmp,
                        "--skip-bindist",
                    ]
                )
                self.assertEqual(rc_headless_fallback, 0)
                self.assertEqual(
                    presets_built,
                    ["release-headless-pgo-gen", "release-headless-lto"],
                )

                presets_built.clear()
                rc_strict = pgo_release.main(
                    [
                        "--compiler",
                        "clang-18",
                        "--pgo-dir",
                        tmp,
                        "--skip-bindist",
                        "--no-fallback",
                    ]
                )
                self.assertEqual(rc_strict, 1)

    def test_lto_only_skips_pgo_and_gates_ccache(self) -> None:
        recorded: list[tuple[list[str], dict[str, str] | None]] = []

        def fake_run(cmd, *, cwd, env=None, dry_run=False):
            recorded.append((list(cmd), env))

        with mock.patch.object(pgo_release, "_run_cmd", side_effect=fake_run):
            rc_no_cache = pgo_release.main(
                ["--lto-only", "--skip-bindist", "--dry-run"]
            )
            self.assertEqual(rc_no_cache, 0)
            cmds = [" ".join(cmd) for cmd, _ in recorded]
            self.assertEqual(len(cmds), 2)
            self.assertTrue(all("release-lto" in c for c in cmds))
            self.assertFalse(any("release-pgo" in c for c in cmds))
            self.assertIn("-DCATA_CCACHE=OFF", cmds[0])
            for _, env in recorded:
                assert env is not None
                self.assertEqual(env.get("CCACHE_DISABLE"), "1")

            recorded.clear()
            with mock.patch.dict(os.environ, {"CCACHE_DISABLE": "1"}):
                rc_cache = pgo_release.main(
                    [
                        "--lto-only",
                        "--use-ccache",
                        "--skip-bindist",
                        "--dry-run",
                    ]
                )
            self.assertEqual(rc_cache, 0)
            cmds = [" ".join(cmd) for cmd, _ in recorded]
            self.assertEqual(len(cmds), 2)
            self.assertTrue(all("release-lto" in c for c in cmds))
            self.assertFalse(any("release-pgo" in c for c in cmds))
            self.assertIn("-DCATA_CCACHE=ON", cmds[0])
            for _, env in recorded:
                assert env is not None
                self.assertNotIn("CCACHE_DISABLE", env)

            recorded.clear()
            rc_invalid = pgo_release.main(
                ["--use-ccache", "--skip-bindist", "--dry-run"]
            )
            self.assertEqual(rc_invalid, 2)
            self.assertEqual(recorded, [])

    def test_bindist_uses_full_ccb_name(self) -> None:
        self.assertEqual(
            pgo_release.BINDIST_ROOT_NAME,
            "Cataclysm-Cleanwater-Bomb",
        )
        script = (ROOT / "build-scripts/pgo-release.py").read_text(
            encoding="utf-8"
        )
        self.assertNotIn("cataclysmdda-", script)
        self.assertIn(
            "--transform=s@^bindist@{BINDIST_ROOT_NAME}@",
            script,
        )
        for rel in (
            "Makefile",
            "build-scripts/windist.ps1",
            ".github/workflows/release.yml",
            ".github/workflows/matrix.yml",
            ".github/workflows/msvc-full-features.yml",
            "android/app/build.gradle",
        ):
            text = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("Cataclysm-Cleanwater-Bomb", text, rel)
            self.assertNotIn("cataclysmdda-0.J", text, rel)

    def test_release_presets_and_bindist_use_portable_userdir(self) -> None:
        presets = json.loads(
            (ROOT / "CMakePresets.json").read_text(encoding="utf-8")
        )
        by_name = {p["name"]: p for p in presets["configurePresets"]}

        def resolved_vars(name: str) -> dict[str, str]:
            preset = by_name[name]
            merged: dict[str, str] = {}
            parents = preset.get("inherits", [])
            if isinstance(parents, str):
                parents = [parents]
            for parent in parents:
                merged.update(resolved_vars(parent))
            merged.update(preset.get("cacheVariables", {}))
            return merged

        for name in (
            "release-linux-tiles",
            "release-lto",
            "release-pgo-gen",
            "release-pgo",
            "release-headless",
            "release-headless-lto",
            "release-headless-pgo-gen",
            "release-headless-pgo",
            "windows-release-pgo-gen",
            "windows-release-pgo",
        ):
            vars_map = resolved_vars(name)
            self.assertEqual(vars_map.get("USE_HOME_DIR"), "OFF", name)
            self.assertEqual(vars_map.get("USE_XDG_DIR"), "OFF", name)

        recorded: list[str] = []

        def fake_run(cmd, *, cwd, env=None, dry_run=False):
            recorded.append(" ".join(cmd))

        with mock.patch.object(pgo_release, "_run_cmd", side_effect=fake_run):
            rc = pgo_release.main(
                [
                    "--lto-only",
                    "--bindist-archive",
                    "out/ccb-portable-test.tar.gz",
                    "--dry-run",
                ]
            )
            self.assertEqual(rc, 0)
            cfg_cmds = [c for c in recorded if "cmake --preset" in c]
            self.assertEqual(len(cfg_cmds), 1)
            self.assertIn("-DUSE_HOME_DIR=OFF", cfg_cmds[0])
            self.assertIn("-DUSE_XDG_DIR=OFF", cfg_cmds[0])


if __name__ == "__main__":
    unittest.main()
