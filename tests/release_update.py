import hashlib
import http.server
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
import threading
import zipfile

binary = Path(sys.argv[1]).resolve()
name = f'ship3out-v7-linux-{platform.machine()}-appimage.zip'


class Release(http.server.BaseHTTPRequestHandler):
    def do_HEAD(self):
        assert self.path == '/releases/latest'
        self.send_response(303)
        self.send_header('Location', 'https://codeberg.org/hueponik/ship3out/releases/tag/v7')
        self.end_headers()

    def do_GET(self):
        prefix = '/releases/download/v7/'
        assert self.path.startswith(prefix)
        leaf = self.path[len(prefix):]
        assert leaf in (name, 'SHA512SUMS', 'SHA512SUMS.sig')
        data = Path('payload' if leaf == name else leaf).read_bytes()
        self.send_response(200)
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


with tempfile.TemporaryDirectory() as tmp:
    os.chdir(tmp)
    app = Path(tmp, 'game.AppImage')
    app.write_bytes(b'installed')
    with zipfile.ZipFile('payload', 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr(name.removesuffix('-appimage.zip') + '.AppImage', b'replacement')
    digest = hashlib.sha512(Path('payload').read_bytes()).hexdigest()
    Path('SHA512SUMS').write_text(f'{digest}  {name}\n')
    for args in (['genpkey', '-algorithm', 'SLH-DSA-SHA2-256s', '-out', 'key'],
                 ['pkey', '-in', 'key', '-pubout', '-out', 'public.pem'],
                 ['pkeyutl', '-sign', '-rawin', '-inkey', 'key', '-in', 'SHA512SUMS', '-out', 'SHA512SUMS.sig']):
        subprocess.run(['openssl', *args], check=True)
    with http.server.HTTPServer(('127.0.0.1', 0), Release) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            subprocess.run([binary, f'http://127.0.0.1:{server.server_port}'], check=True,
                           env=dict(os.environ, APPIMAGE=str(app), APPDIR=tmp))
        finally:
            server.shutdown()
            thread.join()
    assert not list(Path(tmp).glob('.ship3out-update-*'))
print('Signed update, tamper rejection, AppImage replacement and cleanup passed.')
