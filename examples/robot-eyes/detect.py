#!/usr/bin/env python3
"""Finds people, cars and bicycles, and says how sure it is.    python3 detect.py rtsp://192.168.1.10/stream"""
from drawing import AMBER, BLUE, GREEN, Drawing
from eye import Eye
from play import play

COLOURS = {"person": GREEN, "car": BLUE, "bicycle": AMBER}

eye = Eye()
eye.left_out = "3"  # road signs, by their number in detector.txt; the pipeline itself leaves out all but people


def look(picture):
    drawing = Drawing()
    for thing in picture.objects:
        drawing.box(thing, f"{thing.label} {thing.confidence:.0%}", COLOURS[thing.label])
    drawing.title("FIND", f"{len(picture.objects)} here")
    eye.drawing = str(drawing)


play(eye, look)
