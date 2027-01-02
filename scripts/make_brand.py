#!/usr/bin/env python3
"""make_brand.py – draws the mark, its icons and the pictures a link to the
website, the repository and the organization are shown with.

Usage: python3 scripts/make_brand.py
Needs CairoSVG and Pillow. The play button and its output pad match the
opening frame of the live logo.
"""
# SPDX-License-Identifier: MIT

import io
import pathlib

import cairosvg
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parents[1]
LOGO = ROOT / 'assets/logo'
ICONS = ROOT / 'packaging/icons/hicolor'
MEDIA = ROOT / 'docs/media'
FONTS = ROOT / 'site/fonts'

GREEN = '#7ab600'


def mark_svg():
  return f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="512" height="512">
  <defs>
    <linearGradient id="tile" x1="0" y1="0" x2="0" y2="1">
      <stop stop-color="#292929"/>
      <stop offset="1" stop-color="#101010"/>
    </linearGradient>
  </defs>
  <rect x="2" y="2" width="124" height="124" rx="28" fill="url(#tile)" stroke="#393939" stroke-width="2"/>
  <path d="M94 40 A39 39 0 1 0 98 80" fill="none" stroke="#ededed" stroke-width="13" stroke-linecap="round"/>
  <path d="M52 48 L80 64 L52 80 Z" fill="{GREEN}" stroke="{GREEN}" stroke-width="5" stroke-linejoin="round"/>
  <circle cx="98" cy="80" r="12.5" fill="{GREEN}"/>
