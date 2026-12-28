#!/usr/bin/env python3
"""
Converts the art, sounds, fonts and texts of vendor/Dogfield/public into assets/ and the LiveArea pictures in sce_sys/.
Pictures keep the size of the original and also come in half of it, for where the screen shows them small.
Run it through scripts/build.sh, which has the tools (Pillow, fontTools, rsvg-convert, ffmpeg).
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageMath, ImageOps

ROOT = Path(__file__).resolve().parent.parent
DOGFIELD = ROOT / "vendor" / "Dogfield"
PUBLIC = DOGFIELD / "public"
ASSETS = ROOT / "assets"
SCE_SYS = ROOT / "sce_sys"
STAGE = (960, 498)  # the page between the bars, on the screen of the Vita
SHEET = 2048  # the GPU takes 4096, but smaller sheets load in smaller steps
GAP = 2       # keeps a scaled sprite from picking up the colours of its neighbours

# Icons of the original client (vendor/Dogfield/src/ui/icons.ts), drawn white and tinted at run time.
ICONS = {
    "back": "BACK_ICON", "reference": "REFERENCE_ICON", "settings": "SETTINGS_ICON",
    "target": "TARGET_ARROW", "selection": "SELECTION_ICON", "miracles": "MIRACLES_ICON",
    "swap": "SWAP_ARROW_ICON", "lock": "LOCK_ICON", "language": "LANGUAGE_ICON", "history": "HISTORY_ICON",
    "ranking": "RANKING_ICON", "muted": "MUTED_ICON", "volume": "HIGH_VOLUME_ICON", "volume-low": "LOW_VOLUME_ICON",
    "close": "CLOSE_ICON", "send": "SEND_ICON", "chat-all": "ALL_CHAT_ICON",
    "chat-team": "TEAM_CHAT_ICON", "chat-hidden": "HIDDEN_CHAT_ICON", "users": "ROOM_USERS_ICON",
    "circle": "CIRCLE_ICON", "triangle": "TRIANGLE_ICON", "square": "SQUARE_ICON", "pentagon": "PENTAGON_ICON",
    "hexagon": "HEXAGON_ICON", "star": "STAR_ICON", "cross": "CROSS_ICON",
}
# Those that the Replays mod draws. The app has them itself, because a server only sends pictures.
PLAYER_ICONS = {
    "play": "M8 5v14l11-7z", "pause": "M6 19h4V5H6v14zm8-14v14h4V5h-4z", "previous": "M6 6h2v12H6zm3.5 6 8.5 6V6z",
    "next": "m6 18 8.5-6L6 6v12zM16 6v12h2V6h-2z", "download": "M19 9h-4V3H9v6H5l7 7 7-7zM5 18v2h14v-2H5z",
}
# Drawn for this app: what the game modes look like in the menu.
MODE_ICONS = {
    # The head of a robot, because one plays against computers
    "mode-training": '<path fill-rule="evenodd" d="M11 1.8a1.6 1.6 0 1 1 2 1.55V5.5h4A3.5 3.5 0 0 1 20.5 9v8a3.5 3.5 0 0 1-3.5 3.5H7A3.5 3.5 0 0 1 3.5 17V9A3.5 3.5 0 0 1 7 5.5h4V3.35A1.6 1.6 0 0 1 11 1.8z'
        'M8.5 9.8a1.9 1.9 0 1 0 0 3.8 1.9 1.9 0 0 0 0-3.8zM15.5 9.8a1.9 1.9 0 1 0 0 3.8 1.9 1.9 0 0 0 0-3.8zM8 15.8v1.7h8v-1.7z"/><path d="M.8 10.5h1.7v5H.8zM21.5 10.5h1.7v5h-1.7z"/>',
    # The key to a room with a password
    "mode-private": '<path fill-rule="evenodd" d="M8 6a6 6 0 1 0 5.65 8H15.5v3h3.5v-3h1.5v2h3v-6H13.65A6 6 0 0 0 8 6zM8 9.6a2.4 2.4 0 1 1 0 4.8 2.4 2.4 0 0 1 0-4.8z"/>',
    # Two crossed swords
    "mode-duel": '<path d="M2 2 5.6 2.6 16.9 13.9 13.9 16.9 2.6 5.6z"/><path fill="none" stroke="currentColor" stroke-width="2.1" d="M18.3 11.3 11.3 18.3M16 16 21.8 21.8"/>'
        '<path d="M22 2 18.4 2.6 7.1 13.9 10.1 16.9 21.4 5.6z"/><path fill="none" stroke="currentColor" stroke-width="2.1" d="M5.7 11.3 12.7 18.3M8 16 2.2 21.8"/>',
    # The world, whose rooms are open to everybody
    "mode-open-melee": '<g fill="none" stroke="currentColor" stroke-width="1.7"><circle cx="12" cy="12" r="9.8"/><ellipse cx="12" cy="12" rx="4.3" ry="9.8"/><path d="M2.2 12h19.6M3.7 7h16.6M3.7 17h16.6"/></g>',
    # A cup
    "mode-tournament": '<path fill-rule="evenodd" d="M6 2.5h12V4.5h4.5V7a5 5 0 0 1-4.9 5 6 6 0 0 1-4.4 3.4V18H17v3.5H7V18h3.8v-2.6A6 6 0 0 1 6.4 12 5 5 0 0 1 1.5 7V4.5H6zM6 6.5H3.5V7A3 3 0 0 0 6 9.9zM18 6.5v3.4A3 3 0 0 0 20.5 7V6.5z"/>',
}
ICON_SIZE = 96


def from_alpha(alpha: Image.Image) -> Image.Image:
    """White everywhere, also where it is transparent, or scaling darkens the edges."""
    image = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
    image.putalpha(alpha)
    return image


def bleed(image: Image.Image) -> Image.Image:
    """Clear pixels take the colour of those beside them, or scaling darkens the edges."""
    alpha = image.getchannel("A")
    if alpha.getextrema()[0] == 255:
        return image
    filled = image
    for _ in range(3):
        spread = filled.filter(ImageFilter.BoxBlur(1))  # of colours that already count only as much as they cover
        weight = spread.getchannel("A")
        colors = Image.merge("RGB", [ImageMath.lambda_eval(lambda args: args["convert"](args["c"] * 255 / args["max"](args["a"], 1), "L"), c=c, a=weight)
                                     for c in premultiply(filled).filter(ImageFilter.BoxBlur(1)).split()[:3]])
        result = colors.convert("RGBA")
        result.putalpha(weight.point(lambda a: 255 if a else 0))
        result.alpha_composite(filled)
        opaque = filled.getchannel("A").point(lambda a: 255 if a else 0)
        result.paste(filled.convert("RGB"), mask=opaque)
        filled = result
    filled.putalpha(alpha)
    return filled


def premultiply(image: Image.Image) -> Image.Image:
    alpha = image.getchannel("A")
    return Image.merge("RGBA", [ImageChops.multiply(channel, alpha) for channel in image.split()[:3]] + [alpha])


def with_smaller(sprites: dict[str, Image.Image], steps: int = 1) -> dict[str, Image.Image]:
    """Adds `<key>@2` with half the size, and so on: the GPU only looks at 4 pixels for each one that it draws."""
    all_sizes = {}
    for key, image in sprites.items():
        all_sizes[key] = bleed(image)
        for step in range(1, steps + 1):
            size = tuple(max(1, round(side / 2 ** step)) for side in image.size)
            small = premultiply(image).resize(size, Image.Resampling.BOX)
            all_sizes[f"{key}@{2 ** step}"] = bleed(unpremultiply(small))
    return all_sizes


def unpremultiply(image: Image.Image) -> Image.Image:
    *colors, alpha = image.split()
    return Image.merge("RGBA", [ImageMath.lambda_eval(lambda args: args["convert"](args["min"](args["c"] * 255 / args["max"](args["a"], 1), 255), "L"), c=c, a=alpha)
                                for c in colors] + [alpha])


def in_colour(image: Image.Image, color: tuple[int, int, int]) -> Image.Image:
    """The light of the picture with the hue of a colour, like `background-blend-mode: luminosity`."""
    def light(c): return .3 * c[0] + .59 * c[1] + .11 * c[2]
    def at(level: int) -> list[int]:
        c = [value + level - light(color) for value in color]
        l, low, high = light(c), min(c), max(c)
        if low < 0: c = [l + (value - l) * l / (l - low) for value in c]
        if high > 255: c = [l + (value - l) * (255 - l) / (high - l) for value in c]
        return [min(255, max(0, round(value))) for value in c]
    table = [at(level) for level in range(256)]
    gray = image.convert("RGB").convert("L", (.3, .59, .11, 0))
    return Image.merge("RGB", [gray.point([row[i] for row in table]) for i in range(3)])


def pack(name: str, sprites: dict[str, Image.Image], manifest: dict):
    """Rows of sprites, the tallest first, on as many sheets as it takes."""
    sheets: list[Image.Image] = []
    x = y = row = SHEET
    for key, image in sorted(sprites.items(), key=lambda item: (-item[1].height, item[0])):
        w, h = image.size
        if x + w + GAP > SHEET:
            x, y, row = 0, y + row + GAP + -(row + GAP) % 8, h
        if y + h + GAP > SHEET:
            sheets.append(Image.new("RGBA", (SHEET, SHEET), (255, 255, 255, 0)))
            x, y, row = 0, 0, h
        # JPEG works in blocks of 8 pixels. No two sprites share one, and what is left of the last ones goes on as the sprite ends.
        wide = Image.new("RGBA", (w + -w % 8, h + -h % 8))
        wide.paste(image.crop((w - 1, 0, w, h)).resize((wide.width, h)), (0, 0))
        wide.paste(image, (0, 0))
        wide.paste(wide.crop((0, h - 1, wide.width, h)).resize((wide.width, wide.height - h)) if wide.height > h else wide.crop((0, 0, 0, 0)), (0, h))
        cover = Image.new("L", wide.size)
        cover.paste(image.getchannel("A"), (0, 0))
        wide.putalpha(cover)
        sheets[-1].paste(wide, (x, y))
        manifest[key] = {"sheet": f"{name}_{len(sheets) - 1}", "x": x, "y": y, "w": w, "h": h}
        x += w + GAP + -(w + GAP) % 8
    for index, sheet in enumerate(sheets):
        bottom = sheet.getchannel("A").getbbox()[3] + GAP
        save_sheet(sheet.crop((0, 0, SHEET, min(SHEET, bottom))), f"{name}_{index}")


def save_sheet(sheet: Image.Image, name: str):
    """The colours as JPEG, and the transparency as PNG. The art was compressed with losses before; these cannot be seen."""
    sheet.convert("RGB").save(ASSETS / "gfx" / f"{name}.jpg", quality=92, subsampling=0, optimize=True)
    sheet.getchannel("A").save(ASSETS / "gfx" / f"{name}.png", optimize=True)


def rounded(image: Image.Image, part: float) -> Image.Image:
    """With round corners, whose radius is a part of the height."""
    mask = Image.new("L", (image.width * 8, image.height * 8))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, mask.width - 1, mask.height - 1), image.height * part * 8, fill=255)
    result = image.copy()
    result.putalpha(ImageChops.multiply(image.getchannel("A"), mask.resize(image.size, Image.Resampling.BOX)))
    return result


def draw_icons(tmp: Path) -> dict[str, Image.Image]:
    source = (DOGFIELD / "src" / "ui" / "icons.ts").read_text(encoding="utf-8")
    pictures = {key: f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="currentColor"><path d="{path}"/></svg>' for key, path in PLAYER_ICONS.items()}
    pictures |= {key: f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="currentColor">{shapes}</svg>' for key, shapes in MODE_ICONS.items()}
    for key, name in ICONS.items():
        match = re.search(rf"export const {name} = (\"(?:[^\"\\]|\\.)*\"|'[^']*')", source)
        if not match:
            raise SystemExit(f"icons.ts has no {name}")
        literal = match.group(1)
        pictures[key] = json.loads(literal) if literal[0] == '"' else literal[1:-1]
    icons = {}
    for key, svg in pictures.items():
        svg = re.sub(r' style="[^"]*"', "", svg).replace("currentColor", "#ffffff")
        path = tmp / "icon.svg"
        path.write_text(svg, encoding="utf-8")
        for step in range(4):
            size, png = ICON_SIZE >> step, tmp / "icon.png"
            subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), "-o", str(png), str(path)], check=True)
            with Image.open(png) as image:
                icons[f"icons/{key}" + (f"@{2 ** step}" if step else "")] = from_alpha(image.convert("RGBA").getchannel("A"))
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

    for old in (ASSETS / "gfx").iterdir():
        old.unlink()
    pack("cards", with_smaller(read("items")), manifest)
    pack("guardians", with_smaller({key: rounded(image, 0.06 if "/large/" in key else 0.2) for key, image in read("guardians").items()}), manifest)
    ui = with_smaller(read("curses", "elements"))
    ui |= with_smaller({name: Image.open(images / f"{name}.webp").convert("RGBA") for name in ("logo", "icon")})
    with tempfile.TemporaryDirectory() as tmp:
        ui |= draw_icons(Path(tmp))
    pack("ui", ui, manifest)

    screens = {webp.stem: Image.open(webp).convert("RGB") for webp in sorted((images / "screens").glob("*.webp"))}
    screens["room-tournament"] = in_colour(screens["room"], (255, 176, 80))  # as the mod's style.css has it
    for name, image in screens.items():
        save_sheet(ImageOps.fit(image, STAGE, Image.Resampling.LANCZOS).convert("RGBA"), f"screen_{name}")
        manifest[f"screens/{name}"] = {"sheet": f"screen_{name}", "x": 0, "y": 0, "w": STAGE[0], "h": STAGE[1]}
    (ASSETS / "gfx" / "manifest.json").write_text(json.dumps(manifest, indent=1), encoding="utf-8")
    print(f"Packed {len(manifest)} sprites")


DEJAVU = "https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.zip"
NOTO = "https://raw.githubusercontent.com/notofonts/noto-cjk/Sans2.004/Sans/SubsetOTF"


def common_letters(charset: str) -> set[int]:
    letters = set()
    for code in range(0x80, 0x10000):
        try:
            encoded = chr(code).encode(charset)
        except UnicodeEncodeError:
            continue
        if charset == "big5" and 0xC9 <= encoded[0] <= 0xF9:
            continue  # its second level, the rare ones
        if charset == "euc_kr" and 0x4E00 <= code < 0xA000:
            continue  # the Chinese letters come from the other fonts
        letters.add(code)
    return letters | set(range(0xAC00, 0xD7A4)) if charset == "euc_kr" else letters


def subset_font(source: Path, target: Path, letters: set[int]):
    from fontTools import subset
    from fontTools.ttLib import TTFont

    options = subset.Options(layout_features=[], name_IDs=[], notdef_outline=True)
    options.drop_tables += ["GSUB", "GPOS", "GDEF", "BASE", "VORG", "vmtx", "vhea"]
    font = TTFont(source)
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=letters & set(font.getBestCmap()))
    subsetter.subset(font)
    font.save(target)


def build_fonts():
    """
    The web client asks for Meiryo, which may not be passed on. Its Latin letters are those of Verdana, and DejaVu Sans is
    as wide; Chromium on Linux takes it too. Noto Sans has the rest, with the shapes of each region.
    """
    import urllib.request
    import zipfile

    folder = ASSETS / "fonts"
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.iterdir():
        old.unlink()
    downloads = Path(os.environ["GODFIELD_VITA_TOOLS"]) / "downloads" / "fonts"
    downloads.mkdir(parents=True, exist_ok=True)

    def download(url: str) -> Path:
        file = downloads / url.rsplit("/", 1)[1]
        if not file.exists():
            part = file.with_suffix(".part")
            urllib.request.urlretrieve(url, part)
            part.rename(file)
        return file

    with zipfile.ZipFile(download(DEJAVU)) as archive:
        for name, target in {"DejaVuSans.ttf": "sans.ttf", "DejaVuSans-Bold.ttf": "sans-bold.ttf"}.items():
            (folder / target).write_bytes(archive.read(f"dejavu-fonts-ttf-2.37/ttf/{name}"))
    # All of them would be two thirds of the package. The regular files keep the letters that the standards of their region have in
    # daily use. The bold ones only keep those of the game's texts, and the app makes the others bold itself.
    own = {letter for path in [*(PUBLIC / "i18n").glob("*.json"), ROOT / "src" / "ui" / "texts.cpp"] for letter in path.read_text(encoding="utf-8")}
    jobs = []
    for region, charset in {"JP": "shift_jis", "KR": "euc_kr", "SC": "gb2312", "TC": "big5"}.items():
        for weight in ("Regular", "Bold"):
            file = download(f"{NOTO}/{region}/NotoSans{region}-{weight}.otf")
            letters = {ord(letter) for letter in own} | (common_letters(charset) if weight == "Regular" else set())
            jobs.append((file, folder / (region.lower() + ("-bold" if weight == "Bold" else "") + ".otf"), letters))
    with ProcessPoolExecutor(4) as pool:
        list(pool.map(subset_font, *zip(*jobs)))
    print(f"Made {len(list(folder.iterdir()))} fonts")


def build_audio():
    (ASSETS / "audio").mkdir(parents=True, exist_ok=True)

    def convert(mp3: Path):
        # The rate of the Vita's mixer, so that nothing is resampled while playing, and 4 bits for each sample.
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(mp3), "-ac", "1", "-ar", "48000", "-c:a", "adpcm_ima_wav", "-f", "wav",
                        str(ASSETS / "audio" / f"{mp3.stem}.wav")], check=True, stdin=subprocess.DEVNULL)

    for old in (ASSETS / "audio").iterdir():
        old.unlink()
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

    def shadow(canvas: Image.Image, picture: Image.Image, at: tuple[int, int], strength: float = 0.45):
        """The picture with a soft shadow under it."""
        dark = Image.new("RGBA", canvas.size)
        dark.paste((0, 70, 50, 255), (at[0], at[1] + 5), picture.getchannel("A").point(lambda a: int(a * strength)))
        canvas.alpha_composite(dark.filter(ImageFilter.GaussianBlur(6)))
        canvas.alpha_composite(picture, at)

    def plate(size: tuple[int, int], radius: int, color: str) -> Image.Image:
        return rounded(Image.new("RGBA", size, color), radius / size[1])

    # The page behind the bubble: the logo over the gate, which the console puts in the middle, and the game modes under it.
    page = ImageOps.fit(home, (840, 500), Image.Resampling.LANCZOS)
    title = ImageOps.contain(logo, (440, 142), Image.Resampling.LANCZOS)
    shadow(page, title, ((840 - title.width) // 2, 12))
    strip = plate((500, 84), 42, "#009070")
    strip.alpha_composite(plate((492, 76), 38, "#eeffee"), (4, 4))
    with tempfile.TemporaryDirectory() as tmp:
        icons = draw_icons(Path(tmp))
    for index, name in enumerate(("training", "private", "duel", "open-melee", "tournament")):
        icon = icons[f"icons/mode-{name}"].resize((52, 52), Image.Resampling.LANCZOS)
        colored = Image.new("RGBA", icon.size, "#009070")
        colored.putalpha(icon.getchannel("A"))
        strip.alpha_composite(colored, (36 + index * 94, 16))
    shadow(page, strip, (170, 384))
    save(page, contents / "bg.png")

    sword = Image.open(images / "icon.webp").convert("RGBA")
    gate = plate((280, 158), 16, "#009070")
    gate.alpha_composite(plate((272, 150), 13, "#eeffee"), (4, 4))
    gate.alpha_composite(rounded(ImageOps.fit(sword, (264, 142), Image.Resampling.LANCZOS, centering=(0.5, 0.45)), 0.07), (8, 8))
    ground = Image.new("RGBA", gate.size, "#009070")  # these pictures cannot be clear
    ground.alpha_composite(gate)
    save(ground, contents / "startup.png")

    # What the console shows until the app draws: the first page without its form.
    splash = Image.new("RGBA", (960, 544), "#009070")
    splash.alpha_composite(ImageOps.fit(home, (960, 464), Image.Resampling.LANCZOS), (0, 48))
    large = ImageOps.contain(logo, (590, 190), Image.Resampling.LANCZOS)
    shadow(splash, large, ((960 - large.width) // 2, (544 - large.height) // 2))
    save(splash, SCE_SYS / "pic0.png")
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
