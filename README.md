# God Field for the PS Vita

A native [God Field](https://godfield.net) client for the PS Vita. Play on the official server, or on any [Dogfield](https://github.com/God-Field/Dogfield) server.

| | |
| --- | --- |
| ![A battle](docs/screenshots/battle.jpg) | ![The menu](docs/screenshots/menu.jpg) |
| ![What the buttons do](docs/screenshots/controls.jpg) | ![The Bible](docs/screenshots/bible.jpg) |
| ![A room of Hidden Melee](docs/screenshots/lobby.jpg) | ![A tournament](docs/screenshots/tournament.jpg) |

- Training, Hidden Melee and Royal Duel
- Buttons and touch, in all 10 languages of the original
- Open Melee, Tournament, Replays and added cards, on servers with those [mods](https://github.com/God-Field/Dogfield-mods)

## Install

You need a Vita with [HENkaku or h-encore](https://vita.hacks.guide).

1. Download `godfield-vita.vpk` from the [latest release](https://github.com/God-Field/Dogfield-vita/releases/latest).
2. Copy it to the Vita with VitaShell and open it there to install it.

The buttons are explained in the game, under Settings → Controls. If the official server cannot be reached, check the date of the console.

## Build

On Linux (x86-64) or WSL, without root:

```sh
git clone https://github.com/God-Field/Dogfield-vita.git && cd Dogfield-vita
scripts/setup.sh            # once: compilers, VitaSDK, libraries and Dogfield, about 3 GB
scripts/build.sh            # makes build/vita/godfield-vita.vpk

scripts/test.sh             # plays the game on the PC against real servers
scripts/emulator.sh         # runs the build in Vita3K
scripts/server.sh           # runs a Dogfield server to play on
scripts/deploy.sh <Vita>    # sends the build to a Vita that has the vitacompanion plugin
```

The pictures, sounds and texts of the game come from Dogfield during the build. [docs/DEVELOPING.md](docs/DEVELOPING.md) has more about the scripts and the code.

## Credits

A fan project without any tie to the makers of God Field, Guuji and Ami. The licences of the fonts and libraries are in [LICENSES.txt](LICENSES.txt).
