"""Exercise release prerequisite failures without remote downloads."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
RETRY = ROOT / "build-scripts/retry-download-command.py"


class DownloadRetryTest(unittest.TestCase):
    def run_download(self, outcomes):
        with tempfile.TemporaryDirectory() as directory:
            counter = Path(directory) / "attempts"
            command = """
import json, sys
from pathlib import Path
p = Path(sys.argv[1])
n = int(p.read_text()) if p.exists() else 0
p.write_text(str(n + 1))
outcomes = json.loads(sys.argv[2])
message, code = outcomes[min(n, len(outcomes) - 1)]
print(message)
sys.exit(code)
"""
            result = subprocess.run(
                [sys.executable, str(RETRY), "--delay", "0", "--",
                 sys.executable, "-c", command, str(counter),
                 json.dumps(outcomes)], capture_output=True, text=True,
            )
            return result, int(counter.read_text())

    def test_recovers_from_the_observed_http_504(self):
        result, attempts = self.run_download([
            ("HTTP/2 504", 22), ("download complete", 0),
        ])
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(attempts, 2)

    def test_stops_after_three_transient_failures(self):
        result, attempts = self.run_download([("HTTP/2 503", 22)])
        self.assertEqual(result.returncode, 22)
        self.assertEqual(attempts, 3)

    def test_does_not_retry_permanent_or_non_network_errors(self):
        for message in ("HTTP/2 404", "CMake Error: invalid configuration"):
            with self.subTest(message=message):
                result, attempts = self.run_download([(message, 17)])
                self.assertEqual(result.returncode, 17)
                self.assertEqual(attempts, 1)

    def test_success_runs_once(self):
        result, attempts = self.run_download([("cached archive", 0)])
        self.assertEqual(result.returncode, 0)
        self.assertEqual(attempts, 1)


def workflow_script(path, name):
    workflow = (ROOT / path).read_text()
    start = workflow.index("      - name: " + name + "\n")
    start = workflow.index("        run: |\n", start) + len("        run: |\n")
    lines = []
    for line in workflow[start:].splitlines():
        if line and not line.startswith("          "):
            break
        lines.append(line[10:] if line else "")
    return "\n".join(lines)


class TranslationsPipelineTest(unittest.TestCase):
    def test_build_translations_is_secretless_and_uses_ccb_repo(self):
        text = (ROOT / ".github/workflows/build-translations.yml").read_text()
        self.assertNotIn("secrets:", text)
        self.assertNotIn("CROWDIN_PERSONAL_TOKEN", text)
        self.assertNotIn("TX_TOKEN", text)
        self.assertIn("CrimsonCrossBunker/CCB-Translations", text)
        self.assertIn("lang/split_pot.py merge ccb-translations", text)
        self.assertIn("./lang/discard_invalid_po.sh", text)
        self.assertIn("./lang/update_stats.sh", text)
        self.assertIn("./lang/compile_mo.sh all", text)

    def test_caller_workflows_do_not_pass_translation_secrets(self):
        for rel in (
            ".github/workflows/matrix.yml",
            ".github/workflows/msvc-full-features.yml",
            ".github/workflows/release.yml",
        ):
            text = (ROOT / rel).read_text()
            self.assertNotIn("CROWDIN_PERSONAL_TOKEN", text, rel)
            self.assertNotIn("TX_TOKEN", text, rel)


@unittest.skipUnless(shutil.which("make"), "make is required")
class FormatterCheckoutTest(unittest.TestCase):
    def test_sparse_formatter_checkout_resolves_makefile_includes(self):
        path = ROOT / ".github/workflows/compose-tilesets.yml"
        workflow = path.read_text()
        block = workflow.split("          sparse-checkout: |\n", 1)[1]
        paths = []
        for line in block.splitlines():
            if not line.startswith("            "):
                break
            paths.append(line.strip())
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            shutil.copyfile(ROOT / "Makefile", root / "Makefile")
            for rel in (
                "src/domains/systems/json.cpp",
                "src/domains/systems/json_out.cpp",
                "src/domains/systems/json_object.cpp",
                "src/domains/systems/json_array.cpp",
                "src/domains/systems/json_text_in.cpp",
                "src/domains/systems/json_errors_read.cpp",
                "src/domains/systems/wcwidth.cpp",
            ):
                target = root / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                target.touch()
            if "build-scripts" in paths:
                (root / "build-scripts").mkdir()
                shutil.copyfile(ROOT / "build-scripts/coop.mk",
                                root / "build-scripts/coop.mk")
            result = subprocess.run(
                ["make", "-n", "tools/format/json_formatter.cgi"],
                cwd=root, capture_output=True, text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_release_creation_waits_for_prerequisite_artifacts(self):
        workflow = (ROOT / ".github/workflows/release.yml").read_text()
        release_block = workflow.split(
            "  release:\n", 1
        )[1].split("  compose-tilesets:\n", 1)[0]
        for prereq in (
            "compile-shaders",
            "compose-tilesets",
            "build-translations",
        ):
            self.assertIn(f"- {prereq}", release_block)
        formatter_src = (ROOT / "tools/format/format.cpp").read_text()
        self.assertNotIn("get_stream(", formatter_src)


@unittest.skipUnless(shutil.which("unzip"), "unzip is required")
class TilesetDownloadTest(unittest.TestCase):
    def download(self, valid_archive=True, tag="undead-test"):
        with tempfile.TemporaryDirectory(prefix="ccb tileset ") as directory:
            root = Path(directory)
            archive = root / "fixture.zip"
            with zipfile.ZipFile(archive, "w") as output:
                output.writestr("UNDEAD_PEOPLE/tileset.txt", "tileset fixture")
            if not valid_archive:
                archive.write_text("not a zip archive")
            binary_dir = root / "bin"
            binary_dir.mkdir()
            (binary_dir / "gh").write_text("""#!/usr/bin/env python3
