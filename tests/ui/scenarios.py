"""Whole evenings with the game, each against a server of its own: scenarios.py NAME... The pictures go to build/shots."""
import sys, threading
from game import *

SHOTS = ROOT / 'build/shots'
CARD_MODS = ['storm', 'poison', 'moon-amulet', 'house-rules', 'bot-spawner']


def together(*jobs):
    """Runs one job for each console at the same time."""
    problems = []
    def run(job):
        try: job()
        except BaseException as problem: problems.append(problem)
    threads = [threading.Thread(target=run, args=(job,)) for job in jobs]
    for thread in threads: thread.start()
    for thread in threads: thread.join()
    if problems: raise problems[0]


def enter(g, by_keys=False):
    (g.press if by_keys else g.tap)('enter')
    g.until('/page', 'menu')
    g.do('wait 300')


def join(g, password):
    g.tap('mode private')
    g.do(f'text {password}')
    g.tap('text', 'submit')
    g.until('/isRoomKnown', True)
    g.until('/users', 1) if g.state()['users'] < 1 else None


def training(by_keys):
    with Server([]) as server, Game(server.url) as g:
        act = g.press if by_keys else g.tap
        enter(g, by_keys)
        assert g.state()['menu'] == ['training', 'private', 'duel'] or set(g.state()['menu']) == {'training', 'private', 'duel'}, g.state()['menu']
        assert 'replays' not in g.ids()
        act('mode training')
        g.until('/isRoomKnown', True)
        assert 'mods' not in g.ids()
        act('count', 'count 3')
        act('tiebreak', 'gf 0')  # or bots go on for long after the player is dead
        act('start')
        g.until('/battle/hasStarted', True, 15000)
        assert len(g.state()['battle']['fighters']) == 3
        g.do('speed 5')
        turns = g.play_battle(60, by_keys)
        g.do('wait 300')
        assert 'watch again' not in g.ids()
        act('reset')
        g.do('wait 1500')
        assert 'battle' not in g.state(), g.state()
        g.key('circle')
        g.until('/page', 'menu')
        return f'{turns} turns'


def training_keys(): return training(True)
def training_touch(): return training(False)


def private():
    with Server([]) as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        together(lambda: enter(a), lambda: enter(b, True))
        join(a, 'den'), join(b, 'den')
        a.until('/users', 2)
        assert 'mods' not in a.ids()
        a.tap('team 1'), a.until('/entries', 1)
        b.press('team 1'), b.until('/entries', 2)
        a.do('wait 200')
        a.shot(SHOTS / 'lobby.png')
        a.tap('team 1'), a.until('/entries', 1)  # out again, because all of them in one team cannot begin
        b.press('team 1'), a.until('/entries', 0), b.until('/entries', 0)
        a.tap('team 0'), b.press('team 0'), a.until('/entries', 2)
        b.do('text Good luck'), b.key('triangle')
        a.until('/log', ['Bo: Good luck'])
        a.do('wait 1500'), a.shot(SHOTS / 'chat.png')
        a.tap('log'), a.do('wait 100'), a.shot(SHOTS / 'log.png'), a.tap('log')
        a.tap('lock room', 'lock'), a.do('wait 300'), a.shot(SHOTS / 'lock.png'), a.key('circle')
        a.tap('tiebreak'), a.shot(SHOTS / 'tiebreak.png'), a.tap('gf 1'), a.do('wait 400')
        a.tap('start')
        for g in (a, b): g.until('/battle/hasStarted', True, 15000), g.do('speed 5')
        together(lambda: a.play_battle(70, False), lambda: b.play_battle(70, True))
        assert a.state()['battle']['winners'] == b.state()['battle']['winners']
        a.do('wait 500'), a.tap('reset')
        b.do('wait 1500')
        assert 'battle' not in b.state()
        user = next(id for id in a.ids() if id.startswith('user '))
        a.tap(user, 'kick')
        b.until('/page', 'menu')
        return 'ok'


def duel():
    with Server([]) as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        together(lambda: enter(a), lambda: enter(b, True))
        a.tap('mode duel'), b.press('mode duel')
        a.do('wait 500'), a.shot(SHOTS / 'duel.png')
        a.tap('ranking'), a.do('wait 500'), a.shot(SHOTS / 'ranking.png'), a.tap('ranking')
        a.tap('start'), b.press('start')
        for g in (a, b): g.until('/battle/hasStarted', True, 20000), g.do('speed 5')
        together(lambda: a.play_battle(70, False), lambda: b.play_battle(70, True))
        for g in (a, b): g.do('wait 1500')
        a.tap('rating'), a.do('wait 200'), a.shot(SHOTS / 'rating.png')
        b.key('circle'), b.until('/page', 'duel'), b.do('wait 500')
        b.shot(SHOTS / 'record.png')
        return 'ok'


