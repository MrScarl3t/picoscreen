# Visual diff baseline

Build `m3_png_check` and pass the directory containing the current captures.

```sh
python3 -B scripts/visual_diff_baseline.py button /path/to/captures --checker build/release/m3_png_check
```

The script pairs PNGs by filename under `screenshots/<component>/`. Both
directories must contain six PNGs covering light and dark at
`480x320@140`, `800x480@187`, and `1280x720@240`. Use `--baseline-root`
to point to another directory with the same component subdirectory layout.

The existing checker decodes the full frame to RGB, including the header.
Any RGB pixel change fails the comparison. PNG compression and metadata can
vary if the decoded pixels match.

Exit status is `0` for a match, `1` for a visual difference, and `2` for
invalid inputs or a checker failure. Changed captures are reported by filename.

Run the check with `ctest --test-dir build/release -R '^test_visual_diff_baseline$' --output-on-failure`.
It generates temporary PNG fixtures and requires no gallery captures.
