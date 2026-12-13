#!/usr/bin/env python3
"""Diff every picture desync a run screenshotted, and show where they differ.

A split `ship3out --view e,l` writes one pair of frames per picture divergence episode
into the `desync` subfolder of the screenshots directory (`e001-e.ppm` and
`e001-l.ppm`), replacing the previous run's pairs. This writes into `desync/diffs/`:

    e001/report.txt      the pixels, in the units the hardware works in
    e001/diff_map.png    the whole frame, dimmed, with the differing pixels lit
    e001/crop_X_Y.png    one magnified side-by-side per cluster

Run it with no arguments after a session, or point it at another folder:

    tools/desync_diff.py /path/to/desync
    tools/desync_diff.py --limit 8 --zoom 24

Three things it prints that a bare "N pixels differ" does not, each of which
has named a real defect:

- **The five-bit values.**  VRAM holds five bits per component and the display
  widens them, so a delta of 8, 9 or 16 in a screenshot is *one step* in the
  framebuffer.  Printed as (r,g,b) pairs with the delta, a one-step difference
  is obvious and a real colour error is not mistaken for one.
- **Which channels moved, and which way.**  Dithering a primitive flips the
  channels near a truncation boundary and leaves the others; an interpolator
  that floors where the reference rounds moves every channel the same way.
- **The neighbourhood.**  A lone pixel says nothing about what drew it; the
  crop says whether it sits on an edge, in a gradient, or alone in a flat area.

Needs Pillow and nothing else:

    uv venv /tmp/diffenv && uv pip install --python /tmp/diffenv/bin/python pillow
"""

import argparse
import os
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

# The display's widening of a five-bit component, as gpu.c does it.  Inverting
# it is exact for every value the framebuffer can hold, so a value that is not
# in the table did not come out of the framebuffer and is not guessed at.
EXPAND5 = {(v * 527 + 23) >> 6: v for v in range(32)}

EPISODE = re.compile(r"e(?P<n>\d+)-(?P<tag>[A-Za-z0-9]+)\.ppm$")


def five_bit(rgb):
    """The framebuffer value behind a displayed pixel, or None if it is not one."""
    got = []
    for c in rgb[:3]:
        v = EXPAND5.get(c)
        if v is None:
            return None
        got.append(v)
    return tuple(got)


def load(path):
    img = Image.open(path).convert("RGB")
    return img, img.load()


def differences(pa, pb, size):
    w, h = size
    out = []
    for y in range(h):
        for x in range(w):
            a, b = pa[x, y], pb[x, y]
            if a != b:
                out.append((x, y, a, b))
    return out


def clusters(diffs, pad):
    """Group pixels whose crops would overlap, so one artifact makes one crop."""
    groups = []
    for d in diffs:
        x, y = d[0], d[1]
        for g in groups:
            if any(abs(x - e[0]) <= pad * 2 and abs(y - e[1]) <= pad * 2 for e in g):
                g.append(d)
                break
        else:
            groups.append([d])
    merged = True
    while merged:
        merged = False
        for i in range(len(groups)):
            for j in range(i + 1, len(groups)):
                if any(abs(a[0] - b[0]) <= pad * 2 and abs(a[1] - b[1]) <= pad * 2
                       for a in groups[i] for b in groups[j]):
                    groups[i] += groups.pop(j)
                    merged = True
                    break
            if merged:
                break
    return groups


def report(diffs, name_a, name_b, out):
    print(f"{len(diffs)} differing pixels: {name_a} against {name_b}", file=out)
    if not diffs:
        return
    print(f"{'x':>5} {'y':>5}  {'A rgb':>13} {'B rgb':>13}  "
          f"{'A 5-bit':>11} {'B 5-bit':>11}  delta", file=out)
    # Two pictures that share nothing -- a blank against a race scene -- list
    # 131,072 rows, and nobody reads row 500.  The first rows say what kind of
    # difference it is; the count says how much of it there is.
    listed = 0
    for x, y, a, b in diffs:
        if listed == 64:
            print(f"  ... {len(diffs) - listed} more rows not listed", file=out)
            break
        fa, fb = five_bit(a), five_bit(b)
        if fa and fb:
            d = tuple(q - p for p, q in zip(fa, fb))
            five = f"{str(fa):>11} {str(fb):>11}  {d[0]:+d},{d[1]:+d},{d[2]:+d}"
        else:
            five = f"{'--':>11} {'--':>11}  not framebuffer values"
        print(f"{x:>5} {y:>5}  {str(a):>13} {str(b):>13}  {five}", file=out)
        listed += 1


def crop_pair(img_a, img_b, group, pad, zoom, label_a, label_b):
    """Side-by-side zoom of one cluster, with every differing pixel outlined."""
    xs = [d[0] for d in group]
    ys = [d[1] for d in group]
    x0 = max(0, min(xs) - pad)
    y0 = max(0, min(ys) - pad)
    x1 = min(img_a.width, max(xs) + pad + 1)
    y1 = min(img_a.height, max(ys) + pad + 1)
    box = (x0, y0, x1, y1)
    cw, ch = (x1 - x0) * zoom, (y1 - y0) * zoom

    LABEL = 12
    GAP = 4
    out = Image.new("RGB", (cw * 2 + GAP, ch + LABEL), (24, 24, 24))
    for i, (img, label) in enumerate(((img_a, label_a), (img_b, label_b))):
        # Nearest magnification, as the affine map it is: resize(..., NEAREST)
        # in Ubuntu's python3-pil 12.1.1 build returns NULL without touching
        # the pixels, and transform's nearest samples the same pixel.
        pane = img.crop(box).transform(
            (cw, ch), Image.AFFINE, (1 / zoom, 0, 0, 0, 1 / zoom, 0),
            resample=Image.NEAREST)
        ox = i * (cw + GAP)
        out.paste(pane, (ox, LABEL))
        draw = ImageDraw.Draw(out)
        draw.text((ox + 2, 1), f"{label} @ {x0},{y0}", fill=(220, 220, 220))
        # The differing pixels, outlined rather than filled: the colour under
        # the marker is the thing being looked at.
        for x, y, _, _ in group:
            px, py = ox + (x - x0) * zoom, LABEL + (y - y0) * zoom
            draw.rectangle([px, py, px + zoom - 1, py + zoom - 1],
                           outline=(255, 0, 255))
    return out


