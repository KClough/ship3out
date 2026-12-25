#!/usr/bin/env python3
"""Stock PAL snapshot comparisons. Capture on Linux; review offline on any desktop or Android."""
import argparse
import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from threading import Lock
import webbrowser

from capture import BUILD, HERE, LIBRARY, RATES, Recording, build, require


def catalogue():
    paths = sorted(LIBRARY.glob('clip-*/clip.json'), key=lambda f: f.stat().st_mtime, reverse=True)
    return {p.parent.name: json.loads(p.read_text()) for p in paths}


def summary(c):
    return dict(id=c['id'], donor=c['donor'], track=c['track'], rate=c['rate'],
                save=c['start']+c['save'], length=len(c['gap'])-c['save']-1)


def frames(clips):
    for c in clips:
        for k in range(len(c['gap'])):
            yield f"{c['id']}/pal-{k}.jpg"
            if k > c['save']:
                yield f"{c['id']}/other-{k}.jpg"


def player(clips, inline=False):
    require(clips, 'No verified comparisons selected.')
    template = (HERE/'index.html').read_text()
    payload = json.dumps(clips, separators=(',', ':')).replace('<', '\\u003c')
    images = None
    if inline:
        images = {f: 'data:image/jpeg;base64,' + base64.b64encode((LIBRARY/f).read_bytes()).decode('ascii')
                  for f in frames(clips)}
    return template.replace('@@IMAGES@@', json.dumps(images)).replace('@@CLIPS@@', payload).encode()


def export(clips, output):
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.suffix.lower() == '.html':
        output.write_bytes(player(clips, inline=True))
    elif output.suffix.lower() == '.apk':
        with tempfile.TemporaryDirectory(dir=BUILD) as temp:
            assets = Path(temp)/'assets'
            assets.mkdir()
            (assets/'index.html').write_bytes(player(clips))
            for file in frames(clips):
                (assets/file).parent.mkdir(exist_ok=True)
                shutil.copyfile(LIBRARY/file, assets/file)
            subprocess.run(['bash', HERE/'package.sh', temp, output, BUILD/'review.p12'], check=True)
    else:
        raise ValueError('Choose an .html or .apk output.')
    print(output)


