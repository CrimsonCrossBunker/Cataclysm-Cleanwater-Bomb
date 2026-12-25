#!/usr/bin/env python3
"""Reproducible 2-stage PGO + LTO orchestrator for release builds.

This utility builds release binaries via CMake presets only (never touched by
daily PR checks), keeps shared compiler caches unpolluted by disabling ccache
across all instrumented/PGO builds, and falls back to ``release-lto`` unless
``--no-fallback`` is set.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


DEFAULT_SEED = 424242
DEFAULT_HEADLESS_TURNS = 120
MODE_PRESETS = {
    "tiles": (
        "release-pgo-gen",
        "release-pgo",
        "release-lto",
        "cataclysm-tiles",
    ),
    "headless": (
        "release-headless-pgo-gen",
        "release-headless-pgo",
        "release-headless-lto",
        "ccb_headless",
    ),
}


@dataclass(frozen=True)
class ToolchainSpec:
    """Resolved C/C++ compiler and profile merge toolpaths."""

    compiler_tag: str
    cc: str
    cxx: str
    profdata: str | None
    lto_mode: str


def _repo_root() -> Path:
    return Path(__file__).resolve().parents[1]


def _resolve_tool(candidates: tuple[str, ...]) -> str:
    for name in candidates:
        found = shutil.which(name)
        if found:
            return found
    return candidates[0]


def resolve_toolchain(compiler: str) -> ToolchainSpec:
    """Map a user-friendly compiler flag to CC, CXX, profdata, and LTO mode."""
    norm = compiler.strip().lower()
    if norm in ("clang-18", "clang++-18"):
        return ToolchainSpec(
            compiler_tag="clang",
            cc=_resolve_tool(("clang-18", "clang")),
            cxx=_resolve_tool(("clang++-18", "clang++")),
            profdata=_resolve_tool(("llvm-profdata-18", "llvm-profdata")),
            lto_mode="thin",
        )
    if norm in ("clang", "clang++"):
        return ToolchainSpec(
            compiler_tag="clang",
            cc=_resolve_tool(("clang-18", "clang")),
            cxx=_resolve_tool(("clang++-18", "clang++")),
            profdata=_resolve_tool(("llvm-profdata-18", "llvm-profdata")),
            lto_mode="thin",
        )
    if norm in ("gcc", "g++", "gnu"):
        return ToolchainSpec(
            compiler_tag="gcc",
            cc=_resolve_tool(("gcc",)),
            cxx=_resolve_tool(("g++",)),
            profdata=None,
            lto_mode="auto",
        )
    raise ValueError(
        f"Unsupported compiler '{compiler}' (expected clang-18, clang, or gcc)"
    )


def _sanitized_env(
    extra: dict[str, str] | None = None, *, use_ccache: bool = False
) -> dict[str, str]:
    env = dict(os.environ)
    if use_ccache:
        env.pop("CCACHE_DISABLE", None)
    else:
        env["CCACHE_DISABLE"] = "1"
    if extra:
        env.update(extra)
    return env


def _run_cmd(
    cmd: list[str],
    *,
    cwd: Path,
    env: dict[str, str] | None = None,
    dry_run: bool = False,
) -> None:
    printable = " ".join(cmd)
    print(f"[pgo-release] $ {printable}", flush=True)
    if dry_run:
        return
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def _preset_dir(root: Path, preset: str) -> Path:
    return root / "out" / "build" / preset


def _clean_profile_dir(pgo_dir: Path, dry_run: bool) -> None:
    if dry_run:
        print(
            f"[pgo-release] Would prepare clean profile directory: {pgo_dir}",
            flush=True,
        )
        return
    if pgo_dir.exists():
        for pattern in ("*.profraw", "*.profdata", "*.gcda", "*.pgd"):
            for stale in pgo_dir.rglob(pattern):
                stale.unlink(missing_ok=True)
    pgo_dir.mkdir(parents=True, exist_ok=True)


def _read_release_version(root: Path) -> str:
    version_file = root / "VERSION"
    if version_file.is_file():
        for line in version_file.read_text(encoding="utf-8").splitlines():
            stripped = line.strip()
            if stripped:
                return stripped
    makefile = root / "Makefile"
    if makefile.is_file():
        for line in makefile.read_text(encoding="utf-8").splitlines():
            match = re.match(r"^VERSION\s*=\s*(\S+)", line)
            if match:
                return match.group(1)
    raise RuntimeError(
        "Unable to determine release version from VERSION or Makefile"
    )


def _common_cmake_flags(
    args: argparse.Namespace, toolchain: ToolchainSpec
) -> list[str]:
    ccache_flag = "ON" if (args.lto_only and args.use_ccache) else "OFF"
    flags = [
        f"-DCMAKE_C_COMPILER={toolchain.cc}",
        f"-DCMAKE_CXX_COMPILER={toolchain.cxx}",
        f"-DCATA_CCACHE={ccache_flag}",
    ]
    if args.libbacktrace:
        flags.extend(["-DBACKTRACE=ON", "-DLIBBACKTRACE=ON"])
    if args.localize is not None:
        flags.append(f"-DLOCALIZE={'ON' if args.localize else 'OFF'}")
    if args.coop_runtime:
        flags.append("-DCATA_BUILD_COOP_RUNTIME=ON")
    if args.bindist_archive and not args.skip_bindist:
        flags.append("-DCATA_BINDIST_RPATH=ON")
    if args.warn_stale_data or (
        args.bindist_archive and not args.skip_bindist
    ):
        flags.append("-DWARN_STALE_DATA=ON")
    if args.prebuilt_shaders:
        flags.append("-DCATA_PREBUILT_SHADERS=ON")
    return flags


def _clear_cache_if_compiler_changed(
    build_dir: Path, expected_cxx: str, dry_run: bool
) -> None:
    cache_file = build_dir / "CMakeCache.txt"
    if not cache_file.is_file():
        return
    cached_cxx = ""
    cache_lines = cache_file.read_text(
        encoding="utf-8", errors="ignore"
    ).splitlines()
    for line in cache_lines:
        if line.startswith(
            ("CMAKE_CXX_COMPILER:FILEPATH=", "CMAKE_CXX_COMPILER:STRING=")
        ):
            cached_cxx = line.split("=", 1)[1].strip()
            break
    if not cached_cxx:
        return
    try:
        matches = Path(cached_cxx).resolve() == Path(expected_cxx).resolve()
    except OSError:
        matches = cached_cxx == expected_cxx
    if matches:
        return
    print(
        f"[pgo-release] Compiler changed ({cached_cxx} -> {expected_cxx}); "
        f"clearing stale CMake cache in {build_dir}",
        flush=True,
    )
    if dry_run:
        return
    cache_file.unlink(missing_ok=True)
    cmake_files = build_dir / "CMakeFiles"
    if cmake_files.is_dir():
        shutil.rmtree(cmake_files)


def _configure_and_build(
    root: Path,
    *,
    preset: str,
    targets: list[str],
    cmake_args: list[str],
    expected_cxx: str,
    jobs: int,
    env: dict[str, str],
    dry_run: bool,
) -> Path:
    build_dir = _preset_dir(root, preset)
    _clear_cache_if_compiler_changed(build_dir, expected_cxx, dry_run)
    _run_cmd(
        ["cmake", "--preset", preset, *cmake_args],
        cwd=root,
        env=env,
        dry_run=dry_run,
    )
    cmd = ["cmake", "--build", "--preset", preset, "-j", str(jobs)]
    if targets:
        cmd.extend(["--target", *targets])
    _run_cmd(cmd, cwd=root, env=env, dry_run=dry_run)
    return build_dir


def _filter_valid_profraw(
    profdata_tool: str,
    raw_files: list[str],
    *,
    cwd: Path,
    env: dict[str, str],
) -> list[str]:
    """Keep only complete .profraw files accepted by llvm-profdata show."""
    valid: list[str] = []
    for path_str in raw_files:
        p = Path(path_str)
        if not p.is_file() or p.stat().st_size == 0:
            print(
                f"[pgo-release] Skipping empty profile: {path_str}",
                flush=True,
            )
            continue
        probe = subprocess.run(
            [profdata_tool, "show", path_str],
            cwd=cwd,
            env=env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
        if probe.returncode == 0:
            valid.append(path_str)
        else:
            print(
                "[pgo-release] Skipping incomplete/truncated profile: "
                f"{path_str}",
                flush=True,
            )
    return valid


def _collect_profiles(
    root: Path,
    *,
    stage1_dir: Path,
    pgo_dir: Path,
    toolchain: ToolchainSpec,
    args: argparse.Namespace,
    env: dict[str, str],
) -> Path | None:
    tiles_bin = stage1_dir / "cataclysm-tiles"
    headless_bin = stage1_dir / "ccb_headless"
    train_env = dict(env)
    train_env.update(
        {
            "SDL_VIDEODRIVER": "offscreen",
            "SDL_AUDIODRIVER": "dummy",
        }
    )
    if toolchain.compiler_tag == "clang":
        train_env["LLVM_PROFILE_FILE"] = str(pgo_dir / "raw-%p-%m.profraw")

    with tempfile.TemporaryDirectory(prefix="ccb-pgo-train-") as tmp:
        tmp_path = Path(tmp)
        if args.target_mode == "headless":
            headless_ud = tmp_path / "headless_ud"
            headless_ud.mkdir(parents=True, exist_ok=True)
            _run_cmd(
                [
                    str(headless_bin),
                    "--seed",
                    str(args.seed),
                    "--turns",
                    str(args.headless_turns),
                    "--datadir",
                    str(root / "data"),
                    "--userdir",
                    str(headless_ud),
                ],
                cwd=root,
                env=train_env,
                dry_run=args.dry_run,
            )
        else:
            bench_dir = tmp_path / "bench"
            _run_cmd(
                [
                    sys.executable,
                    str(root / "tools/perf/bench/run_benchmarks.py"),
                    "--worktree",
                    str(root),
                    "--binary",
                    str(tiles_bin),
                    "--out-dir",
                    str(bench_dir),
                    "--seed",
                    str(args.seed),
                    "--scenes",
                    "A_day",
                    "C_real_drive",
                    "determinism",
                ],
                cwd=root,
                env=train_env,
                dry_run=args.dry_run,
            )

    if toolchain.compiler_tag == "clang":
        assert toolchain.profdata is not None
        merged = pgo_dir / "ccb.profdata"
        if args.dry_run:
            _run_cmd(
                [
                    toolchain.profdata,
                    "merge",
                    "-output",
                    str(merged),
                    str(pgo_dir / "*.profraw"),
                ],
                cwd=root,
                env=env,
                dry_run=True,
            )
            return merged
        raw_files = sorted(str(p) for p in pgo_dir.glob("*.profraw"))
        valid_files = _filter_valid_profraw(
            toolchain.profdata, raw_files, cwd=root, env=env
        )
        if not valid_files:
            raise RuntimeError(
                f"No valid .profraw files generated in {pgo_dir} "
                f"(candidates={len(raw_files)})"
            )
        _run_cmd(
            [
                toolchain.profdata,
                "merge",
                "-output",
                str(merged),
                *valid_files,
            ],
            cwd=root,
            env=env,
            dry_run=False,
        )
        if not merged.is_file() or merged.stat().st_size == 0:
            raise RuntimeError(
                f"Merged PGO profile is missing or empty: {merged}"
            )
        return merged

    if not args.dry_run:
        gcda_files = list(pgo_dir.rglob("*.gcda"))
        if not gcda_files:
            raise RuntimeError(
                f"No .gcda profile files generated in {pgo_dir}"
            )
    return None


def _stage_bindist(
    root: Path,
    *,
    build_dir: Path,
    archive_path: Path,
    bundle_languages: str,
    coop_runtime: bool,
    env: dict[str, str],
    dry_run: bool,
) -> None:
    release_ver = _read_release_version(root)
    bindist_dir = root / "bindist"
    if dry_run:
        print(
            f"[pgo-release] Would stage Linux bindist ({release_ver}) -> "
            f"{archive_path}",
            flush=True,
        )
        return
    if bindist_dir.exists():
        shutil.rmtree(bindist_dir)
    bindist_dir.mkdir(parents=True, exist_ok=True)

    required_bins = ["cataclysm-tiles", "zzip"]
    if coop_runtime:
        required_bins.append("libccb_bevy_ecs_coop.so")
    for rel in required_bins:
        src = build_dir / rel
        if not src.is_file():
            raise FileNotFoundError(
                f"Required release artifact missing: {src}"
            )
        dst = bindist_dir / rel
        shutil.copy2(src, dst)
        if rel in ("cataclysm-tiles", "zzip"):
            subprocess.run(["strip", "-S", str(dst)], check=False)

    for name in (
        "README.md",
        "LICENSE.txt",
        "LICENSE-OFL-Terminus-Font.txt",
        "LICENSE-libbacktrace.txt",
        "LICENSE-SDL.txt",
        "LICENSE-SDL3_image.txt",
        "LICENSE-SDL3_ttf.txt",
        "LICENSE-SDL3_mixer.txt",
        "VERSION.txt",
        "cataclysm-launcher",
    ):
        src = root / name
        if src.is_file():
            shutil.copy2(src, bindist_dir / name)

    for folder in ("data", "doc", "gfx"):
        src_dir = root / folder
        if src_dir.is_dir():
            shutil.copytree(src_dir, bindist_dir / folder, symlinks=True)

    for prune_rel in (
        "data/cache",
        "data/mods/TEST_DATA",
        "data/lua/reference",
        "data/lua/types",
        "data/reference",
        "data/screenshots",
    ):
        prune_path = bindist_dir / prune_rel
        if prune_path.exists():
            shutil.rmtree(prune_path)

    if bundle_languages.strip():
        lang_script = root / "lang" / "compile_mo.sh"
        if lang_script.is_file():
            _run_cmd(
                ["bash", str(lang_script), *bundle_languages.split()],
                cwd=root,
                env=env,
                dry_run=False,
            )
    lang_mo = root / "lang" / "mo"
    if lang_mo.is_dir():
        shutil.copytree(lang_mo, bindist_dir / "lang" / "mo", symlinks=True)

    _run_cmd(
        [
            "bash",
            str(root / "build-scripts/bundle-sdl3-linux.sh"),
            str(bindist_dir),
            str(bindist_dir / "cataclysm-tiles"),
        ],
        cwd=root,
        env=env,
        dry_run=False,
    )
    archive_path.parent.mkdir(parents=True, exist_ok=True)
    _run_cmd(
        [
            "tar",
            f"--transform=s@^bindist@cataclysmdda-{release_ver}@",
            "-czf",
            str(archive_path),
            "bindist",
        ],
        cwd=root,
        env=env,
        dry_run=False,
    )


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    """Parse CLI arguments for the 2-stage release PGO builder."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--compiler",
        default="clang-18",
        help="Compiler family/binary (clang-18, clang, or gcc)",
    )
    parser.add_argument(
        "--pgo-dir",
        type=Path,
        default=Path("out/pgo-profile"),
        help=(
            "Directory for raw/merged profile data "
            "(absolute or repo-relative)"
        ),
    )
    parser.add_argument("--seed", type=int, default=DEFAULT_SEED)
    parser.add_argument(
        "--headless-turns", type=int, default=DEFAULT_HEADLESS_TURNS
    )
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 8)
    parser.add_argument(
        "--target-mode",
        choices=("tiles", "headless"),
        default="tiles",
        help=(
            "Build/train target family "
            "('tiles' for cataclysm-tiles, 'headless' for ccb_headless)"
        ),
    )
    parser.add_argument(
        "--extra-targets",
        nargs="*",
        default=[],
        help="Additional CMake targets alongside primary binary in Stage 2",
    )
    parser.add_argument("--libbacktrace", action="store_true")
    parser.add_argument("--coop-runtime", action="store_true")
    parser.add_argument("--warn-stale-data", action="store_true")
    parser.add_argument(
        "--prebuilt-shaders",
        action="store_true",
        help="Use precompiled shader artifacts (-DCATA_PREBUILT_SHADERS=ON)",
    )
    parser.add_argument(
        "--localize",
        dest="localize",
        action="store_true",
        default=None,
        help="Force LOCALIZE=ON in CMake configures",
    )
    parser.add_argument(
        "--no-localize",
        dest="localize",
        action="store_false",
        help="Force LOCALIZE=OFF in CMake configures",
    )
    parser.add_argument(
        "--lto-only",
        action="store_true",
        help="Skip 2-stage PGO and build the single-pass LTO preset directly",
    )
    parser.add_argument(
        "--use-ccache",
        action="store_true",
        help="Enable ccache (only allowed together with --lto-only)",
    )
    parser.add_argument("--skip-bindist", action="store_true")
    parser.add_argument("--bindist-archive", type=Path, default=None)
    parser.add_argument("--bundle-languages", default="")
    parser.add_argument("--no-fallback", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    """Run Stage 1/2 LTO+PGO or a single-pass LTO release build."""
    args = parse_args(argv)
    if args.use_ccache and not args.lto_only:
        print(
            "[pgo-release] ERROR: --use-ccache requires --lto-only",
            file=sys.stderr,
        )
        return 2
    root = _repo_root()
    toolchain = resolve_toolchain(args.compiler)
    pgo_dir = (
        args.pgo_dir if args.pgo_dir.is_absolute() else (root / args.pgo_dir)
    ).resolve()
    env = _sanitized_env(use_ccache=bool(args.lto_only and args.use_ccache))
    common_flags = _common_cmake_flags(args, toolchain)
    stage1_preset, stage2_preset, fallback_preset, primary_target = (
        MODE_PRESETS[args.target_mode]
    )
    stage2_targets = [primary_target, *dict.fromkeys(args.extra_targets)]

    if args.lto_only:
        final_dir = _configure_and_build(
            root,
            preset=fallback_preset,
            targets=stage2_targets,
            cmake_args=[
                *common_flags,
                f"-DCATA_LTO_MODE={toolchain.lto_mode}",
            ],
            expected_cxx=toolchain.cxx,
            jobs=args.jobs,
            env=env,
            dry_run=args.dry_run,
        )
    else:
        if toolchain.compiler_tag == "clang" and not args.dry_run:
            profdata_tool = toolchain.profdata or ""
            if not profdata_tool or (
                shutil.which(profdata_tool) is None and
                not Path(profdata_tool).is_file()
            ):
                print(
                    "[pgo-release] ERROR: required profdata tool not found: "
                    f"{profdata_tool}",
                    file=sys.stderr,
                )
                return 1

        _clean_profile_dir(pgo_dir, args.dry_run)
        stage1_dir = _configure_and_build(
            root,
            preset=stage1_preset,
            targets=[primary_target],
            cmake_args=[*common_flags, f"-DCATA_PGO_DIR={pgo_dir}"],
            expected_cxx=toolchain.cxx,
            jobs=args.jobs,
            env=env,
            dry_run=args.dry_run,
        )
        try:
            merged_profile = _collect_profiles(
                root,
                stage1_dir=stage1_dir,
                pgo_dir=pgo_dir,
                toolchain=toolchain,
                args=args,
                env=env,
            )
            stage2_flags = [
                *common_flags,
                f"-DCATA_LTO_MODE={toolchain.lto_mode}",
                f"-DCATA_PGO_DIR={pgo_dir}",
            ]
            if merged_profile is not None:
                stage2_flags.append(
                    f"-DCATA_PGO_PROFILE_FILE={merged_profile}"
                )
            final_dir = _configure_and_build(
                root,
                preset=stage2_preset,
                targets=stage2_targets,
                cmake_args=stage2_flags,
                expected_cxx=toolchain.cxx,
                jobs=args.jobs,
                env=env,
                dry_run=args.dry_run,
            )
        except Exception as exc:
            if args.no_fallback:
                print(
                    f"[pgo-release] ERROR (fallback disabled): {exc}",
                    file=sys.stderr,
                )
                return 1
            print(
                f"[pgo-release] WARNING: PGO pipeline failed ({exc}); "
                f"falling back cleanly to '{fallback_preset}' (-O3 + LTO).",
                file=sys.stderr,
            )
            final_dir = _configure_and_build(
                root,
                preset=fallback_preset,
                targets=stage2_targets,
                cmake_args=[
                    *common_flags,
                    f"-DCATA_LTO_MODE={toolchain.lto_mode}",
                ],
                expected_cxx=toolchain.cxx,
                jobs=args.jobs,
                env=env,
                dry_run=args.dry_run,
            )

    if args.bindist_archive and not args.skip_bindist:
        archive = (
            args.bindist_archive
            if args.bindist_archive.is_absolute()
            else (root / args.bindist_archive)
        )
        _stage_bindist(
            root,
            build_dir=final_dir,
            archive_path=archive,
            bundle_languages=args.bundle_languages,
            coop_runtime=args.coop_runtime,
            env=env,
            dry_run=args.dry_run,
        )
    print(f"[pgo-release] Completed shipping build in {final_dir}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
