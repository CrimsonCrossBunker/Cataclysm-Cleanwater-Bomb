import json
import tempfile
import unittest
from pathlib import Path

try:
    from .message import messages
    from .parse import (
        NON_GAME_DATA_DIRECTORIES,
        is_non_game_data_json,
        parse_json_file,
        parse_json_object,
    )
except ImportError:
    try:
        from lang.string_extractor.message import messages
        from lang.string_extractor.parse import (
            NON_GAME_DATA_DIRECTORIES,
            is_non_game_data_json,
            parse_json_file,
            parse_json_object,
        )
    except ImportError:
        from string_extractor.message import messages
        from string_extractor.parse import (
            NON_GAME_DATA_DIRECTORIES,
            is_non_game_data_json,
            parse_json_file,
            parse_json_object,
        )


class JsonFileParsingTest(unittest.TestCase):
    def test_climate_station_names_are_not_game_text(self):
        messages.clear()
        self.addCleanup(messages.clear)

        parse_json_object(
            {
                "type": "regional_climate_station",
                "name": "Bedford Hanscom Fld, Ma Us",
            },
            "station.json",
        )
        self.assertFalse(messages)

    def test_mounted_data_extracts_pet_slot_text(self):
        root = Path(__file__).resolve().parents[2]
        messages.clear()
        self.addCleanup(messages.clear)

        parse_json_file(root / "data/json/riding_config.json")
        self.assertFalse(messages)
        parse_json_file(root / "data/json/pet_slots/pet_slots.json")
        self.assertIn(("", "saddle"), messages)
        self.assertIn(
            ("", "Holds tack used to control and ride a mount."), messages
        )

    def test_schema_file_is_skipped_before_type_dispatch(self):
        with tempfile.TemporaryDirectory() as directory:
            schema = Path(directory) / "example.schema.json"
            schema.write_text(json.dumps({"type": "object"}), encoding="utf-8")

            parse_json_file(schema)

    def test_platform_reference_directory_is_classified_as_non_game_data(self):
        reference_file = NON_GAME_DATA_DIRECTORIES[0] / "snapshot.json"

        self.assertTrue(is_non_game_data_json(reference_file))

    def test_unknown_type_in_game_json_still_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            game_data = Path(directory) / "game_data.json"
            game_data.write_text(
                json.dumps({"type": "unknown_game_type"}), encoding="utf-8"
            )

            with self.assertRaisesRegex(
                Exception, "Unrecognized JSON data type 'unknown_game_type'"
            ):
                parse_json_file(game_data)


if __name__ == "__main__":
    unittest.main()
