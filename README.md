# God Field for the PS Vita

A native [God Field](https://godfield.net) client for the PS Vita, in C++20. It plays on the **official server** and on **[Dogfield](https://github.com/God-Field/Dogfield) servers**, with pages made for the screen and the buttons of the Vita.

| | |
| --- | --- |
| ![A battle](docs/screenshots/battle.jpg) | ![The menu](docs/screenshots/menu.jpg) |
| ![What the buttons do](docs/screenshots/controls.jpg) | ![The Bible](docs/screenshots/bible.jpg) |
| ![A room of Hidden Melee](docs/screenshots/lobby.jpg) | ![A tournament](docs/screenshots/tournament.jpg) |

## What is in it

- Training, Hidden Melee and Royal Duel, with chat, teams, rating and rankings
- Everything by buttons, and everything by touch
- The Bible with all cards, curses and guardians
- All 10 languages of the original
- On Dogfield servers with the [mods](https://github.com/God-Field/Dogfield-mods): Open Melee, Tournament, Replays, and rooms with the cards of mods

The app is a client: which mods are on is up to the server, or to the owner of a room on the web. What a server does not have is not shown.

## Install

It needs a Vita with [HENkaku or h-encore](https://vita.hacks.guide).

1. Take `godfield-vita.vpk` from the [latest release](https://github.com/God-Field/Dogfield-vita/releases/latest).
2. Copy it to the console with [VitaShell](https://github.com/TheOfficialFloW/VitaShell), and press Cross on it there to install it.
3. Start God Field, write a name, and press Genesis.

For another server choose Custom Server and enter its address, such as `http://192.168.1.10:8787`.

- The date of the console must be right, or the official server cannot be reached.
- Nobody gets into a room where somebody has the same name. Use another one than in your browser.
- Settings, accounts and saved replays are in `ux0:data/godfield-vita/`. `accounts.json` there has the keys to your accounts, so do not share it.

## Buttons

They are also in the app, under Settings → Controls, and a bar on each page shows those that work there.

| Button | |
| --- | --- |
| Pad or left stick | Moves the focus. A focused card shows what it does |
| Cross / Circle | Press / back (the other way round where the console is set so) |
| Start | The main button of the page |
| Select | The Bible |
| Right stick | Scrolls |
| **In a battle** | |
| Cross | Chooses cards, or a target |
| Square | Attacks, defends or buys |
| L, R | Change the target |
| Triangle | The performed miracles |
| Circle | Takes the chosen cards back, and then leaves |
| **Elsewhere** | |
| L, R | The game mode in the menu, the page in the Bible, the turn in a replay |
| Triangle | Writes a message in a room of Hidden Melee, opens the replays in the menu, makes a room in Open Melee, plays and pauses a replay |
| Square | Shows the chat in a room of Hidden Melee, changes the speed of a replay |

Files copied to `ux0:data/godfield-vita/replays/` can be opened from the list of replays.

## Build

On Linux (x86-64) or WSL, without root:

```sh
git clone https://github.com/God-Field/Dogfield-vita.git && cd Dogfield-vita
scripts/setup.sh      # once: compilers, VitaSDK, libraries, Dogfield (about 3 GB in ~/.local/share/godfield-vita)
scripts/build.sh      # makes build/vita/godfield-vita.vpk
```

| Script | |
| --- | --- |
| `scripts/build.sh --assets` | Converts the pictures, sounds and texts again, after a change in `vendor/Dogfield` |
| `scripts/test.sh` | Tests the game on the PC against real servers, by buttons and by touch. With `core` only the quick part |
| `scripts/emulator.sh` | Runs the build in Vita3K |
| `scripts/server.sh` | Runs a Dogfield server for the Vita to play on, at `http://<address of the PC>:8787`. With WSL that needs mirrored networking, or a port forwarded by Windows |
| `scripts/deploy.sh <address of the Vita>` | Sends the new program to the console and starts it, with `--all` also the assets. `--log` shows the log of the app. It needs the [vitacompanion](https://github.com/devnoname120/vitacompanion) plugin: both of its files, each with its line in `ur0:tai/config.txt`, and a restart |
| `. scripts/env.sh` | Puts all tools into the current shell |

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


[docs/PORTING.md](docs/PORTING.md) has what is good to know before changing something.

## Credits

This is a fan project without any tie to the makers of God Field: Guuji (design) and Ami (art). Apart from the screenshots, the pictures, sounds and texts of the game are not in this repository: `tools/build_assets.py` takes them from [Dogfield](https://github.com/God-Field/Dogfield), whose client this one follows. It shares its rules, network code and tests with the client for the 3DS.

The fonts and libraries in the app, and their licences, are in [LICENSES.txt](LICENSES.txt).
