#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 pico-zxspectrum contributors
"""nxc_build.py: makes the .nex files for the Next image (Fruit Jam) from .nxc patches and your
own game files, with the nxc project's converter, tools/nxc.py.

nxc (https://github.com/jattree/nxc, GPL-3.0) makes colour-clash-free versions of Spectrum
games for the ZX Spectrum Next: a .nxc patch holds no game; with your own copy of the game,
nxc.py writes the .nex. This script only finds the files and runs nxc.py for each patch (as a
separate program); no game and no patch comes with it. Get nxc with:

    git clone https://github.com/jattree/nxc

For each patch it writes one bare .nex (no menu: the choices are fixed in it) and one for each
colour set the patch has (Enhanced and so on, unless --sets none), plus index.tsv: one line for
each file it tried, and a summary line at the end.

With --menu it writes instead one .nex for each patch that carries nxc's menu: the colour sets,
toggles and trainers (cheats) are chosen on the Spectrum each time the game starts. These are
made for a 2MB Next (nxc.py --ram 2mb). For a patch with a picture pack (Painted scenery) the
pack's path on the card, C:/nxc/FOLDER/PACK.nxb, is written in (--pack-path); index.tsv then
says where the pack goes on the Fruit Jam's card: /zxspectrum/nxc/FOLDER/PACK.nxb.

--trainer N (repeatable) is given to nxc.py for each .nex: in a bare .nex that trainer is on;
in a menu .nex it is chosen at the start of the menu.

Where the games come from (give one or both):
  --card DIR   a Next card's nxc folder (or a copy of it): one folder per game, with the .nxc
               and the game file side by side, as nxc's loader wants it; nxc.py finds the game
               there itself.
  --games DIR  any folder tree with your game files (.tap, .tzx, .z80, .sna). For each patch of
               the nxc clone (its patches/ folder) whose folder is not on the card, the files
               are matched as the patch lists them ("accepts NAME, KIND, LENGTH bytes" in
               nxc.py's patch info): a file of a listed length, the listed name first; for a
               game on several tapes, each tape by its name and length. nxc.py then checks
               the game against the patch (it can only unlock with the right game).

Example:
    python3 nxc_build.py --nxc ~/nxc --games ~/spectrum-games --out ~/jam-nex
Copy the .nex files to the SD card of the Fruit Jam, folder /zxspectrum/nex.
"""
import argparse, fnmatch, glob, hashlib, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

GAME_EXT = ('.tap', '.tzx', '.z80', '.sna')


def slug(s):
    """A file name safe for FAT and for the menu of the board: letters, digits and _ only."""
    return re.sub(r'[^A-Za-z0-9]+', '_', s).strip('_')[:80]


def md5(path):
    h = hashlib.md5()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()


def tidy(msg):
    """The last line nxc.py wrote (its message on a failure), on one line."""
    lines = [l.strip() for l in msg.splitlines() if l.strip()]
    return (lines[-1] if lines else '').replace('\t', ' ')[:300]


class Nxc:
    def __init__(self, folder):
        self.tool = os.path.join(folder, 'tools', 'nxc.py')
        self.env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1')

    def run(self, args):
        try:
            r = subprocess.run([sys.executable, '-B', self.tool] + args, capture_output=True, text=True,
                               env=self.env, timeout=900)
            return r.returncode, r.stdout + r.stderr
        except subprocess.TimeoutExpired:
            return 1, 'nxc.py took too long'


def colour_sets(info):
    """The colour sets of a patch from nxc.py's info, as names to give to --colours. Two forms:
    'colour sets: (default), A, B' (the default is the game's own colours) and 'colour sets:
    (default) A, on; B, with A off' (the default has A on, B is the other set). A name may itself
    hold a comma: those are put together again in sets_checked."""
    m = re.search(r'^colour sets: (.*)$', info, re.M)
    if not m: return []
    line = m.group(1)
    on = re.match(r'^\(default\) (.*), on; (.*), with (.*) off$', line)
    if on: return [on.group(2)]
    parts = line.split(', ')
    return [p for p in parts if p and p != '(default)']


def pack_name(info):
    """The file name of the patch's picture pack from nxc.py's info ('pack: NAME.nxb beside it,
    ...'), or None."""
    m = re.search(r'^pack: (.+?\.nxb) beside it', info, re.M)
    return m.group(1) if m else None


