# Choose a PicoScreen package

Each package runs the same core printer interface. The tiers trade animation,
memory headroom, and optional features. `eco` is the default build.

| Package | Choose it when… | What you get |
| --- | --- | --- |
| `ultra-eco` | Your panel has very limited resources. | Smallest footprint, motion off, local printer connection. |
| `eco` | You want a lean everyday panel. | Essential motion and the core Home, Print, Console, and System screens. |
| `balanced` | You want the complete local touchscreen experience. | Expressive motion and the Spools screen, including spool inventory tools. |
| `pro` | You need remote connections or advanced modules. | Balanced features plus optional TLS support and advanced modules. |
| `full` | You want every included module and larger local caches. | Pro capabilities, developer tools, and the largest thumbnail, spool, and history caches. |
| `full-custom` | You are preparing a package for a specific device or organization. | The full package with OEM policy and device configuration templates. |

Remote TLS support in `pro`, `full`, and `full-custom` depends on whether the
optional TLS backend is available in the build. `full-custom` uses the full
build tier; its extra templates support OEM configuration.

For build flags, measured memory use, and archive sizes, see the technical
[Build Tiers section in the README](../README.md#build-tiers) and
[benchmarks](BENCHMARKS.md).
