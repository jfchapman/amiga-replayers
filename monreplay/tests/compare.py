"""MONreplay against the original replayer: montrace's writes, tick by tick, against mon-trace's
reference traces (the original replayer run from savestates) and against its Python model.

Usage: python monreplay/tests/compare.py <mon-trace folder> [--tracer path] [--model ticks]

Traces: each case runs the song from its first tick and compares model tick t with trace tick
restart + t - warm, as mon-trace's tests/compare_trace.py does (the savestates were saved mid-song).
The traces are mon-trace's traces/<state>.txt (tools/longtrace.py makes them); a missing one is
skipped. --model: also every song of every rip against jtmodel.py for that many ticks."""
import glob, os, subprocess, sys

# state, song, restart, ticks, warm (mon-trace's tests/regress.sh)
CASES = [
    ('unreal-title', 0, 15650, 30000, 15872),
    ('unreal-menu', 1, 11868, 12000, 12032),
    ('unreal-highscore', 0, 14073, 14000, 14208),
    ('stormlord-jingle', 3, 0, 130, 27),
    ('stormlord-gameover', 4, 0, 330, 169),
    ('insectsinspace', 0, 0, 39000, 134),
    ('razor-jt-tusker-title', 0, 0, 39000, 242),
    ('razor-jt-tusker-ingame', 0, 0, 39000, 104),
    ('razor-jt-insectsinspace', 0, 0, 39000, 232),
    ('razor-jt-stormlord', 0, 0, 39000, 825),
    ('razor-jt-onslaught1', 0, 0, 39000, 161),
    ('razor-jt-onslaught2', 1, 0, 39000, 108),
    ('razor-jt-onslaught3', 2, 0, 39000, 61),
]


def ticks_of(text):
    T = []
    for line in text.splitlines():
        if line.startswith('tick'):
            T.append([])
        elif line.strip() and T:
            T[-1].append(line.rstrip())
    return T


def run(tracer, rip, song, ticks, load=None, immediate=False):
    cmd = [tracer, rip, str(song), str(ticks)] + (['--load', '%X' % load] if load is not None else []) + (
        ['--immediate'] if immediate else [])
    return ticks_of(subprocess.run(cmd, capture_output=True, text=True, check=True).stdout)


def main():
    args = sys.argv[1:]
    root = os.path.abspath(args[0])
    sys.path[:0] = [root, os.path.join(root, 'tools')]
    import jt  # mon-trace's profiles
    here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    tracer = args[args.index('--tracer') + 1] if '--tracer' in args else (
        glob.glob(os.path.join(here, 'build', '*', 'Release', 'montrace.exe')) + glob.glob(os.path.join(here, 'build', '*', 'montrace*')))[0]
    bad = 0
    for state, song, restart, ticks, warm in CASES:
        path = os.path.join(root, 'traces', state + '.txt')
        if not os.path.exists(path):
            print('%-24s no trace, skipped' % state)
            continue
        T = ticks_of(open(path).read())
        prof = jt.profile_for(state)
        rip = prof[0] if os.path.isabs(prof[0]) else os.path.join(jt.JT, prof[0])
        ticks = min(ticks, len(T) - restart - 1)
        M = run(tracer, rip, song, warm + ticks + 1, prof[1], prof[2] == 'calls')[warm:]
        diff = [t for t in range(1, ticks + 1) if M[t] != T[restart + t]]
        bad += bool(diff)
        print('%-24s song %d: %d of %d ticks exact%s' % (state, song, ticks - len(diff), ticks,
                                                         ', first difference at %d' % diff[0] if diff else ''))
    if '--model' in args:
        import rips, jtmodel
        n = int(args[args.index('--model') + 1])
        for f in rips.rips() + [os.path.join(root, 'rips', 'razor-stormlord-title.mem')]:
            r, L = rips.rip(f)
            for song in range(L['nsongs']):
                jtmodel._instr_cache.clear()
                try:
                    m = jtmodel.Model(r, song)
                    P = [m.tick() for _ in range(n)]
                except Exception as e:  # songs the model can't play (junk entries)
                    print('%-24s song %d: model fails (%s)' % (os.path.basename(f)[:24], song, type(e).__name__))
                    continue
                try:
                    C = run(tracer, f, song, n, L['org'], r.immediate)
                except subprocess.CalledProcessError:
                    print('%-24s song %d: montrace refuses it' % (os.path.basename(f)[:24], song))
                    bad += 1
                    continue
                diff = [t for t in range(n) if P[t] != C[t]]
                bad += bool(diff)
                print('%-24s song %d: %d of %d ticks as the model%s' % (os.path.basename(f)[:24], song, n - len(diff), n,
                                                                       ', first difference at %d' % diff[0] if diff else ''))
    print('all exact' if not bad else '%d cases differ' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