def accepts(info):
    """The games a patch takes, from nxc.py's info: [[(name, length), ...] for each target]."""
    out = []
    for line in re.findall(r'^accepts (.*)$', info, re.M):
        files = re.findall(r'(.+?), (?:z80|sna|tap|tzx|unknown kind), (\d+) bytes(?: \+ |$)', line)
        if files: out.append([(n, int(k)) for n, k in files])
    return out


class Games:
    """Your game files, by length and by name (names without regard to case, as FAT)."""
    def __init__(self, roots):
        self.by_len = {}
        for root in roots:
            for d, _, fs in os.walk(root):
                for f in sorted(fs):
                    if not f.lower().endswith(GAME_EXT): continue
                    p = os.path.join(d, f)
                    self.by_len.setdefault(os.path.getsize(p), []).append(p)
        for v in self.by_len.values(): v.sort()

    def candidates(self, targets, folder):
        """Lists of files to try, in order: for each target, the files of its length, those with the
        listed name (and in a folder named as the patch's) first."""
        out = []
        for t in targets:
            per = []
            for name, length in t:
                c = self.by_len.get(length, [])
                rank = lambda p: (os.path.basename(p).lower() != name.lower(),
                                  os.path.basename(os.path.dirname(p)).lower() != folder.lower())
                per.append(sorted(c, key=rank))
            if not all(per): continue
            if len(t) == 1:
                out += [[p] for p in per[0]]
            else:
                # a set of tapes: the best of each (by name; nxc.py checks it)
                out.append([c[0] for c in per])
        seen, uniq = set(), []
        for c in out:
            if tuple(c) not in seen: seen.add(tuple(c)); uniq.append(c)
        return uniq[:8]


def jobs(nxc_dir, card, pattern):
    """(patch path, its root, beside): the card's patches (their game beside them), then the clone's
    patches whose folder the card does not have."""
    out = []
    card_dirs = set()
    if card:
        for d in sorted(os.listdir(card)):
            p = os.path.join(card, d)
            if not os.path.isdir(p) or d.startswith('_'): continue
            card_dirs.add(d)
            for f in sorted(glob.glob(os.path.join(glob.escape(p), '*.nxc'))): out.append((f, card, True))
    pd = os.path.join(nxc_dir, 'patches')
    for d in sorted(os.listdir(pd)) if os.path.isdir(pd) else []:
        p = os.path.join(pd, d)
        if d in card_dirs or not os.path.isdir(p): continue
        for f in sorted(glob.glob(os.path.join(glob.escape(p), '*.nxc'))): out.append((f, nxc_dir, False))
    if pattern:
        out = [j for j in out if fnmatch.fnmatch(os.path.basename(j[0]).lower(), pattern.lower())
               or fnmatch.fnmatch(os.path.basename(os.path.dirname(j[0])).lower(), pattern.lower())]
    return out


