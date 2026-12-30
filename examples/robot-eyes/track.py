#!/usr/bin/env python3
"""Knows everyone again from picture to picture, and draws the way they went."""
import collections

from drawing import Drawing
from eye import Eye
from play import play

LONG = 60  # places a trail keeps

eye = Eye()
trails = collections.defaultdict(lambda: collections.deque(maxlen=LONG))


def look(picture):
    drawing = Drawing()
    for person in picture.objects:
        trail = trails[person.id]
        x, y = person.left + person.width / 2, person.top + person.height
        if trail:  # a box trembles a little; the way someone went does not
            x, y = trail[-1][0] * 0.8 + x * 0.2, trail[-1][1] * 0.8 + y * 0.2
        trail.append((x, y))
        drawing.trail(trail)
        drawing.box(person, f"#{person.id}")
    drawing.title("TRACK", f"{len(trails)} seen so far")
    eye.drawing = str(drawing)


play(eye, look)
