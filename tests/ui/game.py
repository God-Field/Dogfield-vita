"""Plays the PC version of the app by its buttons and its screen, against a server that starts for the test."""
import json, os, shutil, socket, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class Server:
    """A Dogfield server with data of its own. `mods` is a list, or None for those that are on by default."""

    def __init__(self, mods=None):
        for attempt in range(3):
            try: return self.start(mods)
            except RuntimeError as problem:
                # Another test can have taken the port in the meantime.
                if attempt == 2 or 'EADDRINUSE' not in str(problem): raise

    def start(self, mods, port=0):
        self.data = tempfile.mkdtemp()
        with socket.socket() as a, socket.socket() as b:
            a.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            a.bind(('127.0.0.1', port)), b.bind(('127.0.0.1', 0))
            self.port, flash = a.getsockname()[1], b.getsockname()[1]
        env = {**os.environ, 'HOST': '127.0.0.1', 'FLASH_PORT': str(flash), 'DATA_DIR': self.data}
        if mods is not None: env['MODS'] = ','.join(mods)
        self.url = f'http://127.0.0.1:{self.port}'
        self.log = open(Path(self.data) / 'log', 'w+')
        self.process = subprocess.Popen(['scripts/server.sh', str(self.port)], cwd=ROOT, env=env, stdout=self.log, stderr=subprocess.STDOUT)
        for _ in range(200):
            try:
                urllib.request.urlopen(self.url, timeout=1).read(1)
                return
            except OSError:
                if self.process.poll() is not None: break
                time.sleep(.1)
        self.log.seek(0)
        raise RuntimeError('The server did not start: ' + self.log.read()[-2000:])

    def stop(self):
        self.process.terminate()
        self.process.wait()

    def close(self):
        self.stop()
        shutil.rmtree(self.data, ignore_errors=True)

    def __enter__(self): return self
    def __exit__(self, *_): self.close()


class Web:
    """Somebody who plays elsewhere, and can do what this app leaves to others: choose the mods of a room."""

    def __init__(self, server, name='Web'):
        self.url, self.name = server.url, name
        self.token = self.request('auth')['token']

    @classmethod
    def of(cls, server, game):
        """The same person as in the app."""
        web = cls.__new__(cls)
        web.url, web.token = server.url, json.loads((Path(game.folder) / 'build/host-data/accounts.json').read_text())[server.url]['token']
        return web

    def request(self, path, data=None):
        headers = {'Content-Type': 'application/json', **({'Authorization': 'Bearer ' + self.token} if path != 'auth' else {})}
        request = urllib.request.Request(f'{self.url}/api/{path}', json.dumps(data or {}).encode(), headers, method='POST')
        return json.loads(urllib.request.urlopen(request, timeout=10).read() or '{}')

    def create(self, mode, password, mods, **settings):
        self.room = {'mode': mode, 'roomId': self.request('functions/create-room', {'mode': mode, 'userName': self.name, 'password': password})['roomId']}
        self.act('set-mods', mods=mods, settings=settings)

    def act(self, action, **data): return self.request('functions/' + action, {**self.room, **data})


