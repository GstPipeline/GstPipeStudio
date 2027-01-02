#!/usr/bin/env python3
"""build.py – makes the website out of the guide, the examples and this folder.

Usage: site/build.py <viewer.wasm> [<output folder>]    (build-site/ otherwise)
GPS_RELEASED=v0.3.1 is the newest release: the pages say so where it is older
than what they are about.
GPS_FILMS=<folder> plays the films out of it (<name>.mp4) where YouTube does not
have them yet; without it such a film is only its silent part.

viewer/build.sh makes viewer.wasm, which draws the pictures here too. Needs
Python's markdown package and node; no GStreamer and nothing of the program
built. No page loads anything from another server; a film with its sound comes
from YouTube once somebody starts it.
"""
# SPDX-License-Identifier: MIT

import html
import json
import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys

import markdown

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
SITE = 'https://gstpipeline.github.io/GstPipeStudio/'
CODE = 'https://github.com/GstPipeline/GstPipeStudio/blob/main/'
TITLE = 'GstPipeStudio'


def guide_order():
  """The guide's groups and their pages, as its first page lists them."""
  groups = []
  for line in (REPO / 'docs/guide/README.md').read_text().splitlines():
    if heading := re.fullmatch(r'\*\*([^,*]+).*\*\*', line):
      groups.append((heading[1], []))
    elif page := re.match(r'(?:-|\d\.) \[[^]]+\]\(([\w-]+)\.md\)', line):
      groups[-1][1].append(page[1])
  return groups


GUIDE = guide_order()

# The gallery's order: from what everybody can try to what one looks for.
EXAMPLES = [
    'webcam', 'webcam-record', 'play-a-video', 'smaller-video',
    'time-on-the-picture', 'picture-in-picture', 'four-in-one',
    'picture-every-second', 'network-camera', 'network-camera-record',
    'send-over-the-network', 'receive-from-the-network', 'live-on-a-web-page',
    'record-the-microphone', 'find-the-slow-one',
]

# The projects above them, which need more than one file: their folder, a picture
# and whose recording it shows.
PROJECTS = [
    ('films', 'What the films use', 'film-photos.webp',
     'A camera that dies, a counter that stays at 0, a photo of every truck. '
     'Each begins with what does not work, and ends with the program that '
     'does.', 'Kathinka Engels / Sounds of Changes', '3.0'),
    ('robot-eyes', 'Eyes for a robot', 'robot-eyes.webp',
     'Find people, follow one, turn to them, wait for who is lost, choose '
     'among four cameras: six short Python programs over one detector.',
     'MEVA, Kitware and IARPA', '4.0'),
]

# What the viewer shows besides the gallery's.
VIEWED = {'four-cameras': 'robot-eyes/wall'}

# The films of the first page: their address on YouTube, how long they are, and
# what is seen. media/film-<name>.mp4 is a silent part, which plays by itself.
FILMS = {
    'cameras': (
        'lczhXf8fwtM', '0:51',
        'Four cameras of one place. One of them is switched off and all '
        'four pictures stop. GstPipeStudio says so before it happens; '
        'after one click the other three play on.'),
    'photos': (
        'n04Z9ibAQ9Q', '0:58',
        'Trucks on a motorway. Beside the picture a folder fills with one '
        'photo of each truck, taken by a Python program of fourteen '
        'lines.'),
    'count': (
        'J_K3nzieYMQ', '0:59',
        'Cars cross a line on a motorway and the counter stays at 0. In '
        'GstPipeStudio one click puts the missing tracker in, and the '
        'same script counts one, two, three.'),
    'hide': (
        '61lMRDwzuAw', '0:47',
        'People on a crossing. Seven lines are typed in GstPipeStudio, '
        'compiled and put behind the detector: everybody it finds is a '
        'black box now.'),
    'ai': (
        '9aSesSr4RYA', '0:40',
        'A camera that hangs upside down, and a detector that finds '
        'nobody. Claude Code looks at the picture and adds one element, '
        'and people and cars are found.'),
}


