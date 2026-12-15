#!/usr/bin/env python3
"""Writes stand-in generated headers for a host-only build, without the game's XBE.

image_symbols.h comes from the config TOMLs exactly as xbe_recomp writes it (the symbol names and addresses are
public config, not game data). x86_recomp_shared.h declares the named symbols' functions plus every sub_XXXXXXXX
the host sources name, since the full function list needs the XBE. imports.def names those functions in SCDA.dll, as
xbe_recomp's does, so the executable links (it delay loads the DLL, which a test package leaves out). Nothing here
makes a working game.

usage: gen_stub_symbols.py <config.toml> <out_dir> [source_dir ...]
"""
import re
import sys
import tomllib
from pathlib import Path


def load(path: Path, cfg: dict) -> None:
    with open(path, "rb") as f:
        t = tomllib.load(f)
    for inc in t.get("includes", []):
        load(path.parent / inc, cfg)
    if "path" in t.get("xbe", {}):
        cfg["xbe"] = t["xbe"]["path"]
    if "library" in t.get("xbe", {}):
        cfg["library"] = t["xbe"]["library"]
    for key in ("symbols", "data"):
        for name, va in t.get(key, {}).items():
            cfg[key][name] = int(va)


def write_if_changed(path: Path, text: str) -> None:
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def main() -> int:
    cfg_path, out = Path(sys.argv[1]), Path(sys.argv[2])
    cfg = {"xbe": "default.xbe", "symbols": {}, "data": {}}
    load(cfg_path, cfg)
    out.mkdir(parents=True, exist_ok=True)

    lines = ["#pragma once", f'#define IMAGE_XBE "{Path(cfg["xbe"]).name}"']
    absent = 0
    funcs = set()
    for name in sorted(cfg["symbols"]):  # std::map order, as the recompiler iterates
        va = cfg["symbols"][name]
        addr = va if va else 0xFFFF0000 + absent
        absent += 0 if va else 1
        funcs.add(addr)
        lines += [f"#define SYM_{name} {addr:08X}", f"#define HAS_{name} {1 if va else 0}"]
    for name in sorted(cfg["data"]):
        va = cfg["data"][name]
        lines += [f"#define SYM_{name} {va:08X}", f"#define HAS_{name} {1 if va else 0}"]
    write_if_changed(out / "image_symbols.h", "\n".join(lines) + "\n")

    pattern = re.compile(rb"\b(?:__imp__)?sub_([0-9A-F]{8})\b")
    for d in sys.argv[3:]:
        for f in Path(d).rglob("*"):
            if f.suffix in (".cpp", ".h"):
                funcs.update(int(m, 16) for m in pattern.findall(f.read_bytes()))

    shared = ['#pragma once', '#include "cpu/x86_ops.h"', '']
    shared += [f"X86_EXTERN_FUNC(sub_{a:08X});" for a in sorted(funcs)]
    write_if_changed(out / "x86_recomp_shared.h", "\n".join(shared) + "\n")

    library = cfg.get("library", "SCDA.dll")
    exports = [f"    __imp__sub_{a:08X}" for a in sorted(funcs)]
    aliases = [f"    sub_{a:08X} == __imp__sub_{a:08X}" for a in sorted(funcs)]
    write_if_changed(out / "imports.def", "\n".join([f"LIBRARY {library}", "EXPORTS"] + exports + aliases) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
