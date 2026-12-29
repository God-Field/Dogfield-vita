# From the 3DS to the Vita

The port started from the 3DS client, `Dogfield-3ds`, and has its `src/game`, `src/net` and `tests` up to commit `b286d1f`. Paths of that project are relative to its root.

## Done

| Part | From the 3DS | Here |
| --- | --- | --- |
| Rules, cards, texts, battles | `src/game` | The same files |
| Servers, live updates | `src/net` | The same, with standard threads instead of those of libctru |
| Settings and accounts | `src/net/config`, `save_file` | The same, in `ux0:data/godfield-vita/` |
| Pictures | 64x64 cards, atlases of tex3ds | Original sizes (80x80 cards, 300x300 guardians), sheets with the colours as JPEG and the transparency as PNG |
| Drawing | `painter`, `assets` on citro2d | `src/gfx/canvas`: transforms, clips, boxes, outlined and coloured text. One backend on vita2d, one for the PC |
| Sound | `ndsp` | `src/audio`: 16 voices at 48 kHz |
| Input | `src/ui/input` | Buttons, sticks, touch, the Vita's keyboard |
| Pages | `src/ui/screen_*`, two screens | Written anew: what they do after `vendor/Dogfield/modern/src`, how they look for this screen |
| Mods | — | Open Melee, Tournament, Replays, added cards |

## The pages

They are drawn in the pixels of the screen, 960x544, in the colours of the web client. The upper bar is 48 high, and the one with the buttons 32. In a battle that one is gone and its hints stand in the upper bar, see `App::stageH`.

- What a finger presses is about 50 pixels high or more, and text about 20. The bubbles of the cards keep the 300x90 of the web client, which is a third larger here than in the first version (commit `0ccc039`), which had the look of the desktop client.
- The board of a battle keeps the places of the web client, 340x405 for each side, and is scaled to the room that is left. The hand is one row of cards up to 13, and two rows beyond that (`handLook`). Names stand in one, two or three columns.
- Pictures of the game are only shown for what they mean there. The menu has icons of its own, in `MODE_ICONS` of `tools/build_assets.py`.
- The app never sends `set-mods` nor settings. In the tests, `Web` in `tests/ui/game.py` does that for a room.
- Everything that can be pressed goes through `Ui::area` or `Ui::button`, and so gets the focus of the buttons too.
- Drawing and updating are one step. What replaces the page waits for its end with `later`, so a lambda given to it must hold copies and no references.
- Mod features depend on `mods_`, the answer of the server. The official server and one without mods leave it empty.

## Left

- On a real console, signing in to the official server, a battle by buttons and the speed (60 frames a second) are tested. Sleep during a battle and games against people are not.
- Changes to pages that mods make with their own code (`client.tsx`) only exist for Open Melee, Tournament and Replays. Other mods work as far as the server carries them: cards, curses, guardians, rules and settings.

## To know

- Asian letters come from Noto Sans, cut down by `tools/build_assets.py` to those in daily use. The bold files only have the letters of the game's texts; `src/gfx/fonts.cpp` makes others bold. Very rare letters are missing.
- A real console refuses an app more than about 2000 locks (semaphores, mutexes, event flags), and Vita3K does not. The locks of OpenSSL alone used them up, so `src/platform/openssl_locks.cpp` has others. The log counts them: about 50 are normal. `cmake -DKERNEL_LIMIT=2000` makes a build that refuses more, and `VPK=<file> scripts/emulator.sh` runs it.
- Signing in on the official server makes an anonymous account there.
- While the console is locked, the app stands still. That is no crash.
- Vita3K sometimes misses a letter that was just drawn into a font sheet.
- `vita2d` draws at the next `vita2d_end_drawing`. Call `vita2d_wait_rendering_done` before freeing a texture or a font.
- Link pthread once, and whole. `-pthread` from pkg-config links it twice and fails.
- `src/platform/inet_pton.cpp` must stay: without it curl leaves the server's name out of the TLS greeting, and HTTPS fails with "handshake failure".
- The clock of the console must be right, or HTTPS refuses every certificate.
- Vita3K prints "Unhandled SIGSEGV" when a new letter appears and goes on. The fault is in its own code, not at an address of the app.
- `GODFIELD_PC=build/asan/godfield_pc python tests/ui/scenarios.py NAME` runs a test with a build that checks memory.
- `log.txt` has the frames of every 10 seconds: how many, how long each took without the wait for the screen, and on which page the slowest was.
- The first core draws the pages. Everything on a `Worker` runs on the two others.
- Never read with `FILE` or streams, which ask the card for a kilobyte at a time. `http_client.cpp` reads the certificates once for all connections.

## Taking over changes from the 3DS

`src/game`, `src/net` and `tests` are nearly the same in both, so most of a patch fits:

```sh
git -C ../Dogfield-3ds diff b286d1f HEAD -- src/game src/net 'tests/*.cpp' | sed 's#romfs/#assets/#g' | git apply --reject
```

What does not fit is in `.rej` files, mostly from `net_manager`, whose locks and threads differ. Then run `scripts/test.sh` and write the new commit into this file.
