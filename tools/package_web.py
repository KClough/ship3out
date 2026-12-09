"""Publish an immutable browser runtime before updating the game page."""

from hashlib import file_digest, sha256
from os.path import relpath
from pathlib import Path
from shutil import copyfile
from sys import argv
from tempfile import TemporaryDirectory


def resolve_assets(root: Path) -> Path | None:
    return root if (root / 'manifest.txt').is_file() else None


def package(output: Path, files: list[Path]) -> None:
    root = Path(__file__).resolve().parents[1]
    digest = sha256()
    for path in sorted(files, key=lambda path: path.name):
        digest.update(path.name.encode() + b'\0')
        with path.open('rb') as source:
            digest.update(file_digest(source, 'sha256').digest())
    version = digest.hexdigest()[:24]
    runtime = output / 'runtime' / version
    runtime.parent.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=output) as directory:
        stage = Path(directory)
        if not runtime.exists():
            bundle = stage / 'bundle'
            bundle.mkdir()
            for path in files:
                copyfile(path, bundle / path.name)
            bundle.rename(runtime)
        html = (root / 'src/web/index.html').read_text(encoding='utf-8')
        page = stage / 'index.html'
        page.write_text(html.replace('@RUNTIME@', f'runtime/{version}'), encoding='utf-8')
        page.replace(output / 'index.html')
    (output / 'disc.html').unlink(missing_ok=True)
    asset_root = root / 'assets'
    assets = resolve_assets(asset_root)
    if assets:
        link = output / 'assets'
        try:
            link.symlink_to(relpath(assets, output.resolve()), target_is_directory=True)
        except FileExistsError:
            pass


if __name__ == '__main__':
    package(Path(argv[1]), [Path(name) for name in argv[2:]])
