#!/usr/bin/env python3
"""Finds people, and says how sure it is.    python3 detect.py rtsp://192.168.1.10/stream"""
from drawing import Drawing
from eye import Eye
from play import play

eye = Eye()


def look(picture):
    drawing = Drawing()
    for person in picture.objects:
        drawing.box(person, f"{person.label} {person.confidence:.0%}")
    drawing.title("FIND", f"{len(picture.objects)} here")
    eye.drawing = str(drawing)


play(eye, look)
