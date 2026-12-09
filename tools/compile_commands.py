#!/usr/bin/env python3
"""Capture E, M and test compile variants from Make's dry run.

No flags are guessed, and no diagnostics are disabled. Multi-source compile/link
recipes become one entry per translation unit, with the other inputs removed.
"""

import argparse
import json
import shlex
import shutil
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    compiler = shlex.split(args.compiler)
    if not compiler:
        parser.error("empty compiler command")
    plan = subprocess.run(
        # Included .mk fragments are committed inputs and have no remake rules.
        ["make", "--no-print-directory", "-j1", "-B", "-n",
         "GENERATING_COMPDB=1", "all", "machine-m"],
        cwd=root, check=True, text=True, stdout=subprocess.PIPE,
    ).stdout.replace("\\\n", " ")
    entries = []
    seen = set()
    for line in plan.splitlines():
        # Make echoes recipe comments verbatim; they are not shell commands and
        # may contain unbalanced quotes ("the test's wall time").
        if line.lstrip().startswith("#"):
            continue
        command = shlex.split(line)
        if command[:len(compiler)] != compiler:
            continue
        sources = [arg for arg in command[len(compiler):]
                   if not arg.startswith("-") and Path(arg).suffix in (".c", ".cc", ".cpp")]
        if not sources:
            continue  # Object-only link commands are not translation units.
        output = command[command.index("-o") + 1] if "-o" in command else None
        for source in sources:
            arguments = []
            for index, arg in enumerate(command):
                if arg in sources and arg != source:
                    continue
                # Make's test recipes also pass archives, objects, headers and
                # linker scripts. They are not inputs to this source's AST.
                if (index >= len(compiler) and not arg.startswith("-")
                        and Path(arg).suffix in (".o", ".a", ".h", ".ld")
                        and command[index - 1] not in ("-include", "-imacros", "-o", "-MF", "-MT", "-MQ")):
                    continue
                arguments.append(arg)
            arguments[0] = shutil.which(arguments[0]) or arguments[0]
            entry = {"directory": str(root), "file": str(root / source),
                     "arguments": arguments}
            if output:
                entry["output"] = str(root / output)
            key = (entry["file"], tuple(arguments))
            if key not in seen:
                seen.add(key)
                entries.append(entry)
    if not entries:
        raise SystemExit("No compile commands found; check --compiler and Make's recipes")
    # clangd chooses one command per source. Prefer the production object over a
    # test's compile/link command, and the native64 ABI for converted overlays.
    # Keep every alternative.
    def preference(entry):
        source = Path(entry["file"]).relative_to(root).as_posix()
        native_overlay = source.startswith("src/modern/")
        arguments = entry["arguments"]
        return (source, "-c" not in arguments,
                native_overlay and "-DSHIP_NATIVE" not in arguments)

    entries.sort(key=preference)
    content = json.dumps(entries, indent=2) + "\n"
    path = root / "compile_commands.json"
    if not path.exists() or path.read_text() != content:
        with tempfile.NamedTemporaryFile(mode="w", dir=root / "build",
                                         prefix="compile_commands.", suffix=".json", delete=False) as pending:
            pending.write(content)
        Path(pending.name).replace(path)
    print(f"{path.name}: {len(entries)} commands, "
          f"{len({entry['file'] for entry in entries})} translation units")


if __name__ == "__main__":
    main()
