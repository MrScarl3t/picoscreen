# Release operations

Dispatch the release workflow manually after the complete offline build and
test matrix and updater review pass. Verify the published artifacts before
installing them on printers.

For GitHub Pages, set Settings → Pages → Source to GitHub Actions. Restrict the
`github-pages` environment to `main`. Protect `main` with the passing Offline
CI checks and disable force pushes and branch deletion. The manual release
workflow accepts a numeric version, channel, and optional sanitized QA report;
its first-publication option is only for an empty Pages installation.

GitHub marks every numeric version below `0.1.0` as a prerelease, even for
the Stable update channel. GitHub publishes `0.1.0` and later numeric versions
as regular releases. Both the workflow and local uploader apply this rule.
Use device names in public release notes and QA reports. Keep private printer
addresses, port numbers, and address suffixes in local records.

The release workflow verifies the archive matrix before creating a draft and
checks uploaded assets before publication. If Pages deployment fails after a
release is published, the manual Pages recovery workflow deploys the latest
release's verified saved snapshot. A failure before publication can leave a
draft release or tag; investigate and reconcile those explicitly before retrying.
Neither workflow should be dispatched until its implementation and permissions
have been reviewed in the target repository.

For a local release, `scripts/publish-release.sh` separates `build`, `prepare`,
and `upload`. Run the script without arguments for its exact syntax. `prepare`
requires a previously sanitized two-device soak report. Inspect the generated
notes and manifest before an explicitly requested `upload`. Local upload does
not publish or update Pages channels.

## Full-custom bundles

`full-custom` is a packaging tier built with CMake `-DPS_TIER=full`.
It is selected by including `full-custom` in `PS_PKG_TIERS` when running
`scripts/package-releases.sh`. The package records `tier=full-custom` in
`BUILD-INFO` and includes example `config/policy.cfg` and `config/device.cfg`
files for OEM customization. The updater accepts this package identity for a
binary built with the full tier. The same full-tier static build flags and
artifact verification apply.

For source archives without Git metadata, set `PS_PKG_COMMIT` to the source
commit SHA. Packaging passes this value to CMake as `PS_BUILD_COMMIT` and
records it in `BUILD-INFO`. Direct source builds can use
`-DPS_BUILD_COMMIT=<sha>` in their CMake configure command.
