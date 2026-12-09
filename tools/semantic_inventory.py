#!/usr/bin/env python3
"""Inventory original static storage and allocator references, with observed-byte accounting.

The decomp path is an explicit import input, not a build dependency. The checked-in
inventory records source hashes. Overlap with a registered observation proves only
that bytes are read, never that an unknown meaning or pointer lifetime is resolved.
"""

import argparse
import hashlib
import re
import subprocess
from pathlib import Path


DECLARATION = re.compile(r"^\s*((?:\w+[ \t]+)*?\w+)([ \t]*\*+[ \t]*|[ \t]+)(\w+)[ \t]*((?:\[[^\]]*\])*)[ \t]*;")
FUNCTION_POINTER = re.compile(r"^\s*([\w ]+)\s*\(\*(\w+)\)\(([^)]*)\);$")
ADDRESS = re.compile(r"(?:DAT|unknown|PTR_DAT|PTR)_?([0-9a-fA-F]{8})$")
EXTENT = re.compile(r"/\*\s*([0-9a-fA-F]{8})\.\.([0-9a-fA-F]{8})")
LEXEME = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
ALLOCATOR = re.compile(r"\bFUN_8011686c\s*\(")

def annotate_native64(content, applicability, observed=None):
    """Refresh registry coverage when supplied, preserving original source evidence."""
    result = []
    section = ""
    headers = None
    covered_total = extent_total = fully = partial = unobserved = 0
    for line in content.splitlines():
        if line.startswith("Observed-byte accounting:") and observed is not None:
            result.append(f"Observed-byte accounting: **{covered_total:,} / {extent_total:,} bytes**; "
                          f"{fully} fully observed declarations, {partial} partially observed, {unobserved} unobserved.")
            continue
        if line.startswith("## "):
            section, headers = line[3:], None
        if section not in ("BSS storage", "Initialized storage inventory", "Dynamic allocation references") or not line.startswith("|"):
            result.append(line)
            continue
        cells = [cell.strip() for cell in line.strip("|").split("|")]
        if headers is None:
            headers = cells
            old = headers.index("Native64 applicability") if "Native64 applicability" in headers else len(headers)
            result.append("| " + " | ".join(cells[:old] + ["Native64 applicability", "Native64 rationale"]) + " |")
            continue
        if len(cells) != len(headers):
            raise ValueError(f"{section}: malformed inventory row")
        cells = cells[:old]
        if all(re.fullmatch(r":?-{3,}:?", cell) for cell in cells):
            result.append("| " + " | ".join(cells + ["---", "---"]) + " |")
            continue
        status = "needs audit"
        reason = "Original allocation/region needs native ownership, lifetime and reader/writer audit; no filename-based exclusion."
        if section == "BSS storage":
            if observed is not None:
                lo, hi = (int(value, 16) for value in cells[0].strip("`").split(".."))
                coverage = bytearray(hi - lo)
                names = set()
                for start, end, name in observed:
                    a, b = max(start, lo), min(end, hi)
                    if a < b:
                        coverage[a - lo:b - lo] = b"\1" * (b - a)
                        names.add(name)
                covered = sum(coverage)
                cells[3] = f"{covered}/{hi - lo}"
                cells[4] = ", ".join(f"`{name}`" for name in sorted(names)) or "unresolved: no static observation"
                covered_total += covered
                extent_total += hi - lo
                fully += covered == hi - lo
                partial += 0 < covered < hi - lo
                unobserved += covered == 0
            covered, total = map(int, cells[3].split("/"))
            names = re.findall(r"`([^`]+)`", cells[4])
            statuses = {applicability[name][0] for name in names}
            if covered == total and names and statuses <= {"yes", "canonicalize"}:
                status = "canonicalize" if "canonicalize" in statuses else "yes"
                reason = "Fully covered by named observations; compare their semantic values/identities, not original byte layout."
            elif covered == total and names and statuses == {"no"}:
                status = "no"
                reason = "Only observations with evidenced native64 inapplicability cover this declaration; see their contracts."
            else:
                reason = "Unobserved bytes, unresolved meanings or mixed applicability remain; byte overlap alone is not native64 equivalence."
        result.append("| " + " | ".join(cells + [status, reason]) + " |")
    return "\n".join(result) + "\n"



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group(required=True)
    inputs.add_argument("--decomp", type=Path)
    inputs.add_argument("--existing", type=Path, help="annotate the checked-in storage inventory without re-importing source evidence")
    parser.add_argument("--layout", required=True, type=Path,
                        help="check-semantic binary; queried with --static-layout")
    parser.add_argument("--check", type=Path, help="compare with an existing inventory instead of printing")
    parser.add_argument("--output", type=Path, help="write the generated inventory instead of stdout")
    args = parser.parse_args()
    native_output = subprocess.run([str(args.layout.resolve()), "--native64"], check=True,
                                   text=True, stdout=subprocess.PIPE).stdout
    applicability = {}
    for row in native_output.splitlines():
        name, status, reason = row.split("\t")
        applicability[name] = (status, reason)
    # Expand only explicit static mappings from the compiled registry. Heap
    # offsets are intentionally not treated as absolute addresses.
    output = subprocess.run([str(args.layout.resolve()), "--static-layout"], check=True,
                            text=True, stdout=subprocess.PIPE).stdout
    observed = []
    for row in output.splitlines():
        base, stride, count, offset, size, name = row.split("\t")
        for k in range(int(count)):
            address = int(base, 16) + k * int(stride) + int(offset)
            observed.append((address, address + int(size), name))
    if args.existing:
        content = annotate_native64(args.existing.read_text(), applicability, observed)
        if args.check:
            if args.check.read_text() != content:
                raise SystemExit(f"{args.check}: native64 applicability is stale")
        elif args.output:
            args.output.write_text(content)
        else:
            print(content, end="")
        return
    decomp = args.decomp.resolve()
    spans = []
    sources = {}
    extents = []
    for source in sorted((decomp / "src/bss").glob("*.c")):
        text = source.read_text()
        relative = source.relative_to(decomp).as_posix()
        sources[relative] = hashlib.sha256(text.encode()).hexdigest()
        extent = EXTENT.search(text)
        if not extent:
            raise SystemExit(f"{relative}: no declared BSS extent")
        lo, hi = (int(address, 16) for address in extent.groups())
        extents.append((lo, hi, relative))
        declarations = []
        masked = LEXEME.sub(lambda match: "".join("\n" if c == "\n" else " " for c in match[0]), text)
        for line, content in enumerate(masked.splitlines(), 1):
            declaration = DECLARATION.fullmatch(content.rstrip())
            function = FUNCTION_POINTER.fullmatch(content.rstrip())
            if function:
                kind, name, arguments = function.groups()
                kind, shape = kind.strip() + " (*)(" + arguments + ")", ""
            elif declaration:
                kind, pointer, name, shape = declaration.groups()
                kind += pointer.strip()
            else:
                if ";" in content and not content.lstrip().startswith(("}", "BSS_ALIAS(")):
                    raise SystemExit(f"{relative}:{line}: unparsed storage declaration: {content.strip()}")
                continue
            address = ADDRESS.search(name)
            if not address:
                raise SystemExit(f"{relative}:{line}: declaration has no source address: {content}")
            declarations.append((int(address[1], 16), name, kind.strip() + shape, line))
        declarations.sort()
        if not declarations or declarations[0][0] != lo:
            raise SystemExit(f"{relative}: unaccounted leading storage")
        for i, (address, name, kind, line) in enumerate(declarations):
            end = declarations[i + 1][0] if i + 1 < len(declarations) else hi
            if not lo <= address < end <= hi:
                raise SystemExit(f"{relative}:{line}: invalid/overlapping storage extent")
            spans.append((address, end, name, kind, relative, line))
    extents.sort()
    if not extents:
        raise SystemExit("No BSS source units")
    for previous, current in zip(extents, extents[1:]):
        if previous[1] != current[0]:
            raise SystemExit(f"BSS gap or overlap: {previous} then {current}")


    lines = ["# Semantic state inventory", "",
             "Generated by `tools/semantic_inventory.py --decomp PATH --layout build/modern/check-semantic`.", "",
             "This is an exhaustive **storage inventory**, not a claim of semantic completeness.",
             "BSS extents are declaration/address bounds from the decomp, not recovered gameplay counts.",
             "The original units explicitly retain unknown gaps, conflicting views and interior aliases.",
             "Observed bytes are the union of explicit static source mappings in the compiled registry;",
             "heap observations are not credited against unrelated static bytes. Full byte coverage does",
             "not establish meaning, canonicalize a pointer, exercise a transition, or justify an exclusion.",
             "Unknown meanings and unclassified storage remain audit work, including fully observed rows.", "",
             "Menus remain outside comparison. This inventory does not presume that an owner is menu-only",
             "or implementation-only from its filename. Such exclusions still need reader/writer evidence.", "",
             "## BSS storage", "",
             f"{len(spans)} declarations tile `0x{extents[0][0]:08x}..0x{extents[-1][1]:08x}` "
             f"({sum(end - start for start, end, *_ in spans):,} bytes), with no gaps or overlaps.", "",
             "| Range (end exclusive) | Declaration/type | Source | Observed bytes | Observation overlaps |",
             "|---|---|---|---:|---|"]
    covered_total = 0
    unobserved = fully = partial = 0
    for lo, hi, name, kind, source, line in sorted(spans):
        coverage = bytearray(hi - lo)
        names = set()
        for start, end, observation in observed:
            a, b = max(start, lo), min(end, hi)
            if a < b:
                coverage[a - lo:b - lo] = b"\1" * (b - a)
                names.add(observation)
        covered = sum(coverage)
        covered_total += covered
        if not covered:
            unobserved += 1
        elif covered == hi - lo:
            fully += 1
        else:
            partial += 1
        overlaps = ", ".join(f"`{name}`" for name in sorted(names)) or "unresolved: no static observation"
        lines.append(f"| `{lo:08x}..{hi:08x}` | `{name}` / `{kind}` | "
                     f"`{source}:{line}` | {covered}/{hi - lo} | {overlaps} |")
    lines += ["", f"Observed-byte accounting: **{covered_total:,} / "
              f"{sum(end - start for start, end, *_ in spans):,} bytes**; "
              f"{fully} fully observed declarations, {partial} partially observed, {unobserved} unobserved.", "",
              "## Initialized storage inventory", "",
              "Every region classified `data` in the source data map is listed below. The map itself",
              "states that unmapped bytes remain unclassified; this is not an exhaustive initialized-RAM audit.",
              "Constant tables and live state can share a region. No region is excluded merely because it",
              "was unchanged in a replay. The descriptions are source evidence, not completed dispositions.", "",
              "| Address | Bytes | Original classification evidence |", "|---|---:|---|"]
    data_map = decomp / "data-map.txt"
    sources["data-map.txt"] = hashlib.sha256(data_map.read_bytes()).hexdigest()
    for row in data_map.read_text().splitlines():
        match = re.fullmatch(r"([0-9a-fA-F]{8})\s+(\d+)\s+data\s+(.*)", row)
        if match:
            address, size, description = match.groups()
            lines.append(f"| `{address}` | {size} | {description.replace('|', '&#124;')} |")

    lines += ["", "## Dynamic allocation references", "",
              "Every primary allocator reference inside a function body in `src/**/*.c` is listed.",
              "This includes menus and SDK paths: caller reachability, lifetime, reuse, aliases and",
              "canonical pool identity still need a disposition. An observed root does not prove that",
              "all allocations made by its constructor are observed. Reallocators, overlay source outside",
              "`src/`, indirect allocation calls and externally allocated resources are not enumerated here.", "",
              "| Original source | Allocation expression |", "|---|---|"]
    allocations = 0
    for source in sorted((decomp / "src").rglob("*.c")):
        text = source.read_text()
        masked = LEXEME.sub(lambda match: "".join("\n" if c == "\n" else " " for c in match[0]), text)
        for match in ALLOCATOR.finditer(masked):
            if masked[:match.start()].count("{") <= masked[:match.start()].count("}"):
                continue
            depth, end = 1, match.end()
            while end < len(masked) and depth:
                depth += (masked[end] == "(") - (masked[end] == ")")
                end += 1
            if depth:
                raise SystemExit(f"{source}: unclosed allocator expression")
            expression = " ".join(text[match.start():end].split()).replace("|", "&#124;")
            relative = source.relative_to(decomp).as_posix()
            sources[relative] = hashlib.sha256(text.encode()).hexdigest()
            line = text.count("\n", 0, match.start()) + 1
            lines.append(f"| `{relative}:{line}` | `{expression}` |")
            allocations += 1
    lines += ["", f"{allocations} allocator references. This count is independent of how many are exercised.", "",
              "## Import provenance", "", "| Source | SHA-256 |", "|---|---|"]
    lines += [f"| `{source}` | `{digest}` |" for source, digest in sorted(sources.items())]
    content = annotate_native64("\n".join(lines) + "\n", applicability)
    if args.check:
        if args.check.read_text() != content:
            raise SystemExit(f"{args.check}: inventory is stale for these source/layout inputs")
        print(f"inventory: {len(spans)} BSS declarations, {allocations} allocator references; exact regenerated match")
    elif args.output:
        args.output.write_text(content)
    else:
        print(content, end="")


if __name__ == "__main__":
    main()
