"""MONreplay's .mon engine against the original replayer, tick by tick: montrace's writes against the
original's, run from mon-trace's savestates.

Usage: python monreplay/tests/compare_mon.py <mon-trace folder> <state> ... [--ticks N] [--tracer path]

For every subsong of each state's rip: each voice's period and volume registers after every tick, and
the tick's LC, LEN and DMA writes. The rip is played from the savestate's memory (the replayer's
variables included, as the savestate left them), so montrace gets the rip the original ran. Prints, per
subsong and voice, 'ok' or the first differing tick and how many ticks differ."""
import glob, os, subprocess, sys, tempfile


def ticks_of(text):
    T = []
    for line in text.splitlines():
        if line.startswith('tick'):
            T.append([])
        elif line.strip() and T:
            T[-1].append(line.split())
    return T


def states_and_writes(rows, ticks, fmt_lc):
    """Per tick: (period, volume) per voice after the tick, and the LC/LEN/DMA writes per voice."""
    per, vol = [0] * 4, [0] * 4
    S, W = [], []
    for t in range(ticks):
        ws = [set() for _ in range(4)]
        for n, reg, val in rows[t] if t < len(rows) else []:
            n = int(n)
            if reg == 'PER':
                per[n] = int(val, 16)
            elif reg == 'VOL':
                vol[n] = int(val, 16)
            elif reg == 'LC':
                ws[n].add(('LC', fmt_lc(val)))
            elif reg == 'LEN':
                ws[n].add(('LEN', int(val, 16)))
            else:
                ws[n].add((reg,))
        S.append([(per[k], vol[k]) for k in range(4)])
        W.append(ws)
    return S, W


def main():
    args = sys.argv[1:]
    root = os.path.abspath(args[0])
    sys.path[:0] = [root, os.path.join(root, 'probes'), os.path.join(root, 'tools')]
    from monpatch import run, player  # mon-trace: the original replayer from a savestate
    from mondump import PERIODS
    from monmodel import Model
    ticks = int(args[args.index('--ticks') + 1]) if '--ticks' in args else 1500
    here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    tracer = args[args.index('--tracer') + 1] if '--tracer' in args else (
        glob.glob(os.path.join(here, 'build', '*', 'Release', 'montrace.exe')) + glob.glob(os.path.join(here, 'build', '*', 'montrace*')))[0]
    skip = {args.index(a) + 1 for a in ('--ticks', '--tracer') if a in args}
    states = [a for i, a in enumerate(args[1:], 1) if not a.startswith('--') and i not in skip]
    bad = 0
    for st in states:
        p = player(st, {})
        top = max(e for b, e, _ in p.uc.mem_regions() if b <= p.org <= e) + 1
        image = p.read(p.org, min(0x80000, top - p.org))
        count = image[image.find(PERIODS) - 6]
        with tempfile.NamedTemporaryFile(suffix='.mon', delete=False) as f:
            f.write(image)
        try:
            for song in range(1, count + 1):
                on = [v.on for v in Model(image, song).v]
                ev, idle, rows = run(st, {}, song, ticks, per_tick=True)
                orows = [[l.split() for l in r] for r in rows]
                # the harness prints LC as an offset in the rip, else as $address
                o_s, o_w = states_and_writes(orows, ticks, lambda x: x if x.startswith('$') else int(x, 16))
                out = subprocess.run([tracer, f.name, str(song), str(ticks - 1)], capture_output=True, text=True)
                if out.returncode:
                    print('%-30s %2d  montrace refuses it: %s' % (st, song, out.stderr.strip()), flush=True)
                    bad += 1
                    continue
                # montrace's tick t is the original's t + 1 (the original writes nothing on +8's tick)
                crows = [[]] + ticks_of(out.stdout)

                def c_lc(x):
                    v = int(x, 16)
                    return v if 0 <= v < p.size else '$%X' % (p.org + v)
                c_s, c_w = states_and_writes(crows, ticks, c_lc)
                res = []
                for k in range(4):
                    if not on[k]:
                        res.append('-')
                        continue
                    ds = [t for t in range(1, ticks) if c_s[t][k] != o_s[t][k]]
                    dw = [t for t in range(1, ticks) if c_w[t][k] != o_w[t][k]]
                    if not ds and not dw:
                        res.append('ok')
                    else:
                        res.append('%s/%s' % ('t%d(%d)' % (ds[0], len(ds)) if ds else 'ok', 't%d(%d)' % (dw[0], len(dw)) if dw else 'ok'))
                bad += any(x not in ('ok', '-') for x in res)
                print('%-30s %2d  %s' % (st, song, ' '.join(res)), flush=True)
        finally:
            os.unlink(f.name)
    print('all exact' if not bad else '%d subsongs differ (period+volume / LC, LEN, DMA)' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
