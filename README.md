# God Field for the PS Vita

A native client for [Dogfield](https://github.com/God-Field/Dogfield) and God Field, in C++20 with vita2d. It shares its rules, network code and tests with `Godfield-3ds`.

**State:** everything below the interface works. The app shows one test screen, not yet the game. [docs/PORTING.md](docs/PORTING.md) has what is left and in which order.

## Start

On Linux (x86-64) or WSL, without root:

```sh
scripts/setup.sh      # once: compilers, VitaSDK, libraries, Dogfield (about 3 GB in ~/.local/share/godfield-vita)
scripts/build.sh      # makes build/vita/godfield-vita.vpk
scripts/test.sh       # tests the core on the PC, also against a real server
scripts/emulator.sh   # runs the build in Vita3K
```

`scripts/build.sh --assets` converts the pictures, sounds and texts again after a change in `vendor/Dogfield`.
`. scripts/env.sh` puts all tools into the current shell.

## On a console

It needs [HENkaku or h-encore](https://vita.hacks.guide).

1. Copy `build/vita/godfield-vita.vpk` over with VitaShell and install it.
2. Run `scripts/server.sh` on the PC. In the app press Square, enter `http://<address of the PC>:8787`, and it connects.
3. For later builds, install the [vitacompanion](https://github.com/devnoname120/vitacompanion) plugin. `scripts/deploy.sh <address of the Vita>` then sends the new program and starts it, and `--all` sends the assets too.

With WSL the Vita only reaches the server when WSL uses mirrored networking or Windows forwards port 8787.

Settings, accounts and `log.txt` are in `ux0:data/godfield-vita/`.

## Layout

| Folder | |
| --- | --- |
| `src/game` | Rules, cards, texts and battles. No Vita headers |
| `src/net` | Servers, requests, live updates, settings. No Vita headers |
| `src/platform` | Threads, paths, network start, log |
| `src/gfx`, `src/audio`, `src/ui` | Drawing, sound mixer, buttons, touch, keyboard, screens |
| `tools/build_assets.py` | Turns Dogfield's files into `assets/` and `sce_sys/` |
| `vendor/Dogfield` | The original, at the commit named in `scripts/setup.sh` |