class Game:
    """One console. Raises when the app says that something is wrong."""

    def __init__(self, url='', name='Vita', **config):
        self.folder = tempfile.mkdtemp()
        os.symlink(ROOT / 'assets', Path(self.folder) / 'assets')
        settings = {'playerName': name, 'serverProfile': 'dogfield' if url else 'official', 'dogfieldUrl': url, 'language': 'en', **config}
        data = Path(self.folder) / 'build/host-data'
        data.mkdir(parents=True)
        (data / 'config.json').write_text(json.dumps(settings))
        self.start()

    def start(self):
        self.process = subprocess.Popen([os.environ.get('GODFIELD_PC', ROOT / 'build/host/godfield_pc')], cwd=self.folder, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def stop(self):
        if self.process.poll() is None:
            self.process.stdin.write('quit\n')
            self.process.stdin.flush()
        self.process.wait(20)

    def ask(self, command):
        try:
            self.process.stdin.write(command + '\n')
            self.process.stdin.flush()
            answer = self.process.stdout.readline()
        except BrokenPipeError:
            answer = ''
        if not answer: raise RuntimeError(f'The app ended at "{command}" with {self.process.wait()}')
        return json.loads(answer)

    def do(self, *commands):
        for command in commands:
            answer = self.ask(command)
            if isinstance(answer, dict) and answer.get('error'): raise AssertionError(f'{command}: {answer}\n{json.dumps(self.state())[:3000]}')
        return answer

    def state(self): return self.ask('state')
    def tap(self, *ids): return self.do(*(f'tap {id}' for id in ids))
    def key(self, *keys): return self.do(*(f'key {key}' for key in keys))
    def until(self, path, value, ms=8000): return self.do(f'until {path} {json.dumps(value)} {ms}')
    def ids(self): return [area['id'] for area in self.ask('areas')]

    def reach(self, id, limit=60):
        """Moves the focus there with the pad, as somebody would who sees the screen."""
        if not self.state()['isByKeys']: self.key('up')
        seen = set()
        for _ in range(limit):
            areas = {area['id']: area for area in self.ask('areas') if area['isFocusable']}
            focus = self.state()['focus']
            assert id in areas, f'{id} is not on the screen: {list(areas)}'
            if focus == id: return
            x, y = (areas[id]['box'][i] + areas[id]['box'][i + 2] / 2 - areas[focus]['box'][i] - areas[focus]['box'][i + 2] / 2 for i in (0, 1))
            wishes = sorted((('right' if x > 0 else 'left', abs(x)), ('down' if y > 0 else 'up', abs(y))), key=lambda wish: -wish[1])
            rest = [(key, 0) for key in ('down', 'right', 'up', 'left')]
            for key, _ in wishes + rest:
                if (focus, key) in seen: continue
                seen.add((focus, key))
                self.key(key)
                self.do('wait 20')
                break
            else: break
        raise AssertionError(f'The pad does not reach {id}, only {sorted({focus for focus, _ in seen})}')

    def press(self, *ids):
        for id in ids:
            self.reach(id)
            self.key('cross')

    def shot(self, file):
        Path(file).parent.mkdir(parents=True, exist_ok=True)
        return self.do(f'shot {Path(file).resolve()}')

    def play_turn(self, by_keys=True):
        """Takes a turn if it is the own one: some cards that can be used now, and then the command."""
        battle = self.state().get('battle')
        if not battle or not battle['isOwnTurn']: return False
        act = self.press if by_keys else self.tap
        if battle['phase'] == 'purchase':
            act('buy')
        else:
            for _ in range(3):
                cards = [card for card in self.state()['battle']['hand'] if card['canChoose'] and not card['isChosen'] and card['name']]
                if not cards: break
                act(cards[0]['id'])
            if by_keys: self.key('square')
            else: self.tap('command')
        self.do('wait 300')
        battle = self.state().get('battle')
        if battle and battle['isOwnTurn'] and battle['phase'] != 'purchase':
            # Something was not allowed. A prayer or taking the hit always is.
            if any(card['isChosen'] for card in battle['hand']): self.key('circle') # or it would leave
            self.do('wait 1600')
            self.key('square')
        self.do('wait 300')
        return True

    def play_battle(self, seconds=240, by_keys=True):
        end = time.time() + seconds
        turns = 0
        while time.time() < end:
            battle = self.state().get('battle')
            if battle and battle['isOver']: return turns
            if self.play_turn(by_keys): turns += 1
            else: self.do('wait 100')
        raise AssertionError('The battle did not end: ' + json.dumps(self.state().get('battle'))[:2000])

    def close(self):
        self.stop()
        shutil.rmtree(self.folder, ignore_errors=True)

    def __enter__(self): return self
    def __exit__(self, *_): self.close()
