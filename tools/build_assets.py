#!/usr/bin/env python3
"""
Converts the art, sounds, fonts and texts of vendor/Dogfield/public into assets/ and the LiveArea pictures in sce_sys/.
Everything keeps the size of the original: the Vita's screen is close to that of the web client.
Run it through scripts/build.sh, which has the tools (Pillow, fontTools, rsvg-convert, ffmpeg).
"""

import json
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

ROOT = Path(__file__).resolve().parent.parent
DOGFIELD = ROOT / "vendor" / "Dogfield"
PUBLIC = DOGFIELD / "public"
ASSETS = ROOT / "assets"
SCE_SYS = ROOT / "sce_sys"
SCREEN = (960, 544)
SHEET = 2048  # the GPU takes 4096, but smaller sheets load in smaller steps
GAP = 2       # keeps a scaled sprite from picking up the colours of its neighbours

# Icons of the original client (vendor/Dogfield/src/ui/icons.ts), drawn white and tinted at run time.
ICONS = {
    "back": "BACK_ICON", "reference": "REFERENCE_ICON", "settings": "SETTINGS_ICON",
    "target": "TARGET_ARROW", "selection": "SELECTION_ICON", "miracles": "MIRACLES_ICON",
    "swap": "SWAP_ARROW_ICON", "lock": "LOCK_ICON", "language": "LANGUAGE_ICON",
    "ranking": "RANKING_ICON", "muted": "MUTED_ICON", "volume": "HIGH_VOLUME_ICON",
    "close": "CLOSE_ICON", "send": "SEND_ICON", "chat-all": "ALL_CHAT_ICON",
    "chat-team": "TEAM_CHAT_ICON", "chat-hidden": "HIDDEN_CHAT_ICON", "users": "ROOM_USERS_ICON",
    "team/circle": "CIRCLE_ICON", "team/triangle": "TRIANGLE_ICON", "team/square": "SQUARE_ICON",
}
ICON_SIZE = 48


def from_alpha(alpha: Image.Image) -> Image.Image:
    """White everywhere, also where it is transparent, or scaling darkens the edges."""
    image = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
    image.putalpha(alpha)
    return image


def pack(name: str, sprites: dict[str, Image.Image], manifest: dict):
    """Rows of sprites, the tallest first, on as many sheets as it takes."""
    sheets: list[Image.Image] = []
    x = y = row = SHEET
    for key, image in sorted(sprites.items(), key=lambda item: (-item[1].height, item[0])):
        w, h = image.size
        if x + w + GAP > SHEET:
            x, y, row = GAP, y + row + GAP, h
        if y + h + GAP > SHEET:
            sheets.append(Image.new("RGBA", (SHEET, SHEET)))
            x, y, row = GAP, GAP, h
        sheets[-1].paste(image, (x, y))
        manifest[key] = {"sheet": f"{name}_{len(sheets) - 1}", "x": x, "y": y, "w": w, "h": h}
        x += w + GAP
    for index, sheet in enumerate(sheets):
        bottom = sheet.getbbox()[3] + GAP
        sheet.crop((0, 0, SHEET, min(SHEET, bottom))).save(ASSETS / "gfx" / f"{name}_{index}.png")


def draw_icons(tmp: Path) -> dict[str, Image.Image]:
    source = (DOGFIELD / "src" / "ui" / "icons.ts").read_text(encoding="utf-8")
    icons = {}
    for key, name in ICONS.items():
        match = re.search(rf"export const {name} = (\"(?:[^\"\\]|\\.)*\"|'[^']*')", source)
        if not match:
            raise SystemExit(f"icons.ts has no {name}")
        literal = match.group(1)
        svg = json.loads(literal) if literal[0] == '"' else literal[1:-1]
        svg = re.sub(r' style="[^"]*"', "", svg).replace("currentColor", "#ffffff")
        path, png = tmp / "icon.svg", tmp / "icon.png"
        path.write_text(svg, encoding="utf-8")
        subprocess.run(["rsvg-convert", "-w", str(ICON_SIZE), "-h", str(ICON_SIZE), "-o", str(png), str(path)], check=True)
        with Image.open(png) as image:
            icons[f"icons/{key}"] = from_alpha(image.convert("RGBA").getchannel("A"))
    # Teams 2 and 3 have the shapes of teams 1 and 4, turned.
    icons["icons/target-left"] = ImageOps.mirror(icons["icons/target"])
    icons["icons/team/triangle-down"] = icons["icons/team/triangle"].rotate(180)
    big = Image.new("L", (ICON_SIZE * 8,) * 2)
    m, r = ICON_SIZE * 4, ICON_SIZE * 4 * 0.98
    ImageDraw.Draw(big).polygon([(m, m - r), (m + r, m), (m, m + r), (m - r, m)], fill=255)
    icons["icons/team/diamond"] = from_alpha(big.resize((ICON_SIZE,) * 2, Image.Resampling.LANCZOS))
    # A quarter of a circle, for rounded rectangles of any radius up to its size.
    big = Image.new("L", (512, 512))
    ImageDraw.Draw(big).ellipse([0, 0, 1023, 1023], fill=255)
    icons["corner"] = from_alpha(big.resize((64, 64), Image.Resampling.BOX))
    return icons


