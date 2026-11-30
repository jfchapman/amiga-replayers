"""Compares MedleyReplay with the original replayer, tick by tick.

Usage: python compare.py [ticks] [--strict] [--trace DIR] [--tool PATH] [module:song ...]

The reference comes from medley-trace's reference.py (msplay's own replayer, in a 68000 emulator,
started by typing "s<N>"); medleytrace prints the same format. With no songs given, every song of
every module in the Medley folder is compared. Prints, per song, "ok" or the first tick where
they differ and how. A voice whose volume is 0 on both sides counts as equal unless --strict
(nothing of it can be heard; the original plays notes before a song's first one, transposed past
its tables, that a library can't reproduce).
"""
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TRACE = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'medley-trace'))
TOOL = os.path.normpath(os.path.join(HERE, '..', '..', 'build', 'medley', 'Release', 'medleytrace.exe'))
MEDLEY = r'I:\archive\modland\modules\Medley\Paul Van Der Valk'


def parse(text):
    counter, ticks, cur = 0, [], None
    for line in text.splitlines():
        if line.startswith('# counter'):
            counter = int(line.split()[2], 16)
        elif line.startswith('tick'):
            cur = {}
            ticks.append(cur)
        elif line.startswith(' ') and cur is not None:
            parts = line.split()
            cur[int(parts[0])] = parts[1:]
    return counter, ticks


def songs_of(path):
    sys.path.insert(0, os.path.join(TRACE, 'tools'))
    from msodump import tables, load_mso  # noqa: E402
    d = load_mso(path)
    return [i for i, o in enumerate(tables(d)['songs'][2]) if o]


def silent(fields):
    return len(fields) >= 8 and fields[7] == '0'


def compare(path, song, ticks, trace, tool, strict=False):
    ref = subprocess.run([sys.executable, os.path.join(trace, 'reference.py'), path, str(song), str(ticks)],
                         capture_output=True, text=True)
    if ref.returncode:
        return 'reference failed: ' + ref.stderr.strip().splitlines()[-1]
    counter, a = parse(ref.stdout)
    lib = subprocess.run([tool, path, str(song), str(ticks), '--counter', '%X' % counter],
                         capture_output=True, text=True)
    if lib.returncode:
        return 'medleytrace failed: ' + lib.stderr.strip()
    _, b = parse(lib.stdout)
    for t in range(min(len(a), len(b))):
        if a[t] != b[t]:
            for v in sorted(set(a[t]) | set(b[t])):
                fa, fb = a[t].get(v), b[t].get(v)
                if not strict and fa and fb and silent(fa) and silent(fb):
                    continue  # both silent: LC, LEN and PER can't be heard
                if fa != fb:
                    ra, rb = a[t].get(v, ['-']), b[t].get(v, ['-'])
                    diffs = []
                    for k in range(0, max(len(ra), len(rb)), 2):
                        fa, fb = ra[k:k + 2], rb[k:k + 2]
                        if fa != fb:
                            diffs.append('%s %s/%s' % ((fa or fb)[0], fa[1] if len(fa) > 1 else '-',
                                                       fb[1] if len(fb) > 1 else '-'))
                    return 'tick %d voice %d: %s (reference/library)' % (t, v, '; '.join(x[:70] for x in diffs[:4]))
    return 'ok (%d ticks)' % min(len(a), len(b))


def main():
    args = sys.argv[1:]
    ticks, trace, tool, wanted, strict = 1000, TRACE, TOOL, [], False
    i = 0
    while i < len(args):
        if args[i] == '--strict':
            strict = True
            i += 1
        elif args[i] == '--trace':
            trace = args[i + 1]
            i += 2
        elif args[i] == '--tool':
            tool = args[i + 1]
            i += 2
        elif args[i].isdigit():
            ticks = int(args[i])
            i += 1
        else:
            wanted.append(args[i])
            i += 1
    jobs = []
    if wanted:
        for w in wanted:
            mod, song = w.rsplit(':', 1)  # module name (in the Medley folder) or a path
            path = mod if mod.lower().endswith('.mso') else os.path.join(MEDLEY, mod + '.mso')
            jobs.append((path, int(song)))
    else:
        for path in sorted(glob.glob(os.path.join(MEDLEY, '*.mso'))):
            jobs += [(path, s) for s in songs_of(path)]
    bad = 0
    for path, song in jobs:
        res = compare(path, song, ticks, trace, tool, strict)
        bad += not res.startswith('ok')
        print('%-12s s%-3d %s' % (os.path.basename(path)[:-4], song, res))
    print('%d of %d songs differ' % (bad, len(jobs)))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
