# Third-Party Licenses

PicoScreen is copyright (c) 2026 MrScarl3t and is distributed
under the [PicoScreen Source-Available License](LICENSE). PicoScreen bundles or
links the following third-party components. Their original copyright notices
and license terms apply to those components.

## LVGL 9.6.0

- Component: LVGL (Light and Versatile Graphics Library), version 9.6.0
- Location: `third_party/lvgl/`
- License: MIT
- Copyright notice: Copyright (c) 2025 LVGL Kft
- Full license text: `third_party/lvgl/LICENCE.txt`

Some LVGL source-tree subdirectories contain additional third-party components
with their own notices and license files (for example under
`third_party/lvgl/src/libs/`). Those notices are retained in place and apply to
the corresponding files.

## yyjson 0.12.0

- Component: yyjson JSON library, version 0.12.0
- Location: `third_party/yyjson/`
- License: MIT
- Copyright notice: Copyright (c) 2020 YaoYuan <ibireme@gmail.com>
- Notices are included in `third_party/yyjson/yyjson.h` and
  `third_party/yyjson/yyjson.c`

## musl

- Component: musl libc, statically linked into PicoScreen production binaries by
  the `zig cc` musl toolchain targets in `cmake/toolchains/`
- License: MIT
- Copyright notice: Copyright © 2005-2020 Rich Felker, et al.
- The musl libc source is not vendored in this repository; it is provided as
  part of the compiler's musl target sysroot and linked into the distributed
  binaries.

## MIT License Text

The following MIT License terms apply to LVGL, yyjson, and musl:

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
