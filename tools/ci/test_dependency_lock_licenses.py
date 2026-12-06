import json
import pathlib
import tempfile
import unittest

import dependency_lock_licenses as licenses


class DependencyLockLicensesTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(dir=".")
        self.addCleanup(self.directory.cleanup)
        self.root = pathlib.Path(self.directory.name)

    def write(self, name, content):
        path = self.root / name
        path.write_text(content, encoding="utf-8")
        return path

    def test_reads_npm_lock_versions_sources_and_license_fallback(self):
        path = self.write("package-lock.json", json.dumps({
            "lockfileVersion": 3,
            "packages": {
                "": {"name": "fixture", "license": "Apache-2.0"},
                "node_modules/example": {
                    "version": "1.2.3",
                    "resolved": "https://registry.npmjs.org/example/-/example-1.2.3.tgz",
                    "integrity": "sha512-exact",
                    "license": "MIT",
                },
                "node_modules/@scope/nested": {
                    "version": "4.5.6",
                    "resolved": "https://registry.npmjs.org/@scope/nested/-/nested-4.5.6.tgz",
                    "integrity": "sha512-scope",
                },
            },
        }))

        packages = licenses.npm_lock_packages(path)

        self.assertEqual(len(packages), 2)
        example = packages[("npm", "example", "1.2.3")]
        self.assertEqual(example["lock_entries"][0]["source"],
                         "https://registry.npmjs.org/example/-/example-1.2.3.tgz")
        self.assertEqual(example["lock_licenses"], ["MIT"])
        self.assertEqual(packages[("npm", "@scope/nested", "4.5.6")]["purl"],
                         "pkg:npm/%40scope/nested@4.5.6")

    def test_reads_all_pnpm_documents_and_peer_qualified_keys(self):
        path = self.write(
            "pnpm-lock.yaml",
            "---\n"
            "lockfileVersion: '9.0'\n"
            "packages:\n"
            "  pnpm@12.16.1:\n"
            "    resolution: {integrity: sha512-manager}\n"
            "---\n"
            "lockfileVersion: '9.0'\n"
            "packages:\n"
            "  '@scope/pkg@2.0.0(peer@3.0.0)':\n"
            "    resolution: {integrity: sha512-scope}\n"
            "  pkg@1.0.0:\n"
            "    resolution: {tarball: https://registry.npmjs.org/pkg.tgz, integrity: sha512-pkg}\n"
            "snapshots: {}\n",
        )

        packages = licenses.pnpm_lock_packages(path)

        self.assertEqual(set(packages), {
            ("npm", "pnpm", "12.16.1"),
            ("npm", "@scope/pkg", "2.0.0"),
            ("npm", "pkg", "1.0.0"),
        })
        self.assertEqual(packages[("npm", "@scope/pkg", "2.0.0")]["lock_entries"][0]["integrity"],
                         "sha512-scope")

    def test_rejects_non_exact_python_requirements(self):
        path = self.write("requirements.txt", "PyYAML>=6.0\n")
        with self.assertRaises(licenses.InventoryError):
            licenses.requirements_packages(path)

    def test_fetches_exact_registry_metadata_and_keeps_distribution_sources(self):
        npm = {
            "name": "example",
            "version": "1.2.3",
            "license": "MIT",
            "dist": {
                "tarball": "https://registry.npmjs.org/example/-/example-1.2.3.tgz",
                "integrity": "sha512-exact",
            },
            "repository": {"type": "git", "url": "https://github.com/example/example"},
        }
        pypi = {
            "info": {
                "name": "PyYAML",
                "version": "6.0.3",
                "license": "MIT",
                "project_urls": {"Source Code": "https://github.com/yaml/pyyaml"},
            },
            "urls": [{
                "filename": "pyyaml-6.0.3.tar.gz",
                "url": "https://files.pythonhosted.org/packages/pyyaml-6.0.3.tar.gz",
                "digests": {"sha256": "abc123"},
            }],
        }

        def fetcher(url):
            return npm if "registry.npmjs.org/example/" in url else pypi

        npm_package = {
            "name": "example", "version": "1.2.3", "ecosystem": "npm",
            "purl": "pkg:npm/example@1.2.3",
            "lock_entries": [{
                "file": "package-lock.json", "entry": "node_modules/example",
                "source": "https://registry.npmjs.org/example/-/example-1.2.3.tgz",
                "integrity": "sha512-exact",
            }],
            "lock_licenses": [],
        }
        pypi_package = {
            "name": "PyYAML", "version": "6.0.3", "ecosystem": "pypi",
            "purl": "pkg:pypi/pyyaml@6.0.3",
            "lock_entries": [{
                "file": "requirements.txt", "entry": "1",
                "source": None, "integrity": None,
            }],
            "lock_licenses": [],
        }

        resolved_npm = licenses.resolve_package(npm_package, fetcher)
        resolved_pypi = licenses.resolve_package(pypi_package, fetcher)

        self.assertEqual(resolved_npm["license"], ["MIT"])
        self.assertEqual(resolved_npm["license_status"], "registry")
        self.assertTrue(resolved_npm["integrity_matches_registry"])
        self.assertEqual(resolved_pypi["license"], ["MIT"])
        self.assertEqual(resolved_pypi["artifacts"][0]["sha256"], "abc123")
        self.assertEqual(resolved_pypi["source"],
                         "https://github.com/yaml/pyyaml")

    def test_rejects_registry_version_mismatch_and_does_not_invent_license(self):
        package = {
            "name": "example", "version": "1.2.3", "ecosystem": "npm",
            "purl": "pkg:npm/example@1.2.3",
            "lock_entries": [{
                "file": "pnpm-lock.yaml", "entry": "example@1.2.3",
                "source": None, "integrity": "sha512-lock",
            }],
            "lock_licenses": [],
        }
        with self.assertRaises(licenses.InventoryError):
            licenses.resolve_package(package, lambda _: {
                "name": "example", "version": "1.2.4", "license": "MIT"
            })

        resolved = licenses.resolve_package(package, lambda _: {
            "name": "example", "version": "1.2.3",
            "dist": {"integrity": "sha512-registry"},
        })

        self.assertEqual(resolved["license"], [])
        self.assertEqual(resolved["license_status"], "not-declared")
        self.assertFalse(resolved["integrity_matches_registry"])

    def test_custom_source_requires_matching_integrity_before_using_registry_license(self):
        package = {
            "name": "example", "version": "1.2.3", "ecosystem": "npm",
            "purl": "pkg:npm/example@1.2.3",
            "lock_entries": [{
                "file": "package-lock.json", "entry": "node_modules/example",
                "source": "https://mirror.example.invalid/example.tgz",
                "integrity": "sha512-lock",
            }],
            "lock_licenses": ["MIT"],
        }
        resolved = licenses.resolve_package(package, lambda _: {
            "name": "example", "version": "1.2.3", "license": "Apache-2.0",
            "dist": {"tarball": "https://registry.npmjs.org/example/-/example-1.2.3.tgz",
                     "integrity": "sha512-registry"},
        })

        self.assertEqual(resolved["license"], ["MIT"])
        self.assertEqual(resolved["license_status"], "lockfile")
        self.assertFalse(resolved["integrity_matches_registry"])

    def test_merges_licenses_into_existing_cyclonedx_and_adds_missing_packages(self):
        packages = [{
            "name": "example", "version": "1.2.3", "purl": "pkg:npm/example@1.2.3",
            "license": ["MIT"], "license_source": "https://registry.npmjs.org/example/1.2.3",
            "license_status": "registry", "source": "https://registry.npmjs.org/example.tgz",
            "integrity_matches_registry": True, "lock_entries": [{
                "file": "package-lock.json", "entry": "node_modules/example",
                "integrity": "sha512-example",
            }],
        }, {
            "name": "PyYAML", "version": "6.0.3", "purl": "pkg:pypi/pyyaml@6.0.3",
            "license": [], "license_source": None, "license_status": "not-declared",
            "source": "https://pypi.org/project/PyYAML/6.0.3/",
            "integrity_matches_registry": None, "lock_entries": [{
                "file": "requirements.txt", "entry": "1", "integrity": None,
            }],
        }]
        base = {
            "bomFormat": "CycloneDX", "specVersion": "1.6", "version": 1,
            "components": [{
                "type": "library", "name": "example", "version": "1.2.3",
                "purl": "pkg:npm/example@1.2.3",
                "properties": [{"name": "osv:status", "value": "scanned"}],
            }],
        }

        sbom = licenses.merge_sbom(packages, base)

        self.assertEqual(len(sbom["components"]), 2)
        existing = sbom["components"][0]
        self.assertEqual(existing["licenses"], [{"license": {"name": "MIT"}}])
        self.assertIn({"name": "osv:status", "value": "scanned"}, existing["properties"])
        self.assertEqual(sbom["components"][1]["licenses"], [])
        self.assertIn(
            {"name": "lux:license-status", "value": "not-declared"},
            sbom["components"][1]["properties"],
        )


if __name__ == "__main__":
    unittest.main()
