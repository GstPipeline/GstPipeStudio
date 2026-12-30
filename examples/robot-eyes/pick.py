#!/usr/bin/env python3
"""Click on someone: the picture comes near and goes with them. Click beside them, and it goes back."""
from drawing import AMBER, GREY, Drawing
from eye import Eye
from lens import Lens
from play import play
from steady import Steady
from window import listen

eye = Eye()
lens = Lens()
steady = Steady()
clicked = target = None


def click(x, y):
    global clicked
    clicked = lens.in_camera(x, y)


def look(picture):
    global clicked, target
    picture = steady(picture)
    if clicked:
        x, y = clicked
        there = [p for p in picture.objects if p.left <= x <= p.left + p.width and p.top <= y <= p.top + p.height]
        target, clicked = (there[0].id if there else None), None
    chosen = next((person for person in picture.objects if person.id == target), None)
    if chosen:
        lens.look_at(chosen)
    else:
        lens.look_wide()
    eye.lens = str(lens)
    drawing = Drawing(lens)
    for person in picture.objects:
        drawing.box(person, f"#{person.id}", AMBER if person is chosen else GREY)
    drawing.title("PICK", f"with #{target}, {lens.zoom:.1f}x" if chosen else "click on someone")
    eye.drawing = str(drawing)


listen(eye.element("screen"), click=click)
play(eye, look)