def melee():
    with Server() as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        together(lambda: enter(a), lambda: enter(b, True))
        a.shot(SHOTS / 'menu-mods.png')
        if 'open-melee' not in a.state()['menu']: raise AssertionError(a.state()['menu'])
        a.tap('mode open-melee'), b.press('mode open-melee')
        a.do('wait 300'), a.tap('new room'), a.do('text Den'), a.tap('text', 'submit')
        a.until('/isRoomKnown', True)
        b.until('/rooms', 1, 12000)
        b.shot(SHOTS / 'rooms.png')
        b.press(next(id for id in b.ids() if id.startswith('room ')))
        a.until('/users', 2)
        a.tap('team 0'), b.press('team 0'), a.until('/entries', 2), a.tap('tiebreak', 'gf 0'), a.do('wait 400'), a.tap('start')
        for g in (a, b): g.until('/battle/hasStarted', True, 15000), g.do('speed 5')
        together(lambda: a.play_battle(60, False), lambda: b.play_battle(60, True))
        b.key('circle'), b.until('/page', 'rooms')
        return 'ok'


def replays():
    with Server() as server, Game(server.url) as g:
        enter(g, True)
        g.press('mode training'), g.until('/isRoomKnown', True), g.press('tiebreak', 'gf 1', 'start')
        g.until('/battle/hasStarted', True, 15000), g.do('speed 5')
        g.play_battle(60, True)
        g.do('speed 1', 'wait 1500'), g.shot(SHOTS / 'over-replay.png')
        g.press('watch again'), g.until('/page', 'replay')
        g.key('r'), g.key('r'), g.do('wait 700'), g.shot(SHOTS / 'replay.png')
        assert g.state()['replay']['position'] >= 0, g.state()['replay']
        g.key('l'), g.key('square'), g.key('triangle')
        assert g.state()['replay']['speed'] > 1, g.state()['replay']
        g.press('viewer'), g.do('wait 100'), g.shot(SHOTS / 'viewer.png'), g.key('circle')
        g.key('circle'), g.until('/page', 'room')
        g.do('wait 800'), g.press('download'), g.do('wait 1500')
        assert list((Path(g.folder) / 'build/host-data/replays').glob('*.json')), g.state()['status']
        g.key('circle'), g.until('/page', 'menu')
        g.press('replays'), g.until('/replays', 1), g.shot(SHOTS / 'replays.png')
        g.press('mine'), g.do('wait 500'), g.until('/replays', 1)
        g.press(next(id for id in g.ids() if id.startswith('replay '))), g.until('/page', 'replay')
        g.do('touch 420 532'), g.do('wait 200')  # the slider
        assert g.state()['replay']['position'] > 1, g.state()['replay']
        g.key('circle'), g.until('/page', 'replays')
        g.press('open file'), g.do('wait 100'), g.shot(SHOTS / 'files.png')
        g.press(next(id for id in g.ids() if id.startswith('file '))), g.until('/page', 'replay')
        return 'ok'


def cup():
    with Server() as server, Game(server.url) as g:
        enter(g, True)
        if 'tournament' not in g.state()['menu']:
            g.press('settings'), g.do('wait 500'), g.shot(SHOTS / 'settings.png'), g.press('show tournament'), g.key('circle'), g.do('wait 300')
        g.press('mode tournament'), g.do('text cup'), g.press('text'), g.press('submit')
        g.until('/isRoomKnown', True), g.do('wait 300')
        g.press('team 0'), g.until('/entries', 1), g.shot(SHOTS / 'cup-lobby.png'), g.press('start')
        g.do('wait 1500')
        if 'ready' in g.ids(): g.shot(SHOTS / 'cup-ready.png'), g.press('ready')
        g.ask('sounds')
        g.until('/battle/hasStarted', True, 15000), g.do('wait 3000')
        sounds = g.ask('sounds')
        assert sounds.count('start-game') == 1, sounds  # only the own game
        g.shot(SHOTS / 'cup-start.png')
        end, hasBracket = time.time() + 100, False
        g.do('speed 5')
        while time.time() < end:
            state = g.state()
            battle = state.get('battle')
            if state.get('cup', {}).get('isOver') and (not battle or battle['isOver']): break
            if 'ready' in g.ids(): g.press('ready')
            elif battle and battle['hasStarted'] and not battle['isOver']:
                if not hasBracket:
                    hasBracket = True
                    g.press('bracket'), g.do('wait 100'), g.shot(SHOTS / 'bracket.png'), g.key('circle')
                g.play_turn(True) or g.do('wait 100')
            else: g.do('wait 300')
        else: raise AssertionError('The tournament did not end: ' + json.dumps(g.state())[:1500])
        if 'to hub' in g.ids(): g.shot(SHOTS / 'cup-over.png'), g.press('to hub')
        g.do('wait 1500'), g.shot(SHOTS / 'cup-hub.png')
        return 'ok'


