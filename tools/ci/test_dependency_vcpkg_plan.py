import pathlib
import unittest
from unittest import mock

import dependency_vcpkg_plan
import yaml


class VcpkgPlanTest(unittest.TestCase):
    def test_parse_host_target_features_and_overlay(self):
        packages = dependency_vcpkg_plan.parse_plan(
            "Detecting compiler\nThe following packages will be built and installed:\n"
            "    curl[core,http2,ssl]:x64-linux@8.23.0 -- /path/to/port\n"
            "  * vcpkg-cmake:x64-linux@2025-08-07#1\n"
            "Additional packages (*) will be modified to complete this operation.\n"
        )
        self.assertEqual(packages[0]["features"], ["core", "http2", "ssl"])
        self.assertEqual(packages[1]["version"], "2025-08-07#1")

    def test_rejects_unrecognized_incomplete_or_duplicate_plan(self):
        for text in ("", "The following packages will be built and installed:\n",
                     "The following packages will be built and installed:\n    unknown output\n",
                     "The following packages will be built and installed:\n"
                     "    a:x64-linux@1\n    a:x64-linux@1\n"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                dependency_vcpkg_plan.parse_plan(text)

    @mock.patch("dependency_vcpkg_plan.dependency_inventory.installed_inventory")
    def test_compares_both_host_and_target_and_versions(self, inventory):
        plan = [{"triplet": "arm64-ios-lux", "name": "a", "version": "1"},
                {"triplet": "arm64-osx", "name": "tool", "version": "2#1"}]
        inventory.return_value = list(plan)
        dependency_vcpkg_plan.verify_installed(plan, pathlib.Path("installed"))
        inventory.return_value = plan[:1]
        with self.assertRaises(ValueError):
            dependency_vcpkg_plan.verify_installed(plan, pathlib.Path("installed"))
        inventory.return_value = [plan[0], dict(plan[1], version="2")]
        with self.assertRaises(ValueError):
            dependency_vcpkg_plan.verify_installed(plan, pathlib.Path("installed"))

    def test_workflow_scans_installed_closures_off_pull_requests(self):
        path = pathlib.Path(__file__).resolve().parents[2] / ".github/workflows/dependency-scan.yml"
        workflow = yaml.load(path.read_text(encoding="utf-8"), Loader=yaml.BaseLoader)
        self.assertNotIn("pull_request", workflow["on"])
        job = workflow["jobs"]["cross-triplet"]
        rows = {row["triplet"]: row for row in job["strategy"]["matrix"]["include"]}
        self.assertEqual(rows["x64-linux"]["features"], "desktop tests")
        self.assertEqual(rows["wasm32-emscripten"]["features"], "tests")
        self.assertEqual(rows["wasm32-emscripten-threaded"]["features"], "tests")
        self.assertEqual(rows["arm64-ios-lux"]["host"], "arm64-osx")
        names = {step.get("name"): step for step in job["steps"]}
        self.assertIn("dependency_native_scan.py", names["Verify installed upstream provenance"]["run"])
        self.assertIn("dependency_scan.py", names["Scan resolved upstream commits"]["run"])
        self.assertEqual(names["Upload plan, inventory, provenance and findings"]["if"], "always()")


if __name__ == "__main__":
    unittest.main()