def one(job, a, nxc, games):
    patch, root, beside = job
    name = os.path.basename(patch)[:-4]
    s = slug(name)
    rel = os.path.relpath(patch, root)
    rows = []
    rc, info = nxc.run([patch])
    if rc != 0:
        return [(rel, '-', 'fail', '', '', tidy(info))]
    sets = colour_sets(info)
    common = sum((['--trainer', t] for t in a.trainer), [])
    note = ''
    if a.menu:
        # one .nex with nxc's menu: no colour sets of its own; the pack's path written in
        sets = []
        common += ['--ram', '2mb']
        pack = pack_name(info)
        if pack:
            folder = os.path.basename(os.path.dirname(patch))
            common += ['--pack-path', 'C:/nxc/%s/%s' % (folder, pack)]
            note = 'pack: copy %s (beside the patch) to /zxspectrum/nxc/%s/%s' % (pack, folder, pack)
    elif a.sets == 'none': sets = []
    elif a.sets != 'all': sets = [x for x in sets if x.lower() == a.sets.lower() or slug(x).lower() == slug(a.sets).lower()]

    def build(game_args, out, extra):
        if os.path.exists(out): os.remove(out)
        rc, msg = nxc.run([patch] + game_args + ([] if a.menu else ['--bare']) + ['-o', out] + common + extra)
        ok = rc == 0 and os.path.exists(out)
        if not ok and os.path.exists(out): os.remove(out)
        return ok, msg

    # The bare .nex: the game beside the patch (nxc.py finds it), else from the games
    base = os.path.join(a.out, s + '.nex')
    game_args, found, msg, ok = [], '', '', False
    if beside:
        ok, msg = build([], base, [])
        m = re.search(r'^found beside it: (.*)$', msg, re.M)
        found = m.group(1) if m else ''
    tried = beside
    if not ok and games:
        for c in games.candidates(accepts(info), os.path.basename(os.path.dirname(patch))):
            tried = True
            args = [c[0]] + sum((['--also', x] for x in c[1:]), [])
            ok, msg = build(args, base, [])
            if ok:
                game_args, found = args, ', '.join(os.path.basename(x) for x in c)
                break
    if not ok:
        # no game: nothing to try, or nxc.py found none beside the patch and none of the games fits
        nogame = not tried or (not game_args and 'not beside the patch' in msg.lower())
        if not tried: msg = 'no game file of a length the patch lists'
        return [(rel, '-', 'no game' if nogame else 'fail', '', '', tidy(msg))]
    rows.append((rel, found, 'ok', os.path.basename(base), md5(base), note))

    # One for each colour set; a name with a comma in it comes in parts: put them together again
    i = 0
    while i < len(sets):
        for j in range(i + 1, len(sets) + 1):
            x = ', '.join(sets[i:j])
            out = os.path.join(a.out, s + '__' + slug(x) + '.nex')
            ok, msg = build(game_args, out, ['--colours', x])
            if ok or 'no colours set called' not in msg: break
        rows.append((rel, found, 'ok' if ok else 'fail', os.path.basename(out) if ok else '',
                     md5(out) if ok else '', '' if ok else 'colours %s: %s' % (x, tidy(msg))))
        i = j
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0], epilog='Get nxc: git clone https://github.com/jattree/nxc',
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--nxc', required=True, help='the nxc clone (its tools/nxc.py and patches/)')
    ap.add_argument('--games', action='append', default=[], help='a folder tree with your game files; repeatable')
    ap.add_argument('--card', help="a Next card's nxc folder: patch and game side by side in one folder per game")
    ap.add_argument('--out', required=True, help='the folder for the .nex files and index.tsv')
    ap.add_argument('--match', help='only the patches whose file or folder name matches this pattern (* and ?, no case)')
    ap.add_argument('--sets', default='all', help='colour sets: all (default), none, or one set by name (as Enhanced)')
    ap.add_argument('--menu', action='store_true',
                    help="one .nex per patch with nxc's menu (sets, toggles, trainers chosen as it starts), for a 2MB Next")
    ap.add_argument('--trainer', action='append', default=[],
                    help='a trainer by number from 1 or by name, given to nxc.py for each .nex; repeatable')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4, help='patches at once')
    a = ap.parse_args()
    if not os.path.isfile(os.path.join(a.nxc, 'tools', 'nxc.py')):
        ap.error('%s has no tools/nxc.py: give the nxc clone (git clone https://github.com/jattree/nxc)' % a.nxc)
    if not a.games and not a.card: ap.error('give --games, --card or both')
    os.makedirs(a.out, exist_ok=True)
    nxc = Nxc(a.nxc)
    games = Games(a.games + ([a.card] if a.card else [])) if a.games else None
    js = jobs(a.nxc, a.card, a.match)
    with ThreadPoolExecutor(max(1, a.jobs)) as ex:
        results = list(ex.map(lambda j: one(j, a, nxc, games), js))
    with open(os.path.join(a.out, 'index.tsv'), 'w', encoding='utf-8') as f:
        f.write('patch\tgame\tstatus\toutput\tmd5\tmessage\n')
        for rows in results:
            for r in rows: f.write('\t'.join(r) + '\n')
    built = sum(1 for rows in results if rows[0][2] == 'ok')
    files = sum(1 for rows in results for r in rows if r[2] == 'ok')
    nogame = sum(1 for rows in results if rows[0][2] == 'no game')
    failed = sum(1 for rows in results for r in rows if r[2] == 'fail')
    line = 'patches %d, built %d (%d .nex files), no game %d, failed %d' % (len(results), built, files, nogame, failed)
    with open(os.path.join(a.out, 'index.tsv'), 'a', encoding='utf-8') as f: f.write('# ' + line + '\n')
    print(line)
    for rows in results:
        for r in rows:
            if r[2] != 'ok': print('%s: %s: %s' % (r[2], r[0], r[5]))
            elif r[5]: print('%s: %s' % (r[0], r[5]))
    return 0 if not failed else 1


if __name__ == '__main__':
    sys.exit(main())
