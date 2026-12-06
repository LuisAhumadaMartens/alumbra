import argparse
import datetime
import json
import math
import pathlib
import re
import subprocess
import sys


class ScanError(Exception):
    pass


def load_exemptions(path, today):
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, list):
        raise ScanError("exemptions must be a list")
    exemptions = set()
    for entry in data:
        if not isinstance(entry, dict) or set(entry) != {
            "ecosystem", "name", "version", "id", "reason", "expires"
        }:
            raise ScanError("invalid exemption fields")
        if any(not isinstance(value, str) or not value.strip() for value in entry.values()):
            raise ScanError("exemption fields must be nonempty strings")
        if len(entry["reason"].strip()) < 20:
            raise ScanError("exemption reason must explain the decision")
        try:
            expires = datetime.date.fromisoformat(entry["expires"])
        except ValueError as error:
            raise ScanError("invalid exemption expiry") from error
        if expires < today:
            raise ScanError(f"expired exemption: {entry['id']}")
        key = tuple(entry[field] for field in ("ecosystem", "name", "version", "id"))
        if key in exemptions:
            raise ScanError(f"duplicate exemption: {entry['id']}")
        exemptions.add(key)
    return exemptions


def assess(report, paths, exemptions):
    results = report.get("results")
    if not isinstance(results, list):
        raise ScanError("missing scanner results")
    expected = {str(path.resolve()) for path in paths}
    seen = set()
    components = {}
    blocked = []
    count = 0
    for result in results:
        source = result.get("source", {}).get("path")
        packages = result.get("packages")
        if not isinstance(source, str) or not isinstance(packages, list):
            raise ScanError("invalid scanner source")
        source = str(pathlib.Path(source).resolve())
        if source not in expected:
            raise ScanError(f"unexpected scanner source: {source}")
        if packages:
            seen.add(source)
        for item in packages:
            package = item.get("package", {})
            name, version, ecosystem, purl = (
                package.get("name"), package.get("version"),
                package.get("ecosystem"), package.get("purl")
            )
            if ecosystem == "GIT":
                commit = package.get("commit")
                if not isinstance(name, str) or not re.fullmatch(
                        r"(?:github\.com|gitlab\.freedesktop\.org)/[\w.-]+/[\w.-]+", name):
                    raise ScanError("invalid Git package source")
                if not isinstance(commit, str) or not re.fullmatch(r"[0-9a-f]{40}", commit):
                    raise ScanError("invalid Git package commit")
                version = commit
                purl = (f"pkg:github/{name.removeprefix('github.com/')}@{commit}"
                        if name.startswith("github.com/")
                        else f"pkg:generic/{name}@{commit}")
            if not all(isinstance(value, str) and value for value in (name, version, ecosystem, purl)):
                raise ScanError(f"incomplete package in {source}")
            component = components.setdefault(purl, {
                "type": "library", "name": name, "version": version,
                "purl": purl, "properties": []
            })
            prop = {"name": "lux:source", "value": source}
            if prop not in component["properties"]:
                component["properties"].append(prop)
            vulnerabilities = item.get("vulnerabilities", [])
            groups = item.get("groups", [])
            if not isinstance(vulnerabilities, list) or not isinstance(groups, list):
                raise ScanError("invalid vulnerability data")
            scores = {}
            for group in groups:
                ids = group.get("ids")
                if not isinstance(ids, list) or not ids:
                    raise ScanError("invalid vulnerability group")
                try:
                    score = float(group["max_severity"])
                    if not math.isfinite(score) or not 0 <= score <= 10:
                        raise ValueError
                except (KeyError, TypeError, ValueError):
                    score = None
                for advisory in ids:
                    if advisory in scores:
                        raise ScanError(f"duplicate advisory group: {advisory}")
                    scores[advisory] = score
            for vulnerability in vulnerabilities:
                advisory = vulnerability.get("id")
                if not isinstance(advisory, str) or not advisory:
                    raise ScanError("missing advisory ID")
                count += 1
                score = scores.get(advisory)
                key = (ecosystem, name, version, advisory)
                severity = vulnerability.get("database_specific", {}).get("severity")
                if (score is None or score >= 7 or severity in ("HIGH", "CRITICAL")) and key not in exemptions:
                    blocked.append(f"{ecosystem} {name}@{version} {advisory}: {score if score is not None else 'unknown'}")
    if seen != expected:
        raise ScanError(f"no packages extracted from: {', '.join(sorted(expected - seen))}")
    return count, blocked, list(components.values())


def scan(scanner, paths, exemptions, output, custom=False):
    command = [scanner, "scan", "source", "--all-packages", "--all-vulns",
               "--format=json", f"--output-file={output / 'results.json'}"]
    for path in paths:
        target = str(path.resolve())
        command.extend(["--lockfile", f"osv-scanner:{target}" if custom else target])
    result = subprocess.run(command, check=False)
    if result.returncode not in (0, 1):
        raise ScanError(f"scanner failed with exit code {result.returncode}")
    report = json.loads((output / "results.json").read_text(encoding="utf-8"))
    count, blocked, components = assess(report, paths, exemptions)
    if custom:
        expected = set()
        for path in paths:
            data = json.loads(path.read_text(encoding="utf-8"))
            for entry in data["results"]:
                for item in entry["packages"]:
                    package = item["package"]
                    ecosystem = package.get("ecosystem") or ("GIT" if package.get("commit") else None)
                    expected.add((ecosystem, package["name"], package.get("version") or package.get("commit")))
        actual = set()
        for entry in report["results"]:
            for item in entry["packages"]:
                package = item["package"]
                actual.add((package.get("ecosystem"), package["name"],
                            package.get("version") or package.get("commit")))
        if not expected or actual != expected:
            raise ScanError("custom scan did not extract every requested package")
    if (result.returncode == 1) != (count > 0):
        raise ScanError("scanner exit code disagrees with findings")
    sbom = {
        "bomFormat": "CycloneDX", "specVersion": "1.6", "version": 1,
        "components": components
    }
    (output / "lockfiles.cdx.json").write_text(json.dumps(sbom, indent=2) + "\n", encoding="utf-8")
    for finding in blocked:
        print(finding, file=sys.stderr)
    return bool(blocked)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--scanner", required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--exemptions", type=pathlib.Path, required=True)
    parser.add_argument("--custom", action="store_true")
    parser.add_argument("--no-git-exemptions", action="store_true")
    parser.add_argument("lockfiles", nargs="+", type=pathlib.Path)
    args = parser.parse_args()
    try:
        args.output.mkdir(parents=True, exist_ok=True)
        for name in ("results.json", "lockfiles.cdx.json"):
            (args.output / name).unlink(missing_ok=True)
        exemptions = load_exemptions(args.exemptions, datetime.date.today())
        if args.no_git_exemptions:
            exemptions = {entry for entry in exemptions if entry[0] != "GIT"}
        return int(scan(args.scanner, args.lockfiles, exemptions, args.output, args.custom))
    except (OSError, ValueError, TypeError, KeyError, AttributeError, ScanError) as error:
        print(f"dependency scan failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
