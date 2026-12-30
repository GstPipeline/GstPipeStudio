#!/usr/bin/env python3
"""Turns a robot to the nearest person, and stays with them while they are there."""
from drawing import AMBER, GREY, Drawing
from eye import Eye
from play import play
from robot import in_words, turn_to
from steady import Steady

eye = Eye()
steady = Steady()
target = None  # whom it looks at


def look(picture):
    global target
    picture = steady(picture)
    drawing = Drawing()
    if target not in [person.id for person in picture.objects]:
        nearest = max(picture.objects, key=lambda person: person.height, default=None)
        target = nearest and nearest.id
    for person in picture.objects:
        drawing.box(person, f"#{person.id}", AMBER if person.id == target else GREY)
        if person.id == target:
            drawing.arrow(person.left + person.width / 2, person.top + person.height / 2)
            drawing.note(in_words(turn_to(person)))
    drawing.title("AIM", f"at #{target}" if target is not None else "nobody here")
    eye.drawing = str(drawing)


play(eye, look)
