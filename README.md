# God Field for the PS Vita

A native client for [Dogfield](https://github.com/God-Field/Dogfield) and God Field, in C++20 with vita2d. It shares its rules, network code and tests with `Godfield-3ds`.

The whole game is here: Training, Hidden Melee, Royal Duel, chat, the Bible, settings and credits, with pages made for the screen and the buttons of the Vita. It plays on the official server and on any Dogfield server.

The app is a client, like the one for the 3DS: which mods are on is up to the server, or to somebody who owns the room on the web. With a server that has them, Open Melee, Tournament, Replays and the cards of its mods appear, and nowhere else.

The branch `desktop-ui` has the earlier version, in the look of the desktop web client and with the choice of mods.

It was tested on the PC and in Vita3K. On a real console it signed in to the official server and played part of a Training battle at 60 frames a second. Sleep during a battle and online play against people are not tested there yet.

## Start

On Linux (x86-64) or WSL, without root:

```sh
scripts/setup.sh      # once: compilers, VitaSDK, libraries, Dogfield (about 3 GB in ~/.local/share/godfield-vita)
scripts/build.sh      # makes build/vita/godfield-vita.vpk
scripts/test.sh       # tests the game on the PC against real servers, by buttons and by touch (add "core" for the quick part)
scripts/emulator.sh   # runs the build in Vita3K
```

A real console refuses an app more than about 2000 locks (semaphores, mutexes, event flags), and Vita3K does not. A build with `cmake -DKERNEL_LIMIT=2000` refuses them too, and `VPK=<file> scripts/emulator.sh` runs it. The log counts them: about 50 are normal.

`scripts/build.sh --assets` converts the pictures, sounds and texts again after a change in `vendor/Dogfield`.
`. scripts/env.sh` puts all tools into the current shell.

## On a console

It needs [HENkaku or h-encore](https://vita.hacks.guide).

1. Copy `build/vita/godfield-vita.vpk` over with VitaShell and install it.
2. Run `scripts/server.sh` on the PC. In the app choose Custom Server and enter `http://<address of the PC>:8787`.
3. For later builds, install the [vitacompanion](https://github.com/devnoname120/vitacompanion) plugin: both of its files, each with its line in `ur0:tai/config.txt`, then restart. `scripts/deploy.sh <address of the Vita>` then sends the new program and starts it, and `--all` sends the assets too. `scripts/deploy.sh <address of the Vita> --log` shows the log of the app.

With WSL the Vita only reaches the server when WSL uses mirrored networking or Windows forwards port 8787.

Settings, accounts and `log.txt` are in `ux0:data/godfield-vita/`.

## Buttons

The same list is in the app, under Settings → Controls, with a drawing of the console for each kind of page. Everything can also be touched. The bar under the page, or in a battle the upper one, shows what the buttons do at the moment.

| Button | |
| --- | --- |
| Pad or left stick | Moves the focus. A focused card shows what it does |
| Cross / Circle | Press / back (the other way round where the console is set so) |
| Start | The main button of the page |
| Select | The Bible, where L and R turn the pages |
| Square, Triangle | In a battle: attack, defend or buy with Square, and see the performed miracles with Triangle. Circle first takes the chosen cards back. In a lobby Triangle writes a message, and Square shows the chat |
| L, R | In the menu: the game mode, which a swipe turns too. In a battle: the target. In a replay: one turn back or on, with Triangle for pause and Square for the speed |
| Right stick | Scrolls |

Saved replays are in `ux0:data/godfield-vita/replays/`. Files copied there can be opened from the list of replays.

## Layout

| Folder | |
| --- | --- |
| `src/game` | Rules, cards, texts and battles. No Vita headers |
| `src/net` | Servers, requests, live updates, settings. No Vita headers |
| `src/ui` | Pages, focus, touch. `battle_view` is the battle, `shell` the bars |
| `src/gfx`, `src/audio` | Drawing and sound mixer. No Vita headers |
| `src/platform` | What only the Vita has: GPU, sound output, buttons, keyboard, power |
| `src/host` | The same for the PC: draws into PNG files and obeys commands, for the tests |
| `tests/ui` | `scenarios.py` plays whole battles and presses things at random (`monkey`), also while the server is gone (`outage`), `tour.py` takes pictures of all pages |
| `tools/build_assets.py` | Turns Dogfield's files into `assets/` and `sce_sys/` |
| `vendor/Dogfield` | The original, at the commit named in `scripts/setup.sh` |

The fonts are DejaVu Sans (Bitstream Vera licence) and Noto Sans CJK (SIL Open Font License).
