#!/usr/bin/env python3
"""Unit tests for custom instance-set resolution, time caps, and guards in scripts/fitness.py."""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fitness  # noqa: E402


class TestInstanceResolution(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.bks = fitness.load_bks()

    def test_level_defaults_unchanged(self) -> None:
        self.assertEqual(fitness.resolve_instances("H", None, bks=self.bks)[1], fitness.SCREENING)
        self.assertEqual(fitness.resolve_instances("S", "", bks=self.bks)[1], fitness.SCREENING)
        self.assertEqual(fitness.resolve_instances("ref", None, bks=self.bks)[1], fitness.SCREENING)
        self.assertEqual(fitness.resolve_instances("L", None, bks=self.bks)[1], fitness.LARGE)
        self.assertEqual(fitness.resolve_instances("X", None, bks=self.bks)[1], fitness.HOLDOUT)
        self.assertEqual(fitness.resolve_instances("XL", None, bks=self.bks)[1], fitness.HOLDOUT_LARGE)
        self.assertEqual(len(fitness.HOLDOUT_LARGE), 12)
        for s, n, _ in fitness.HOLDOUT_LARGE:
            self.assertIn((s, n), fitness.HOLDOUT_KEYS)
            self.assertTrue(fitness.instance_path(s, n).is_file())
            self.assertIn((s, n), self.bks)

    def test_presets_valid_and_holdout_guarded(self) -> None:
        label, items = fitness.resolve_instances("L", "sota-gap", bks=self.bks)
        self.assertEqual(label, "sota-gap")
        self.assertEqual(len(items), 12)
        for s, n, _ in items:
            self.assertNotIn((s, n), fitness.HOLDOUT_KEYS)

        label_l, items_l = fitness.resolve_instances("H", "large", bks=self.bks)
        self.assertEqual(label_l, "large")
        self.assertEqual(items_l, fitness.LARGE)

        with self.assertRaisesRegex(ValueError, "Holdout instance"):
            fitness.resolve_instances("L", "holdout", allow_holdout=False, bks=self.bks)
        with self.assertRaisesRegex(ValueError, "Holdout instance"):
            fitness.resolve_instances("L", "holdout-large", allow_holdout=False, bks=self.bks)

        label_h, items_h = fitness.resolve_instances("L", "holdout", allow_holdout=True, bks=self.bks)
        self.assertEqual(label_h, "holdout")
        self.assertEqual(items_h, fitness.HOLDOUT)
        label_hl, items_hl = fitness.resolve_instances("L", "holdout-large", allow_holdout=True, bks=self.bks)
        self.assertEqual(label_hl, "holdout-large")
        self.assertEqual(items_hl, fitness.HOLDOUT_LARGE)

    def test_comma_list_and_at_file(self) -> None:
        spec = "Set5/100-10-2, Set4b/Instance50-27 , Set7/2e-100-10-3c"
        label, items = fitness.resolve_instances("L", spec, bks=self.bks)
        self.assertEqual([f"{s}/{n}" for s, n, _ in items], [
            "Set5/100-10-2", "Set4b/Instance50-27", "Set7/2e-100-10-3c"
        ])
        self.assertEqual(label, spec)

        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "custom.txt"
            p.write_text(
                "# benchmark subset\n\n"
                "Set5/100-10-2   # high headroom\n"
                "Set6a/C-n76-6\n"
            )
            f_label, f_items = fitness.resolve_instances("L", f"@{p}", bks=self.bks)
            self.assertEqual(f_label, f"@{p}")
            self.assertEqual([f"{s}/{n}" for s, n, _ in f_items], ["Set5/100-10-2", "Set6a/C-n76-6"])

    def test_validation_rejects_bad_inputs(self) -> None:
        with self.assertRaisesRegex(ValueError, "Excluded instance set"):
            fitness.resolve_instances("L", "Set6b/A-n51-4", bks=self.bks)
        with self.assertRaisesRegex(ValueError, "Holdout instance"):
            fitness.resolve_instances("L", "Set7/2e-300-10-1a", bks=self.bks)
        with self.assertRaisesRegex(ValueError, "Duplicate instance"):
            fitness.resolve_instances("L", "Set5/100-10-2,Set5/100-10-2", bks=self.bks)
        with self.assertRaisesRegex(ValueError, "Instance file not found"):
            fitness.resolve_instances("L", "Set5/does-not-exist", bks=self.bks)
        with self.assertRaisesRegex(ValueError, "Invalid instance entry"):
            fitness.resolve_instances("L", "no-slash-here", bks=self.bks)
        with self.assertRaisesRegex(ValueError, "not found"):
            fitness.resolve_instances("L", "@/nonexistent/path/list.txt", bks=self.bks)


class TestTimeCapsAndEvaluate(unittest.TestCase):
    def test_per_size_time_caps_level_l(self) -> None:
        prof_l = fitness.PROFILES["L"]
        # Default (custom_instances=False): unchanged 150s
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set4b", 50, False), ["-t", "150"])
        # Custom (custom_instances=True): 60s for non-large or <=75c, 150s for >=100c
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set4b", 50, True), ["-t", "60"])
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set6a", 75, True), ["-t", "60"])
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set6a", 100, True), ["-t", "150"])
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set5", 100, True), ["-t", "150"])
        self.assertEqual(fitness._resolve_base_flags(prof_l, "Set7", 300, True), ["-t", "150"])

    def test_evaluate_records_instances_and_guards_baseline(self) -> None:
        def fake_eval(binary, sol_set, name, weight, seed, base_flags,
                      variant_args, timeout_s, budget_ms, tmp_dir):
            return fitness.InstanceResult(
                sol_set, name, weight, seed, 100.0, 100.0, 100.0,
                0.0, 0.0, 0.0, False, None, "Optimal", 10, 100, 1, 10, 50, 10.0,
            )

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            # Baseline from a different instance set
            base_file = tmp_path / "base.json"
            base_file.write_text(json.dumps({
                "run_id": "base",
                "level": "L",
                "score": 0.5,
                "instances": ["Set5/200-10-1"],
                "results_raw": [],
                "per_instance": [{"set": "Set5", "name": "200-10-1"}],
            }))
            with mock.patch.object(fitness, "evaluate_instance", side_effect=fake_eval):
                report = fitness.evaluate(
                    binary=Path("/bin/true"),
                    level="L",
                    variant_args=[],
                    seeds=[1, 2],
                    workers=2,
                    out_dir=tmp_path,
                    run_id="test_custom",
                    baseline_path=base_file,
                    race=True,
                    instances_spec="Set4b/Instance50-27,Set5/100-10-2",
                )
            self.assertEqual(report["instances_spec"], "Set4b/Instance50-27,Set5/100-10-2")
            self.assertEqual(report["instances"], ["Set4b/Instance50-27", "Set5/100-10-2"])
            self.assertIsNone(report["paired_vs_baseline"])
            self.assertFalse(report["early_stopped"])
            self.assertEqual(report["evaluated_jobs"], 4)

    def test_search_statistics_are_copied_when_present(self) -> None:
        def extract(data: dict) -> fitness.InstanceResult:
            return fitness.extract_instance_result(
                "Set5", "200-10-1", 1.0, 1, 100.0, True, None, data, 10.0, 1000
            )

        solution = {"algo": "ILS", "time": 5, "solution": {"cost": 101.0}}
        statistics = {"time": {"se_descent": 3.0}}
        incumbents = [{"time": 900, "cost": 101.0, "improved_cost": 100.5}]
        result = extract({
            "solutions": [solution],
            "search_statistics": statistics,
            "sp_result": {"incumbents": incumbents},
        })
        self.assertEqual(result.search_statistics, statistics)
        self.assertEqual(result.sp_incumbents, incumbents)

        # Output of a binary without statistics
        result = extract({"solutions": [solution]})
        self.assertIsNone(result.search_statistics)
        self.assertIsNone(result.sp_incumbents)

    def test_cli_help_and_holdout_error(self) -> None:
        script = Path(__file__).resolve().parent / "fitness.py"
        help_out = subprocess.run(
            [sys.executable, str(script), "--help"],
            capture_output=True, text=True, check=True,
        )
        self.assertIn("--instances", help_out.stdout)
        self.assertIn("--allow-holdout", help_out.stdout)

        bad = subprocess.run(
            [sys.executable, str(script), "--level", "L", "--instances", "Set7/2e-300-10-1a"],
            capture_output=True, text=True,
        )
        self.assertNotEqual(bad.returncode, 0)
        self.assertIn("Holdout instance", bad.stderr)


if __name__ == "__main__":
    unittest.main()