class Example:
  """An example's words and parameters, and what the viewer makes of it."""

  def __init__(self, name):
    self.name = name
    self.text = (REPO / 'examples' / f'{name}.conf').read_text()
    notes = [line[1:].strip() for line in
             self.text.split('\n\n')[0].splitlines()]
    self.title = notes[0]
    parts = '\n'.join(notes[1:]).strip().split('\n\n')
    self.words = parts[0].replace('\n', ' ')
    self.parameters = [line.split(': ', 1) for line in
                       '\n'.join(parts[1:]).splitlines() if ': ' in line]
    self.picture = self.launch = ''

  def command(self):
    """How it is run, with its first parameter as an example."""
    given = []
    if self.parameters:
      name, words = self.parameters[0]
      element, prop = re.search(
          rf'^\[expose:{name}\]\ntarget=(.+)\.(.+)$', self.text, re.M).groups()
      part = self.text.split(f'[element:{element}]')[1].split('\n\n')[0]
      value = (re.search(rf'^prop\.{prop}=(.+)$', part, re.M) or
               re.search(r'(/[\w/]+)', words))
      given = [f'{name}={shlex.quote(value[1])}']
    return ' '.join(['gps-run', f'{self.name}.conf', *given])


def drawn(wasm, texts):
  """The viewer's answer to each text."""
  answers = json.loads(subprocess.run(
      ['node', str(HERE / 'viewer/draw.mjs'), wasm], input=json.dumps(texts),
      text=True, check=True, capture_output=True).stdout)
  for text, answer in zip(texts, answers):
    if 'error' in answer:
      raise SystemExit(f'the viewer does not read {text!r}: {answer["error"]}')
  return answers


STYLE = re.compile(r'<style>\n?(.*?)</style>\n?', re.S)


def inline(svg):
  """A picture as a part of a page, which has its style (page_style) and its
  ground."""
  svg = STYLE.sub('', svg, count=1)
  svg = re.sub(r'<rect class="paper"[^>]*/>\n?', '', svg, count=1)
  return svg.replace('<svg ', '<svg class="pipeline" ', 1)


def page_style(svg):
  """The picture's own style for a page: only for pictures, and dark where the
  page is, which may be chosen on it."""
  def scoped(rules, at):
    return re.sub(r'([^{}]+)\{([^{}]*)\}', lambda m: ','.join(
        f'{at}svg.pipeline {name.strip()}' for name in m[1].split(',')) +
        '{' + m[2] + '}\n', rules)
  style = STYLE.search(svg)[1]
  light, dark = re.fullmatch(
      r'(.*?)@media\(prefers-color-scheme:dark\)\{(.*)\}\s*', style,
      re.S).groups()
  return (scoped(light, '') + '@media screen and (prefers-color-scheme:dark){' +
          scoped(dark, ':root:not([data-theme="light"]) ') + '}@media screen{' +
          scoped(dark, ':root[data-theme="dark"] ') + '}')


def fill(text, values):
  def one(match):
    key = match[1]
    if key not in values:
      raise SystemExit(f'nothing is known of {{{{{key}}}}}')
    return values[key]
  return re.sub(r'\{\{([^{}]+)\}\}', one, text)


