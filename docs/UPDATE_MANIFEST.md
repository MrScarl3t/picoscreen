# Update manifest contract

`tests/fixtures/update_channel.json` is a synthetic offline example; its URLs,
digests and sizes do not identify published files. The generator and consumers
must agree on this contract before updates are enabled.

The default manifest URL is `https://mrscarl3t.github.io/picoscreen/channels/`
followed by `stable.json`, `beta.json` or `nightly.json`. The persisted setting
maps stable, beta and nightly to 0, 1 and 2 respectively; stable is the default.
The manifest channel must match the requested channel. URLs must use HTTPS and
all fields shown in the fixture are required. The channel-specific
`sha256sums_url` identifies the checksum file for the selected release.
`artifacts` is keyed by ISA (`armv7`, `aarch64`, `mipsel`) and then tier
(`ultra-eco`, `eco`, `balanced`, `pro`, `full`, `full-custom`). A selected
entry contains separate SHA-256 digests and byte sizes for the tar and ZIP.
Tar filenames contain the version; ZIP asset names use the stable form
`picoscreen-<isa>-<tier>.zip` for Moonraker's next-release asset lookup.
Digests are 64 lowercase hexadecimal characters; sizes are positive integers.
The exact archive filename must occur once in SHA256SUMS, and its digest, the
manifest digest, downloaded size and computed digest must agree. Metadata is
never executed or sourced.

Versions are three nonnegative decimal integer components `major.minor.patch`,
without leading zeroes except for zero itself. Each component is at most
999999. Compare components numerically;
prerelease labels and build metadata are not supported. A greater version is
an update; the same version with a different full 40-character lowercase Git
commit is also an update, subject to fresh confirmation. A lower version is a
downgrade and must not be installed by the normal update flow. Channel switches
do not bypass this rule. The confirmed version, commit and archive digest must
still match when installation begins. Missing or invalid installed identity is
reported as unknown and requires explicit confirmation, not an assumed version.

Installed `BUILD-INFO` identifies the build using `version`, `commit`, `isa`
and `tier` alongside its existing target, timestamp and content hashes. Existing
installs without that file remain supported as unknown identity. Installers must
preserve user configuration and the selected channel across upgrades.
