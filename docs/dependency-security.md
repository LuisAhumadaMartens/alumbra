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

The current automated lockfile scan covers the design npm lockfile, the site
pnpm lockfile, and the CI Python requirements. It does not yet cover the
resolved vcpkg graph, Swift, action commits, or downloaded toolchains; review
those separately. The generated lockfile inventory does not yet contain
licences, so it is not a complete project SBOM.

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
