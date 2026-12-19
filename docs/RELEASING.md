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
