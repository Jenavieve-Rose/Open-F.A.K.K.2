#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - suite T5.5: the light level of the original game, from a
# gameplay recording of it.
#
#   scripts/t5-footage-stats.py <levels.txt> <map>=<video>[@<from>-<to>] ...
#
# (from and to, in seconds, pick the part of a recording that shows the
# level)
# For each level, one frame every 4 seconds of the recording is read (with
# ffmpeg, at 320 by 180); black frames (loading screens, fades) and
# letterboxed ones (cut-scenes) are left out, and the mean brightness and
# mean colour of the rest are written to levels.txt, one line per level:
#
#   <map> <frames> <luma> <r> <g> <b>
#
# The recordings and levels.txt stay with the T5 references, outside the
# repository; RendererTests.cpp compares the renderer's views of each level
# with these numbers.
import subprocess
import sys

W, H = 320, 180


def frames(video, span=None):
    cmd = ['ffmpeg', '-loglevel', 'error']
    if span:
        cmd += ['-ss', str(span[0]), '-to', str(span[1])]
    cmd += ['-i', video, '-vf', f'fps=1/4,scale={W}:{H}', '-f', 'rawvideo',
           '-pix_fmt', 'rgb24', '-']
    data = subprocess.run(cmd, check=True, capture_output=True).stdout
    size = W * H * 3
    for i in range(0, len(data) - size + 1, size):
        yield data[i:i + size]


def mean(rgb, y0=0, y1=H):
    r = g = b = 0
    n = 0
    for y in range(y0, y1):
        row = rgb[y * W * 3:(y + 1) * W * 3]
        r += sum(row[0::3])
        g += sum(row[1::3])
        b += sum(row[2::3])
        n += W
    return r / n, g / n, b / n


def luma(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]


def level(video, span=None):
    total = [0.0, 0.0, 0.0]
    used = 0
    for f in frames(video, span):
        whole = mean(f)
        top, bottom = mean(f, 0, H // 10), mean(f, H - H // 10, H)
        if luma(whole) < 10:
            continue  # black: a loading screen or a fade
        if luma(top) < 2 and luma(bottom) < 2:
            continue  # letterboxed: a cut-scene
        for i in range(3):
            total[i] += whole[i]
        used += 1
    if not used:
        return 0, (0, 0, 0)
    return used, tuple(t / used for t in total)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__ if __doc__ else 'usage: t5-footage-stats.py <levels.txt> <map>=<video> ...')
    out = sys.argv[1]
    lines = ['# Open-F.A.K.K.2 T5.5: <map> <frames> <luma> <r> <g> <b>, from scripts/t5-footage-stats.py']
    for arg in sys.argv[2:]:
        name, video = arg.split('=', 1)
        span = None
        if '@' in video:
            video, times = video.rsplit('@', 1)
            span = tuple(float(t) for t in times.split('-'))
        used, c = level(video, span)
        lines.append(f'{name} {used} {luma(c):.2f} {c[0]:.2f} {c[1]:.2f} {c[2]:.2f}')
        print(lines[-1])
    with open(out, 'w') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
