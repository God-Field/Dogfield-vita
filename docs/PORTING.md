# From the 3DS to the Vita

The port started from `Godfield-3ds` and has its `src/game`, `src/net` and `tests` up to commit `b286d1f`. Paths of that project are relative to its root.

## Done

| Part | From the 3DS | Here |
| --- | --- | --- |
| Rules, cards, texts, battles | `src/game` | The same files |
| Servers, live updates | `src/net` | The same, with standard threads instead of those of libctru |
| Settings and accounts | `src/net/config`, `save_file` | The same, in `ux0:data/godfield-vita/` |
| Pictures | 64x64 cards, atlases of tex3ds | Original sizes (80x80 cards, 300x300 guardians), PNG sheets |
| Drawing | `painter`, `assets` on citro2d | `src/gfx/canvas`: transforms, clips, boxes, outlined and coloured text. One backend on vita2d, one for the PC |
| Sound | `ndsp` | `src/audio`: 16 voices at 48 kHz |
| Input | `src/ui/input` | Buttons, sticks, touch, the Vita's keyboard |
| Pages | `src/ui/screen_*`, two screens | Written anew after `vendor/Dogfield/modern/src` |
| Mods | — | Open Melee, Tournament, Replays, the choice of mods, added cards |

## The pages

They use the pixels and colours of the desktop web client: 1080x660 with bars of 30 above and below. Here the page is as high as there, and 1270 wide instead of 1080 (`STAGE_W`). What stands in the middle keeps its place (`SIDE`), and the rest shares the room: a wider board, longer names, 11 cards in a row of the hand instead of 9, 11 pictures in a row of the Bible.

- Text is as small as on the web. That was chosen over larger text.
- Everything that can be pressed goes through `Ui::area` or `Ui::button`, and so gets the focus of the buttons too.
- Drawing and updating are one step. What replaces the page waits for its end with `later`, so a lambda given to it must hold copies and no references.
- Mod features depend on `mods_`, the answer of the server. The official server and one without mods leave it empty.

## Left

- A real console: speed, memory, touch, the keyboard, sound, sleep.
- The official server from the Vita. Signing in there makes an anonymous account.
- Changes to pages that mods make with their own code (`client.tsx`) only exist for Open Melee, Tournament and Replays. Other mods work as far as the server carries them: cards, curses, guardians, rules and settings.

## To know

- Asian letters come from the fonts in the console's firmware. Vita3K shows boxes for them until its firmware font package is installed.
- `vita2d` draws at the next `vita2d_end_drawing`. Call `vita2d_wait_rendering_done` before freeing a texture or a font.
- Link pthread once, and whole. `-pthread` from pkg-config links it twice and fails.
- `src/platform/inet_pton.cpp` must stay: without it curl leaves the server's name out of the TLS greeting, and HTTPS fails with "handshake failure".
- The clock of the console must be right, or HTTPS refuses every certificate.
- Vita3K prints "Unhandled SIGSEGV" when a new letter appears and goes on. The fault is in its own code, not at an address of the app.
- `GODFIELD_PC=build/asan/godfield_pc python tests/ui/scenarios.py NAME` runs a test with a build that checks memory.

- `log.txt` has the frames of every 10 seconds: how many, how long each took without the wait for the screen, and on which page the slowest was.
- The first core draws the pages. Everything on a `Worker` runs on the two others.
- Never read with `FILE` or streams, which ask the card for a kilobyte at a time. OpenSSL also failed to read `cacert.pem` by itself on a real console, so `http_client.cpp` reads it once for all connections.

## Taking over changes from the 3DS

`src/game`, `src/net` and `tests` are nearly the same in both, so most of a patch fits:

```sh
git -C ../Godfield-3ds diff b286d1f HEAD -- src/game src/net 'tests/*.cpp' | sed 's#romfs/#assets/#g' | git apply --reject
```

What does not fit is in `.rej` files, mostly from `net_manager`, whose locks and threads differ. Then run `scripts/test.sh` and write the new commit into this file.