</svg>
"""


def mark(size):
  """Rasterize the same artwork for desktop and link previews."""
  side = 4 * size
  data = cairosvg.svg2png(bytestring=mark_svg().encode(), output_width=side,
                         output_height=side)
  return Image.open(io.BytesIO(data)).resize((size, size), Image.LANCZOS)


def social():
  """What a chat or a feed shows beside a link to the website: 1200 x 630."""
  ground, panel, line = '#111214', '#17191c', '#2a2e33'
  text, muted, violet = '#e7e9ec', '#9aa0a8', '#a3a3ff'
  fine = 2
  image = Image.new('RGB', (1200 * fine, 630 * fine), ground)
  draw = ImageDraw.Draw(image)

  def font(name, size):
    return ImageFont.truetype(str(FONTS / f'{name}.woff2'), size * fine)

  def write(x, y, words, name, size, colour, anchor='ls'):
    draw.text((x * fine, y * fine), words, font=font(name, size), fill=colour,
              anchor=anchor)

  big = mark(72 * fine)
  image.paste(big, (72 * fine, 64 * fine), big)
  write(164, 113, 'GstPipeStudio', 'sans-semibold', 38, text)
  write(70, 250, 'Draw the vision pipeline.', 'sans-semibold', 82, text)
  write(70, 342, 'Drive it from your code.', 'sans-semibold', 82, text)

  # The pipeline of the first page (site/build.py, PROJECT), and its last part
  # marked as there.
  boxes = [('nvinfer', 'finds people', 72), ('nvtracker', 'follows them', 352),
           ('nvdsosd', 'draws them', 632), ('your program', 'acts on it', 912)]
  top, width, height = 430, 216, 92
  middle = top + height / 2
  for i, (name, does, x) in enumerate(boxes):
    yours = i == len(boxes) - 1
    draw.rounded_rectangle([x * fine, top * fine, (x + width) * fine,
                            (top + height) * fine], radius=12 * fine,
                           fill=panel, outline=violet if yours else line,
                           width=3 * fine if yours else 2 * fine)
    write(x + 22, top + 40, name, 'mono-regular', 24, text)
    write(x + 22, top + 71, does, 'sans-medium', 21, muted)
    if i:
      from_x = boxes[i - 1][2] + width
      draw.line([from_x * fine, middle * fine, x * fine, middle * fine],
                fill=GREEN, width=4 * fine)
      for at in (from_x, x):
        draw.ellipse([(at - 7) * fine, (middle - 7) * fine,
                      (at + 7) * fine, (middle + 7) * fine], fill=GREEN)
  write(72, top + height + 52, 'For NVIDIA DeepStream and GStreamer. '
        'Free and open source.', 'sans-medium', 24, muted)
  return image.resize((1200, 630), Image.LANCZOS)


# The pipelines behind the name: row by row, each element with its middle and
# those it leads to.
BEHIND = {
    'v4l2src': (100, 62, ['videoconvert']),
    'videoconvert': (330, 112, ['tee']),
    'tee': (560, 62, ['queue', 'queue ']),
    'queue': (790, 40, ['x264enc']),
    'x264enc': (1000, 40, ['filesink']),
    'filesink': (1200, 90, []),
    'queue ': (790, 130, ['compositor']),
    'compositor': (1010, 150, ['autovideosink']),
    'autovideosink': (1200, 190, []),
    'rtspsrc': (100, 540, ['rtph264depay']),
    'rtph264depay': (330, 580, ['nvv4l2decoder']),
    'nvv4l2decoder': (560, 580, ['nvstreammux']),
    'nvurisrcbin': (330, 480, ['nvstreammux']),
    'nvstreammux': (790, 530, ['nvinfer']),
    'nvinfer': (1000, 500, ['appsink']),
    'appsink': (1200, 560, []),
}


def poster():
  """What a link to the repository is shown with: 1280 x 640. GitHub takes it
  by hand only, under Settings > General > Social preview."""
  ground, panel, line = '#111214', '#141618', '#2b2f34'
  text, muted, quiet, wire = '#f1f2f4', '#b4bac2', '#565c64', '#34500f'
  fine, width, height = 2, 1280, 640
  image = Image.new('RGB', (width * fine, height * fine), ground)
  draw = ImageDraw.Draw(image)

  def font(name, size):
    return ImageFont.truetype(str(FONTS / f'{name}.woff2'), size * fine)

  half, high = 78, 20
  for x, y1, following in BEHIND.values():
    for then in following:
      x1, x2, y2 = x + half, BEHIND[then][0] - half, BEHIND[then][1]
      turn = x2 - 22
      draw.line([(x * fine, y * fine) for x, y in
                 ((x1, y1), (turn, y1), (turn, y2), (x2, y2))],
                fill=wire, width=2 * fine, joint='curve')
  for name, (x, y, _) in BEHIND.items():
    draw.rounded_rectangle([(x - half) * fine, (y - high) * fine,
                            (x + half) * fine, (y + high) * fine],
                           radius=8 * fine, fill=panel, outline=line,
                           width=2 * fine)
    draw.text((x * fine, y * fine), name.strip(), fill=quiet, anchor='mm',
              font=font('mono-regular', 15))

  words, says = 'GstPipeStudio', 'GStreamer pipelines you can see.'
  name_font, tile, gap = font('sans-semibold', 112), 124, 30
  wide = draw.textlength(words, font=name_font) / fine
  left = (width - wide - tile - gap) / 2
  middle = height / 2 - 26
  big = mark(tile * fine)
  image.paste(big, (round(left * fine), round((middle - tile / 2) * fine)), big)
  draw.text(((left + tile + gap) * fine, (middle + 38) * fine), words,
            font=name_font, fill=text, anchor='ls')
  draw.text((width / 2 * fine, (middle + 122) * fine), says,
            font=font('sans-medium', 40), fill=muted, anchor='ms')
  return image.resize((width, height), Image.LANCZOS)


def main():
  svg = mark_svg()
  (LOGO / 'gstpipestudio.svg').write_text(svg)
  (ROOT / 'agent_plugin/gstpipestudio/assets/logo.svg').write_text(svg)
  (ICONS / 'scalable/apps/gstpipestudio.svg').write_text(svg)
  for size in (16, 24, 32, 48, 64, 128, 256, 512):
    mark(size).save(ICONS / f'{size}x{size}/apps/gstpipestudio.png',
                    optimize=True)
  social().save(MEDIA / 'social.png', optimize=True)
  poster().save(MEDIA / 'repository.png', optimize=True)


if __name__ == '__main__':
  main()
