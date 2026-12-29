"""Whole evenings with the game, each against a server of its own: scenarios.py NAME... The pictures go to build/shots."""
import random, signal, sys, threading
from game import *

SHOTS = ROOT / 'build/shots'
CARD_MODS = ['storm', 'poison', 'moon-amulet', 'house-rules', 'bot-spawner', 'starting-cards']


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


def choose(g, mode, by_keys=False):
    """Turns the ring of modes until this one is in front, and enters it."""
    modes = g.state()['menu']
    for _ in modes:
        front = next(area['id'] for area in g.ask('areas') if area['id'].startswith('mode ') and area['isFocusable'])
        if front == 'mode ' + mode: break
        if by_keys: g.reach(front), g.key('right')
        else: g.do('drag 600 250 380 250 150')
        g.do('wait 500')
    else: raise AssertionError(f'{mode} does not come to the front, but {front}')
    (g.press if by_keys else g.tap)('mode ' + mode)


def join(g, password):
    choose(g, 'private')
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
        choose(g, 'training', by_keys)
        g.until('/isRoomKnown', True)
        act('count 3')
        act('gf 0')  # or bots go on for long after the player is dead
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
        a.tap('lock room'), a.do('wait 300'), a.shot(SHOTS / 'lock.png'), a.tap('lock room')
        a.tap('tiebreak'), a.shot(SHOTS / 'tiebreak.png'), a.tap('gf 0'), a.do('wait 400')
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
        choose(a, 'duel'), choose(b, 'duel', True)
        a.do('wait 500'), a.shot(SHOTS / 'duel.png')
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
        choose(a, 'open-melee'), choose(b, 'open-melee', True)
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
        choose(g, 'training', True), g.until('/isRoomKnown', True), g.press('gf 0', 'start')
        g.until('/battle/hasStarted', True, 15000), g.do('speed 5')
        g.play_battle(110, True)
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
        g.do('touch 420 516'), g.do('wait 200')  # the slider
        assert g.state()['replay']['position'] > 1, g.state()['replay']
        g.key('circle'), g.until('/page', 'replays')
        g.press('open file'), g.do('wait 100'), g.shot(SHOTS / 'files.png')
        g.press(next(id for id in g.ids() if id.startswith('file '))), g.until('/page', 'replay')
        return 'ok'


