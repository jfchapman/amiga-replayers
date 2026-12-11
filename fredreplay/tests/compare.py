"""FredReplay against fred-trace's model of the original replayer: fredtrace's writes and synth
buffers, tick by tick, against fredmodel.py's. (fred-trace's tests/compare_model.py checks the model
against the original replayer itself: exact on every song of every rip.)

Usage: python fredreplay/tests/compare.py <fred-trace folder> [--tracer path] [--modland folder]
       [--ticks N] [--extra folder] [--extra-ticks N]

Every song of every rip in <modland>/FredMon for N ticks (default 10000); --extra: every .fred file
in a folder (e.g. fred-trace's random test songs, tests/fuzz.py --save) as song 0 (default 2000 ticks)."""
import glob, os, subprocess, sys

args = sys.argv[1:]


def opt(name, default):
    if name in args:
        i = args.index(name)
        v = args[i + 1]
        del args[i:i + 2]
        return v
    return default


ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
tracer = opt('--tracer', None)
modland = opt('--modland', r'I:\archive\modland\modules')
ticks = int(opt('--ticks', 10000))
extra = opt('--extra', None)
extra_ticks = int(opt('--extra-ticks', 2000))
if not args:
    sys.exit(__doc__)
sys.path.insert(0, args[0])
sys.path.insert(0, os.path.join(args[0], 'tools'))
from fredmodel import Model  # noqa: E402
from fredlayout import layout  # noqa: E402

if not tracer:
    found = glob.glob(os.path.join(ROOT, 'build', '**', 'fredtrace.exe'), recursive=True) + \
        glob.glob(os.path.join(ROOT, 'build', '**', 'fredtrace'), recursive=True)
    if not found:
        sys.exit('no fredtrace under build/: build it or give --tracer')
    tracer = max(found, key=os.path.getmtime)


def compare(path, song, n):
    """The first difference as (tick, what, model, library), or None."""
    data = open(path, 'rb').read()
    out = subprocess.run([tracer, path, str(song), str(n), '--waves'], capture_output=True, text=True).stdout.splitlines()
    m = Model(data, song)
    for t in range(n):
        want = ('%d %s' % (t, ' '.join(m.tick()))).rstrip()
        got = out[2 * t].rstrip() if 2 * t < len(out) else '(none)'
        if want != got:
            return t, 'writes', want, got
        waves = 'w ' + ' '.join(bytes(v.buf).hex().upper() for v in m.voices)
        got = out[2 * t + 1] if 2 * t + 1 < len(out) else '(none)'
        if waves != got:
            return t, 'synth buffers', waves, got
    return None


def report(name, song, n, r):
    if r:
        t, what, want, got = r
        print('%-44s %2d DIFFERS at tick %d (%s)\n    model:   %s\n    library: %s' % (name, song, t, what, want[:160], got[:160]))
        return False
    print('%-44s %2d exact' % (name, song))
    return True


print('tracer', tracer)
ok = total = 0
for path in sorted(glob.glob(os.path.join(modland, 'FredMon', '**', '*.fred'), recursive=True)):
    name = os.path.relpath(path, os.path.join(modland, 'FredMon'))
    for song in range(layout(open(path, 'rb').read())['songs']):
        total += 1
        ok += report(name, song, ticks, compare(path, song, ticks))
print('%d/%d songs exact over %d ticks' % (ok, total, ticks))
if extra:
    eok = etotal = 0
    for path in sorted(glob.glob(os.path.join(extra, '*.fred'))):
        etotal += 1
        r = compare(path, 0, extra_ticks)
        eok += r is None
        if r:
            report(os.path.basename(path), 0, extra_ticks, r)
    print('%d/%d extra songs exact over %d ticks' % (eok, etotal, extra_ticks))
    ok, total = ok + eok, total + etotal
sys.exit(0 if ok == total else 1)
