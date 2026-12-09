#!/usr/bin/env python3
"""Generate diagnostic function boundaries from an explicit ag3-decomp checkout.

Usage: python3 tools/gen_functions.py AG3_DIR OUTPUT
Normal builds consume the committed map and never run this tool.
"""

import argparse
import json
from pathlib import Path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ag3_dir", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    names = {}
    for line in (args.ag3_dir / "symbols.txt").read_text().splitlines():
        fields = line.split("#", 1)[0].split()
        if fields:
            name, address = fields
            names[int(address, 16)] = name

    functions = []
    for line in (args.ag3_dir / "functions.txt").read_text().splitlines():
        fields = line.split("#", 1)[0].split()
        if fields:
            address, size = int(fields[0], 16), int(fields[1])
            functions.append((address, address + size))
    functions.sort()
    for i, (lo, hi) in enumerate(functions):
        if hi <= lo or (i and functions[i - 1][1] > lo):
            raise ValueError(f"invalid or overlapping function at {lo:08x}")

    lines = [
        "/* Generated from ag3-decomp functions.txt and symbols.txt: the functions the",
        " * decomp has matched, with their sizes and any names.  Regenerate with",
        " * tools/gen_functions.py.  Used to name the code that wrote a differing byte. */",
        "typedef struct { uint32_t lo, hi; const char *name; } GuestFunction;",
        "static const GuestFunction GUEST_FUNCTIONS[] = {",
    ]
    for lo, hi in functions:
        name = json.dumps(names[lo], ensure_ascii=True) if lo in names else "NULL"
        lines.append(f"    {{ 0x{lo:08x}u, 0x{hi:08x}u, {name} }},")
    lines += [
        "};",
        "#define GUEST_FUNCTION_COUNT (sizeof GUEST_FUNCTIONS / sizeof *GUEST_FUNCTIONS)",
    ]
    args.output.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