class Site:

  def __init__(self, wasm, out):
    self.out = out
    self.wasm = wasm
    self.examples = {n: Example(n) for n in EXAMPLES}
    self.viewed = {n: Example(at) for n, at in VIEWED.items()}
    every = [*self.examples.values(), *self.viewed.values()]
    for example, answer in zip(every, drawn(wasm, [e.text for e in every])):
      example.picture, example.launch = answer['svg'], answer['launch']
    self.not_yet = not_yet()
    left = {f.stem for f in (REPO / 'examples').glob('*.conf')} - set(EXAMPLES)
    if left:
      raise SystemExit(f'no place in the gallery: {", ".join(sorted(left))}')
    self.layout = (HERE / 'layout.html').read_text()
    self.pages = []

  def write(self, path, title, description, content, kind='text'):
    """A page at path ('' or 'guide/slow/'). '404.html' is shown at every
    address that is none, so its links begin at the top."""
    lost = path.endswith('.html')
    root = ('/' + SITE.split('/', 3)[3] if lost else
            '../' * path.count('/') or './')
    extra_head = ''
    if kind == 'first':
      extra_head = (f'<link rel="stylesheet" href="{root}home.css">\n'
                    f'<script defer src="{root}get.js"></script>\n')
    elif kind == 'viewer':
      extra_head = f'<script defer src="{root}view.js"></script>\n'
    values = {'root': root, 'site': SITE, 'url': SITE + path, 'kind': kind,
              'title': html.escape(title),
              'description': html.escape(description),
              'scripts': extra_head}
    for place in ('guide', 'examples', 'view'):
      here = path.startswith(place + '/')
      values[f'at-{place}'] = ' aria-current="page"' if here else ''
    values['content'] = fill(content, {**values, **self.made(root)})
    file = self.out / path if lost else self.out / path / 'index.html'
    file.parent.mkdir(parents=True, exist_ok=True)
    file.write_text(fill(self.layout, values))
    if not lost:
      self.pages.append(path)

  def made(self, root):
    values = {'flow': flow(PROJECT, 1128, 'wide') + flow(
        [('cameras', 'four of them', 112), ('nvinfer', 'finds people', 118),
         ('your program', 'acts on it', 126)], 420, 'small'),
              'not-yet': self.not_yet}
    for name in FILMS:
      values[f'film:{name}'] = film(name, root)
    for file in (HERE / 'parts').glob('*'):
      language = {'.cpp': 'cpp', '.py': 'python'}.get(file.suffix, 'script')
      text = html.escape(file.read_text().rstrip())
      values[f'code:{file.name}'] = f'<pre>{coloured(text, language)}</pre>'
    return values

  def gallery(self, names, root):
    out = []
    for name in names:
      e = self.examples[name]
      # Large enough to read: what is too wide goes on beyond the edge.
      picture = re.sub(
          r'width="(\d+)" height="(\d+)"',
          lambda m: ' '.join(f'{side}="{int(n) * 0.72:.0f}"' for side, n in
                             zip(('width', 'height'), m.groups())),
          inline(e.picture), count=1)
      out.append(
          f'<li><a href="{root}examples/{name}/"><span class="shot canvas">'
          f'{picture}</span><b>{html.escape(e.title)}</b>'
          f'<span>{html.escape(e.words)}</span></a></li>')
    return f'<ul class="gallery">{"".join(out)}</ul>'

  def projects(self, root):
    out = []
    for folder, title, picture, words, owner, licence in PROJECTS:
      terms = f'https://creativecommons.org/licenses/by/{licence}/'
      out.append(
          f'<li><a href="{CODE.replace("/blob/", "/tree/")}examples/{folder}">'
          f'<img src="{root}media/{picture}" alt="" width="800" height="450" '
          f'loading="lazy"><b>{title}</b><span>{words}</span></a>'
          f'<small>Recording: {owner}, <a href="{terms}">CC BY {licence}</a>, '
          'drawn over</small></li>')
    return f'<ul class="gallery projects">{"".join(out)}</ul>'

  # ---- the guide

  def guide_side(self, here, titles, root):
    out = []
    for group, names in GUIDE:
      out.append(f'<p>{group}</p><ul>')
      for name in names:
        at = ' aria-current="page"' if name == here else ''
        out.append(f'<li><a href="{root}guide/{name}/"{at}>{titles[name]}</a>')
      out.append('</ul>')
    return f'<nav class="side" aria-label="The guide">{"".join(out)}</nav>'

  def prose(self, text, root):
    """Markdown as the guide writes it, its links as the website has them."""
    body = markdown.markdown(
        text, extensions=['fenced_code', 'tables', 'toc', 'sane_lists'],
        extension_configs={'toc': {'slugify': slug}})

    def link(match):
      to = match[1]
      if re.match(r'(https?:|#|mailto:)', to):
        return match[0]
      if to.startswith('../development/'):
        return f'href="{CODE}docs/{to[3:]}"'
      if to.startswith('../'):
        return f'href="{root}{to[3:]}"'
      page, _, name = to.partition('#')
      page = page.removesuffix('.md')
      page = '' if page == 'README' else page + '/'
      return f'href="{root}guide/{page}{"#" + name if name else ""}"'

    body = re.sub(r'href="([^"]*)"', link, body)
    body = body.replace('src="../media/', f'src="{root}media/')
    body = re.sub(r'<table>.*?</table>', r'<div class="wide">\g<0></div>',
                  body, flags=re.S)
    return re.sub(r'<pre><code(?: class="language-(\w+)")?>(.*?)</code></pre>',
                  lambda m: code(m[2], m[1]), body, flags=re.S)

  def guide(self):
    folder = REPO / 'docs' / 'guide'
    order = [n for _, names in GUIDE for n in names]
    there = {f.stem for f in folder.glob('*.md')} - {'README'}
    if there != set(order):
      raise SystemExit(f'the guide and its order differ: {there ^ set(order)}')
    texts = {n: (folder / f'{n}.md').read_text() for n in order}
    titles = {n: re.match(r'# (.+)', t)[1] for n, t in texts.items()}
    for i, name in enumerate(order):
      root = '../../'
      body = self.prose(texts[name], root)
      before = order[i - 1] if i else None
      after = order[i + 1] if i + 1 < len(order) else None
      ends = ''.join(
          f'<a href="{root}guide/{n}/">{arrow.format(titles[n])}</a>'
          if n else '<span></span>'
          for n, arrow in ((before, '← {}'), (after, '{} →')))
      first = re.search(r'<p>(.*?)</p>', body, flags=re.S)[1]
      if name == 'install':
        body = body.replace('</h1>', '</h1>' + self.not_yet, 1)
      self.write(
          f'guide/{name}/', f'{titles[name]} · {TITLE}', plain(first),
          f'<div class="page"><article class="prose">{literal(body)}'
          f'<nav class="next" aria-label="The next page">{ends}</nav>'
          f'</article>{self.guide_side(name, titles, root)}</div>')
    body = self.prose((folder / 'README.md').read_text(), '../')
    self.write('guide/', f'The guide · {TITLE}',
               'How to draw a vision pipeline with GStreamer and DeepStream, and drive it from your code.',
               f'<div class="page"><article class="prose">{literal(body)}'
               f'</article>{self.guide_side("", titles, "../")}</div>')

  # ---- the examples

  def gallery_pages(self):
    self.write(
        'examples/', f'DeepStream and GStreamer examples · {TITLE}',
        'Vision projects with NVIDIA DeepStream and Python, and GStreamer '
        'pipelines for cameras, recording and the network, to run and change.',
        '<div class="hero" style="padding-bottom:0"><h1 style="font-size:'
        'clamp(2.2rem,5vw,3.6rem)">Examples</h1><p class="lead">Files to run, '
        'to break and to change.</p></div><div class="story">'
        '<h2>Vision projects</h2><p>A detector, and a program that acts on '
        'what it finds. For NVIDIA DeepStream.</p>'
        + self.projects('../') +
        '<h2>Single pipelines</h2><p>They need no graphics card. '
        'Each says which values are yours to change. In the program they are '
        'under Help &gt; Open an Example.</p>'
        + literal(self.gallery(EXAMPLES, '../')) +
        '</div>')
    for name, e in self.examples.items():
      values = ''.join(
          f'<tr><td><code>{html.escape(k)}</code></td>'
          f'<td>{html.escape(v)}</td></tr>' for k, v in e.parameters)
      table = ('<h2>Yours to change</h2><div class="wide"><table><tbody>'
               f'{values}</tbody></table></div>') if values else ''
      self.write(
          f'examples/{name}/', f'{e.title} with GStreamer · {TITLE}', e.words,
          '<div class="page" style="display:block"><article class="prose" '
          'style="max-width:none">'
          f'<p style="margin:0"><a href="../">All examples</a></p>'
          f'<h1>{html.escape(e.title)}</h1>'
          f'<p style="max-width:45em">{html.escape(e.words)}</p>'
          f'<div class="drawn canvas">{literal(inline(e.picture))}</div>'
          f'<div style="max-width:52em">{table}'
          '<h2>In a terminal</h2>'
          + literal(code(html.escape(e.command()), 'sh')) +
          '<p>Or with GStreamer alone:</p>'
          + literal(code(html.escape(e.launch.strip()), 'sh')) +
          '<h2>In the window</h2><p>Help &gt; Open an Example, or take '
          f'<a href="{name}.conf" download>{name}.conf</a> and drop it on the '
          f'window. <a href="../../view/#example={name}">Look at it in the '
          'viewer</a>.</p></div></article></div>')
      (self.out / 'examples' / name / f'{name}.conf').write_text(e.text)

  # ---- the rest

  def files(self):
    for name in ('site.js', 'view.js', 'home.css', 'get.js', 'intro.js', 'menu.js'):
      shutil.copy(HERE / name, self.out / name)
    some = next(iter(self.examples.values()))
    # First the picture's own, so that a page can say otherwise.
    (self.out / 'style.css').write_text(
        page_style(some.picture) + (HERE / 'style.css').read_text())
    shutil.copytree(HERE / 'fonts', self.out / 'fonts', dirs_exist_ok=True)
    media = self.out / 'media'
    media.mkdir(exist_ok=True)
    shutil.copy(REPO / 'assets/logo/gstpipestudio.svg', media / 'mark.svg')
    if (REPO / 'docs/media').is_dir():
      for file in (REPO / 'docs/media').glob('*.*'):
        if file.suffix in ('.png', '.webp', '.mp4', '.svg'):
          shutil.copy(file, media)
    for name, (address, *_) in FILMS.items():
      if PREVIEW and not address:
        shutil.copy(pathlib.Path(PREVIEW) / f'{name}.mp4', media)
    shutil.copy(self.wasm, self.out / 'viewer.wasm')
    ex_json = {n: {'title': e.title, 'text': e.text, 'launch': e.launch}
               for n, e in (self.examples | self.viewed).items()}
    (self.out / 'examples.json').write_text(json.dumps(ex_json))
    (self.out / '.nojekyll').touch()
    (self.out / 'sitemap.xml').write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<urlset '
        'xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' +
        ''.join(f'<url><loc>{SITE}{p}</loc></url>\n' for p in self.pages) +
        '</urlset>\n')

  def build(self):
    self.write('', f'{TITLE}: draw the vision pipeline, drive it from your code',
               'The desktop studio for NVIDIA DeepStream and GStreamer. Put '
               'cameras, a model and a tracker on a canvas, watch them work, '
               'and take home a Python or C++ class. Free and open source.',
               (HERE / 'index.html').read_text(), 'first')
    self.guide()
    self.gallery_pages()
    self.write('view/', f'GStreamer pipeline viewer · {TITLE}',
               'Paste a gst-launch line, or the code that holds one, and see '
               'the pipeline. It is drawn in your browser; nothing is sent.',
               (HERE / 'view.html').read_text(), 'viewer')
    self.write('404.html', f'No such page · {TITLE}',
               'There is no page at this address.',
               '<div class="hero"><h1>There is no page here</h1>'
               '<p class="lead">The address may be an old one. '
               '<a href="{{root}}guide/">The guide</a>, '
               '<a href="{{root}}examples/">the examples</a> and '
               '<a href="{{root}}view/">the viewer</a> are where they '
               'were.</p></div>')
    self.files()
    print(f'{len(self.pages)} pages in {self.out}')


