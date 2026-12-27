# hotlines.py elf prof.txt func [skip]: source lines of the samples in one function
import bisect, collections, subprocess, sys
elf, prof, fn = sys.argv[1:4]; skip = float(sys.argv[4]) if len(sys.argv) > 4 else 0.2
out = subprocess.run(['arm-none-eabi-nm', '-n', '-S', '--defined-only', elf], capture_output=True, text=True).stdout
lo = hi = None
for l in out.splitlines():
    p = l.split()
    if len(p) == 4 and p[3] == fn: lo = int(p[0], 16); hi = lo + int(p[1], 16)
lines = [l.split() for l in open(prof) if len(l.split()) >= 2]
lines = lines[int(len(lines) * skip):]
c = collections.Counter(int(l[0], 16) for l in lines if lo <= int(l[0], 16) < hi)
pcs = sorted(c)
res = subprocess.run(['arm-none-eabi-addr2line', '-e', elf] + [hex(x) for x in pcs], capture_output=True, text=True).stdout.splitlines()
byline = collections.Counter()
for pc, src in zip(pcs, res): byline[src.split('/')[-1].split(' ')[0]] += c[pc]
print(sum(c.values()), 'samples in', fn)
for k, n in byline.most_common(25): print(f'{n:5d} {k}')