def cup():
    with Server() as server, Game(server.url) as g:
        enter(g, True)
        choose(g, 'tournament', True), g.do('text cup'), g.press('text'), g.press('submit')
        g.until('/isRoomKnown', True), g.do('wait 300')
        g.press('team 0'), g.until('/entries', 1), g.shot(SHOTS / 'cup-lobby.png'), g.press('tiebreak', 'gf 0'), g.do('wait 400'), g.press('start')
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
    """Cards of mods that somebody on the web chose for the room: seen, explained and played."""
    with Server() as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        web = Web(server)
        web.create('private', 'cards', CARD_MODS)
        for g in (a, b): enter(g)
        # A full hand of 18 from the start
        added = ['storm/thunder-rod', 'poison/poison-dagger', 'storm/lightning-jar', 'poison/antidote', 'moon-amulet/moon-amulet', 'storm/rubber-boots']
        Web.of(server, a).request('functions/starting-cards:choose', {'data': added * 3})
        for g in (a, b): join(g, 'cards')
        assert set(CARD_MODS) <= set(a.state()['mods']), a.state()
        assert 'shuffle' not in a.ids() and 'start' not in a.ids()  # only for the owner
        a.key('select'), a.do('wait 200')
        for page in ('elements', 'curses', 'gadgets', 'sundries', 'guardians'):
            a.tap('pages', 'page ' + page), a.do('wait 100'), a.shot(SHOTS / f'bible-{page}.png')
        a.key('select')
        web.act('leave-room'), a.until('/users', 2), a.do('wait 500')  # the next one is the owner now, and the mods stay
        a.press('tiebreak', 'gf 4'), a.do('wait 400')
        end, seen, played = time.time() + 70, set(), set()

        def look():
            battle = a.state().get('battle')
            if not battle or not battle['isOwnTurn']: return
            for card in battle['hand']:
                if not card['isAdded']: continue
                if card['name'] not in seen:
                    seen.add(card['name']), a.reach(card['id']), a.do('wait 60'), a.shot(SHOTS / f"card-{card['name'].replace(' ', '-')}.png")
                if card['canChoose'] and not card['isChosen'] and battle['phase'] == 'attack' and not any(other['isChosen'] for other in battle['hand']): a.press(card['id'])
            chosen = [card['name'] for card in a.state()['battle']['hand'] if card['isChosen'] and card['isAdded']]
            if not chosen: return
            a.key('square'), a.do('wait 300')
            if not a.state()['battle']['isOwnTurn']: played.update(chosen)
            elif any(card['isChosen'] for card in a.state()['battle']['hand']): a.key('circle') # or it would leave

        while time.time() < end and len(played) < 2:
            for g in (a, b): g.press('team 0')
            a.until('/entries', 2), a.press('start')
            for g in (a, b): g.until('/battle/hasStarted', True, 15000)
            a.do('wait 6000'), a.shot(SHOTS / 'hand-18.png')
            for g in (a, b): g.do('speed 6')
            assert len(a.state()['battle']['hand']) >= 17, a.state()['battle']['hand']
            while time.time() < end and not a.state()['battle']['isOver']:
                look()
                for g in (a, b): g.play_turn(True) or g.do('wait 40')
            if a.state()['battle']['isOver']: a.press('reset'), a.do('wait 1500'), b.do('wait 100')
        assert played, f'seen {seen}'
        return f'seen {sorted(seen)}, played {sorted(played)}'


def gating():
    """Nothing of the mods is left on a server without them, nor on the official one."""
    with Server() as modded, Server([]) as plain, Game(modded.url) as g:
        enter(g)
        assert {'open-melee', 'tournament'} <= set(g.state()['menu']) and 'replays' in g.ids()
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


def outage():
    """The network hangs in the middle of a battle, and later the server is gone for a while."""
    with Server([]) as server, Game(server.url) as g:
        enter(g), choose(g, 'training'), g.until('/isRoomKnown', True), g.tap('count 2', 'gf 0', 'start')
        g.until('/battle/hasStarted', True, 15000)
        g.until('/battle/isOwnTurn', True, 60000)
        server.process.send_signal(signal.SIGSTOP)
        g.key('square'), g.do('wait 7000')
        server.process.send_signal(signal.SIGCONT)
        end = time.time() + 30
        while not g.play_turn() and not g.state()['battle']['isOver']: # the battle goes on
            assert time.time() < end, g.state()
            g.do('wait 100')
        server.stop()
        g.key('square'), g.do('wait 3000')
        g.key('select', 'select', 'triangle', 'triangle') # nothing hangs
        server.start([], server.port)
        g.do('wait 6000')
        for _ in range(4): # whether the battle goes on or not, there is a way to the menu, and to a new battle
            if g.state()['page'] == 'menu': break
            g.tap('back'), g.do('wait 300')
            if g.state()['dialog'] == 'abandon': g.tap('abandon'), g.do('wait 300')
        if g.state()['page'] == 'home': enter(g)
        g.until('/page', 'menu')
        choose(g, 'training')
        try: g.until('/page', 'room')
        except AssertionError: # the new server does not know this player any more
            while g.state()['page'] != 'home': g.key('circle'), g.do('wait 300')
            enter(g), choose(g, 'training'), g.until('/page', 'room')
        g.until('/isRoomKnown', True), g.tap('start'), g.until('/battle/hasStarted', True, 15000)
        return 'ok'


