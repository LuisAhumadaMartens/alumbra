import hashlib
import io
import json
import subprocess
import tarfile
import unittest
from unittest import mock
import pathlib

import dependency_native_scan as native


def archive(root, content=b"data", extra=None):
    output = io.BytesIO()
    with tarfile.open(fileobj=output, mode="w:gz") as result:
        info = tarfile.TarInfo(f"{root}/file")
        info.size = len(content)
        info.mode = 0o644
        result.addfile(info, io.BytesIO(content))
        if extra:
            info = tarfile.TarInfo(f"{root}/{extra}")
            info.size = 0
            result.addfile(info, io.BytesIO())
    return output.getvalue()


class NativeScanTest(unittest.TestCase):
    def setUp(self):
        self.tag_archive = archive("project-tag")
        self.commit_archive = archive("project-commit")
        self.resource = {
            "downloadLocation": "git+https://github.com/example/project@v1.0",
            "checksums": [{"algorithm": "SHA512",
                           "checksumValue": hashlib.sha512(self.tag_archive).hexdigest()}]
        }

    def test_verified_tag_matches_commit_archive(self):
        with mock.patch.object(native, "resolve_commit", return_value="a" * 40), \
                mock.patch.object(native, "download", side_effect=[self.tag_archive, self.commit_archive]):
            result = native.verify_resource(self.resource)
        self.assertEqual(result["name"], "github.com/example/project")
        self.assertEqual(result["commit"], "a" * 40)
        self.assertEqual(result["ref"], "v1.0")

    def test_rejects_moved_tags_and_checksum_mismatch(self):
        with mock.patch.object(native, "resolve_commit", return_value="a" * 40), \
                mock.patch.object(native, "download", side_effect=[self.tag_archive, archive("commit", b"changed")]):
            with self.assertRaisesRegex(ValueError, "differs"):
                native.verify_resource(self.resource)
        with mock.patch.object(native, "resolve_commit", return_value="a" * 40), \
                mock.patch.object(native, "download", return_value=archive("tag", b"changed")):
            with self.assertRaisesRegex(ValueError, "SHA512 mismatch"):
                native.verify_resource(self.resource)

    def test_rejects_unsupported_source_and_missing_checksum(self):
        for location in ("git+https://evil.example/owner/repo@v1",
                         "git+https://github.com/owner/repo@../main",
                         "https://github.com/owner/repo/archive/v1.tar.gz"):
            self.resource["downloadLocation"] = location
            with self.assertRaises(ValueError):
                native.source_details(self.resource)
        self.resource["downloadLocation"] = "git+https://github.com/owner/repo@v1"
        self.resource["checksums"] = []
        with self.assertRaises(ValueError):
            native.source_details(self.resource)

    def test_ref_resolution_peels_annotated_tags(self):
        output = "b" * 40 + "\trefs/tags/v1\n" + "c" * 40 + "\trefs/tags/v1^{}\n"
        with mock.patch.object(native.subprocess, "run",
                               return_value=subprocess.CompletedProcess([], 0, stdout=output)) as run, \
                mock.patch.object(native, "confirm_commit") as confirm:
            self.assertEqual(native.resolve_commit("github.com", "owner/repo", "v1"), "c" * 40)
            self.assertEqual(run.call_args.kwargs["timeout"], 60)
            confirm.assert_called_once_with("github.com", "owner/repo", "c" * 40)
        with mock.patch.object(native.subprocess, "run",
                               return_value=subprocess.CompletedProcess([], 0, stdout="")):
            with self.assertRaises(ValueError):
                native.resolve_commit("github.com", "owner/repo", "v1")

    def test_commit_api_rejects_mismatched_sha(self):
        response = io.BytesIO(json.dumps({"sha": "b" * 40}).encode())
        with mock.patch.object(native.urllib.request, "build_opener") as opener:
            opener.return_value.open.return_value = response
            with self.assertRaisesRegex(ValueError, "cannot confirm commit"):
                native.confirm_commit("github.com", "owner/repo", "a" * 40)

    def test_archive_marks_submodules_as_unresolved(self):
        _, submodules = native.archive_contents(archive("root", extra=".gitmodules"))
        self.assertTrue(submodules)

    def test_unresolved_ports_do_not_suppress_other_results(self):
        ports = [
            {"name": "a", "version": "1", "triplet": "arm64-osx", "spdx": "a"},
            {"name": "b", "version": "2", "triplet": "x64-linux", "spdx": "b"}
        ]
        documents = {
            "a": {"packages": [{"SPDXID": "SPDXRef-resource-0"}]},
            "b": {"packages": []}
        }
        resolved = {"name": "github.com/example/project", "commit": "a" * 40,
                    "ref": "v1", "sha512": "b" * 128, "has_submodules": True}
        with mock.patch.object(native.dependency_inventory, "installed_inventory", return_value=ports), \
                mock.patch.object(native.third_party, "read_json",
                                  side_effect=lambda path: documents[str(path)]), \
                mock.patch.object(native, "verify_resource", return_value=resolved):
            data, inventory, provenance, unresolved = native.build_input(pathlib.Path("installed"), "arm64-osx")
            self.assertEqual(len(data["results"][0]["packages"]), 1)
            self.assertEqual(inventory, ports)
            self.assertEqual(provenance[0]["triplet"], "arm64-osx")
            self.assertTrue(any("a:arm64-osx" in item and "submodules" in item for item in unresolved))
            self.assertTrue(any("b:x64-linux" in item for item in unresolved))
            with self.assertRaisesRegex(ValueError, "not installed"):
                native.build_input(pathlib.Path("installed"), "wasm32-emscripten")


if __name__ == "__main__":
    unittest.main()
