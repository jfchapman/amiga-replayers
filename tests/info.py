"""Record what amigarender reports about every song in a collection, and compare two records.

usage: python tests/info.py <amigarender> <record.json> <folder> [<folder> ...] [--compare <old.json>]
       python tests/info.py --diff <old.json> <new.json>

For each file in the folders (recursively; TFMX smpl.* files are left out, as amigarender finds them
itself) it stores the output of `amigarender -n`: the format, the rules or variant it detected, the
voices, every subsong with its length and loop, and the sample names; or the error, for a file it
refuses. Compare the record of a build before a change with one made after it: a song whose detected
rules, subsongs or lengths changed shows up even when the change was meant to alter its sound, so an
expected change in a song can't hide an unexpected one.

With modland's folder layout, the Amiga formats are under TFMX, BP SoundMon 1-3, Hippel, Hippel 7V,
Hippel COSO, Hippel ST, Hippel ST COSO, Medley, Future Player, Jeroen Tel, Maniacs Of Noise and FredMon.
"""
import argparse
import difflib
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor


def songs(folders):
    for folder in folders:
        for root, _, files in os.walk(folder):
            for f in sorted(files):
                if not f.lower().startswith('smpl.'):
                    yield os.path.join(root, f)


def info(exe, path):
    r = subprocess.run([exe, '-n', path], capture_output=True)
    text = (r.stdout + r.stderr).decode('latin-1').replace('\r\n', '\n').rstrip('\n')
    if r.returncode:
        # the message names the file: keep only what it says about it
        text = 'error %d: %s' % (r.returncode, text.replace(path, '<song>'))
    return text


def record(exe, folders):
    paths = list(songs(folders))
    # names start with each folder's own name (TFMX/..., Hippel COSO/...)
    common = os.path.commonpath([os.path.dirname(os.path.abspath(f)) for f in folders])
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        results = list(ex.map(lambda p: info(exe, p), paths))
    return {os.path.relpath(os.path.abspath(p), common).replace('\\', '/'): t for p, t in zip(paths, results)}


def first_line(text, key):
    for line in text.split('\n'):
        if line.startswith(key):
            return line.strip()
    return None


def diff(old, new):
    added = sorted(set(new) - set(old))
    removed = sorted(set(old) - set(new))
    changed = sorted(k for k in set(old) & set(new) if old[k] != new[k])
    print('%d songs: %d unchanged, %d changed, %d only in the old record, %d only in the new'
          % (len(set(old) | set(new)), len(set(old) & set(new)) - len(changed), len(changed), len(removed), len(added)))
    # the detected rules first: any change there needs explaining
    rules = [k for k in changed if any(first_line(old[k], key) != first_line(new[k], key)
                                       for key in ('format:', 'type:', 'error', 'hippel.replayer:', 'tfmx.variant:', 'voices:'))]
    if rules:
        print('\nFORMAT, RULES OR VOICES CHANGED (%d):' % len(rules))
        for k in rules:
            print('  %s' % k)
    for k in changed:
        print('\n%s' % k)
        for line in difflib.unified_diff(old[k].split('\n'), new[k].split('\n'), 'old', 'new', n=0, lineterm=''):
            if not line.startswith(('---', '+++', '@@')):
                print('  ' + line)
    for k in removed:
        print('\nonly in the old record: %s' % k)
    for k in added:
        print('\nonly in the new record: %s' % k)
    return bool(changed or added or removed)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('args', nargs='*')
    ap.add_argument('--compare', metavar='OLD')
    ap.add_argument('--diff', nargs=2, metavar=('OLD', 'NEW'))
    a = ap.parse_args()
    if a.diff:
        old, new = (json.load(open(p, encoding='utf-8')) for p in a.diff)
        sys.exit(1 if diff(old, new) else 0)
    if len(a.args) < 3:
        ap.error('give amigarender, the record to write and at least one folder')
    exe, out, folders = os.path.abspath(a.args[0]), a.args[1], a.args[2:]
    rec = record(exe, folders)
    with open(out, 'w', encoding='utf-8') as f:
        json.dump(rec, f, indent=0, sort_keys=True, ensure_ascii=False)
    print('%d songs recorded in %s' % (len(rec), out))
    if a.compare:
        sys.exit(1 if diff(json.load(open(a.compare, encoding='utf-8')), rec) else 0)


if __name__ == '__main__':
    main()
