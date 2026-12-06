import argparse
import hashlib
import io
import json
import os
import pathlib
import re
import subprocess
import sys
import tarfile
import urllib.parse
import urllib.request

import dependency_inventory
import third_party


SOURCE = re.compile(
    r"^git\+https://(github\.com|gitlab\.freedesktop\.org)/+"
    r"([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)@([A-Za-z0-9_./-]+)$"
)
SHA = re.compile(r"^[0-9a-f]{40}$")
MAX_ARCHIVE = 256 * 1024 * 1024
MAX_CONTENT = 1024 * 1024 * 1024


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, new_url):
        return None


def confirm_commit(host, repository, commit):
    if host == "github.com":
        url = f"https://api.github.com/repos/{repository}/commits/{commit}"
        token = os.environ.get("GITHUB_TOKEN")
    else:
        project = urllib.parse.quote(repository, safe="")
        url = f"https://{host}/api/v4/projects/{project}/repository/commits/{commit}"
        token = None
    headers = {"User-Agent": "lux-dependency-scan", "Accept": "application/json"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    request = urllib.request.Request(url, headers=headers)
    with urllib.request.build_opener(NoRedirect()).open(request, timeout=60) as response:
        body = response.read(5 * 1024 * 1024 + 1)
    if len(body) > 5 * 1024 * 1024:
        raise ValueError(f"oversized commit response for {repository}")
    result = json.loads(body)
    if not isinstance(result, dict) or result.get("sha" if host == "github.com" else "id") != commit:
        raise ValueError(f"cannot confirm commit {repository}@{commit}")


def source_details(resource):
    location = resource.get("downloadLocation")
    match = SOURCE.fullmatch(location) if isinstance(location, str) else None
    if not match:
        raise ValueError(f"unsupported source: {location!r}")
    host, repository, ref = match.groups()
    if any(part in ("", ".", "..") or part.startswith("-") for part in ref.split("/")):
        raise ValueError(f"invalid source ref: {ref}")
    checksums = resource.get("checksums")
    if not isinstance(checksums, list):
        raise ValueError("source has no checksum")
    values = [entry.get("checksumValue") for entry in checksums
              if isinstance(entry, dict) and entry.get("algorithm") == "SHA512"]
    if len(values) != 1 or not isinstance(values[0], str) or not re.fullmatch(r"[a-f0-9]{128}", values[0]):
        raise ValueError("source needs one SHA512 checksum")
    return host, repository, ref, values[0]


def resolve_commit(host, repository, ref):
    if SHA.fullmatch(ref):
        confirm_commit(host, repository, ref)
        return ref
    tag = f"refs/tags/{ref}"
    env = dict(os.environ, GIT_TERMINAL_PROMPT="0", GIT_CONFIG_NOSYSTEM="1")
    result = subprocess.run(
        ["git", "-c", "credential.helper=", "-c", "protocol.file.allow=never",
         "ls-remote", "--", f"https://{host}/{repository}.git", tag, tag + "^{}"],
        text=True, capture_output=True, check=True, timeout=60, env=env)
    refs = {}
    for line in result.stdout.splitlines():
        sha, separator, name = line.partition("\t")
        if not separator or not SHA.fullmatch(sha) or name not in (tag, tag + "^{}") or name in refs:
            raise ValueError(f"unexpected remote tag response for {repository}@{ref}")
        refs[name] = sha
    commit = refs.get(tag + "^{}", refs.get(tag))
    if not commit:
        raise ValueError(f"cannot resolve tag {repository}@{ref}")
    confirm_commit(host, repository, commit)
    return commit


def archive_url(host, repository, ref):
    quoted = urllib.parse.quote(ref, safe="")
    if host == "github.com":
        return f"https://github.com/{repository}/archive/{quoted}.tar.gz"
    name = repository.rsplit("/", 1)[1]
    return f"https://{host}/{repository}/-/archive/{quoted}/{name}-{quoted}.tar.gz"


def download(url):
    request = urllib.request.Request(url, headers={"User-Agent": "lux-dependency-scan"})
    with urllib.request.urlopen(request, timeout=120) as response:
        data = response.read(MAX_ARCHIVE + 1)
    if len(data) > MAX_ARCHIVE:
        raise ValueError(f"source archive exceeds size limit: {url}")
    return data


def archive_contents(data):
    files = {}
    root = None
    total = 0
    has_submodules = False
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
        for member in archive:
            path = pathlib.PurePosixPath(member.name)
            parts = path.parts
            if not parts or path.is_absolute() or any(part in (".", "..") for part in parts):
                raise ValueError("unsafe archive path")
            if root is None:
                root = parts[0]
            if parts[0] != root:
                raise ValueError("source archive has multiple roots")
            if len(parts) == 1:
                if not member.isdir():
                    raise ValueError("source archive root is not a directory")
                continue
            relative = "/".join(parts[1:])
            if relative == ".gitmodules" or relative.endswith("/.gitmodules"):
                has_submodules = True
            if member.isdir():
                continue
            if relative in files:
                raise ValueError(f"duplicate archive path: {relative}")
            if len(files) >= 200000:
                raise ValueError("source archive contains too many files")
            if member.isfile():
                total += member.size
                if total > MAX_CONTENT:
                    raise ValueError("source archive contents exceed size limit")
                content = archive.extractfile(member)
                if content is None:
                    raise ValueError(f"cannot read archive member: {relative}")
                digest = hashlib.sha256()
                for block in iter(lambda: content.read(1024 * 1024), b""):
                    digest.update(block)
                files[relative] = ("file", bool(member.mode & 0o111), digest.hexdigest())
            elif member.issym():
                files[relative] = ("symlink", member.linkname)
            else:
                raise ValueError(f"unsupported archive member: {relative}")
    if not files:
        raise ValueError("empty source archive")
    return files, has_submodules


def verify_resource(resource):
    host, repository, ref, checksum = source_details(resource)
    commit = resolve_commit(host, repository, ref)
    original = download(archive_url(host, repository, ref))
    if hashlib.sha512(original).hexdigest() != checksum:
        raise ValueError(f"archive SHA512 mismatch for {repository}@{ref}")
    pinned = original if ref == commit else download(archive_url(host, repository, commit))
    original_contents = archive_contents(original)
    if original_contents != archive_contents(pinned):
        raise ValueError(f"tag archive differs from commit archive for {repository}@{ref}")
    return {"name": f"{host}/{repository}", "commit": commit,
            "ref": ref, "sha512": checksum, "has_submodules": original_contents[1]}


def build_input(installed, triplet):
    ports = dependency_inventory.installed_inventory(installed)
    if not any(port["triplet"] == triplet for port in ports):
        raise ValueError(f"requested triplet {triplet} is not installed")
    packages = {}
    provenance = []
    unresolved = []
    for port in ports:
        spdx = third_party.read_json(pathlib.Path(port["spdx"]))
        resources = [entry for entry in spdx["packages"]
                     if isinstance(entry, dict)
                     and str(entry.get("SPDXID", "")).startswith("SPDXRef-resource-")]
        if not resources:
            unresolved.append(f"{port['name']}:{port['triplet']}: no upstream SPDX resources")
            continue
        for resource in resources:
            try:
                resolved = verify_resource(resource)
            except (OSError, ValueError, subprocess.SubprocessError, tarfile.TarError) as error:
                unresolved.append(f"{port['name']}:{port['triplet']}: {error}")
                continue
            provenance.append({"port": port["name"], "version": port["version"],
                               "triplet": port["triplet"], **resolved})
            if resolved["has_submodules"]:
                unresolved.append(f"{port['name']}:{port['triplet']}: source declares submodules")
            key = (resolved["name"], resolved["commit"])
            packages[key] = {"package": {"name": key[0], "commit": key[1]}}
    return {"results": [{"packages": list(packages.values())}]}, ports, provenance, unresolved


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--installed", type=pathlib.Path, required=True)
    parser.add_argument("--triplet", required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        args.output.mkdir(parents=True, exist_ok=True)
        for name in ("osv-scanner.json", "inventory.json", "provenance.json"):
            (args.output / name).unlink(missing_ok=True)
        custom, ports, provenance, unresolved = build_input(args.installed, args.triplet)
        (args.output / "osv-scanner.json").write_text(json.dumps(custom, indent=2) + "\n", encoding="utf-8")
        (args.output / "inventory.json").write_text(json.dumps(ports, indent=2) + "\n", encoding="utf-8")
        (args.output / "provenance.json").write_text(
            json.dumps({"resolved": provenance, "unresolved": unresolved}, indent=2) + "\n",
            encoding="utf-8")
        for error in unresolved:
            print(f"unscanned: {error}", file=sys.stderr)
        return 1 if unresolved else 0
    except (OSError, ValueError, KeyError, TypeError, third_party.InventoryError) as error:
        print(f"native inventory failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
