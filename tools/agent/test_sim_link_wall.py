from __future__ import annotations

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "agent"))

import check_sim_link_wall as lwb  # noqa: E402


def _compile_cpp(src: Path, obj: Path) -> None:
    obj.parent.mkdir(parents=True, exist_ok=True)
    subprocess.check_call(["g++", "-std=c++17", "-c", str(src), "-o", str(obj)])


class SimLinkWallTests(unittest.TestCase):
    def setUp(self) -> None:
        if shutil.which("g++") is None or shutil.which("ar") is None or shutil.which("nm") is None:
            self.skipTest("g++/ar/nm toolchain required")

    def test_detects_legacy_frontend_and_external_ui_symbols(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_b0_pos_") as tmp:
            base = Path(tmp)
            src = base / "src"
            obj = base / "obj"
            (src / "domains").mkdir(parents=True)
            (src / "legacy_frontends").mkdir(parents=True)

            dom_cpp = src / "domains/caller.cpp"
            dom_cpp.write_text(
                'extern "C" void SDL_PollEvent(void *);\n'
                "void ui_modal_helper();\n"
                "int sim_tick() {\n"
                "    ui_modal_helper();\n"
                "    SDL_PollEvent(nullptr);\n"
                "    return 1;\n"
                "}\n",
                encoding="utf-8",
            )
            lf_cpp = src / "legacy_frontends/ui.cpp"
            lf_cpp.write_text(
                "void ui_modal_helper() {}\n",
                encoding="utf-8",
            )
            _compile_cpp(dom_cpp, obj / "domains/caller.o")
            _compile_cpp(lf_cpp, obj / "legacy_frontends/ui.o")

            res = lwb.analyze_sim_link_wall(obj)
            self.assertTrue(res["available"])
            self.assertEqual(res["B0"], 2)
            self.assertEqual(res["lf_only_count"], 1)
            self.assertEqual(res["external_ui_count"], 1)
            cats = {row["demangled"]: row["category"] for row in res["top_symbols"]}
            self.assertEqual(cats.get("ui_modal_helper()"), "legacy_frontends")
            self.assertEqual(cats.get("SDL_PollEvent"), "external_ui_lib")

    def test_ignores_intra_sim_and_scripting_symbols(self) -> None:
        with tempfile.TemporaryDirectory(prefix="ccb_b0_neg_") as tmp:
            base = Path(tmp)
            src = base / "src"
            obj = base / "obj"
            (src / "sim").mkdir(parents=True)
            (src / "domains").mkdir(parents=True)
            (src / "scripting").mkdir(parents=True)

            sim_cpp = src / "sim/engine.cpp"
            sim_cpp.write_text("int sim_helper() { return 42; }\n", encoding="utf-8")
            dom_cpp = src / "domains/rule.cpp"
            dom_cpp.write_text(
                "int sim_helper();\n"
                "int script_bridge_fn();\n"
                "int main_tick() { return sim_helper() + script_bridge_fn(); }\n",
                encoding="utf-8",
            )
            scr_cpp = src / "scripting/glue.cpp"
            scr_cpp.write_text("int script_bridge_fn() { return 7; }\n", encoding="utf-8")
            main_cpp = src / "main.cpp"
            main_cpp.write_text(
                'extern "C" void SDL_Quit();\n'
                "int main() { SDL_Quit(); return 0; }\n",
                encoding="utf-8",
            )

            _compile_cpp(sim_cpp, obj / "sim/engine.o")
            _compile_cpp(dom_cpp, obj / "domains/rule.o")
            _compile_cpp(scr_cpp, obj / "scripting/glue.o")
            _compile_cpp(main_cpp, obj / "main.o")

            res = lwb.analyze_sim_link_wall(obj)
            self.assertTrue(res["available"])
            self.assertEqual(res["B0"], 0)
            self.assertEqual(res["lf_only_count"], 0)
            self.assertEqual(res["external_ui_count"], 0)


if __name__ == "__main__":
    unittest.main()