def serve(args):
    recordings = [Recording(p) for p in args.demos]
    clips = catalogue()
    capture_lock = Lock()

    class Studio(BaseHTTPRequestHandler):
        def reply(self, data, content_type, filename=None, status=200):
            self.send_response(status)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(data)))
            self.send_header('X-Content-Type-Options', 'nosniff')
            self.send_header('X-Frame-Options', 'SAMEORIGIN')
            self.send_header('Cache-Control', 'private, max-age=86400' if content_type == 'image/jpeg' else 'no-store')
            if filename:
                self.send_header('Content-Disposition', f'attachment; filename="{filename}"')
            self.end_headers()
            self.wfile.write(data)

        def respond(self, obj, status=200):
            self.reply(json.dumps(obj).encode(), 'application/json', status=status)

        def do_GET(self):
            if self.headers.get('Host') != address:
                return self.send_error(403)
            if self.path == '/':
                return self.reply((HERE/'studio.html').read_bytes(), 'text/html; charset=utf-8')
            if self.path == '/library':
                return self.respond(dict(recordings=[r.name for r in recordings], library=[summary(c) for c in clips.copy().values()]))
            if self.path == '/export/all' and clips:
                return self.reply(player(list(clips.copy().values()), True), 'text/html', 'rate-review.html')
            match = re.fullmatch(r'/(view|csv|export)/(clip-[\w-]+)(?:/((?:pal|other)-\d+\.jpg))?', self.path)
            if not match or match[2] not in clips:
                return self.send_error(404)
            action, name, image = match.groups()
            if image:
                path = LIBRARY/name/image
                if not path.is_file():
                    return self.send_error(404)
                return self.reply(path.read_bytes(), 'image/jpeg')
            if action == 'csv':
                return self.reply((LIBRARY/name/'steps.csv').read_bytes(), 'text/csv', name+'.csv')
            return self.reply(player([clips[name]], action == 'export'), 'text/html; charset=utf-8',
                              name+'.html' if action == 'export' else None)

        def do_POST(self):
            nonlocal clips
            if (self.headers.get('Host') != address or self.headers.get('Origin') != 'http://'+address
                    or self.headers.get_content_type() != 'application/json'):
                return self.send_error(403)
            if self.path not in ('/capture','/scan'):
                return self.send_error(404)
            try:
                size = int(self.headers.get('Content-Length', '0'))
                require(0 < size <= 8192, 'Invalid request size.')
                req = json.loads(self.rfile.read(size))
                require(isinstance(req, dict) and type(req.get('source')) is int and 0 <= req['source'] < len(recordings),
                        'Select a recording from this session.')
                recording = recordings[req['source']]
                with capture_lock:
                    if self.path == '/scan':
                        return self.respond(recording.describe())
                    fields = ('save','key','length','rate','lead')
                    require(all(type(req.get(k)) is int for k in fields) and isinstance(req.get('note'), str), 'Use integer ticks.')
                    clip = recording.capture(**{k:req[k] for k in fields}, note=req['note'][:450])
                    clips = {clip['id']: clip, **clips}
                    self.respond(summary(clip))
            except (ValueError, OSError, subprocess.SubprocessError) as e:
                self.respond({'error':str(e)}, 400)

        def log_message(self, fmt, *values):
            if self.command != 'GET' or not self.path.endswith('.jpg'):
                super().log_message(fmt, *values)

    with ThreadingHTTPServer(('127.0.0.1', args.port), Studio) as server:
        address = f'127.0.0.1:{server.server_port}'
        print(f'http://{address}/', flush=True)
        if not args.no_open:
            webbrowser.open('http://'+address+'/')
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    studio = commands.add_parser('serve', help='open the local desktop editor and viewer')
    studio.add_argument('demos', type=Path, nargs='*', help='Stock PAL .dmo recordings to offer in the editor')
    studio.add_argument('--port', type=int, default=8740)
    studio.add_argument('--no-open', action='store_true')
    scan = commands.add_parser('scan', help='list detected PAL contacts and tick range')
    scan.add_argument('demo', type=Path)
    capture = commands.add_parser('capture', help='add a verified comparison to the desktop library')
    capture.add_argument('demo', type=Path)
    capture.add_argument('--save', type=int, required=True, help='snapshot after this 1-based PAL update')
    capture.add_argument('--key', type=int, required=True, help='1-based PAL update at which to compare')
    capture.add_argument('--rate', type=int, choices=RATES, default=8)
    capture.add_argument('--length', type=int, default=25, help='PAL updates after the snapshot')
    capture.add_argument('--lead', type=int, default=12, help='PAL updates before the snapshot')
    capture.add_argument('--title', default='')
    capture.add_argument('--note', default='')
    commands.add_parser('list', help='list saved comparison IDs')
    pack = commands.add_parser('export', help='export a standalone HTML file or Android APK')
    pack.add_argument('output', type=Path)
    pack.add_argument('clips', nargs='*', help='comparison IDs in tour order; default: all, newest first')
    args = parser.parse_args()
    if args.command in ('list','export'):
        clips = catalogue()
        if args.command == 'list':
            for c in clips.values():
                print(json.dumps(summary(c), ensure_ascii=False))
        else:
            require(all(k in clips for k in args.clips), 'Unknown comparison ID. See list.')
            export([clips[k] for k in args.clips] if args.clips else list(clips.values()), args.output)
        return
    if args.command != 'serve' or args.demos:
        build()
    if args.command == 'serve':
        serve(args)
    elif args.command == 'scan':
        print(json.dumps(Recording(args.demo).describe(), indent=2, ensure_ascii=False))
    else:
        options = vars(args).copy()
        del options['command'], options['demo']
        print(json.dumps(summary(Recording(args.demo).capture(**options)), ensure_ascii=False))


if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, subprocess.SubprocessError) as e:
        sys.exit(str(e))