def sleep():
    """The console sleeps in the middle of the moves of others. Afterwards the battle stands as it is now, without showing how it came to that."""
    now = lambda g: [(f['name'], f['hp'], f['mp'], f['cp'], f['isDead']) for f in g.state()['battle']['fighters']]
    with Server([]) as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        together(lambda: enter(a), lambda: enter(b))
        join(a, 'nap'), join(b, 'nap'), a.until('/users', 2)
        a.tap('team 0'), b.tap('team 0'), a.until('/entries', 2), a.do('wait 300')
        a.tap('tiebreak', 'gf 0'), a.do('wait 400'), a.tap('start')
        for g in (a, b): g.until('/battle/hasStarted', True, 15000)
        a.do('speed 2'), b.do('speed 5')
        naps = 0
        end = time.time() + 60
        while naps < 4 and time.time() < end:
            if a.state()['battle']['isOver'] or b.state()['battle']['isOver']: break
            if a.play_turn(False): continue
            if not b.play_turn(False):
                a.do('wait 50'), b.do('wait 100')
                continue
            # Ada misses a part of what Bo did, or all of it.
            if naps % 2: a.until('/battle/isPlaying', True)
            b.do('wait 2500')
            a.do('sounds')
            a.do('sleep 300')
            if naps % 2: assert not a.state()['battle']['isPlaying'], a.state()['battle']
            a.do('wait 700')
            assert not a.state()['battle']['isPlaying'], a.state()['battle']
            assert a.state()['battle']['isOwnTurn'] or b.state()['battle']['isOwnTurn'] or a.state()['battle']['isOver'], (a.state()['battle'], b.state()['battle'])
            assert now(a) == now(b), (now(a), now(b))
            naps += 1
        assert naps >= 2, (naps, now(a), now(b), a.state()['battle']['isPlaying'])
        a.do('speed 5')
        together(lambda: a.play_battle(70, False), lambda: b.play_battle(70, False))
        return f'{naps} naps'


def monkey(seconds=45):
    """Presses whatever there is, on two consoles in the same rooms. Nothing may crash, and the pad may never be without a focus."""
    seed = int(os.environ.get('SEED', time.time()))
    chance, pages, count = random.Random(seed), set(), 0
    keys = ['up', 'down', 'left', 'right'] * 3 + ['cross'] * 8 + ['circle', 'square', 'square', 'triangle', 'l', 'r', 'start', 'start', 'select']
    with Server() as server, Game(server.url, 'Ada') as a, Game(server.url, 'Bo') as b:
        enter(a), enter(b)
        end = time.time() + seconds
        try:
            while time.time() < end:
                for g in (a, b):
                    # Most is behind the first page, and not on a server that is not there.
                    if g.state()['page'] == 'home' and chance.random() < .2: g.ask('text ' + server.url), g.ask('tap address'), g.ask('tap enter'), g.ask('wait 500')
                    count += 1
                    key = chance.choice(keys)
                    # The official server is for people, so its button is never pressed.
                    if chance.random() < .6: g.ask('key ' + ('down' if key == 'cross' and g.state()['focus'] == 'official' else key))
                    elif ids := [id for id in g.ids() if id != 'official']: g.ask('tap ' + chance.choice(ids))
                    if chance.random() < .1: g.ask('text ' + chance.choice(['x', 'room', '\u795e\u3005 \uc2e0 \u0416 \U0001f600', server.url]))
                    if chance.random() < .1: g.ask('wait 700')
                    state = g.state()
                    pages.add(state['page'])
                    assert not state['isByKeys'] or state['focus'] or not g.ids(), state
        except Exception as problem:
            raise AssertionError(f'With SEED={seed}, after {count} steps: {problem}') from problem
    return f'{count} steps on {len(pages)} pages, seed {seed}'


ALL = [training_keys, training_touch, private, duel, melee, replays, cup, cards, gating, outage, sleep, monkey]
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
