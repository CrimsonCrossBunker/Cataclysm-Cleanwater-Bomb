from __future__ import annotations

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))

from check_arch_boundaries import check_mutable_statics_caps  # noqa: E402


class StaticDefaultArgumentsTests(unittest.TestCase):
    def check_source(self, source: str) -> list[str]:
        errors: list[str] = []
        check_mutable_statics_caps("src/protocol/command.h", source, errors)
        return errors

    def test_static_factories_accept_braced_default_arguments(self) -> None:
        source = """struct ChoiceSpec {
    static ChoiceSpec target_coord(std::string id,
        std::vector<ChoiceOption> hints = {}, bool cancelable = true);
    static ChoiceSpec text_input(std::string id, std::string value = {});
    static ChoiceSpec rejected(std::string code,
        std::vector<Point> points = {{1, 2}, {3, 4}});
};
"""
        self.assertEqual(self.check_source(source), [])

    def test_function_body_still_checks_local_mutable_statics(self) -> None:
        source = """struct Factory {
    static Value make(Options options = {}) {
        static int calls = 0;
        return {};
    }
};
"""
        errors = self.check_source(source)
        self.assertEqual(len(errors), 1)
        self.assertIn("command.h:3: mutable static", errors[0])

    def test_braced_mutable_objects_are_still_rejected(self) -> None:
        for declaration in (
            "static Widget cache{};",
            "static Widget cache = {};",
            "static Widget cache(Widget{});",
            "static Widget *cache{};",
            "static auto cache = [] { return Widget{}; };",
        ):
            with self.subTest(declaration=declaration):
                errors = self.check_source(declaration)
                self.assertEqual(len(errors), 1)
                self.assertIn(
                    "mutable static declaration forbidden", errors[0]
                )


if __name__ == "__main__":
    unittest.main()