def slug(value, separator):
  """The names GitHub gives headings, so that one link serves both."""
  text = re.sub(r'[^\w\- ]', '', value.strip().lower())
  return text.replace(' ', separator)


def plain(text):
  text = html.unescape(re.sub(r'<[^>]+>', '', text)).replace('\n', ' ')
  return text if len(text) < 158 else text[:155].rsplit(' ', 1)[0] + ' …'


def not_yet():
  """What is said while the version of these pages cannot be downloaded."""
  about = re.search(r'^project\(GstPipeStudio VERSION ([\d.]+)',
                    (REPO / 'CMakeLists.txt').read_text(), re.M)[1]
  newest = os.environ.get('GPS_RELEASED', '').strip().removeprefix('v')
  parts = [[int(n) for n in v.split('.')] for v in (newest or about, about)]
  if parts[0] >= parts[1]:
    return ''
  return (f'<p class="notyet">Version {about.removesuffix(".0")}, which these '
          'pages are about, is not out yet. Today\'s package is '
          f'{html.escape(newest)}: it lacks some of what they show.</p>')


PREVIEW = os.environ.get('GPS_FILMS', '')


def film(name, root):
  """A film: its silent part, and over it the way to the whole."""
  address, long, seen = FILMS[name]
  part = (f'<video src="{root}media/film-{name}.mp4" '
          f'poster="{root}media/film-{name}.webp" width="1280" '
          'height="720" muted loop playsinline preload="none" '
          f'aria-label="{html.escape(seen)}"></video>')
  if address:
    to = f'https://www.youtube.com/watch?v={address}'
  elif PREVIEW:
    to = f'{root}media/{name}.mp4'
  elif os.environ.get('GPS_RELEASED'):
    raise SystemExit(f'the film "{name}" is not on YouTube: see FILMS')
  else:
    return part
  return (f'<a class="watch" href="{to}">{part}<span><svg viewBox="0 0 24 24" '
          'aria-hidden="true"><path d="M8 5v14l11-7z"/></svg><i>Watch with sound</i> '
          f'<small>{long}</small></span></a>')


