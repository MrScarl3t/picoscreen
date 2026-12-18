# Visual-diff evidence

The retained inputs are the HTML-reference captures in
`../screenshots/` and the matching LVGL captures in `m2b/lvgl/`. They are the
reproducible evidence set. The `m2b/*-diff.png` files are historical sheets
kept for links and review; new sheets belong in the ignored `.local/` tree.

Generate the current comparison set from a clean checkout with:

```sh
python3 scripts/make-visual-diffs.py
```

The default output is `.local/visual-diff/m2b/`. Use `--output-dir` for an
explicit review directory. This tool is standard-library-only and does not
contact a printer or other device.

To report checkout storage separately from device footprint, measure the
retained evidence and historical sheets independently; neither is packaged
into a production device image.
