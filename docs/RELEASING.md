# Release operations

Release workflows are manual and have not yet been exercised against GitHub.
Do not publish until the complete offline matrix, updater review, and device
gates have passed.

For GitHub Pages, set Settings → Pages → Source to GitHub Actions. Restrict the
`github-pages` environment to `main`. Protect `main` with the passing Offline
CI checks and disable force pushes and branch deletion. The manual release
workflow accepts a numeric version, channel, and optional sanitized QA report;
its first-publication option is only for an empty Pages installation.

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
