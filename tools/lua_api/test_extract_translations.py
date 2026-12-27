import contextlib
import io
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from extract_translations import extract, main, write_template


class ExtractTranslationsTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.source = self.root / "main.lua"
        self.source.write_text(
            'ccb.services.translate("hello")\n', encoding="utf-8"
        )

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_no_messages_produces_a_valid_empty_template(self):
        self.source.write_text("local value = 42\n", encoding="utf-8")
        output = extract([self.source])
        self.assertIn("charset=UTF-8", output)
        self.assertEqual(output.count("msgid "), 1)
        self.assertNotIn("POT-Creation-Date", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_format_flags_follow_enclosing_string_format(self):
        self.source.write_text(
            "string.format(ccb.services.translate_plural("
            '"%d apple", "%d apples", n, "fruit"), n)',
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertIn("#, lua-format", output)
        self.assertIn('msgctxt "fruit"', output)

    def test_failed_replacement_preserves_the_previous_template(self):
        destination = self.root / "messages.pot"
        destination.write_text("existing template", encoding="utf-8")
        with patch.object(
            Path, "replace", side_effect=OSError("replacement failed")
        ):
            with self.assertRaisesRegex(OSError, "replacement failed"):
                write_template(destination, "new template")
        self.assertEqual(destination.read_text(), "existing template")
        self.assertEqual(list(self.root.glob(".messages.pot.*.tmp")), [])
        write_template(destination, "new template")
        self.assertEqual(destination.read_text(), "new template")

    def test_hardlinked_input_cannot_be_the_output(self):
        destination = self.root / "messages.pot"
        try:
            destination.hardlink_to(self.source)
        except OSError as error:
            self.skipTest(f"hard links unavailable: {error}")
        before = self.source.read_bytes()
        with (
            contextlib.redirect_stderr(io.StringIO()),
            patch("extract_translations.extract") as run,
        ):
            self.assertEqual(
                main([str(self.source), "--output", str(destination)]), 2
            )
            run.assert_not_called()
        self.assertEqual(self.source.read_bytes(), before)

    def test_failed_extractor_is_not_success(self):
        failure = subprocess.CompletedProcess([], 1, "", "parse error")
        with patch(
            "extract_translations.subprocess.run", return_value=failure
        ):
            with self.assertRaisesRegex(ValueError, "parse error"):
                extract([self.source])

    def test_missing_tool_has_actionable_error(self):
        with patch(
            "extract_translations.subprocess.run",
            side_effect=FileNotFoundError("missing"),
        ):
            with self.assertRaisesRegex(ValueError, "cannot run GNU xgettext"):
                extract([self.source])

    def test_no_source_execution_or_directory_traversal(self):
        with self.assertRaisesRegex(ValueError, "existing Lua source"):
            extract([self.root])
        with self.assertRaisesRegex(ValueError, "at least one"):
            extract([])

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_context_plural_literals_and_no_execution(self):
        self.source.write_text(
            """
error("must never execute")
ccb.services.translate("Hello")
ccb.services.translate("Open", "verb")
ccb.services.translate_plural("apple", "apples", n)
ccb.services.translate_plural("pear", "pears", n, "fruit")
ccb.services.translate([[多行
文字]])
-- ccb.services.translate("comment is not a message")
ccb.services.translate(variable)
""",
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertIn('msgid "Hello"', output)
        self.assertIn('msgctxt "verb"\nmsgid "Open"', output)
        self.assertIn('msgid "apple"\nmsgid_plural "apples"', output)
        self.assertIn(
            'msgctxt "fruit"\nmsgid "pear"\nmsgid_plural "pears"', output
        )
        self.assertIn("多行", output)
        self.assertNotIn("comment is not a message", output)
        self.assertNotIn("must never execute", output)
        self.assertEqual(output, extract([self.source, self.source]))

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_static_content_markers_extract_context_and_plural_forms(self):
        self.source.write_text(
            """
local item = ccb.content.Item {
    name = ccb.content.plural_text("bottle", "bottles", "container"),
    description = ccb.content.text("A small bottle.", "item description")
}
local other_name = ccb.content.plural_text("fish", "fish")
local other_description = ccb.content.text("Fresh water.")
""",
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertIn(
            'msgctxt "container"\nmsgid "bottle"\nmsgid_plural "bottles"',
            output,
        )
        self.assertIn(
            'msgctxt "item description"\nmsgid "A small bottle."', output
        )
        self.assertIn('msgid "fish"\nmsgid_plural "fish"', output)
        self.assertIn('msgid "Fresh water."', output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_migrated_dialogue_markers_extract_only_direct_literal_fields(
        self,
    ):
        source = """ccb.dialogue.register_topic {
    id = "TALK_migrated_truefalsetext",
    dynamic_line = "Check the selected mission.",
    responses = {
        {
            text = "I killed him.",
            text_translation = {  },
            text_condition = function(context)
                local false_text_translation = { context = "callback only" }
                local text = "callback only"
                return context:get("selected") == true
            end,
            false_text = "I killed it.",
            false_text_translation = { context = "dialogue response" },
        },
        { text = "Unmarked plain response." },
        { text = dynamic_response, text_translation = {  } },
        {
            text = "Parent text without its own marker.",
            nested = { text_translation = {  } },
        },
    },
    dynamic_line_translation = { context = "dialogue line" },
}
"""
        self.source.write_text(source, encoding="utf-8")
        output = extract([self.source])

        self.assertIn('msgid "Check the selected mission."', output)
        self.assertIn('msgid "I killed him."', output)
        self.assertIn(
            'msgctxt "dialogue response"\nmsgid "I killed it."', output
        )
        self.assertIn('msgctxt "dialogue line"', output)
        self.assertNotIn("Unmarked plain response.", output)
        self.assertNotIn("callback only", output)
        self.assertNotIn("Parent text without its own marker.", output)
        self.assertNotIn("dynamic_response", output)
        true_text_line = (
            source.splitlines().index('            text = "I killed him.",') +
            1
        )
        self.assertIn(f"#: {self.source}:{true_text_line}", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_dialogue_marker_with_nonliteral_text_or_context_is_skipped(self):
        self.source.write_text(
            """
ccb.dialogue.register_topic {
    id = "TALK_nonliteral_dialogue",
    dynamic_line = computed_line,
    dynamic_line_translation = {  },
    responses = {
        {
            text = computed_response,
            text_translation = {  },
        },
        {
            text = "Computed context must not be catalogued.",
            text_translation = { context = active_context },
        },
        {
            text = "Concatenated response must not be catalogued." .. suffix,
            text_translation = {  },
        },
        {
            text = "Concatenated context must not be catalogued.",
            text_translation = { context = "computed" .. suffix },
        },
        {
            text = "Concatenated marker must not be catalogued.",
            text_translation = {  } .. marker_tail,
        },
    },
}
""",
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertEqual(output.count("msgid "), 1)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_explicit_translator_notes_are_retained(self):
        self.source.write_text(
            """
-- TRANSLATORS: This is a button action, not a door state.
ccb.services.translate("Open", "MyMod action")
-- This implementation comment is not a translator note.
ccb.content.text("A description.")
""",
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertIn(
            "TRANSLATORS: This is a button action, not a door state.", output
        )
        self.assertNotIn("This implementation comment", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_check_does_not_write_and_rejects_input_overwrite(self):
        destination = self.root / "messages.pot"
        args = [str(self.source), "--output", str(destination)]
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(main(args + ["--check"]), 1)
            self.assertFalse(destination.exists())
            self.assertEqual(main(args), 0)
            original = destination.read_bytes()
            self.assertEqual(main(args + ["--check"]), 0)
            self.source.write_text(
                'ccb.services.translate("changed")', encoding="utf-8"
            )
            self.assertEqual(main(args + ["--check"]), 1)
            self.assertEqual(destination.read_bytes(), original)
            source_bytes = self.source.read_bytes()
            self.assertEqual(
                main([str(self.source), "--output", str(self.source)]), 2
            )
            self.assertEqual(self.source.read_bytes(), source_bytes)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_short_aliases_extract_text_plural_and_format_flags(self):
        self.source.write_text(
            """
local ccb = require("ccb")
local content = ccb.content
local services = ccb.services
local w = content.text("Cloudy")
local wc = content.text("Sunny", "weather")
local p = content.plural_text("coin", "coins")
local s = string.format(services.translate("%d hit"), 1)
local sp = string.format(
    services.translate_plural("%d arrow", "%d arrows", 2, "ammo"), 2
)
""",
            encoding="utf-8",
        )
        output = extract([self.source])
        self.assertIn('msgid "Cloudy"', output)
        self.assertIn('msgctxt "weather"\nmsgid "Sunny"', output)
        self.assertIn('msgid "coin"\nmsgid_plural "coins"', output)
        self.assertIn('#, lua-format\nmsgid "%d hit"', output)
        self.assertIn(
            '#, lua-format\nmsgctxt "ammo"\n'
            'msgid "%d arrow"\nmsgid_plural "%d arrows"',
            output,
        )

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_static_defines_extract_bare_literals_and_skip_tags(self):
        data_file = self.root / "spells.data.lua"
        data_file.write_text(
            """
local ccb = require("ccb")
ccb.content.define_spell {
    id = "spirit_walk",
    name = "Spirit-Walking",
    description = "Turn into spirit.",
    message = "<u_val:spell_msg>",
}
ccb.content.define_spell {
    id = "hidden_spell",
    name = ccb.content.text_without_extraction("Hidden Debug"),
    description = ccb.content.text_without_extraction("Do not extract."),
}
ccb.content.define_item {
    id = "shotgun_primer",
    name = "shotgun primer",
    description = "A primer from a shotgun shell.",
}
ccb.content.define_martial_art {
    id = "style_aikido",
    name = "Aikido",
    description = "Japanese martial art.",
    initiate = { "You enter stance.", "%s enters stance." },
    static_buffs = {
        { id = "b1", name = "Aikido Stance", description = "Defense buff." },
    },
}
ccb.content.define_dialogue_topic {
    id = "TALK_TEST",
    actions = {
        actions.set_translated_string(
            { scope = "conversation", key = "req" },
            { "Must have level 8", "<trait_name:foo>" }
        ),
    },
}
ccb.content.define_widget {
    id = "bar",
    text = "████",
}
""",
            encoding="utf-8",
        )
        output = extract([data_file])
        self.assertIn('msgid "Spirit-Walking"', output)
        self.assertIn('msgid "Turn into spirit."', output)
        self.assertNotIn("Hidden Debug", output)
        self.assertNotIn("<u_val:spell_msg>", output)
        self.assertIn(
            'msgid "shotgun primer"\nmsgid_plural "shotgun primers"', output
        )
        self.assertIn('msgid "Aikido"', output)
        self.assertIn('msgid "You enter stance."', output)
        self.assertIn('msgid "Aikido Stance"', output)
        self.assertIn('msgid "Must have level 8"', output)
        self.assertNotIn("<trait_name:foo>", output)
        self.assertNotIn("████", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_native_paths_and_logic_helpers_extract_translations(self):
        dream_file = self.root / "dreams.lua"
        dream_file.write_text(
            'register_dreams { { category = "CAT", messages = '
            '{ "You dream of cats." } } }\n',
            encoding="utf-8",
        )
        stats_dir = self.root / "statistics"
        stats_dir.mkdir()
        stat_file = stats_dir / "combat.lua"
        stat_file.write_text(
            'return { { id = "k", description = "zombie killed", '
            'description_plural = "zombies killed" } }\n',
            encoding="utf-8",
        )
        eff_dir = self.root / "native_effects"
        eff_dir.mkdir()
        eff_file = eff_dir / "fire.lua"
        eff_file.write_text(
            'return { { id = "onfire", '
            'apply_memorial_log = "Caught on fire." } }\n',
            encoding="utf-8",
        )
        logic_dir = self.root / "logic"
        logic_dir.mkdir()
        logic_file = logic_dir / "power.lua"
        logic_file.write_text(
            """
helpers.msg("Power activated.", "good", actor)
core.notice("A shadow stirs.", actor)
H.tr("Alarm triggered")
local s = { label = "Purge Asthma", fail = "No asthma.", id_debug = "SKIP" }
""",
            encoding="utf-8",
        )
        output = extract([dream_file, stat_file, eff_file, logic_file])
        self.assertIn('msgid "You dream of cats."', output)
        self.assertIn(
            'msgid "zombie killed"\nmsgid_plural "zombies killed"', output
        )
        self.assertIn(
            'msgctxt "memorial_male"\nmsgid "Caught on fire."', output
        )
        self.assertIn(
            'msgctxt "memorial_female"\nmsgid "Caught on fire."', output
        )
        self.assertIn('msgid "Power activated."', output)
        self.assertIn('msgid "A shadow stirs."', output)
        self.assertIn('msgid "Alarm triggered"', output)
        self.assertIn('msgid "Purge Asthma"', output)
        self.assertIn('msgid "No asthma."', output)
        self.assertNotIn("SKIP", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_filtered_calls_skip_tags_and_support_content_alias(self):
        data_file = self.root / "short.data.lua"
        data_file.write_text(
            """
local content = require("ccb").content
content.define_martial_art {
    id = "style_test",
    name = "Fighting Style",
    description = "Fight well.",
}
content.define_monster {
    id = "mon_test",
    name = "test beast",
    special_attacks = {
        {
            casting_message = "The %s leaps!",
            avatar_hit = "%1$s hits your %2$s!",
        },
    },
}
content.define_item {
    id = "necklace",
    conditional_names = {
        { kind = "COMPONENT_ID", key = "c", name = "shell necklace" },
    },
}
content.define_mapgen {
    sign_placements = { { x = 1, y = 2, text = "Keep Out" } },
}
helpers.msg("<global_val:x>", "neutral", actor)
core.notice("[<context_val:id>]", actor)
helpers.msg("  <npc_name>", "neutral", actor)
say(actor, "You hunt for cans.")
""",
            encoding="utf-8",
        )
        output = extract([data_file])
        self.assertIn('msgid "Fighting Style"', output)
        self.assertIn('msgid "The %s leaps!"', output)
        self.assertIn('msgid "%1$s hits your %2$s!"', output)
        self.assertIn(
            'msgid "shell necklace"\nmsgid_plural "shell necklaces"', output
        )
        self.assertIn('msgid "Keep Out"', output)
        self.assertIn('msgid "You hunt for cans."', output)
        self.assertNotIn("<global_val:x>", output)
        self.assertNotIn("<context_val:id>", output)
        self.assertNotIn("<npc_name>", output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_nested_inheritance_mapgen_overmap_and_logic_fields(self):
        data_file = self.root / "extra.data.lua"
        data_file.write_text(
            """
ccb.content.define_monster {
    id = "mon_boss",
    inheritance = {
        add = {
            attacks = {
                { avatar_hit = "Boss hits your %2$s!" },
            },
        },
    },
}
ccb.content.define_item {
    id = "sword",
    tick_actions = {
        {
            noise_message = "The blade hums.",
            charges_extinguish_message = "The Light Fades.",
        },
    },
}
ccb.content.define_mapgen {
    object = {
        computer_glyphs = {
            ["!"] = {
                name = "Lab PC",
                access_denied = "Credentials Unrecognized.",
            },
        },
        graffiti_placements = {
            { x = 1, y = 2, text = "Cargo Bay 01" },
        },
    },
}
ccb.content.define_overmap_special {
    id = "om_forge",
    overmaps = {
        { point = { 0, 0, 0 }, camp_name = "Forge of Wonders" },
    },
}
""",
            encoding="utf-8",
        )
        logic_file = self.root / "logic" / "extra.lua"
        logic_file.parent.mkdir(parents=True)
        logic_file.write_text(
            """
local specs = {
    { msg_not_cloudy = "Rain begins to fall.", spiritual_msg = "Ethereal." },
    { notice = "A wave approaches." },
}
H.emit_sound(pos, 15, "movement", "*ENGINE IDLES*", false)
helpers.expand_text("Your mind steadies.", actor)
""",
            encoding="utf-8",
        )
        dlg_file = self.root / "dialogue" / "handlers.lua"
        dlg_file.parent.mkdir(parents=True)
        dlg_file.write_text(
            '{ id = "d1", msg = "Attack repelled!" }\n',
            encoding="utf-8",
        )
        output = extract([data_file, logic_file, dlg_file])
        for expected in (
            'msgid "Boss hits your %2$s!"',
            'msgid "The blade hums."',
            'msgid "The Light Fades."',
            'msgid "Lab PC"',
            'msgid "Credentials Unrecognized."',
            'msgid "Cargo Bay 01"',
            'msgid "Forge of Wonders"',
            'msgid "Rain begins to fall."',
            'msgid "Ethereal."',
            'msgid "A wave approaches."',
            'msgid "*ENGINE IDLES*"',
            'msgid "Your mind steadies."',
            'msgid "Attack repelled!"',
        ):
            self.assertIn(expected, output)

    @unittest.skipUnless(
        shutil.which("xgettext"), "GNU xgettext is not installed"
    )
    def test_recipe_categories_and_named_colors_extract_unprefixed_and_ctx(
        self,
    ):
        cat_file = self.root / "recipe_categories.lua"
        cat_file.write_text(
            """
register_entries {
    {
        id = "CC_*",
        calls = {
            { "subcategory", "CSC_*_FAVORITE" },
            { "subcategory", "CSC_*_NESTED" },
        },
    },
    {
        id = "CC_WEAPON",
        calls = {
            { "subcategory", "CSC_ALL" },
            { "subcategory", "CSC_WEAPON_BASHING" },
        },
    },
    {
        id = "CC_ANIMALS",
        calls = {
            { "subcategory", "CSC_ANIMALS_BOVINE ARMOR" },
        },
    },
    { id = "CC_NONCRAFT" },
}
""",
            encoding="utf-8",
        )
        ext_cat = self.root / "recipes_categories.data.lua"
        ext_cat.write_text(
            """
local ccb = require("ccb")
local content = ccb.content
ccb.content.define_recipe_category {
    id = "CC_ELECTRONIC",
    copy_from = "CC_ELECTRONIC",
    extend_subcategories = { "CSC_ELECTRONIC_CBMS" },
    delete_subcategories = { "CSC_ELECTRONIC_OBSOLETE" },
}
local warp = content.RecipeCategory { id = "CC_WARP" }
warp:subcategory("CSC_WARP_GEAR")
""",
            encoding="utf-8",
        )
        colors_file = self.root / "named_colors.lua"
        colors_file.write_text(
            """
local NAMED_COLORS = {
    { "Cataclysm Red", 98, 38, 37, 255 },
}
ccb.content.NamedColor { name = "Signal yellow", red = 1, green = 2, blue = 3 }
""",
            encoding="utf-8",
        )
        output = extract([cat_file, ext_cat, colors_file])
        for expected in (
            'msgid "WEAPON"',
            'msgid "ALL"',
            'msgid "BASHING"',
            'msgid "FAVORITE"',
            'msgid "NESTED"',
            'msgid "ANIMALS"',
            'msgid "BOVINE ARMOR"',
            'msgid "ELECTRONIC"',
            'msgid "CBMS"',
            'msgid "WARP"',
            'msgid "GEAR"',
            'msgctxt "named_color"\nmsgid "Cataclysm Red"',
            'msgctxt "named_color"\nmsgid "Signal yellow"',
        ):
            self.assertIn(expected, output)
        self.assertNotIn("NONCRAFT", output)
        self.assertNotIn("OBSOLETE", output)
        self.assertNotIn("CC_WEAPON", output)


if __name__ == "__main__":
    unittest.main()
