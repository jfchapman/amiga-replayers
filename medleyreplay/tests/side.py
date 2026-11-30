"""Side by side: python side.py module song voice [from] [count] [ticks]"""
import sys, subprocess, os
sys.path.insert(0, os.path.dirname(__file__))
from compare import TRACE, TOOL, MEDLEY, parse
mod, song, voice = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
start = int(sys.argv[4]) if len(sys.argv) > 4 else 0
count = int(sys.argv[5]) if len(sys.argv) > 5 else 20
ticks = start + count
path = mod if os.path.exists(mod) else os.path.join(MEDLEY, mod + '.mso')
ref = subprocess.run([sys.executable, os.path.join(TRACE, 'reference.py'), path, str(song), str(ticks)], capture_output=True, text=True).stdout
c, a = parse(ref)
_, b = parse(subprocess.run([TOOL, path, str(song), str(ticks), '--counter', '%X' % c], capture_output=True, text=True).stdout)
for t in range(start, min(ticks, len(a), len(b))):
    ra, rb = ' '.join(a[t].get(voice, ['-'])[:8]), ' '.join(b[t].get(voice, ['-'])[:8])
    print('%4d %s %-40s | %s' % (t, '  ' if ra == rb else '**', ra, rb))
