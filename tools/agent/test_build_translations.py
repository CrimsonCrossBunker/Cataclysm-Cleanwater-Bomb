from __future__ import annotations

import unittest
from pathlib import Path
import yaml


ROOT = Path(__file__).resolve().parents[2]
WORKFLOW = ROOT / ".github/workflows/build-translations.yml"


class BuildTranslationsWorkflowTest(unittest.TestCase):
    def setUp(self) -> None:
        self.text = WORKFLOW.read_text(encoding="utf-8")
        self.data = yaml.safe_load(self.text)

    def test_workflow_requires_no_secrets_and_is_read_only(self) -> None:
        on_block = self.data.get("on", self.data.get(True, {}))
        call_cfg = on_block.get("workflow_call") or {}
        self.assertNotIn("secrets", call_cfg)
        self.assertNotIn("TX_TOKEN", self.text)
        self.assertNotIn("CROWDIN_PERSONAL_TOKEN", self.text)
        job = self.data["jobs"]["build-translations"]
        self.assertEqual(job["permissions"], {"contents": "read"})

    def test_checks_out_modular_translations_and_runs_pipeline(self) -> None:
        job = self.data["jobs"]["build-translations"]
        steps = job["steps"]
        ccb_step = next(
            s for s in steps if s.get("name") == "Checkout CCB-Translations"
        )
        self.assertEqual(
            ccb_step["with"]["repository"],
            "CrimsonCrossBunker/CCB-Translations",
        )
        self.assertEqual(ccb_step["with"]["ref"], "main")
        self.assertEqual(ccb_step["with"]["path"], "ccb-translations")
        self.assertFalse(ccb_step["with"]["persist-credentials"])

        runs = "\n".join(s.get("run", "") for s in steps)
        self.assertIn("lang/split_pot.py merge ccb-translations", runs)
        self.assertIn("./lang/discard_invalid_po.sh", runs)
        self.assertIn("./lang/update_stats.sh", runs)
        self.assertIn("./lang/compile_mo.sh all", runs)


if __name__ == "__main__":
    unittest.main()