# The project of the first page: its elements, what each one does, how wide it is
# drawn. intro.js has the same pipeline in its background, and brings it here.
PROJECT = [('nvmultiurisrcbin', 'your cameras', 178),
           ('nvinfer', 'finds people', 132),
           ('nvtracker', 'follows them', 132),
           ('nvdsosd', 'draws them', 132),
           ('your program', 'acts on it', 148)]


def flow(boxes, width, name):
  """A pipeline in one row, with data that moves along it."""
  gap = (width - 4 - sum(w for *_, w in boxes)) / (len(boxes) - 1)
  links, cards, pins, left = '', '', '', 2
  for i, (title, words, wide) in enumerate(boxes):
    if i:
      path = f'd="M{left - gap:.0f} 36H{left:.0f}" pathLength="1"'
      links += (f'<path {path} class="wire"/><path {path} class="wire packet" '
                f'style="animation-delay:{i * .3:.1f}s"/>')
      pins += ''.join(f'<circle cx="{x:.0f}" cy="36" r="4.5" class="pin"/>'
                      for x in (left - gap, left))
    cards += (f'<g transform="translate({left + wide / 2:.0f} 36)"'
              f'{" class=yours" if i == len(boxes) - 1 else ""}>'
              f'<rect class="card" x="{-wide / 2}" y="-33" width="{wide}" '
              f'height="66" rx="9"/><text y="-8" class="title">{title}</text>'
              f'<path stroke="var(--line)" d="M{1 - wide / 2} 1h{wide - 2}"/>'
              f'<text y="22" class="value">{words}</text></g>')
    left += wide + gap
  told = ', '.join(f'{title}: {words}' for title, words, _ in boxes)
  return (f'<svg class="flow {name}" viewBox="0 0 {width} 72" role="img" '
          f'aria-label="The pipeline. {told}.">{links}{cards}{pins}</svg>')


