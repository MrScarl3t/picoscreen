#!/usr/bin/env python3
import importlib.util
import json
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gen_i18n", root / "scripts" / "gen-i18n.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
data = mod.load(root)
assert set(data) == set(mod.LANGS)
assert all(data[lang] for lang in mod.LANGS)
print(f"i18n ok: {len(data['en_us'])} keys, {len(data)} languages")

def rejects(root, message):
    try:
        mod.load(root)
    except ValueError as error:
        assert message in str(error), error
    else:
        raise AssertionError(f"expected rejection: {message}")


with tempfile.TemporaryDirectory() as work:
    temp = Path(work)
    (temp / "assets/i18n").mkdir(parents=True)
    for language in mod.LANGS:
        (temp / "assets/i18n" / f"{language}.json").write_text(
            json.dumps({"label": "100%% {count}", "number": "%zu"}), encoding="utf-8"
        )
    assert mod.load(temp)["en_us"]["label"] == "100%% {count}"
    dutch = temp / "assets/i18n/nl_nl.json"
    dutch.write_text('{"label":"100%% {count}","number":"%d"}')
    rejects(temp, "placeholder mismatch")
    dutch.write_text('{"label":"100%% {count}","number":"%zu %q"}')
    rejects(temp, "malformed placeholder")
    dutch.write_text('{"label":"100%% {count}","number":"\u2603"}', encoding="utf-8")
    rejects(temp, "unsupported glyph")
    dutch.write_text('{"label":"100%% {count}"}')
    rejects(temp, "key mismatch")
    dutch.write_text('{"label":"100%% {count}","label":"again","number":"%zu"}')
    rejects(temp, "duplicate key")
    dutch.write_text('{"label":"100%% {count}","number":42}')
    rejects(temp, "expected string")
    dutch.write_text('{"label":"","number":"%zu"}')
    assert mod.load(temp)["nl_nl"]["label"] == ""
    output = temp / "generated"
    mod.emit(temp, mod.load(temp), output)
    assert (output / "ps_i18n_generated.h").is_file()
    assert (output / "ps_i18n_generated.c").is_file()
