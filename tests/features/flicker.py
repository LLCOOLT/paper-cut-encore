# flicker.py GAMEFOLDER OUT.tsv [MAP...]: rooms in which something blinks. With Mario standing still ten pictures of each room are taken one step
# after the other; a pixel that changes for one picture and is back in the next one is a flicker (what moves on doesn't come back). Paper Cut's
# rule: 24 of 255 away from both neighbours, which agree to 8. Rooms over 0.05 % are looked at by eye: OUT.tsv names the pictures that are kept.
# Without maps: every room in the copy of the game that PCE_ROM names. The game is one that tests/features/live.py has started.
import os
import sys

import numpy
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import live

COUNT, JUMP, SAME, LIMIT = 10, 24, 8, 0.0005


def share(pictures):
    grey = [numpy.asarray(p.convert('L'), dtype=numpy.int16) for p in pictures]
    worst, heat = 0.0, numpy.zeros(grey[0].shape, dtype=bool)
    for a, b, c in zip(grey, grey[1:], grey[2:]):
        toggles = (abs(b - a) > JUMP) & (abs(b - c) > JUMP) & (abs(a - c) <= SAME)
        worst, heat = max(worst, float(toggles.mean())), heat | toggles
    return worst, heat


def main():
    game, out = live.Game(sys.argv[1]), sys.argv[2]
    maps = sys.argv[3:] or sorted(name for name in os.listdir(os.environ['PCE_ROM'] + '/data/map') if name[3:4] == '_')
    for name in maps:
        try:
            game.do('warp ' + name, 'wait 90')
            game.free(60)
            game.do('wait 60')
            game.do(*[step for i in range(COUNT) for step in ('picture flicker%d' % i, 'wait 1')])
        except AssertionError as error:
            open(out, 'a').write('%s\t-\tnot free: %s\n' % (name, str(error)[-80:].replace('\n', ' ')))
            continue
        files = ['%s/save/flicker%d.png' % (game.folder, i) for i in range(COUNT)]
        worst, heat = share([Image.open(file) for file in files])
        kept = ''
        if worst > LIMIT:
            kept = '%s_%s.png' % (os.path.splitext(out)[0], name)
            picture = numpy.asarray(Image.open(files[-1]).convert('L').convert('RGB')).copy()
            picture[heat] = (255, 0, 0)
            Image.fromarray(picture).save(kept)
        open(out, 'a').write('%s\t%.4f %%\t%s\n' % (name, worst * 100, kept))


if __name__ == '__main__':
    main()