import os, sys
assert sys.argv[1:3] == ["release", "list"], "REST asset API is rate limited"
print(os.environ["TEST_TAG"])
""")
            (binary_dir / "curl").write_text("""#!/usr/bin/env python3
import os, shutil, sys
args = sys.argv[1:]
assert "--fail" in args and "--retry" in args
assert "--header" not in args and "--user" not in args
expected = ("https://github.com/CrimsonCrossBunker/CCB_UNDEAD_PEOPLE/"
            "releases/download/undead-test/CCB_UNDEAD_PEOPLE.zip")
assert args[-1] == expected
shutil.copyfile(os.environ["TEST_ARCHIVE"], args[args.index("--output") + 1])
""")
            for executable in binary_dir.iterdir():
                executable.chmod(0o755)
            env = dict(os.environ)
            env.update(
                PATH=str(binary_dir) + os.pathsep + os.environ["PATH"],
                TEST_ARCHIVE=str(archive), TEST_TAG=tag,
                TILESET_REPOSITORY="CrimsonCrossBunker/CCB_UNDEAD_PEOPLE",
                ASSET_NAME="CCB_UNDEAD_PEOPLE.zip", SUBDIR="UNDEAD_PEOPLE",
            )
            result = subprocess.run(
                ["bash", "-e", "-o", "pipefail", "-c", workflow_script(
                    ".github/workflows/compose-tilesets.yml",
                    "Download ${{ matrix.name }} from latest release")],
                cwd=root, env=env, capture_output=True, text=True,
            )
            return result, (root / "precomposed-tileset/tileset.txt").exists()

    def test_downloads_public_asset_without_rest_asset_api(self):
        result, installed = self.download()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(installed)

    def test_rejects_invalid_archive_before_copying(self):
        result, installed = self.download(valid_archive=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(installed)

    def test_missing_release_does_not_download(self):
        result, installed = self.download(tag="")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(installed)


if __name__ == "__main__":
    unittest.main()
