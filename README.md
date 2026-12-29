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

On Linux (x86-64) or WSL:

```sh
scripts/setup.sh   # once, about 3 GB
scripts/build.sh   # makes build/vita/godfield-vita.vpk
```

More is in [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Credits

A fan project without any tie to the makers of God Field, Guuji and Ami. The licences of the fonts and libraries are in [LICENSES.txt](LICENSES.txt).
