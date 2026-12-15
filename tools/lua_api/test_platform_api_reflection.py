#!/usr/bin/env python3
"""Regression tests for method-level LuaLS/C++ reflection parity."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

try:
    from .check_platform_coverage import check as check_coverage
    from .generate_platform_contract import (
        DEFAULT_DECLARATIONS,
        build_contract,
    )
    from .generate_platform_coverage import (
        build_coverage,
        serialize_coverage,
    )
    from .generate_platform_native_inventory import build_native_inventory
    from .platform_api_reflection import (
        REPOSITORY_ROOT,
        audit_method_parity,
    )
except ImportError:
    from check_platform_coverage import (  # type: ignore
        check as check_coverage,
    )
    from generate_platform_contract import (  # type: ignore
        DEFAULT_DECLARATIONS,
        build_contract,
    )
    from generate_platform_coverage import (  # type: ignore
        build_coverage,
        serialize_coverage,
    )
    from generate_platform_native_inventory import (  # type: ignore
        build_native_inventory,
    )
    from platform_api_reflection import (  # type: ignore
        REPOSITORY_ROOT,
        audit_method_parity,
    )


class PlatformApiReflectionTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.live_inventory = build_native_inventory()
        cls.declarations_text = DEFAULT_DECLARATIONS.read_text(
            encoding="utf-8"
        )

    def test_real_repo_achieves_100_percent_method_parity(self) -> None:
        parity = audit_method_parity(
            DEFAULT_DECLARATIONS,
            self.live_inventory,
            repo_root=REPOSITORY_ROOT,
        )
        self.assertTrue(parity["synchronized"], parity)
        self.assertEqual(parity["missing_table_functions"], [])
        self.assertEqual(parity["ghost_table_functions"], [])
        self.assertEqual(parity["missing_usertype_members"], [])
        self.assertEqual(parity["ghost_usertype_members"], [])
        self.assertEqual(parity["unmapped_native_registrations"], [])
        self.assertGreaterEqual(parity["native_table_function_count"], 1390)
        self.assertEqual(
            parity["native_table_function_count"],
            parity["declared_table_function_count"],
        )
        self.assertGreaterEqual(parity["native_usertype_member_count"], 1170)
        self.assertEqual(
            parity["native_usertype_member_count"],
            parity["declared_usertype_member_count"],
        )

    def test_missing_service_function_is_detected(self) -> None:
        target = (
            "function CcbSpawnsApi.monster_configured"
            "(monster_type, position, options) end"
        )
        self.assertIn(target, self.declarations_text)
        mutated = self.declarations_text.replace(target, "", 1)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / DEFAULT_DECLARATIONS.name
            path.write_text(mutated, encoding="utf-8")
            parity = audit_method_parity(
                path, self.live_inventory, repo_root=REPOSITORY_ROOT
            )
            self.assertFalse(parity["synchronized"])
            self.assertIn(
                "ccb.services.spawns.monster_configured",
                parity["missing_table_functions"],
            )

    def test_ghost_service_function_is_detected(self) -> None:
        anchor = "local CcbSpawnsApi = {}\n"
        self.assertIn(anchor, self.declarations_text)
        mutated = self.declarations_text.replace(
            anchor,
            anchor + "function CcbSpawnsApi.nonexistent_ghost() end\n",
            1,
        )
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / DEFAULT_DECLARATIONS.name
            path.write_text(mutated, encoding="utf-8")
            parity = audit_method_parity(
                path, self.live_inventory, repo_root=REPOSITORY_ROOT
            )
            self.assertFalse(parity["synchronized"])
            self.assertIn(
                "ccb.services.spawns.nonexistent_ghost",
                parity["ghost_table_functions"],
            )

    def test_usertype_member_drift_is_detected(self) -> None:
        missing_anchor = (
            "---@field personal boolean "
            "Whether the zone is a personal avatar-relative zone.\n"
        )
        ghost_anchor = "---@field y integer\n"
        self.assertIn(missing_anchor, self.declarations_text)
        self.assertIn(ghost_anchor, self.declarations_text)
        mutated = self.declarations_text.replace(missing_anchor, "", 1)
        mutated = mutated.replace(
            ghost_anchor,
            ghost_anchor + "---@field xy fun(self: PointCoord): PointCoord\n",
            1,
        )
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / DEFAULT_DECLARATIONS.name
            path.write_text(mutated, encoding="utf-8")
            parity = audit_method_parity(
                path, self.live_inventory, repo_root=REPOSITORY_ROOT
            )
            self.assertFalse(parity["synchronized"])
            self.assertIn(
                "ZoneToken.personal", parity["missing_usertype_members"]
            )
            self.assertIn(
                "PointCoord.xy", parity["ghost_usertype_members"]
            )

    def test_end_to_end_coverage_generation_and_check(self) -> None:
        contract = build_contract(
            native_inventory=self.live_inventory,
        )
        coverage = build_coverage(
            contract=contract,
            native_inventory=self.live_inventory,
            declarations_path=DEFAULT_DECLARATIONS,
        )
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            inv_path = tmp / "inventory.json"
            contract_path = tmp / "contract.json"
            cov_path = tmp / "coverage.json"
            inv_path.write_text(
                json.dumps(self.live_inventory), encoding="utf-8"
            )
            contract_path.write_text(
                json.dumps(contract), encoding="utf-8"
            )
            cov_path.write_text(
                serialize_coverage(coverage), encoding="utf-8"
            )
            summary = check_coverage(
                path=cov_path,
                native_inventory=inv_path,
                contract=contract_path,
                declarations=DEFAULT_DECLARATIONS,
            )
            self.assertGreaterEqual(summary["native_table_functions"], 1390)
            self.assertGreaterEqual(summary["native_usertype_members"], 1170)


if __name__ == "__main__":
    unittest.main()
