# From the 3DS to the Vita

The port started from `Godfield-3ds` and has its `src/game`, `src/net` and `tests` up to commit `b286d1f`. Paths of that project are relative to its root.

## Done

| Part | From the 3DS | Here |
| --- | --- | --- |
| Rules, cards, texts, battles | `src/game` | The same files |
| Servers, live updates | `src/net` | The same, with standard threads instead of those of libctru |
| Settings and accounts | `src/net/config`, `save_file` | The same, in `ux0:data/godfield-vita/` |
| Pictures | 64x64 cards, atlases of tex3ds | Original sizes (80x80 cards, 300x300 guardians), PNG sheets |
| Drawing | `painter`, `assets` on citro2d | `src/gfx/painter` on vita2d: sprites, rounded boxes, one line of text |
| Sound | `ndsp` | `src/audio`: 16 voices at 48 kHz |
| Input | `src/ui/input` | Buttons, sticks, touch, the Vita's keyboard |

## Left, in this order

1. **Painter:** bring over `paragraph` (several lines, colours), `framed`, `plate`, halo and `setAlpha` from the 3DS `src/gfx/painter.cpp`. The screens need them.
2. **App:** `src/ui/app.cpp` holds the state between the screens. Only its input and frame parts are of the 3DS. It replaces `src/ui/bringup.cpp`.
3. **Menus:** `screen_home_menu`, `screen_settings`, `screen_rooms`, `screen_lobby`.
4. **Battle:** `screen_battle_top` and `screen_battle_bottom` become one screen. This is the real design work, see below.
5. **Pictures of mods:** `src/gfx/pictures.cpp` and `image_decode.cpp` load the cards that a server adds. `testImages` in the 3DS tests goes with them.
6. **Bible:** `screen_bible`, with its turning cards. vita2d has `vita2d_draw_array_textured` for the corners of a tilted card.
7. **Console:** reconnect after sleep (`NetManager::restartWatches`, from a `scePowerRegisterCallback`), and keep the console awake during a battle (`sceKernelPowerTick`).

## One screen instead of two

The 3DS has 400x240 above 320x240. The Vita has 960x544, 5 inches wide, with touch on all of it. The original web client already fits a battle on one wide screen, so `vendor/Dogfield/modern/src` is a better guide for the layout than the 3DS screens. The 3DS code is the guide for behaviour: focus, buttons, motion.

- Do not scale the 3DS screens up. Their sizes are in pixels of a smaller, coarser screen.
- Text under 18 pixels is hard to read, and things to touch need about 60 pixels.
- The stereo depth and `StereoRenderer` go away.

## To know

- Asian letters come from the fonts in the console's firmware. Vita3K shows boxes for them until its firmware font package is installed.
- `vita2d` draws at the next `vita2d_end_drawing`. Call `vita2d_wait_rendering_done` before freeing a texture or a font.
- Link pthread once, and whole. `-pthread` from pkg-config links it twice and fails.
- `src/platform/inet_pton.cpp` must stay: without it curl leaves the server's name out of the TLS greeting, and HTTPS fails with "handshake failure".
- The clock of the console must be right, or HTTPS refuses every certificate.
- Vita3K prints "Unhandled SIGSEGV" when a new letter appears and goes on. The fault is in its own code, not at an address of the app.
- The test screen only connects to a Dogfield server. `OfficialBackend` is built and shared with the 3DS, but nobody ran it on the Vita yet.

## Taking over changes from the 3DS

`src/game` and `tests` are nearly the same in both, so most of a patch fits:

```sh
git -C ../Godfield-3ds diff b286d1f HEAD -- src/game src/net 'tests/*.cpp' | sed 's#romfs/#assets/#g' | git apply --reject
```

What does not fit is in `.rej` files, mostly from `net_manager`, whose locks and threads differ. Then run `scripts/test.sh` and write the new commit into this file.
