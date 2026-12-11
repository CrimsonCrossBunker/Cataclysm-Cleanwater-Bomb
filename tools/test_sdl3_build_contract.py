"""Exercise legacy flag failures and dependency-free utility targets."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import textwrap
import unittest


ROOT = Path(__file__).resolve().parents[1]


class SDL3BuildContractTest(unittest.TestCase):
    def run_command(self, command, **kwargs):
        return subprocess.run(
            command,
            cwd=ROOT,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=45,
            **kwargs,
        )

    def test_macos_setup_keeps_host_library_resolution_unchanged(self):
        path = ROOT / ".github/actions/setup-sdl3-stack-macos/action.yml"
        action = path.read_text()
        configure = action.split("- name: Configure SDL3 environment\n", 1)[1]
        script = textwrap.dedent(configure.split("run: |\n", 1)[1])
        with tempfile.TemporaryDirectory(prefix="ccb-macos-env-") as directory:
            prefix = Path(directory) / "SDL3 prefix"
            env_file = Path(directory) / "github-env"
            result = self.run_command(
                ["bash", "-eu", "-c", script],
                env=dict(
                    os.environ,
                    SDL3_PREFIX=str(prefix),
                    GITHUB_ENV=str(env_file),
                ),
            )
            self.assertEqual(result.returncode, 0, result.stdout)
            exported = dict(
                line.split("=", 1)
                for line in env_file.read_text().splitlines()
            )
            self.assertEqual(
                exported["PKG_CONFIG_PATH"],
                f"{prefix}/lib/pkgconfig:/opt/local/lib/pkgconfig",
            )
            self.assertEqual(
                exported["DYLIBBUNDLER_SEARCH_PATHS"],
                f"{prefix}/lib /opt/local/lib",
            )
            # Job-wide loader overrides also affect Homebrew git/gh and
            # checkout cleanup, even though SDL3 binaries have their own rpath.
            self.assertFalse(
                any(key.startswith("DYLD_") for key in exported), exported
            )

    @unittest.skipUnless(shutil.which("cmake"), "CMake is unavailable")
    def test_cmake_rejects_removed_backend_before_toolchain_discovery(self):
        with tempfile.TemporaryDirectory(
            prefix="ccb-sdl3-cmake-"
        ) as directory:
            result = self.run_command(
                [
                    "cmake",
                    "-S",
                    str(ROOT),
                    "-B",
                    directory,
                    "-DTILES=ON",
                    "-DUSE_SDL3=OFF",
                    "-DCMAKE_CXX_COMPILER=/nonexistent/ccb-cxx",
                ]
            )
            self.assertNotEqual(result.returncode, 0, result.stdout)
            self.assertIn("USE_SDL3=OFF is no longer supported", result.stdout)
            self.assertNotIn("compiler identification", result.stdout)

    @unittest.skipUnless(shutil.which("make"), "GNU Make is unavailable")
    def test_make_rejects_removed_tiles_backend(self):
        result = self.run_command(
            [
                "make",
                "-n",
                "TILES=1",
                "SDL3=0",
                "ASTYLE=0",
                "LINTJSON=0",
                "LOCALIZE=0",
                "TESTS=0",
            ]
        )
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn("SDL3=0 is no longer supported", result.stdout)

    @unittest.skipUnless(shutil.which("make"), "GNU Make is unavailable")
    def test_localization_ignores_inherited_sdl_dependency_flags(self):
        with tempfile.TemporaryDirectory(
            prefix="ccb-sdl3-utility-"
        ) as directory:
            marker = Path(directory) / "sdl-query"
            pkg_config = Path(directory) / "pkg-config"
            pkg_config.write_text(
                '#!/bin/sh\ncase "$*" in *sdl*|*SDL*) '
                ': > "$CCB_SDL_QUERY_MARKER"; exit 99;; esac\nexit 0\n'
            )
            pkg_config.chmod(0o755)
            environment = dict(
                os.environ,
                SDL3="1",
                TILES="1",
                SOUND="1",
                CCB_SDL_QUERY_MARKER=str(marker),
                PATH=directory + os.pathsep + os.environ["PATH"],
            )
            result = self.run_command(
                [
                    "make",
                    "-n",
                    "localization",
                    "SDL3=1",
                    "TILES=1",
                    "SOUND=1",
                    "ASTYLE=0",
                    "LINTJSON=0",
                    "LOCALIZE=0",
                    "LANGUAGES=",
                    "ODIR=" + directory + "/obj",
                ],
                env=environment,
            )
            self.assertEqual(result.returncode, 0, result.stdout[-4000:])
            self.assertFalse(marker.exists(), result.stdout[-4000:])

    @unittest.skipUnless(shutil.which("make"), "GNU Make is unavailable")
    def test_release_workflow_and_make_retire_terminal_curses(self):
        workflow = (ROOT / ".github/workflows/release.yml").read_text()
        self.assertNotIn("Build CDDA (osx, curses)", workflow)
        self.assertNotIn("Linux Curses x64", workflow)
        self.assertNotIn("tiles: 0", workflow)
        result = self.run_command(
            [
                "make",
                "-n",
                "TILES=0",
                "ASTYLE=0",
                "LINTJSON=0",
                "LOCALIZE=0",
                "TESTS=0",
            ]
        )
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(
            "Terminal CURSES/ImTui builds are retired", result.stdout
        )


if __name__ == "__main__":
    unittest.main()
