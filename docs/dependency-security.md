# Dependency security

Lux uses third-party software to build and to process untrusted media and network
input. Dependency review includes build-time tools as well as shipped libraries.
Version and licence information must come from the resolved dependencies, not
only the top-level manifests: platform features and host tools can change the
dependency graph.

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
