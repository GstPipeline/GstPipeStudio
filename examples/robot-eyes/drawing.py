"""What is drawn on one picture. str(drawing) is an SVG, which GStreamer's own rsvgoverlay lays over the video."""
from html import escape

from lens import HEIGHT, WIDTH, Lens

GREEN, AMBER, RED, BLUE, GREY = "#76b900", "#ffb000", "#ff5a5a", "#4aa3ff", "#a7adb8"
LETTER = 10.6  # the width of one, at most, in the size of a name


class Drawing:
    def __init__(self, lens=None):
        """With a lens, everything is drawn where the lens shows it."""
        self._lens = lens or Lens()
        self._marks = []

    def box(self, thing, words="", colour=GREEN):
        left, top = self._lens.on_screen(thing.left, thing.top)
        wide, high = thing.width * self._lens.zoom, thing.height * self._lens.zoom
        self._marks.append(f'<rect x="{left:.1f}" y="{top:.1f}" width="{wide:.1f}" height="{high:.1f}" rx="5" fill="none" '
                           f'stroke="{colour}" stroke-width="3"/>')
        if words:
            top = max(top, 26)  # a name stays on the picture
            self._marks.append(f'<rect x="{left - 1.5:.1f}" y="{top - 26:.1f}" width="{len(words) * LETTER + 14:.1f}" height="24" '
                               f'rx="5" fill="{colour}"/>')
            self._text(left + 6, top - 9, words, 16, "#000", bold=True)

    def trail(self, places, colour=GREEN):
        """Where something has been, the oldest first."""
        points = " ".join("{:.1f},{:.1f}".format(*self._lens.on_screen(x, y)) for x, y in places)
        self._marks.append(f'<polyline points="{points}" fill="none" stroke="{colour}" stroke-width="4" stroke-linecap="round" '
                           'stroke-linejoin="round" stroke-opacity=".85"/>')

    def arrow(self, x, y, colour=AMBER):
        """From the robot, at the bottom, to a place."""
        x, y = self._lens.on_screen(x, y)
        self._marks.append(f'<path d="M{WIDTH / 2},{HEIGHT - 96} L{x:.1f},{y:.1f}" stroke="{colour}" stroke-width="6" '
                           f'stroke-linecap="round"/><circle cx="{x:.1f}" cy="{y:.1f}" r="10" fill="{colour}"/>')

    def ring(self, x, y, colour=RED):
        x, y = self._lens.on_screen(x, y)
        self._marks.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="60" fill="none" stroke="{colour}" stroke-width="4" '
                           'stroke-dasharray="14 10"/>')

    def title(self, name, words=""):
        """At the top left, on glass."""
        self._glass(20, 20, 56 + len(name) * 21 + len(words) * 11, 54)
        self._text(38, 56, name, 26, "#fff", bold=True)
        self._text(54 + len(name) * 21, 55, words, 19, "#d5d9e0")

    def note(self, words):
        """At the bottom, in the middle."""
        wide = len(words) * 15 + 48
        self._glass(WIDTH / 2 - wide / 2, HEIGHT - 84, wide, 54)
        self._text(WIDTH / 2, HEIGHT - 48, words, 26, "#fff", middle=True)

    def _glass(self, x, y, wide, high):
        self._marks.append(f'<rect x="{x:.0f}" y="{y:.0f}" width="{wide:.0f}" height="{high}" rx="14" fill="#000" fill-opacity=".66"/>')

    def _text(self, x, y, words, size, colour, bold=False, middle=False):
        style = (' font-weight="bold"' if bold else "") + (' text-anchor="middle"' if middle else "")
        self._marks.append(f'<text x="{x:.1f}" y="{y:.1f}" font-family="sans-serif" font-size="{size}" fill="{colour}"{style}>'
                           f'{escape(words)}</text>')

    def __str__(self):
        return f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}">{"".join(self._marks)}</svg>'
