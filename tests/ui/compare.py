"""Puts pictures of the web client and of the app beside each other: compare.py NAME... Reads and writes build/shots."""
import sys
from pathlib import Path
from PIL import Image, ImageChops

folder = Path(__file__).resolve().parents[2] / 'build/shots'
for name in sys.argv[1:]:
    web, app = Image.open(folder / f'web-{name}.png').convert('RGB'), Image.open(folder / f'{name}.png').convert('RGB')
    app = app.crop((0, 0, 960, 544)).resize((web.width, 544))
    difference = ImageChops.difference(web, app).convert('L')
    sheet = Image.new('RGB', (web.width * 2, 544))
    sheet.paste(web, (0, 0)), sheet.paste(app, (web.width, 0))
    sheet.save(folder / f'both-{name}.png')
    difference.point(lambda value: min(255, value * 3)).save(folder / f'diff-{name}.png')
    print(name, 'mean difference', round(sum(i * n for i, n in enumerate(difference.histogram())) / (web.width * 544), 2))