def diff_map(img_a, diffs):
    """The whole frame, dimmed, with the differing pixels lit -- where to look."""
    out = Image.eval(img_a, lambda c: c // 3)
    px = out.load()
    for x, y, _, _ in diffs:
        px[x, y] = (255, 0, 255)
    return out


def episodes(directory):
    """Every screenshot pair the run wrote, by episode number."""
    found = {}
    for entry in sorted(os.listdir(directory)):
        m = EPISODE.match(entry)
        if m:
            found.setdefault(int(m.group("n")), {})[m.group("tag")] = os.path.join(directory, entry)
    return found


def compare(path_a, path_b, args, out_dir):
    """Report one pair, write its crops, and say whether they differed."""
    img_a, pa = load(path_a)
    img_b, pb = load(path_b)
    if img_a.size != img_b.size:
        sys.exit(f"different sizes: {img_a.size} against {img_b.size}")

    name_a, name_b = os.path.basename(path_a), os.path.basename(path_b)
    diffs = differences(pa, pb, img_a.size)
    print(f"{len(diffs)} differing pixels: {name_a} against {name_b}")
    if not diffs:
        # Nothing to look at: the pictures agree, and a crop of an agreement
        # is not evidence of anything.
        return False
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "report.txt"), "w") as out:
        print(f"{name_a} against {name_b}", file=out)
        report(diffs, name_a, name_b, out)

    # Clustering is quadratic in the group count, and two pictures that share
    # nothing -- a blank against a race scene -- make a group per pixel.
    if len(diffs) > 4096:
        print("not clustering: more than 4096 differing pixels")
    else:
        groups = clusters(diffs, args.pad)
        print(f"{len(groups)} cluster(s):")
        for g in groups:
            xs = [d[0] for d in g]
            ys = [d[1] for d in g]
            print(f"  {len(g):>3} pixel(s) in x {min(xs)}..{max(xs)}, y {min(ys)}..{max(ys)}")
        for g in groups[:args.limit]:
            xs = [d[0] for d in g]
            ys = [d[1] for d in g]
            path = os.path.join(out_dir, f"crop_{min(xs)}_{min(ys)}.png")
            crop_pair(img_a, img_b, g, args.pad, args.zoom,
                      name_a.split("-")[0], name_b.split("-")[0]).save(path)
        if len(groups) > args.limit:
            print(f"  ({len(groups) - args.limit} more cluster(s) not drawn)")
    diff_map(img_a, diffs).save(os.path.join(out_dir, "diff_map.png"))
    return True


def default_directory():
    if sys.platform == "win32":
        local = os.environ.get("LOCALAPPDATA")
        if not local:
            return Path(__file__).resolve().parents[1] / "build/screenshots/desync"
        base = Path(local)
    elif sys.platform == "darwin":
        base = Path.home() / "Library/Application Support"
    else:
        base = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return base / "ship3out/screenshots/desync"


def main():
    ap = argparse.ArgumentParser(description="Diff the picture desyncs a session screenshotted.")
    ap.add_argument("directory", nargs="?", default=default_directory(),
                    help="comparison capture directory (default: screenshots/desync)")
    ap.add_argument("--out", help="where the per-episode folders go (default: DIRECTORY/diffs)")
    ap.add_argument("--zoom", type=int, default=16, help="crop magnification")
    ap.add_argument("--pad", type=int, default=12, help="pixels of neighbourhood around a cluster")
    ap.add_argument("--limit", type=int, default=32, help="most crops to write per episode")
    ap.add_argument("--fail-on-diff", action="store_true",
                    help="exit 1 when any episode differed, for a script to check")
    args = ap.parse_args()

    if not os.path.isdir(args.directory):
        sys.exit(f"{args.directory}: no such folder -- run a split session first")
    out_root = args.out or os.path.join(args.directory, "diffs")
    found = episodes(args.directory)
    if not found:
        sys.exit(f"{args.directory}: no eNNN-*.ppm pairs -- the pictures never diverged")

    # The reference is E when it is there, because that is what G is held
    # against; otherwise the first tag.
    differing = 0
    for n in sorted(found):
        panes = found[n]
        tags = sorted(panes)
        ref = "e" if "e" in panes else tags[0]
        others = [t for t in tags if t != ref]
        if not others:
            print(f"e{n:03d}: only {ref} was screenshotted, nothing to compare")
            continue
        for tag in others:
            print(f"\n== e{n:03d} {ref} against {tag}")
            if compare(panes[ref], panes[tag], args, os.path.join(out_root, f"e{n:03d}")):
                differing += 1
            else:
                print("  the pictures agree; nothing written")

    print(f"\n{len(found)} episode(s), {differing} with a difference; "
          f"diffs under {out_root}")
    return 1 if differing and args.fail_on_diff else 0


if __name__ == "__main__":
    sys.exit(main())