def literal(text):
  """Text that is no template, however it looks."""
  return text.replace('{{', '&#123;&#123;')


WORDS = {
    'python': 'from import for in if else return with as def class lambda while',
    'cpp': 'for if const auto return int struct class void while continue',
    'script': 'on for in if else',
}


def coloured(text, language):
  if language in ('sh', 'python', 'ini', 'cpp', 'script'):
    note = r'//[^\n]*' if language == 'cpp' else r'(?<![\w$&])#[^\n]*'
    text = re.sub(rf'({note})|(&quot;[^\n]*?&quot;)',
                  lambda m: f'<span class="{"c" if m[1] else "s"}">{m[0]}'
                  '</span>', text)
  if language in WORDS:
    words = '|'.join(WORDS[language].split())
    text = re.sub(rf'(<span.*?</span>)|\b({words})\b',
                  lambda m: m[1] or f'<span class="k">{m[2]}</span>', text)
  return text


def code(text, language):
  """Code with its notes, texts and words coloured. text is escaped already."""
  return f'<div class="code"><pre>{coloured(text, language).rstrip()}</pre></div>'


def main():
  if len(sys.argv) < 2:
    raise SystemExit(__doc__)
  out = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else REPO / 'build-site')
  out.mkdir(parents=True, exist_ok=True)
  Site(sys.argv[1], out).build()


if __name__ == '__main__':
  main()
