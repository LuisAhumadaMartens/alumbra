# Dependency security

Lux uses third-party software to build and to process untrusted media and network
input. Dependency review includes build-time tools as well as shipped libraries.
Version and licence information must come from the resolved dependencies, not
only the top-level manifests: platform features and host tools can change the
dependency graph.

## Inventory and scans

The dependency scan workflow runs daily and on changes to the lockfile inputs.
It downloads a version-pinned OSV-Scanner binary and verifies its checksum before
use. The workflow retains its CycloneDX inventory and raw scan results as an
artefact. Scan errors and high, critical, or unscored findings fail the job.

The lockfile scan covers the design npm lockfile, the site pnpm lockfile, and
the CI Python requirements. A separate coverage job inventories action pins,
selected tool versions, and the Swift manifest, and attempts an OSV scan of
action commits and three tools. It reports incomplete coverage as a failure:
action advisory matching, tool provenance, and lockfile licences still need
work. The native job installs the macOS arm64 desktop and test dependencies,
checks source archives against the vcpkg SPDX checksums, and scans verified
upstream commits. It fails on unresolved provenance as well as findings.

The cross-triplet jobs install the core Apple iOS and tvOS device and simulator
slices, Linux x64 desktop with tests, Windows x64 clang-cl with tests, and both
WASM variants with tests.
Each records a vcpkg dry-run plan, compares its package versions with the
installed target and host closure, inventories the installed SPDX metadata,
and attempts to verify and scan upstream commits. The plan is not evidence of
installed source or licences, and unsupported or unverifiable source remains
unscanned. These jobs run on the dependency workflow's push, schedule and
manual triggers, not on pull requests. Windows desktop features, other desktop
architectures, sanitizer triplets, decoder fuzzing and patent-free feature
combinations are not covered by these jobs. Review the gaps separately; the
inventory is not a complete project SBOM.

The WebAssembly workflow pins the Emscripten SDK manager to a release commit
and verifies its archive checksum. Update both manager pins when changing the
SDK version in `cmake/emsdk-version.txt`.

To inspect an existing native build, run
`python3 tools/ci/dependency_inventory.py --swift <swift-dump.json> --installed build/debug/vcpkg_installed --output <inventory.json>`.
Generate the Swift dump using
`swift package --package-path tools/apple/swiftpm-consumer dump-package`.
The inventory reports native versions and licences from the installed vcpkg
status and SPDX files; one build does not cover every triplet.

## Review

Check advisory aliases and fixed version ranges against the exact resolved
version. Consult OSV, GitHub advisories, and the National Vulnerability
Database; an absence of results in one database does not establish that a
dependency is unaffected. Review severity and whether the vulnerable code is
present and reachable in the relevant build. Prefer upgrading to a fixed version
and validating the supported configurations over suppressing a finding.

Record the evidence and scope of each exception against a specific advisory and
dependency version. An exception is not a permanent
allow-list: review it when the dependency, build configuration, or advisory
changes, and remove it when it no longer applies. Do not treat an unverified
finding as not affected.

## Exemptions

The scan reads `tools/ci/dependency_exemptions.json`. Each entry specifies the
ecosystem, package name, exact version, advisory ID, reason, and expiry date.
The reason must describe the evidence for the decision. Expired, duplicate, or
malformed entries fail the scan. Use the ID reported by the scanner and review
exceptions in the same way as other security-sensitive changes.
The native commit scan does not accept Git exemptions because the same source
commit can be used by different ports and triplets with different features.
