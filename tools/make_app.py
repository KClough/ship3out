"""Assemble a self-contained macOS .app bundle.

usage: make_app.py OUT.app Info.plist icon.icns EXECUTABLE [MACH-O ...]

The first Mach-O becomes CFBundleExecutable; every one goes in Contents/MacOS.
Each non-system dylib they load, directly or not, is copied into
Contents/Frameworks and referenced through @rpath. Everything is then signed
ad hoc, which Apple silicon requires of any binary install_name_tool changed.
Runs on macOS only: it needs otool, install_name_tool and codesign.
"""

from pathlib import Path
from shutil import copy2, copyfile, rmtree
from subprocess import run
from sys import argv, exit
from tempfile import mkdtemp

SYSTEM = ('/usr/lib/', '/System/')


def tool(*args: str) -> str:
    return run(args, capture_output=True, text=True, check=True).stdout


def dependencies(path: Path) -> list[str]:
    """The install names path loads, without its own id."""
    lines = tool('otool', '-L', str(path)).splitlines()[1:]
    names = [line.strip().split(' (')[0] for line in lines]
    own = tool('otool', '-D', str(path)).splitlines()[1:]
    return [name for name in names if name not in own]


def rpaths(path: Path) -> list[str]:
    lines = [line.strip() for line in tool('otool', '-l', str(path)).splitlines()]
    return [lines[i + 2].split()[1] for i, line in enumerate(lines)
            if line == 'cmd LC_RPATH' and i + 2 < len(lines)]


def resolve(name: str, loader: Path, executable: Path) -> Path:
    """Where an install name found by loader points on this machine."""
    def expand(prefix: str) -> str:
        return (prefix.replace('@loader_path', str(loader.parent))
                      .replace('@executable_path', str(executable.parent)))
    if name.startswith('@rpath/'):
        leaf = name[len('@rpath/'):]
        for prefix in rpaths(loader) + rpaths(executable) + [str(loader.parent)]:
            candidate = Path(expand(prefix)) / leaf
            if candidate.exists():
                return candidate.resolve()
        raise SystemExit(f'{loader}: cannot find {name}')
    candidate = Path(expand(name))
    if not candidate.exists():
        raise SystemExit(f'{loader}: cannot find {name}')
    return candidate.resolve()


def main() -> None:
    if len(argv) < 5:
        exit(__doc__)
    out, plist, icon = Path(argv[1]), Path(argv[2]), Path(argv[3])
    binaries = [Path(arg) for arg in argv[4:]]
    stage = Path(mkdtemp(dir=out.parent, prefix='app.'))
    try:
        app = stage / out.name
        macos, frameworks, resources = (app / 'Contents' / d for d in ('MacOS', 'Frameworks', 'Resources'))
        for directory in (macos, frameworks, resources):
            directory.mkdir(parents=True)
        copyfile(plist, app / 'Contents/Info.plist')
        copyfile(icon, resources / f'{binaries[0].stem}.icns')
        (app / 'Contents/PkgInfo').write_text('APPL????')

        # origin: the file each bundled image was copied from, for resolving
        # its own relative install names.
        origin: dict[Path, Path] = {}
        for binary in binaries:
            copy2(binary, macos / binary.name)
            origin[macos / binary.name] = binary.resolve()
        bundled: dict[Path, str] = {}  # source dylib -> its name in Frameworks
        needs_rpath: set[Path] = set()
        pending = list(origin)
        while pending:
            image = pending.pop()
            changes = []
            for name in dependencies(image):
                if name.startswith(SYSTEM):
                    continue
                source = resolve(name, origin[image], binaries[0].resolve())
                if source not in bundled:
                    leaf = source.name
                    if leaf in bundled.values():
                        raise SystemExit(f'two dylibs named {leaf}')
                    bundled[source] = leaf
                    target = frameworks / leaf
                    copy2(source, target)
                    target.chmod(0o755)
                    origin[target] = source
                    run(['install_name_tool', '-id', f'@rpath/{leaf}', str(target)], check=True)
                    pending.append(target)
                needs_rpath.add(image)
                if name != f'@rpath/{bundled[source]}':
                    changes += ['-change', name, f'@rpath/{bundled[source]}']
            if changes:
                run(['install_name_tool', *changes, str(image)], check=True)

        for image in needs_rpath:
            rpath = '@executable_path/../Frameworks' if image.parent == macos else '@loader_path'
            if rpath not in rpaths(image):
                run(['install_name_tool', '-add_rpath', rpath, str(image)], check=True)
        for image in origin:
            run(['codesign', '--force', '--sign', '-', str(image)], check=True)
        run(['codesign', '--force', '--sign', '-', str(app)], check=True)

        if out.exists():
            rmtree(out)
        app.rename(out)
    finally:
        rmtree(stage, ignore_errors=True)


if __name__ == '__main__':
    main()
