import datetime
import json
import pathlib
import sys
import tempfile
import unittest
from unittest import mock

import dependency_scan


class DependencyScanTest(unittest.TestCase):
    def setUp(self):
        self.path = pathlib.Path("tools/design/package-lock.json").resolve()
        self.package = {
            "package": {
                "name": "example", "version": "1.0", "ecosystem": "npm",
                "purl": "pkg:npm/example@1.0"
            },
            "vulnerabilities": [{"id": "GHSA-example"}],
            "groups": [{"ids": ["GHSA-example"], "max_severity": "7.0"}]
        }
        self.report = {"results": [{
            "source": {"path": str(self.path)}, "packages": [self.package]
        }]}

    def test_severity_and_missing_score(self):
        _, blocked, _ = dependency_scan.assess(self.report, [self.path], set())
        self.assertEqual(len(blocked), 1)
        self.package["groups"][0]["max_severity"] = "6.9"
        self.assertFalse(dependency_scan.assess(self.report, [self.path], set())[1])
        self.package["vulnerabilities"][0]["database_specific"] = {"severity": "HIGH"}
        self.assertTrue(dependency_scan.assess(self.report, [self.path], set())[1])
        del self.package["vulnerabilities"][0]["database_specific"]
        for value in ("NaN", "11", None):
            self.package["groups"][0]["max_severity"] = value
            self.assertTrue(dependency_scan.assess(self.report, [self.path], set())[1])
        self.package["groups"] = []
        self.assertTrue(dependency_scan.assess(self.report, [self.path], set())[1])

    def test_exemption_is_exact_package_version_and_advisory(self):
        key = ("npm", "example", "1.0", "GHSA-example")
        self.assertFalse(dependency_scan.assess(self.report, [self.path], {key})[1])
        self.package["package"]["version"] = "1.1"
        self.assertTrue(dependency_scan.assess(self.report, [self.path], {key})[1])

    def test_missing_input_and_malformed_result_fail(self):
        with self.assertRaises(dependency_scan.ScanError):
            dependency_scan.assess(self.report, [self.path, pathlib.Path("missing")], set())
        del self.package["package"]["purl"]
        with self.assertRaises(dependency_scan.ScanError):
            dependency_scan.assess(self.report, [self.path], set())

    def test_git_commit_findings_and_invalid_commits(self):
        self.package["package"] = {
            "name": "github.com/example/action", "version": "", "ecosystem": "GIT",
            "commit": "a" * 40
        }
        _, blocked, components = dependency_scan.assess(self.report, [self.path], set())
        self.assertTrue(blocked)
        self.assertEqual(components[0]["purl"], "pkg:github/example/action@" + "a" * 40)
        self.package["package"]["commit"] = "main"
        with self.assertRaises(dependency_scan.ScanError):
            dependency_scan.assess(self.report, [self.path], set())
        self.package["package"]["name"] = "gitlab.freedesktop.org/freetype/freetype"
        self.package["package"]["commit"] = "b" * 40
        _, blocked, components = dependency_scan.assess(self.report, [self.path], set())
        self.assertTrue(blocked)
        self.assertEqual(components[0]["purl"],
                         "pkg:generic/gitlab.freedesktop.org/freetype/freetype@" + "b" * 40)

    def test_custom_scan_rejects_missing_package(self):
        with tempfile.TemporaryDirectory(dir=".") as directory:
            output = pathlib.Path(directory)
            input_path = output / "osv-scanner.json"
            input_path.write_text(json.dumps({"results": [{"packages": [
                {"package": {"name": "missing", "version": "1.0", "ecosystem": "npm"}}
            ]}]}), encoding="utf-8")
            self.report["results"][0]["source"]["path"] = str(input_path.resolve())
            (output / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
            with mock.patch("dependency_scan.subprocess.run", return_value=mock.Mock(returncode=1)):
                with self.assertRaises(dependency_scan.ScanError):
                    dependency_scan.scan("scanner", [input_path], set(), output, custom=True)

    def test_native_scan_does_not_apply_cross_triplet_git_exemptions(self):
        git = ("GIT", "github.com/example/project", "a" * 40, "CVE-1")
        npm = ("npm", "example", "1.0", "GHSA-1")
        with tempfile.TemporaryDirectory(dir=".") as directory, \
                mock.patch.object(sys, "argv", ["dependency_scan.py", "--scanner", "scanner",
                           "--output", directory, "--exemptions", "exemptions.json",
                           "--no-git-exemptions", "--custom", "source.json"]), \
                mock.patch.object(dependency_scan, "load_exemptions", return_value={git, npm}), \
                mock.patch.object(dependency_scan, "scan", return_value=False) as scan:
            self.assertEqual(dependency_scan.main(), 0)
            self.assertEqual(scan.call_args.args[2], {npm})

    def test_exemptions_require_reason_and_unexpired_date(self):
        with tempfile.TemporaryDirectory(dir=".") as directory:
            path = pathlib.Path(directory) / "exemptions.json"
            entry = {
                "ecosystem": "npm", "name": "example", "version": "1.0",
                "id": "GHSA-example", "reason": "The vulnerable feature is not used",
                "expires": "2027-01-01"
            }
            path.write_text(json.dumps([entry]), encoding="utf-8")
            self.assertEqual(len(dependency_scan.load_exemptions(path, datetime.date(2026, 12, 1))), 1)
            with self.assertRaises(dependency_scan.ScanError):
                dependency_scan.load_exemptions(path, datetime.date(2027, 1, 2))
            entry["reason"] = "accepted"
            path.write_text(json.dumps([entry]), encoding="utf-8")
            with self.assertRaises(dependency_scan.ScanError):
                dependency_scan.load_exemptions(path, datetime.date(2026, 12, 1))

    def test_scanner_errors_are_not_ignored(self):
        with tempfile.TemporaryDirectory(dir=".") as directory:
            output = pathlib.Path(directory)
            (output / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
            for code in (2, 127, 128):
                with mock.patch("dependency_scan.subprocess.run", return_value=mock.Mock(returncode=code)):
                    with self.assertRaises(dependency_scan.ScanError):
                        dependency_scan.scan("scanner", [self.path], set(), output)
            with mock.patch("dependency_scan.subprocess.run", return_value=mock.Mock(returncode=0)):
                with self.assertRaises(dependency_scan.ScanError):
                    dependency_scan.scan("scanner", [self.path], set(), output)
            self.package["groups"][0]["max_severity"] = "6.0"
            (output / "results.json").write_text(json.dumps(self.report), encoding="utf-8")
            with mock.patch("dependency_scan.subprocess.run", return_value=mock.Mock(returncode=1)):
                self.assertFalse(dependency_scan.scan("scanner", [self.path], set(), output))
            sbom = json.loads((output / "lockfiles.cdx.json").read_text(encoding="utf-8"))
            self.assertEqual(sbom["components"][0]["purl"], "pkg:npm/example@1.0")


if __name__ == "__main__":
    unittest.main()
