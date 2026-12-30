#!/usr/bin/env python3
"""An eye that decides by itself. It SEARCHes, FOLLOWs the nearest person it is sure of, and when they are LOST it waits
where they were, before it searches again.

Every mode is one function: it looks at a picture, draws, and says which mode comes next. In the window: a click follows
someone else, the space bar lets go.
"""
import collections

from drawing import AMBER, BLUE, GREY, RED, Drawing
from eye import Eye
from lens import Lens
from play import play
from robot import in_words, turn_to
from steady import Steady
from window import listen

SURE = 12  # pictures in which someone was seen, before they are followed
WAITS = 3.0  # seconds for someone who is lost
NEAR = 160  # pixels: who comes back so near to where someone was lost is them

eye = Eye()
lens = Lens()
steady = Steady()
seen = collections.Counter()  # how often each one was seen
target = None  # the last we saw of whom we follow
lost_at = 0.0
wish = None  # what somebody did in the window


def middle(thing):
    return thing.left + thing.width / 2, thing.top + thing.height / 2


def search(picture, drawing):
    global target
    lens.look_wide()
    for person in picture.objects:
        seen[person.id] += 1
        drawing.box(person, f"#{person.id}  {min(1, seen[person.id] / SURE):.0%}", BLUE)
    sure = [person for person in picture.objects if seen[person.id] >= SURE]
    if not sure:
        return search
    target = max(sure, key=lambda person: person.height)
    return follow


def follow(picture, drawing):
    global target, lost_at
    now = next((person for person in picture.objects if person.id == target.id), None)
    if not now:
        lost_at = picture.time
        return lost
    target = now
    lens.look_at(target)
    for person in picture.objects:
        drawing.box(person, f"#{person.id}", AMBER if person is target else GREY)
    drawing.arrow(*middle(target))
    drawing.note(in_words(turn_to(target)))
    return follow


def lost(picture, drawing):
    global target
    x, y = middle(target)
    back = [person for person in picture.objects if abs(middle(person)[0] - x) < NEAR and abs(middle(person)[1] - y) < NEAR]
    if back:
        target = back[0]
        return follow
    drawing.ring(x, y, RED)
    left = WAITS - (picture.time - lost_at)
    drawing.note(f"waiting {max(0, left):.0f} s")
    if left > 0:
        return lost
    seen.clear()
    return search


def do_as_wished(picture):
    """Someone's click or key goes before what the eye would do."""
    global wish, target, mode
    if wish == "let go":
        seen.clear()
        mode = search
    elif wish:
        x, y = wish
        for person in picture.objects:
            if person.left <= x <= person.left + person.width and person.top <= y <= person.top + person.height:
                target, mode = person, follow
    wish = None


def look(picture):
    global mode
    picture = steady(picture)
    do_as_wished(picture)
    for _ in range(3):  # a mode that hands over leaves this picture to the next one: none is shown without a drawing
        drawing = Drawing(lens)
        drawing.title(mode.__name__.upper(), f"{len(picture.objects)} here, {lens.zoom:.1f}x")
        before, mode = mode, mode(picture, drawing)
        if mode is before:
            break
    eye.lens = str(lens)
    eye.drawing = str(drawing)


def click(x, y):
    global wish
    wish = lens.in_camera(x, y)


def key(name):
    global wish
    if name == "space":
        wish = "let go"


mode = search
listen(eye.element("screen"), click, key)
play(eye, look)