def cards():
    """Cards that a mod adds: seen, explained and played."""
    with Server([*CARD_MODS, 'open-melee']) as server, Game(server.url) as g:
        enter(g)
        g.tap('mode training'), g.until('/isRoomKnown', True)
        g.press('mods'), g.do('wait 200')
        for mod in CARD_MODS: g.press('mod ' + mod)
        g.shot(SHOTS / 'mods-on.png'), g.press('update mods'), g.do('wait 1000')
        assert set(CARD_MODS) <= set(g.state()['mods']), g.state()
        g.key('select'), g.do('wait 200')
        for page in ('elements', 'curses', 'gadgets', 'sundries', 'guardians'):
            g.tap('page ' + page), g.do('wait 100'), g.shot(SHOTS / f'bible-{page}.png')
        g.key('select')
        end, seen, played = time.time() + 70, set(), set()
        while time.time() < end and len(played) < 2:
            g.press('start'), g.until('/battle/hasStarted', True, 15000), g.do('speed 6')
            while time.time() < end:
                battle = g.state()['battle']
                if battle['isOver']: break
                for card in battle['hand']:
                    if not card['isAdded'] or not battle['isOwnTurn']: continue
                    if card['name'] not in seen:
                        seen.add(card['name']), g.reach(card['id']), g.do('wait 60'), g.shot(SHOTS / f"card-{card['name'].replace(' ', '-')}.png")
                    if card['canChoose'] and not card['isChosen'] and battle['phase'] == 'attack' and not any(other['isChosen'] for other in battle['hand']): g.press(card['id'])
                chosen = [card['name'] for card in g.state()['battle']['hand'] if card['isChosen'] and card['isAdded']]
                if chosen:
                    g.key('triangle'), g.do('wait 300')
                    if not g.state()['battle']['isOwnTurn']: played.update(chosen)
                    else: g.key('square')
                g.play_turn(True) or g.do('wait 60')
            if g.state()['battle']['isOver']: g.press('reset'), g.do('wait 1500')
        assert played, f'seen {seen}'
        return f'seen {sorted(seen)}, played {sorted(played)}'


def gating():
    """Nothing of the mods is left on a server without them, nor on the official one."""
    with Server() as modded, Server([]) as plain, Game(modded.url) as g:
        enter(g)
        assert {'open-melee'} <= set(g.state()['menu']) and 'replays' in g.ids()
        g.key('circle'), g.until('/page', 'home')
        g.do(f'text {plain.url}'), g.tap('address'), g.do('wait 300')
        enter(g)
        assert set(g.state()['menu']) == {'training', 'private', 'duel'}, g.state()['menu']
        assert g.state()['serverMods'] == [] and 'replays' not in g.ids()
        g.key('circle'), g.until('/page', 'home')
        g.do(f'text {modded.url}'), g.tap('address'), g.do('wait 300'), enter(g)
        assert 'open-melee' in g.state()['menu']
        g.key('circle'), g.until('/page', 'home'), g.tap('official'), g.do('wait 300')
        assert g.state()['serverMods'] == [] and set(g.state()['menu']) == {'training', 'private', 'duel'}, g.state()
        return 'ok'


ALL = [training_keys, training_touch, private, duel, melee, replays, cup, cards, gating]
if __name__ == '__main__':
    SHOTS.mkdir(parents=True, exist_ok=True)
    names = sys.argv[1:] or [test.__name__ for test in ALL]
    if len(names) == 1:
        started = time.time()
        print(names[0], next(test for test in ALL if test.__name__ == names[0])(), f'{time.time() - started:.0f} s')
        sys.exit()
    # Three at a time leave the frames of each console their time.
    waiting, running, failed = list(names), {}, []
    while waiting or running:
        while waiting and len(running) < 3:
            name = waiting.pop(0)
            running[name] = subprocess.Popen([sys.executable, __file__, name], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for name, process in list(running.items()):
            if process.poll() is None: continue
            output = process.stdout.read().strip().splitlines()
            print(output[-1] if process.returncode == 0 else f'FAILED {name}\n' + '\n'.join(output[-8:]), flush=True)
            if process.returncode: failed.append(name)
            del running[name]
        time.sleep(.2)
    sys.exit(1 if failed else 0)
