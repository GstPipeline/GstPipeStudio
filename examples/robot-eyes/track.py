#!/usr/bin/env python3
"""Knows everyone and every vehicle again from picture to picture, and draws the way they went."""
import collections

from drawing import MANY, Drawing
from eye import Eye
from play import play
from steady import Steady

LONG = 60  # places a trail keeps

eye = Eye()
steady = Steady()
eye.left_out = "3"  # road signs: see detect.py
trails = collections.defaultdict(lambda: collections.deque(maxlen=LONG))


def look(picture):
    picture = steady(picture)
    drawing = Drawing()
    for thing in picture.objects:
        trail = trails[thing.id]
        x, y = thing.left + thing.width / 2, thing.top + thing.height
        if trail:  # a box trembles a little; the way someone went does not
            x, y = trail[-1][0] * 0.8 + x * 0.2, trail[-1][1] * 0.8 + y * 0.2
        trail.append((x, y))
        colour = MANY[thing.id % len(MANY)]
        drawing.trail(trail, colour)
        drawing.box(thing, f"#{thing.id}", colour)
    drawing.title("TRACK", f"{len(trails)} seen so far")
    eye.drawing = str(drawing)


play(eye, look)