def build_graphics():
    (ASSETS / "gfx").mkdir(parents=True, exist_ok=True)
    images = PUBLIC / "images"
    manifest: dict = {}

    def read(*folders: str) -> dict[str, Image.Image]:
        paths = [path for folder in folders for path in sorted((images / folder).rglob("*.webp"))]
        with ThreadPoolExecutor() as pool:
            loaded = pool.map(lambda path: Image.open(path).convert("RGBA"), paths)
            return {path.relative_to(images).with_suffix("").as_posix(): image for path, image in zip(paths, loaded)}

    pack("cards", read("items"), manifest)
    pack("guardians", read("guardians"), manifest)
    with tempfile.TemporaryDirectory() as tmp:
        ui = read("curses", "elements") | draw_icons(Path(tmp))
    for name in ("logo", "icon"):
        ui[name] = Image.open(images / f"{name}.webp").convert("RGBA")
    pack("ui", ui, manifest)

    for webp in sorted((images / "screens").glob("*.webp")):
        with Image.open(webp) as image:
            ImageOps.fit(image.convert("RGB"), SCREEN, Image.Resampling.LANCZOS).save(ASSETS / "gfx" / f"screen_{webp.stem}.png")
        manifest[f"screens/{webp.stem}"] = {"sheet": f"screen_{webp.stem}", "x": 0, "y": 0, "w": SCREEN[0], "h": SCREEN[1]}
    (ASSETS / "gfx" / "manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    print(f"Packed {len(manifest)} sprites")


def build_fonts():
    """Roboto. The Asian letters come from the fonts in the Vita's firmware."""
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    (ASSETS / "fonts").mkdir(parents=True, exist_ok=True)
    for name, weight in {"regular": 400, "bold": 700}.items():
        font = TTFont(PUBLIC / "fonts" / "roboto-android.woff2")
        axes = {axis.axisTag: axis.defaultValue for axis in font["fvar"].axes}
        instancer.instantiateVariableFont(font, axes | {"wght": weight}, inplace=True)
        font.flavor = None
        font.save(ASSETS / "fonts" / f"{name}.ttf")
    print("Converted 2 fonts")


def build_audio():
    (ASSETS / "audio").mkdir(parents=True, exist_ok=True)

    def convert(mp3: Path):
        # The rate of the Vita's mixer, so that nothing is resampled while playing.
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(mp3), "-ac", "1", "-ar", "48000", "-f", "s16le",
                        str(ASSETS / "audio" / f"{mp3.stem}.pcm")], check=True, stdin=subprocess.DEVNULL)

    sounds = sorted((PUBLIC / "audio").glob("*.mp3"))
    with ThreadPoolExecutor(8) as pool:
        list(pool.map(convert, sounds))
    print(f"Converted {len(sounds)} sounds")


def build_texts():
    (ASSETS / "i18n").mkdir(parents=True, exist_ok=True)
    texts = sorted((PUBLIC / "i18n").glob("*.json"))
    for path in texts:
        shutil.copyfile(path, ASSETS / "i18n" / path.name)
    import certifi
    shutil.copyfile(certifi.where(), ASSETS / "cacert.pem")
    print(f"Copied {len(texts)} languages and the certificates")


def build_livearea():
    """The Vita refuses to install a package whose pictures here are not PNGs of at most 256 colours in exactly these sizes."""
    contents = SCE_SYS / "livearea" / "contents"
    contents.mkdir(parents=True, exist_ok=True)

    def save(image: Image.Image, path: Path):
        image.convert("RGB").quantize(256, dither=Image.Dither.FLOYDSTEINBERG).save(path)

    images = PUBLIC / "images"
    home = Image.open(images / "screens" / "home.webp").convert("RGBA")
    logo = Image.open(images / "logo.webp").convert("RGBA")
    icon = Image.new("RGBA", (128, 128), "#55bb99")
    icon.alpha_composite(Image.open(images / "icon.webp").convert("RGBA").resize((128, 128), Image.Resampling.LANCZOS))
    save(icon, SCE_SYS / "icon0.png")
    save(ImageOps.fit(home, (840, 500), Image.Resampling.LANCZOS), contents / "bg.png")
    gate = ImageOps.fit(home, (280, 158), Image.Resampling.LANCZOS)
    small = ImageOps.contain(logo, (250, 130), Image.Resampling.LANCZOS)
    gate.alpha_composite(small, ((280 - small.width) // 2, (158 - small.height) // 2))
    save(gate, contents / "startup.png")
    print("Made the LiveArea pictures")


STEPS = {"graphics": build_graphics, "fonts": build_fonts, "audio": build_audio, "texts": build_texts, "livearea": build_livearea}

if __name__ == "__main__":
    if not PUBLIC.exists():
        raise SystemExit(f"{PUBLIC} does not exist. Run scripts/setup.sh first.")
    names = sys.argv[1:] or list(STEPS)
    if unknown := [name for name in names if name not in STEPS]:
        raise SystemExit(f"Unknown step {unknown[0]}; there are {', '.join(STEPS)}")
    for name in names:
        STEPS[name]()
