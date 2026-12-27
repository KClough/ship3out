# prof2.py elf prof.txt skip [top]: profile split by the game's phase (third column)
import bisect, collections, subprocess, sys
elf, prof = sys.argv[1], sys.argv[2]
skip = float(sys.argv[3]); top = int(sys.argv[4]) if len(sys.argv) > 4 else 12
import re
MS = 40.0
for l in open(prof.replace("prof.txt","log.txt"), errors="ignore"):
    m = re.match(r"RACE .*: ([0-9.]+) ms/update", l)
    if m: MS = float(m.group(1))
out = subprocess.run(['arm-none-eabi-nm', '-n', '--defined-only', elf], capture_output=True, text=True).stdout
syms = sorted((int(p[0], 16), p[2]) for p in (l.split() for l in out.splitlines()) if len(p) >= 3 and p[1] in 'tTwW')
addrs = [a for a, n in syms]
def f(x):
    if x < 0x01000000: return 'low/BIOS'
    i = bisect.bisect_right(addrs, x) - 1
    return syms[i][1] if i >= 0 else '?'
names = {0: 'other', 1: 'logic', 2: 'scene build', 3: 'submit', 4: 'frame end', 5: 'model jobs', 6: 'sound', 7: 'report'}
lines = [l.split() for l in open(prof) if len(l.split()) == 3]
lines = lines[int(len(lines) * skip):]
lines = [l for l in lines if l[2] != '7']
N = len(lines); print(N, 'samples (report excluded)')
by = collections.defaultdict(collections.Counter)
for pc, lr, ph in lines: by[int(ph)][f(int(pc, 16))] += 1
for ph in sorted(by, key=lambda k: -sum(by[k].values())):
    n = sum(by[ph].values())
    print(f'\n== {names.get(ph, ph)}: {100*n/N:.1f}% ({MS*n/N:.1f} ms of {MS})')
    for k, m in by[ph].most_common(top): print(f'  {100*m/N:5.1f}% {k}')
