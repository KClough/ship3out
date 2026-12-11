#!/usr/bin/env python3
"""Serve the Wasm game and, optionally, assets extracted from a server disc."""

import argparse
from contextlib import ExitStack
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import signal
import socket
import ssl
import subprocess
import sys
from tempfile import TemporaryDirectory
from threading import Thread

from package_web import resolve_assets


ROOT = Path(__file__).resolve().parents[1]


def stop_on_term(_signum, _frame):
    raise SystemExit(0)


class IsolatedHandler(SimpleHTTPRequestHandler):
    """Cross-origin isolation, which the game's shared-memory thread needs."""

    def end_headers(self) -> None:
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        super().end_headers()


def lan_address() -> str | None:
    """The address other machines reach this one on; connecting UDP sends nothing."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(('192.0.2.1', 9))
            return probe.getsockname()[0]
        except OSError:
            return None


def self_signed(directory: Path, hosts: list[str]) -> tuple[Path, Path]:
    """A certificate naming these hosts, made again when they change."""
    san = ','.join([f'IP:{host}' for host in hosts] + ['DNS:localhost'])
    cert, key, record = directory / 'cert.pem', directory / 'key.pem', directory / 'san.txt'
    if cert.is_file() and key.is_file() and record.is_file() and record.read_text() == san:
        return cert, key
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    made = subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '825',
                           '-keyout', str(key), '-out', str(cert), '-subj', '/CN=ship3out',
                           '-addext', f'subjectAltName={san}'], capture_output=True, text=True)
    if made.returncode:
        sys.exit(f'openssl could not make a certificate:\n{made.stderr}')
    record.write_text(san)
    print(f'Made a self-signed certificate for {san} in {directory}', flush=True)
    return cert, key


def extract(disc: Path, work: Path) -> Path:
    native = ROOT / 'build/ship3out'
    if not native.is_file():
        sys.exit(f'--disc imports with {native}; run make first')
    assets = work / 'extracted'
    subprocess.run([str(native), str(assets), '--import', str(disc)], check=True)
    return assets


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bind', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=8176)
    parser.add_argument('--https-port', type=int, default=8177)
    parser.add_argument('--cert', type=Path, help='enable HTTPS with this PEM certificate')
    parser.add_argument('--key', type=Path, help='PEM private key for --cert')
    parser.add_argument('--self-signed', type=Path, metavar='DIR',
                        help='enable HTTPS with a self-signed certificate kept in DIR, made if missing')
    parser.add_argument('--web', type=Path, default=ROOT / 'build/web')
    data = parser.add_mutually_exclusive_group()
    data.add_argument('--assets', type=Path, help='serve an extracted asset directory')
    data.add_argument('--disc', type=Path, help='extract and serve a CHD, CUE with its BINs, or disc ZIP')
    args = parser.parse_args()
    if not (args.web / 'index.html').is_file() or not (args.web / 'runtime').is_dir():
        parser.error(f'no browser build in {args.web}; run make wasm')
    if args.disc and (not args.disc.is_file() or args.disc.suffix.lower() not in {'.cue', '.chd', '.zip'}):
        parser.error('--disc must be a readable CHD, CUE or disc ZIP')
    if args.assets and not resolve_assets(args.assets):
        parser.error('--assets must contain manifest.txt')
    elif not args.assets and not args.disc:
        link = args.web / 'assets'
        if link.is_symlink():
            args.assets = resolve_assets(link.resolve())
    if bool(args.cert) != bool(args.key):
        parser.error('--cert and --key must be supplied together')
    if args.cert and args.self_signed:
        parser.error('--self-signed replaces --cert and --key')
    hosts = [args.bind]
    if args.bind in ('0.0.0.0', ''):
        hosts = ['127.0.0.1'] + [address for address in [lan_address()] if address and address != '127.0.0.1']
    if args.self_signed:
        args.cert, args.key = self_signed(args.self_signed, hosts)
    tls = None
    if args.cert:
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(args.cert, args.key)

    signal.signal(signal.SIGTERM, stop_on_term)

    with TemporaryDirectory(prefix='ship3out-web-') as directory:
        work = Path(directory)
        site = work / 'site'
        site.mkdir()
        for name in ('index.html', 'runtime'):
            (site / name).symlink_to((args.web / name).resolve(), target_is_directory=name == 'runtime')
        assets = extract(args.disc.resolve(), work) if args.disc else args.assets
        if args.disc:
            assets = resolve_assets(assets)
            if not assets:
                sys.exit('--disc did not produce a completed import')
        if assets:
            published = site / 'assets'
            published.mkdir()
            for name in ('manifest.txt', 'files', 'music'):
                path = assets / name
                if path.exists():
                    (published / name).symlink_to(path.resolve(), target_is_directory=path.is_dir())
            music = (assets / 'music').rglob('*')
            (published / 'music-index').write_text(
                ''.join(f'{path.relative_to(assets).as_posix()}\0' for path in music
                        if not path.is_symlink() and path.is_file()),
                encoding='utf-8')
        handler = partial(IsolatedHandler, directory=site)
        with ExitStack() as listeners:
            http = listeners.enter_context(ThreadingHTTPServer((args.bind, args.port), handler))
            if tls:
                https = listeners.enter_context(ThreadingHTTPServer((args.bind, args.https_port), handler))
                https.socket = tls.wrap_socket(https.socket, server_side=True, do_handshake_on_connect=False)
                Thread(target=https.serve_forever, daemon=True).start()
                listeners.callback(https.shutdown)
                for host in hosts:
                    print(f'Serving Ship3out at https://{host}:{https.server_port}/', flush=True)
            for host in hosts:
                print(f'Serving Ship3out at http://{host}:{http.server_port}/', flush=True)
            try:
                http.serve_forever()
            except KeyboardInterrupt:
                pass


if __name__ == '__main__':
    main()
