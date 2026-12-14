#!/usr/bin/env python3
"""Build an offline HTML browser from the two generated semantic catalogues.

Only the Markdown subset emitted by semantic.c and semantic_inventory.py is
accepted. Summary/detail mismatches are errors, not silently missing entries.
No runtime results or semantic interpretations are invented by this renderer.
"""

import argparse
import html
import json
import re
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
INLINE = re.compile(r"`([^`]+)`|\*\*([^*]+)\*\*")
SECTION = re.compile(r"^## (.+)$", re.M)
DETAIL = re.compile(r"^### `([^`]+)`\s*$", re.M)
SEPARATOR = re.compile(r":?-{3,}:?")


def inline(text, links):
    result = []
    end = 0
    for match in INLINE.finditer(text):
        result.append(html.escape(html.unescape(text[end:match.start()])))
        code, bold = match.groups()
        value = html.escape(html.unescape(code if code is not None else bold))
        if code is not None:
            value = f"<code>{value}</code>"
            if code in links:
                value = f'<a href="#{html.escape(links[code], quote=True)}">{value}</a>'
        else:
            value = f"<strong>{value}</strong>"
        result.append(value)
        end = match.end()
    result.append(html.escape(html.unescape(text[end:])))
    return "".join(result)


def prose(text, links):
    """Render emitted paragraphs and nested bullet lists; never allow raw HTML."""
    lines = text.strip().splitlines()
    result = []
    index = 0
    while index < len(lines):
        if not lines[index].strip():
            index += 1
            continue
        if lines[index].startswith("- "):
            result.append("<ul>")
            while index < len(lines) and lines[index].startswith("- "):
                result.append("<li>" + inline(lines[index][2:], links))
                index += 1
                if index < len(lines) and lines[index].startswith("  - "):
                    result.append("<ul>")
                    while index < len(lines) and lines[index].startswith("  - "):
                        result.append("<li>" + inline(lines[index][4:], links) + "</li>")
                        index += 1
                    result.append("</ul>")
                result.append("</li>")
            result.append("</ul>")
        else:
            paragraph = []
            while index < len(lines) and lines[index].strip() and not lines[index].startswith("- "):
                if lines[index].startswith(("#", "|", "  - ")):
                    raise ValueError(f"Unsupported generated Markdown: {lines[index]}")
                paragraph.append(lines[index])
                index += 1
            result.append("<p>" + inline(" ".join(paragraph), links) + "</p>")
    return "\n".join(result)


def cells(line):
    return [cell.strip() for cell in line.strip().strip("|").split("|")]


def parse_document(text, prefix):
    headings = list(SECTION.finditer(text))
    if not headings:
        raise ValueError("Catalogue has no sections")
    intro = text[:headings[0].start()].split("\n", 1)[1]
    sections = []
    for index, heading in enumerate(headings):
        name = heading[1]
        key = prefix + "-" + re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
        body = text[heading.end():headings[index + 1].start() if index + 1 < len(headings) else len(text)]
        details = list(DETAIL.finditer(body))
        overview = body[:details[0].start()] if details else body
        lines = overview.splitlines()
        table_start = next((i for i, line in enumerate(lines) if line.startswith("|")), None)
        if table_start is None or table_start + 1 >= len(lines):
            raise ValueError(f"{name}: missing table")
        headers = cells(lines[table_start])
        if len(headers) != len(cells(lines[table_start + 1])) or not all(
                SEPARATOR.fullmatch(cell) for cell in cells(lines[table_start + 1])):
            raise ValueError(f"{name}: invalid table separator")
        table_end = table_start + 2
        rows = []
        while table_end < len(lines) and lines[table_end].startswith("|"):
            row = cells(lines[table_end])
            if len(row) != len(headers):
                raise ValueError(f"{name}: expected {len(headers)} columns: {row}")
            rows.append(row)
            table_end += 1
        contracts = {}
        for item, detail in enumerate(details):
            if detail[1] in contracts:
                raise ValueError(f"{name}: duplicate details for {detail[1]}")
            contracts[detail[1]] = body[detail.end():details[item + 1].start() if item + 1 < len(details) else len(body)]
        if name in ("Observations", "Outputs") and not details:
            raise ValueError(f"{name}: missing detail contracts")
        if details and set(contracts) != {row[0].strip("`") for row in rows}:
            raise ValueError(f"{name}: summary rows and detail sections disagree")
        records = []
        identities = set()
        for row in rows:
            title = row[0].strip("`")
            identity = key + ":" + title
            # Multiple allocator calls may share a source line. Preserve every row.
            while identity in identities:
                identity += ":next"
            identities.add(identity)
            contract = contracts.get(title)
            tag = ""
            if name == "Observations":
                meaning = re.search(r"^- Meaning: (.+)$", contract, re.M)
                if not meaning:
                    raise ValueError(f"{title}: missing meaning status")
                tag = meaning[1]
            elif name == "Audit inventory":
                tag = row[3]
            elif name == "BSS storage":
                observed, total = map(int, row[3].split("/"))
                tag = "unobserved" if not observed else "fully observed" if observed == total else "partially observed"
            elif name == "Outputs":
                tag = row[1]
            applicability = row[headers.index("Native64 applicability")] if "Native64 applicability" in headers else None
            if applicability is not None and applicability not in ("yes", "canonicalize", "no", "needs audit"):
                raise ValueError(f"{title}: invalid Native64 applicability {applicability!r}")
            records.append({"id": identity, "title": title, "cells": row,
                            "contract": contract, "tag": tag, "native64": applicability})
        sections.append({"id": key, "title": name, "headers": headers, "records": records,
                         "notes": "\n".join(lines[:table_start] + lines[table_end:])})
    return intro, sections


def generate(registry, inventory, template):
    registry_intro, sections = parse_document(registry, "registry")
    inventory_intro = ""
    if inventory is not None:
        inventory_intro, storage = parse_document(inventory, "inventory")
        sections.extend(storage)
    links = {record["title"]: record["id"] for section in sections[:2] for record in section["records"]}
    for section in sections:
        section["notes"] = prose(section["notes"], links)
        for record in section["records"]:
            contract = record.pop("contract")
            record["detail"] = prose(contract, links) if contract is not None else (
                "<dl>" + "".join(f"<dt>{inline(header, {})}</dt><dd>{inline(value, links)}</dd>"
                                  for header, value in zip(section["headers"], record["cells"])) + "</dl>")
            record["cells"] = [inline(value, {}) for value in record["cells"]]
    payload = json.dumps({"sections": sections, "registryIntro": prose(registry_intro, links),
                          "inventoryIntro": prose(inventory_intro, links)}, ensure_ascii=True, separators=(",", ":"))
    # Embedded JSON must not terminate its script element, including source text
    # such as </script>. Escaping '<' also covers HTML parser comment states.
    payload = payload.replace("<", "\\u003c").replace(">", "\\u003e").replace("&", "\\u0026")
    if template.count("@@CATALOGUE_DATA@@") != 1:
        raise ValueError("HTML template must contain one data placeholder")
    return template.replace("@@CATALOGUE_DATA@@", payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--registry", type=Path, default=ROOT / "build/semantic-registry.md")
    parser.add_argument("--inventory", type=Path, help="include a storage audit from semantic_inventory.py")
    parser.add_argument("--output", type=Path, default=ROOT / "build/semantic-catalogue.html")
    args = parser.parse_args()
    document = generate(args.registry.read_text(), args.inventory.read_text() if args.inventory else None,
                        Path(__file__).with_suffix(".html").read_text())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(document)
    print(f"Semantic HTML catalogue: {args.output}")


if __name__ == "__main__":
    main()
