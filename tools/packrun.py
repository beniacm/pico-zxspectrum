#!/usr/bin/python3
# SPDX-License-Identifier: MIT
# Origin: written for this project (pico-zxspectrum Fruit Jam Next image)
"""packrun: a .nex runs freely on the Fruit Jam (Next image) with a key script, and the figures
around its esxDOS calls are taken once a second (for the .nxb picture packs of the nxc patches).

    packrun.py <sd path of the .nex> <script> <outdir> [--nopack BANK:OFF] [--hdmi SECONDS]

The Z80 is stopped, the .nex loaded, the call figures set to 0 ("esx reset"), then it runs.
--nopack BANK:OFF  the first byte of the pack's path in the game (16K bank, offset) is made 0 before
                   the start: the game then has no pack and shows its own scenery (as the loader
                   does with the toggle off). The same build so the two runs differ only in the reads.
--hdmi SECONDS     the HDMI sound is recorded meanwhile (outdir/hdmi.wav) for the gaps, with ffmpeg
                   from the PulseAudio source in PACKRUN_PULSE (an HDMI capture device; default
                   "default"). tools/wavgaps.py lists the gaps of the file.
Script (counted in frames of the Z80): wait n, tap k n, press k, release k; shot/still lines are
only noted with the frame they came at.
Each second: frames, lines drawn before the Z80 got there (render_missed), lines the display missed,
sound underruns, esxDOS calls and their time. outdir/windows.tsv, outdir/esx.txt (the last calls,
the longest call, the longest turn of the main loop, open files, free RAM), outdir/summary.txt.
"""

import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jamctl  # noqa: E402

# The PulseAudio source of the HDMI capture (pactl list short sources)
PULSE = os.environ.get('PACKRUN_PULSE', 'default')


def kv(lines, key):
    for l in lines:
        m = re.search(r'(?:^|\s)' + re.escape(key) + r' (-?[0-9.]+)', l)
        if m:
            return float(m.group(1))
    return None


def sample(j):
    n = j.cmd('nexstate')
    s = j.cmd('status')
    e = j.cmd('esx')
    a = [l for l in s if l.startswith('audio rate')]
    return {
        't': time.time(),
        'frame': int(kv(n, 'frame') or 0),
        'render_missed': int(kv(n, 'render_missed') or 0),
        'missed_lines': int(kv(s, 'missed_lines') or 0),
        'half_frames': int(kv(s, 'half_frames') or 0),
        'underruns': int(kv(a, 'underruns') or 0),
        'calls': int(sum(kv(e, k) or 0 for k in ('opens', 'reads', 'seeks', 'closes'))),
        'esx_us': int(kv(e, 'total_us') or 0),
        'fault': [l for l in s if l.startswith('last_start')],
    }


def main():
    a = sys.argv[1:]
    nopack = None
    hdmi = 0
    if '--nopack' in a:
        i = a.index('--nopack')
        nopack = a[i + 1]
        del a[i:i + 2]
    if '--hdmi' in a:
        i = a.index('--hdmi')
        hdmi = int(a[i + 1])
        del a[i:i + 2]
    nex, script, out = a
    os.makedirs(out, exist_ok=True)
    j = jamctl.Jam()
    if 'menu shown' in '\n'.join(j.cmd('status')):
        j.cmd('menu')
        time.sleep(0.5)
    j.cmd('pause')
    time.sleep(0.2)
    j.cmd('load ' + nex)
    if nopack:
        bank, off = (int(x, 0) for x in nopack.split(':'))
        old = j.cmd('nextreg 0x56')[0].split('=')[1].strip()
        j.cmd('nextreg 0x56 %d' % (bank * 2 + off // 8192))
        j.cmd('poke 0x%04X 00' % (0xC000 + off % 8192))
        j.cmd('nextreg 0x56 ' + old)
    j.cmd('esx reset')
    rows = [sample(j)]
    rec = None
    if hdmi:
        rec = subprocess.Popen(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 'pulse', '-i', PULSE,
                                '-t', str(hdmi), '-ac', '2', '-ar', '48000', os.path.join(out, 'hdmi.wav')])
        time.sleep(0.5)
    t_run = time.time()
    j.cmd('run')
    f0 = rows[0]['frame']
    target = f0
    notes = []

    def until(frame):
        # Wait for the frame, a sample each second
        while True:
            f = int(kv(j.cmd('nexstate'), 'frame') or 0)
            if f >= frame:
                return
            if time.time() - rows[-1]['t'] >= 1.0:
                rows.append(sample(j))
            time.sleep(min(0.2, max(0.02, (frame - f) / 50.0)))

    for line in open(script).read().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == 'wait':
            target += int(w[1])
            until(target)
        elif w[0] in ('press', 'release'):
            j.cmd('zxkey %s %s' % (w[1], 'down' if w[0] == 'press' else 'up'))
        elif w[0] == 'tap':
            j.cmd('zxkey %s down' % w[1])
            target += int(w[2])
            until(target)
            j.cmd('zxkey %s up' % w[1])
        elif w[0] in ('shot', 'still'):
            notes.append('%s at frame %d (script frame %d)' % (w[1], int(kv(j.cmd('nexstate'), 'frame') or 0) - f0, target - f0))
    # Two seconds more
    until(target + 100)
    rows.append(sample(j))
    log = j.cmd('esx log')
    st = j.cmd('status')
    if rec:
        rec.wait()
    with open(os.path.join(out, 'windows.tsv'), 'w') as f:
        f.write('t\tframe_from\tframe_to\tfps\trender_missed\tmissed_lines\thalf_frames\tunderruns\tcalls\tesx_ms\n')
        for p, q in zip(rows, rows[1:]):
            dt = q['t'] - p['t']
            f.write('%.2f\t%d\t%d\t%.1f\t%d\t%d\t%d\t%d\t%d\t%.1f\n' % (
                p['t'] - t_run, p['frame'] - f0, q['frame'] - f0, (q['frame'] - p['frame']) / dt if dt else 0,
                q['render_missed'] - p['render_missed'], q['missed_lines'] - p['missed_lines'],
                q['half_frames'] - p['half_frames'], q['underruns'] - p['underruns'], q['calls'] - p['calls'],
                (q['esx_us'] - p['esx_us']) / 1000.0))
    open(os.path.join(out, 'esx.txt'), 'w').write('\n'.join(log + [l for l in st if l.startswith(('last_start', 'free_ram', 'audio rate'))]) + '\n')
    r0, r1 = rows[0], rows[-1]
    em = [l for l in log if l.startswith('esx_max')][0]
    es = [l for l in log if l.startswith('esx ')][0]
    calls = [l for l in log if l.startswith('call ')]
    frames = sorted(set(int(c.split()[2]) - f0 for c in calls))
    summ = [
        'nex %s nopack %s' % (nex, nopack or '-'),
        es, em,
        'frames %d seconds %.1f fps %.2f render_missed %d missed_lines %d half_frames %d underruns %d' % (
            r1['frame'] - f0, r1['t'] - t_run, (r1['frame'] - f0) / (r1['t'] - t_run),
            r1['render_missed'] - r0['render_missed'], r1['missed_lines'] - r0['missed_lines'],
            r1['half_frames'] - r0['half_frames'], r1['underruns'] - r0['underruns']),
        'frames with calls (the last %d calls): %s' % (len(calls), ' '.join(str(x) for x in frames)),
    ] + notes + r1['fault']
    open(os.path.join(out, 'summary.txt'), 'w').write('\n'.join(summ) + '\n')
    print('\n'.join(summ))
    return 0


if __name__ == '__main__':
    sys.exit(main())
