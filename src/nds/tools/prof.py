# usage: prof.py elf prof.txt [skip_fraction]
import bisect, collections, subprocess, sys
elf, prof = sys.argv[1], sys.argv[2]
skip = float(sys.argv[3]) if len(sys.argv) > 3 else 0
out = subprocess.run(['arm-none-eabi-nm', '-n', '--defined-only', elf], capture_output=True, text=True).stdout
syms = []
for l in out.splitlines():
    p = l.split()
    if len(p) >= 3 and p[1] in 'tTwW': syms.append((int(p[0], 16), p[2]))
syms.sort(); addrs = [a for a, n in syms]
def f(x):
    if x < 0x01000000: return 'ITCM/BIOS'
    i = bisect.bisect_right(addrs, x) - 1
    return syms[i][1] if i >= 0 else '?'
lines = [l.split() for l in open(prof) if len(l.split()) == 2]
lines = lines[int(len(lines) * skip):]
c = collections.Counter(); callers = collections.defaultdict(collections.Counter)
for pc, lr in lines:
    a = f(int(pc, 16)); c[a] += 1; callers[a][f(int(lr, 16))] += 1
N = len(lines); print(N, 'samples')
for k, n in c.most_common(int(sys.argv[4]) if len(sys.argv) > 4 else 30):
    top = ', '.join(f'{x}:{m}' for x, m in callers[k].most_common(3))
    print(f'{100*n/N:5.1f}% {k:28s} <- {top}')
