"""Pictures of the pages that web.mjs also takes, for compare.py."""
from game import *

out = ROOT / 'build/shots'
with Server() as server:
    web = subprocess.Popen(['node', 'tests/ui/web.mjs', server.url, 'build/shots'], cwd=ROOT, stdout=subprocess.DEVNULL)
    with Game(server.url) as g:
        def shot(name):
            g.do('wait 120')
            g.shot(out / f'{name}.png')
        shot('home')
        g.tap('settings'), g.do('wait 700'), shot('settings')
        g.tap('settings')
        g.tap('enter'), g.until('/page', 'menu'), g.do('wait 500'), shot('menu')
        g.tap('bible'), shot('bible0')
        for i in range(1, 10):
            g.key('r'), g.do('wait 60')
            if i > 1: g.key('right')
            g.do('touch 940 60')  # no focus on the picture
            shot(f'bible{i}')
        g.tap('bible')
        g.tap('mode private'), g.do('text vita'), g.tap('text'), shot('password')
        g.tap('submit')
        g.until('/isRoomKnown', True), g.do('wait 500'), shot('lobby')
        g.tap('mods'), shot('mods')
        g.tap('mod storm', 'mod house-rules'), shot('mods-on')
        print(g.ids())
    web.wait()
