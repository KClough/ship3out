"""Consumer-visible safety boundaries of the generated documentation browser."""

import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("catalogue", ROOT / "tools/semantic_html.py")
catalogue = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(catalogue)
INVENTORY_SPEC = importlib.util.spec_from_file_location("inventory", ROOT / "tools/semantic_inventory.py")
inventory = importlib.util.module_from_spec(INVENTORY_SPEC)
INVENTORY_SPEC.loader.exec_module(inventory)

REGISTRY = """# Registry

Definition inventory, not a passing run.

## Observations

| Name | Subsystem |
| --- | --- |
| `ship.position` | physics |

### `ship.position`

Position, not velocity.

- Meaning: established
- Sources:
  - I: guest source
  - M: not implemented
"""
INVENTORY = """# Inventory

Unresolved storage stays visible.

## BSS storage

| Range | Declaration | Source | Observed bytes | Overlap |
| --- | --- | --- | --- | --- |
| `80100000..80100004` | `state` | `source.c:1` | 4/4 | `ship.position` |
"""


class CatalogueBoundaries(unittest.TestCase):
    def test_missing_contract_is_an_error(self):
        source = REGISTRY.replace("| `ship.position` | physics |", "| `ship.position` | physics |\n| `ship.velocity` | physics |")
        with self.assertRaisesRegex(ValueError, "summary rows and detail sections disagree"):
            catalogue.parse_document(source, "registry")

    def test_duplicate_contract_is_an_error(self):
        source = REGISTRY + "\n### `ship.position`\n\nA conflicting definition.\n"
        with self.assertRaisesRegex(ValueError, "duplicate details"):
            catalogue.parse_document(source, "registry")

    def test_malformed_table_cannot_drop_a_field(self):
        source = INVENTORY.replace("| 4/4 |", "| 4/4 | unexpected column |")
        with self.assertRaisesRegex(ValueError, "expected 5 columns"):
            catalogue.parse_document(source, "inventory")

    def test_embedded_source_cannot_become_html_or_script(self):
        source = REGISTRY.replace("Position, not velocity.", '</script><img src=x onerror="alert(1)"> & `ship.position`.')
        document = catalogue.generate(source, INVENTORY, "<script>@@CATALOGUE_DATA@@</script>")
        self.assertEqual(document.count("</script>"), 1)
        payload = json.loads(document[len("<script>"):-len("</script>")])
        detail = payload["sections"][0]["records"][0]["detail"]
        self.assertIn("&lt;/script&gt;&lt;img", detail)
        self.assertNotIn("<img", detail)
        self.assertIn("not implemented", detail)
        overlap = payload["sections"][1]["records"][0]["detail"]
        self.assertIn('href="#registry-observations:ship.position"', overlap)

    def test_same_line_allocations_remain_distinct(self):
        source = """# Inventory
## Dynamic allocation references
| Source | Expression |
| --- | --- |
| `source.c:9` | `alloc(4)` |
| `source.c:9` | `alloc(8)` |
"""
        _, sections = catalogue.parse_document(source, "inventory")
        first, second = sections[0]["records"]
        self.assertNotEqual(first["id"], second["id"])
        self.assertEqual(first["cells"][1], "`alloc(4)`")
        self.assertEqual(second["cells"][1], "`alloc(8)`")

    def test_unavailable_exporter_is_not_inapplicable(self):
        source = REGISTRY.replace("| Subsystem |", "| Subsystem | Native64 applicability |")
        source = source.replace("| --- | --- |", "| --- | --- | --- |")
        source = source.replace("| physics |", "| physics | yes |")
        _, sections = catalogue.parse_document(source, "registry")
        record = sections[0]["records"][0]
        self.assertEqual(record["native64"], "yes")
        self.assertIn("M: not implemented", record["contract"])
        with self.assertRaisesRegex(ValueError, "invalid Native64 applicability"):
            catalogue.parse_document(source.replace("| yes |", "| probably |"), "registry")

    def test_storage_coverage_does_not_resolve_unknown_native_meaning(self):
        annotated = inventory.annotate_native64(INVENTORY, {"ship.position": ("canonicalize", "object identity")})
        _, sections = catalogue.parse_document(annotated, "inventory")
        self.assertEqual(sections[0]["records"][0]["native64"], "canonicalize")
        partial = inventory.annotate_native64(INVENTORY.replace("4/4", "3/4"), {"ship.position": ("yes", "position")})
        _, sections = catalogue.parse_document(partial, "inventory")
        self.assertEqual(sections[0]["records"][0]["native64"], "needs audit")
        unresolved_inventory = inventory.annotate_native64(INVENTORY, {"ship.position": ("needs audit", "unknown consumers")})
        _, sections = catalogue.parse_document(unresolved_inventory, "inventory")
        self.assertEqual(sections[0]["records"][0]["native64"], "needs audit")
        self.assertEqual(inventory.annotate_native64(annotated, {"ship.position": ("canonicalize", "object identity")}), annotated)

    def test_registry_split_refreshes_coverage_without_losing_source_evidence(self):
        # Adjacent/overlapping new observations replace a removed aggregate.
        observed = [(0x80100000, 0x80100002, "sound.left"),
                    (0x80100001, 0x80100004, "sound.right")]
        applicability = {"sound.left": ("yes", "gain"), "sound.right": ("yes", "gain")}
        refreshed = inventory.annotate_native64(INVENTORY, applicability, observed)
        _, sections = catalogue.parse_document(refreshed, "inventory")
        record = sections[0]["records"][0]
        self.assertEqual(record["cells"][2], "`source.c:1`")
        self.assertEqual(record["cells"][3], "4/4")  # Union, not summed overlaps.
        self.assertEqual(record["cells"][4], "`sound.left`, `sound.right`")
        self.assertEqual(record["native64"], "yes")
        reduced = inventory.annotate_native64(refreshed, applicability, observed[:1])
        _, sections = catalogue.parse_document(reduced, "inventory")
        self.assertEqual(sections[0]["records"][0]["cells"][3], "2/4")
        self.assertEqual(sections[0]["records"][0]["native64"], "needs audit")


if __name__ == "__main__":
    unittest.main()
