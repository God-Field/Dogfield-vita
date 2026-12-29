"""Pictures of all pages, in build/shots: tour.py [LANGUAGE]"""
from game import *
from scenarios import choose, together

out = ROOT / 'build/shots'
language = sys.argv[1] if len(sys.argv) > 1 else 'en'


def shooter(g):
    def shot(name):
        g.do('wait 350')
        g.shot(out / f'{name}.png')
    return shot


def pages():
    with Game(server.url, language=language) as g:
        shot = shooter(g)
        shot('home')
        g.tap('settings'), shot('settings'), g.tap('language'), shot('language'), g.key('circle'), g.tap('credits'), shot('credits'), g.key('circle'), g.tap('controls')
        for i in range(4): shot(f'controls{i}'), g.key('r')
        g.key('circle'), g.key('circle')
        g.tap('enter'), g.until('/page', 'menu'), g.do('wait 500'), shot('menu')
        for i in range(1, len(g.state()['menu'])): g.key('r'), shot(f'menu{i}')
        g.key('select')
        for i in range(12): shot(f'bible{i}'), g.key('r')
        g.key('select'), g.do('wait 200')
        choose(g, 'training'), g.until('/isRoomKnown', True), shot('training'), g.key('circle'), g.until('/page', 'menu')


def lobby():
    with Game(server.url, 'Ada', language=language) as a, Game(server.url, 'Bo', language=language) as b:
        shot = shooter(a)
        for g in (a, b): g.tap('enter'), g.until('/page', 'menu')
        choose(a, 'private'), a.do('text vita'), a.tap('text'), shot('password'), a.tap('submit'), a.until('/isRoomKnown', True)
        choose(b, 'private'), b.do('text vita'), b.tap('text', 'submit'), b.until('/isRoomKnown', True), a.until('/users', 2)
        a.tap('team 1'), b.tap('team 3'), a.until('/entries', 2), shot('lobby')
        b.do('text Good luck to all of you, prophets!'), b.key('triangle'), a.do('wait 2500'), shot('crossing')
        a.tap('log'), shot('chat')


if __name__ == '__main__':
    with Server() as server: together(pages, lobby)
